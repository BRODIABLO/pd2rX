// Ruff Loot Filter's category data and a player's changes: the data agrees with the seven profiles, changes become
// rules, and a save that is cut off leaves the previous file.
#include "rule_store.h"
#include "rules/personal_changes.h"

#include <cstdio>
#include <set>

using namespace RuffLootFilter;
namespace C = RuffLootFilter::Changes;
namespace fs = std::filesystem;

static int g_failed = 0;
static void Check(bool ok, const std::string& name) {
    if (!ok) {
        std::printf("FAIL %s\n", name.c_str());
        ++g_failed;
    }
}

static const fs::path Root = PD2RX_ROOT;
static C::Catalog g_catalog;
static std::shared_ptr<Schema::FilterRuleTable> g_profiles[C::Strictness];

static std::shared_ptr<Schema::FilterRuleTable> Profile(std::size_t s) {
    const auto file = Root / "companions" / "config" / "filter" / g_catalog.profiles[s];
    return Schema::LoadFilterRuleTable(file, 1, {}, Root / "files");
}

// An item the group's conditions describe, as the plugin would read it from the ground.
static Schema::ItemFacts Item(const Schema::Conditions& c, std::uint32_t code) {
    Schema::ItemFacts item{};
    item.code = code;
    item.quantityKnown = item.qualityKnown = item.socketsKnown = item.etherealKnown = true;
    item.identifiedKnown = item.statsKnown = true;
    item.quantity = 1000000;
    item.quality = c.qualities.empty() ? 2U : c.qualities.front();
    item.sockets = !c.sockets.enabled ? 0 : c.sockets.hasEq ? c.sockets.eq : c.sockets.min;
    item.ethereal = c.etherealEnabled && c.etherealExpected;
    item.identified = true;
    for (const auto& stat : c.stats) {
        const auto value = stat.value.min;
        if (stat.kind == Schema::StatKind::AllResist) {
            for (const std::uint16_t id : {39, 41, 43, 45}) item.SetOrAddStat(id, 0, value);
        } else {
            item.SetOrAddStat(stat.statId, stat.layers.empty() ? 0 : stat.layers.front(), value);
        }
    }
    return item;
}

static std::string Level(const Schema::EvaluatedDecision& d) {
    if (!d.show) return "hide";
    if (!d.hasMinimapIcon) return "show";
    switch (d.minimapShape) {
        case Schema::MinimapShape::Star: return "chase";
        case Schema::MinimapShape::Diamond: return "high";
        case Schema::MinimapShape::Kite: return "notable";
        default: return "good";
    }
}

static Schema::EvaluatedDecision Decide(const Schema::FilterRuleTable& table, const Schema::ItemFacts& item) {
    Schema::EvaluatedDecision out{};
    (void)Schema::ResolveDecision(&table, item, out);
    return out;
}

static std::vector<std::size_t> g_first;  // each group's first rule below

// Each group's conditions, parsed by the plugin's own reader, in the data's order.
static std::shared_ptr<Schema::FilterRuleTable> GroupRules(std::size_t s) {
    std::string text = "{\"version\":3,\"rules\":[";
    std::size_t rules = 0;
    g_first.clear();
    for (const auto& kept : g_catalog.kept) {
        text += std::string(text.back() == '[' ? "" : ",") + "{\"show\":{\"conditions\":" + C::Dump(kept) + "}}";
        ++rules;
    }
    for (const auto& g : g_catalog.groups) {
        g_first.push_back(rules);
        for (const auto& conditions : C::ConditionsTexts(g, {})) {
            text += std::string(text.back() == '[' ? "" : ",") + "{\"show\":{\"conditions\":" + conditions + "}}";
            ++rules;
        }
    }
    std::string error;
    auto table = Schema::ParseFilterRuleTable(text + "]}", Root / "companions" / "config" / "filter" / g_catalog.profiles[s], 1, {},
                                              Root / "files", &error);
    Check(table != nullptr, "every group's conditions load: " + error);
    return table;
}

// The code of an item that belongs to group g, or 0.
static const Schema::Conditions& Of(const Schema::FilterRuleTable& groups, std::size_t g) { return groups.rules[g_first[g]].conditions; }

static std::uint32_t Representative(const Schema::FilterRuleTable& groups, std::size_t g, const std::string& code) {
    const auto& c = Of(groups, g);
    std::vector<std::uint32_t> candidates;
    if (!code.empty()) candidates = {Tables::PackCode(code)};
    else if (!c.codes.empty()) candidates = c.codes;
    else if (!c.typeCodes.empty()) candidates = c.typeCodes;
    else if (!c.tierCodes.empty()) candidates = c.tierCodes;
    else
        for (const char* any : {"amu", "rin", "cm1", "cap", "hax", "pa1", "ssd", "lsd", "bst"}) candidates.push_back(Tables::PackCode(any));
    for (const auto candidate : candidates) {
        const auto item = Item(c, candidate);
        std::size_t first = 0;
        while (first < groups.rules.size() && !groups.rules[first].conditions.Matches(item)) ++first;
        if (first >= g_first[g] && (g + 1 == g_first.size() || first < g_first[g + 1])) return candidate;
    }
    return 0;
}

static void CheckData(const Schema::FilterRuleTable& groups) {
    static const char* Categories[] = {"Runes", "Orbs & currency", "Ubers & bosses", "Maps", "Gems", "Identified skill gear",
                                       "Charms, jewels & jewelry", "Uniques & sets", "Skill rolls & bases",
                                       "Runeword & crafting bases", "White bases", "Rare, crafted & magic gear", "Potions & misc"};
    Check(g_catalog.categories.size() == std::size(Categories), "13 categories");
    for (std::size_t i = 0; i < g_catalog.categories.size() && i < std::size(Categories); ++i)
        Check(g_catalog.categories[i].name == Categories[i], std::string("category ") + Categories[i]);
    std::set<std::string> ids;
    int items = 0, wrong = 0;
    for (std::size_t g = 0; g < g_catalog.groups.size(); ++g) {
        const auto& group = g_catalog.groups[g];
        Check(ids.insert(group.id).second, "one group per id: " + group.id);
        auto codes = group.items;
        if (codes.empty()) codes.push_back({});
        int claimed = 0;
        for (const auto& code : codes) {
            const auto item = Representative(groups, g, code);
            if (item == 0) continue;
            ++claimed;
            ++items;
            for (std::size_t s = 0; s < C::Strictness; ++s) {
                const auto got = Level(Decide(*g_profiles[s], Item(Of(groups, g), item)));
                if (got != group.levels[s] && ++wrong <= 20)
                    Check(false, group.id + " " + group.name + " " + code + " strictness " + std::to_string(s) + ": data " +
                                     group.levels[s] + ", profile " + got);
            }
        }
        Check(claimed == static_cast<int>(codes.size()), "every item of " + group.id + " can belong to it: " +
                                                             std::to_string(claimed) + " of " + std::to_string(codes.size()));
    }
    Check(wrong == 0, std::to_string(wrong) + " levels differ from the profiles");
    std::printf("checked %d items of %zu groups at %zu strictness levels\n", items, g_catalog.groups.size(), C::Strictness);
}

static C::Changes Parse(const std::string& text) {
    C::Changes changes;
    std::string error;
    Check(C::ParseChanges(text, changes, error), "changes parse: " + error);
    return changes;
}

static std::shared_ptr<Schema::FilterRuleTable> Combined(std::size_t s, const C::Changes& changes, C::Applied want = C::Applied::Ok) {
    auto table = Profile(s);
    std::string error;
    const auto file = Root / "companions" / "config" / "filter" / g_catalog.profiles[s];
    const auto got = C::Apply(*table, g_catalog, changes, static_cast<int>(s), file, Root / "files", {}, error);
    Check(got == want, "changes apply: " + error);
    return table;
}

static bool Same(const Schema::EvaluatedDecision& a, const Schema::EvaluatedDecision& b) {
    return a.show == b.show && a.hasName == b.hasName && a.name == b.name && a.hasBackground == b.hasBackground &&
           a.background == b.background && a.hasTextColor == b.hasTextColor && a.textColor == b.textColor &&
           a.hasBorderColor == b.hasBorderColor && a.borderColor == b.borderColor && a.hasDropSound == b.hasDropSound &&
           a.dropSound == b.dropSound && a.hasMinimapIcon == b.hasMinimapIcon && a.minimapShape == b.minimapShape &&
           a.minimapFillColor == b.minimapFillColor && a.minimapBorderColor == b.minimapBorderColor &&
           a.minimapSizePx == b.minimapSizePx && a.hasLightBeam == b.hasLightBeam && a.lightBeam.color == b.lightBeam.color &&
           a.lightBeam.width == b.lightBeam.width && a.lightBeam.height == b.lightBeam.height && a.hasLightGlow == b.hasLightGlow;
}

// With no changes, every rule of every profile gives its own result.
static void CheckNoChanges() {
    for (std::size_t s = 0; s < C::Strictness; ++s) {
        const auto plain = g_profiles[s];
        const auto combined = Combined(s, Parse(R"({"version":1,"groups":{},"items":{}})"));
        Check(combined->rules.size() == plain->rules.size(), "no rule is added or lost");
        int compared = 0;
        for (const auto& rule : plain->rules) {
            const auto& c = rule.conditions;
            const auto& codes = !c.codes.empty() ? c.codes : !c.typeCodes.empty() ? c.typeCodes : c.tierCodes;
            const std::uint32_t code = codes.empty() ? Tables::PackCode("amu") : codes.front();
            const auto item = Item(c, code);
            Check(Same(Decide(*plain, item), Decide(*combined, item)), "same result with no changes, strictness " + std::to_string(s));
            ++compared;
        }
        Check(compared == static_cast<int>(plain->rules.size()), "every rule compared");
    }
}

static std::size_t GroupOf(const std::string& category, const std::string& code) {
    for (std::size_t g = 0; g < g_catalog.groups.size(); ++g) {
        const auto& group = g_catalog.groups[g];
        if (g_catalog.categories[group.category].id == category &&
            std::find(group.items.begin(), group.items.end(), code) != group.items.end())
            return g;
    }
    Check(false, "a group of " + category + " holds " + code);
    return 0;
}

static void CheckChanges(const Schema::FilterRuleTable& groups) {
    const auto& high = g_catalog.groups[GroupOf("runes", "r33")];
    const auto zod = Item(groups.rules[0].conditions, Tables::PackCode("r33"));
    const auto lo = Item(groups.rules[0].conditions, Tables::PackCode("r28"));
    const auto gem = Item(groups.rules[0].conditions, Tables::PackCode("gpv"));

    C::Changes changes;
    changes.SetGroup(high.id, {"hide", {}});
    const auto grouped = Combined(3, changes);
    Check(!Decide(*grouped, zod).show && !Decide(*grouped, lo).show, "a group change changes its items");
    Check(Same(Decide(*grouped, gem), Decide(*g_profiles[3], gem)), "a group change leaves other items");

    changes.SetItem(high.id, "r33", {"good", {}});
    const auto both = Combined(3, changes);
    Check(Level(Decide(*both, zod)) == "good", "a single item's setting beats its group's");
    Check(!Decide(*both, lo).show, "the group's other items keep the group's setting");

    changes.SetGroup(high.id, {});
    const auto single = Combined(3, changes);
    Check(Level(Decide(*single, zod)) == "good" && Level(Decide(*single, lo)) == "chase", "a single item change alone");

    // A strictness change keeps the changes, and what is not changed follows the strictness.
    for (std::size_t s = 0; s < C::Strictness; ++s) {
        const auto table = Combined(s, changes);
        Check(Level(Decide(*table, zod)) == "good", "the change stays at strictness " + std::to_string(s));
        Check(Same(Decide(*table, lo), Decide(*g_profiles[s], lo)), "the rest follows strictness " + std::to_string(s));
    }

    changes.SetGroup(high.id, {"hide", {}});
    changes.ResetItem(high.id, "r33");
    Check(!Decide(*Combined(3, changes), zod).show, "reset of one item: the group's setting is back");
    changes.SetItem(high.id, "r33", {"good", {}});
    changes.ResetAll();
    Check(changes.Empty() && Same(Decide(*Combined(3, changes), zod), Decide(*g_profiles[3], zod)), "reset of everything");
    changes.SetItem(high.id, "r33", {"good", {}});
    changes.ResetGroup(high.id);
    Check(changes.Empty(), "reset of a group resets its items");

    // A look alone keeps the strictness's level; an item's own look beats its group's.
    const auto looks = Parse(R"({"version":1,"groups":{")" + high.id + R"(":{"look":{"dropSound":"Filter02"}}},"items":{")" +
                             high.id + R"(/r33":{"look":{"dropSound":"Filter04"}}}})");
    const auto looked = Combined(3, looks);
    Check(std::string(Decide(*looked, lo).dropSound.data()) == "Filter02", "a group's look");
    Check(std::string(Decide(*looked, zod).dropSound.data()) == "Filter04", "an item's look beats its group's");
    Check(Level(Decide(*looked, zod)) == "chase", "a look keeps the level");

    // A change leaves what an earlier group claims: plain elite bases do not take the ethereal ones.
    std::size_t plain = 0, ethereal = 0;
    for (std::size_t g = 0; g < g_catalog.groups.size(); ++g) {
        if (g_catalog.groups[g].name == "Plain elite bases") plain = g;
        if (g_catalog.groups[g].name == "Ethereal elite bases") ethereal = g;
    }
    const auto code = Representative(groups, plain, {});
    C::Changes hidden;
    hidden.SetGroup(g_catalog.groups[plain].id, {"hide", {}});
    const auto table = Combined(0, hidden);
    const auto eth = Item(Of(groups, ethereal), code);
    Check(!Decide(*table, Item(Of(groups, plain), code)).show, "plain elite bases are hidden");
    Check(Same(Decide(*table, eth), Decide(*g_profiles[0], eth)), "ethereal elite bases keep their own group");

    // Every group and every level gives rules that load.
    C::Changes all;
    for (const auto& group : g_catalog.groups) all.SetGroup(group.id, {"notable", {}});
    (void)Combined(6, all);
    for (const auto level : C::Levels) {
        C::Changes one;
        for (const auto& group : g_catalog.groups) one.SetGroup(group.id, {std::string(level), {}});
        (void)Combined(0, one);
    }

    // Quest items are in no group: no change touches them.
    Schema::ItemFacts quest = Item(Of(groups, plain), Tables::PackCode("d33"));
    for (std::size_t s = 0; s < C::Strictness; ++s) {
        C::Changes every;
        for (const auto& group : g_catalog.groups) every.SetGroup(group.id, {"hide", {}});
        Check(Same(Decide(*Combined(s, every), quest), Decide(*g_profiles[s], quest)), "a change leaves quest items");
    }

    (void)Combined(3, Parse(R"({"version":1,"groups":{"gone.1":{"level":"hide"}}})"));
    (void)Combined(3, Parse(R"({"version":1,"groups":{")" + high.id + R"(":{"look":{"dropSound":5}}}})"), C::Applied::BadChanges);
}

// The group of the data an item belongs to, or the number of groups.
static std::size_t Owner(const Schema::FilterRuleTable& groups, const Schema::ItemFacts& item) {
    std::size_t first = 0;
    while (first < groups.rules.size() && !groups.rules[first].conditions.Matches(item)) ++first;
    if (first == groups.rules.size() || first < g_first.front()) return g_first.size();
    return static_cast<std::size_t>(std::upper_bound(g_first.begin(), g_first.end(), first) - g_first.begin()) - 1;
}

// A group's "mixed" list names the strictness levels where the profile hides some of its items and shows others, or
// shows what the level says is hidden: ethereal and socketed variants that another rule of the profile takes.
static void CheckMixed(const Schema::FilterRuleTable& groups, const Json::Value& data) {
    std::vector<std::set<std::size_t>> found(g_catalog.groups.size()), listed(g_catalog.groups.size());
    std::size_t g = 0;
    for (const auto& category : data["categories"].arrayValues)
        for (const auto& group : category["groups"].arrayValues) {
            for (const auto& s : group["mixed"].arrayValues) listed[g].insert(static_cast<std::size_t>(s.as_uint64()));
            ++g;
        }
    for (g = 0; g < g_catalog.groups.size(); ++g) {
        auto codes = g_catalog.groups[g].items;
        if (codes.empty()) codes.push_back({});
        for (const auto& code : codes) {
            const auto representative = Representative(groups, g, code);
            if (representative == 0) continue;
            for (const bool ethereal : {false, true}) {
                for (std::uint32_t sockets = 0; sockets <= 6; ++sockets) {
                    auto item = Item(Of(groups, g), representative);
                    item.ethereal = ethereal;
                    item.sockets = sockets;
                    if (Owner(groups, item) != g) continue;
                    for (std::size_t s = 0; s < C::Strictness; ++s) {
                        if (Decide(*g_profiles[s], item).show != (g_catalog.groups[g].levels[s] != "hide")) found[g].insert(s);
                    }
                }
            }
        }
    }
    for (g = 0; g < g_catalog.groups.size(); ++g) {
        std::string want;
        for (const auto s : found[g]) want += std::to_string(s) + " ";
        Check(found[g] == listed[g], "mixed list of " + g_catalog.groups[g].id + " is: " + want);
    }
}

// A change of looks alone changes no item's shown or hidden result, in any shipped profile.
static void CheckLooksKeepVisibility(const Schema::FilterRuleTable& groups) {
    const auto look = Parse(R"({"version":1,"groups":{"a":{"look":{"dropSound":"Filter02"}}}})").groups.at("a");
    std::set<std::uint32_t> codes{Tables::PackCode("gld")};
    std::vector<std::vector<Schema::StatCondition>> stats{{}};
    for (const auto& rule : groups.rules) {
        const auto& c = rule.conditions;
        for (const auto* list : {&c.codes, &c.typeCodes, &c.tierCodes}) codes.insert(list->begin(), list->end());
        if (!c.stats.empty()) stats.push_back(c.stats);
    }
    const auto variant = [](std::uint32_t code, std::uint32_t quality, std::uint32_t sockets, bool ethereal, bool identified,
                            const std::vector<Schema::StatCondition>& with) {
        Schema::Conditions c;
        c.stats = with;
        auto item = Item(c, code);
        item.quality = quality;
        item.sockets = sockets;
        item.ethereal = ethereal;
        item.identified = identified;
        return item;
    };
    // `full`: every quality, socket count and stat set. Else the few that single-item changes are tried with.
    const auto compare = [&](const Schema::FilterRuleTable& plain, const Schema::FilterRuleTable& changed,
                             const std::set<std::uint32_t>& which, bool full, int& wrong) {
        const auto one = [&](Schema::ItemFacts item) {
            const auto quantities = item.code == Tables::PackCode("gld")
                                        ? std::vector<std::uint32_t>{1, 999, 1000, 4999, 5000, 9999, 10000, 1000000}
                                        : std::vector<std::uint32_t>{1};
            for (const auto quantity : quantities) {
                item.quantity = quantity;
                if (Decide(plain, item).show != Decide(changed, item).show) ++wrong;
            }
        };
        for (const auto code : which)
            for (std::uint32_t quality = 1; quality <= (full ? 8U : 3U); ++quality)
                for (std::uint32_t sockets = 0; sockets <= 6; sockets += full ? 1 : 4)
                    for (const bool ethereal : {false, true}) {
                        one(variant(code, quality, sockets, ethereal, false, {}));
                        for (std::size_t w = 0; w < (full ? stats.size() : 1); ++w)
                            one(variant(code, quality, sockets, ethereal, true, stats[w]));
                    }
    };
    for (std::size_t s = 0; s < C::Strictness; ++s) {
        C::Changes every;
        for (const auto& group : g_catalog.groups) every.SetGroup(group.id, look);
        int wrong = 0;
        compare(*g_profiles[s], *Combined(s, every), codes, true, wrong);
        Check(wrong == 0, "group looks keep what is shown, strictness " + std::to_string(s) + ": " + std::to_string(wrong) + " differ");
        wrong = 0;
        for (std::size_t g = 0; g < g_catalog.groups.size(); ++g) {
            const auto& group = g_catalog.groups[g];
            C::Changes items;
            std::set<std::uint32_t> own;
            for (const auto& code : group.items) {
                items.SetItem(group.id, code, look);
                own.insert(Tables::PackCode(code));
            }
            if (!items.Empty()) compare(*g_profiles[s], *Combined(s, items), own, false, wrong);
        }
        Check(wrong == 0, "item looks keep what is shown, strictness " + std::to_string(s) + ": " + std::to_string(wrong) + " differ");
    }

    const auto& runeword = *g_catalog.Find("runeword.5");
    const auto base = variant(Tables::PackCode("7ha"), 2, 4, true, true, {});
    for (const std::size_t s : {std::size_t{5}, std::size_t{6}}) {
        C::Changes one;
        one.SetGroup(runeword.id, look);
        Check(Decide(*g_profiles[s], base).show && Decide(*Combined(s, one), base).show,
              "a runeword look keeps an ethereal elite base shown, strictness " + std::to_string(s));
    }
}

// A change to gold keeps the profile's smallest amount unless it hides gold; no other group's change touches gold.
static void CheckGold() {
    const auto gold = g_catalog.groups[GroupOf("misc", "gld")].id;
    static constexpr std::uint32_t Minimum[C::Strictness] = {0, 1000, 1000, 5000, 10000, 10000, 10000};
    const auto pile = [](std::uint32_t quantity) {
        auto item = Item({}, Tables::PackCode("gld"));
        item.quantity = quantity;
        return item;
    };
    const char* changes[] = {R"({"level":"good"})", R"({"look":{"dropSound":"Filter02"}})"};
    for (std::size_t s = 0; s < C::Strictness; ++s) {
        const auto at = std::to_string(s);
        std::vector<std::uint32_t> amounts{std::max(Minimum[s], 1U), Minimum[s] + 1};
        if (Minimum[s] > 0) amounts.push_back(Minimum[s] - 1);
        for (const std::string change : changes) {
            const auto own = Combined(s, Parse(R"({"version":1,"groups":{")" + gold + "\":" + change + "}}"));
            const auto item = Combined(s, Parse(R"({"version":1,"items":{")" + gold + "/gld\":" + change + "}}"));
            const auto other = Combined(s, Parse(R"({"version":1,"groups":{"misc.1":)" + change + "}}"));
            for (const auto amount : amounts) {
                const auto plain = Decide(*g_profiles[s], pile(amount));
                Check(plain.show == (amount >= Minimum[s]), "the profile's gold minimum, strictness " + at);
                for (const auto* table : {own.get(), item.get()})
                    Check(Decide(*table, pile(amount)).show == plain.show,
                          "a gold change keeps the minimum, strictness " + at + ", " + std::to_string(amount) + " " + change);
                Check(Same(Decide(*other, pile(amount)), plain),
                      "another group's change leaves gold, strictness " + at + ", " + std::to_string(amount) + " " + change);
            }
        }
        const auto hidden = Combined(s, Parse(R"({"version":1,"groups":{")" + gold + R"(":{"level":"hide"}}})"));
        Check(!Decide(*hidden, pile(1000000)).show, "hidden gold is hidden, strictness " + at);
    }
}

static void CheckFiles() {
    const auto dir = fs::temp_directory_path() / "pd2rx-loot-changes-check";
    fs::remove_all(dir);
    fs::create_directories(dir);
    const auto file = dir / C::ChangesFile;
    std::string error, text;

    C::Changes first;
    first.SetGroup("runes.1", {"hide", {}});
    first.SetItem("runes.1", "r33", {"good", {}});
    Check(C::Save(file, first, error), "a save works: " + error);
    C::Changes back;
    Check(C::ReadText(file, text) && C::ParseChanges(text, back, error) && C::Serialize(back) == C::Serialize(first),
          "a saved file reads back");

    // A save that stopped half way left its second file behind: the previous file is whole.
    std::ofstream(fs::path(file).concat(L".tmp"), std::ios::binary) << R"({"version":1,"gro)";
    Check(C::ReadText(file, text) && text == C::Serialize(first), "an interrupted save leaves the previous file");
    fs::remove(fs::path(file).concat(L".tmp"));
    // A save that cannot write its second file.
    fs::create_directory(fs::path(file).concat(L".tmp"));
    Check(!C::Save(file, C::Changes{}, error), "a failed save says so");
    Check(C::ReadText(file, text) && text == C::Serialize(first), "a failed save leaves the previous file");

    for (const char* damaged : {"{", R"({"version":2})", R"({"version":1,"groups":{"a":{"level":"best"}}})", R"({"version":1,"items":[]})"}) {
        C::Changes none;
        Check(!C::ParseChanges(damaged, none, error) && none.Empty() && !error.empty(), std::string("refused: ") + damaged);
    }
    std::ofstream(file, std::ios::binary | std::ios::trunc) << "{one";
    const auto one = C::SetAside(file);
    std::ofstream(file, std::ios::binary) << "{two";
    const auto two = C::SetAside(file);
    Check(!fs::exists(file) && one != two && C::ReadText(one, text) && text == "{one" && C::ReadText(two, text) && text == "{two",
          "a damaged file is set aside and never overwritten");
    fs::remove_all(dir);
}

// A look that names one field of a look object keeps the object's other fields: a group's over its level's, and an
// item's over its group's.
static void CheckNestedLooks(const Schema::FilterRuleTable& groups) {
    const auto& high = g_catalog.groups[GroupOf("runes", "r33")];
    const auto zod = Item(groups.rules[0].conditions, Tables::PackCode("r33"));
    const auto level = Decide(*g_profiles[3], zod);
    const auto white = Schema::EvaluatedDecision{.textColor = {1, 1, 1, 1}}.textColor;
    const auto groupLook = [&](const std::string& look) {
        return R"({"version":1,"groups":{")" + high.id + R"(":{"look":)" + look + "}}";
    };
    const auto both = [&](const std::string& group, const std::string& item) {
        return Decide(*Combined(3, Parse(groupLook(group) + R"(,"items":{")" + high.id + R"(/r33":{"look":)" + item + "}}}")),
                      zod);
    };

    const std::string text = R"j({"tooltip":{"textColor":"RGBA(255, 255, 255, 1)"}})j";
    const auto grouped = Decide(*Combined(3, Parse(groupLook(text) + "}")), zod);
    const auto single = Decide(
        *Combined(3, Parse(R"({"version":1,"items":{")" + high.id + R"(/r33":{"look":)" + text + "}}}")), zod);
    for (const auto* d : {&grouped, &single}) {
        Check(d->textColor == white && level.textColor != white, "a text color alone is used");
        Check(level.hasBackground && d->hasBackground && d->background == level.background,
              "a text color alone keeps the background");
        Check(level.hasBorderColor && d->hasBorderColor && d->borderColor == level.borderColor,
              "a text color alone keeps the border");
    }

    const auto tooltip = both(R"j({"tooltip":{"backgroundColor":"RGBA(255, 255, 255, 1)"}})j", text);
    Check(tooltip.textColor == white && tooltip.background == white && tooltip.borderColor == level.borderColor,
          "an item's tooltip field keeps its group's and its level's");
    const auto icon = both(R"({"minimapIcon":{"size":30}})", R"j({"minimapIcon":{"fillColor":"RGBA(255, 255, 255, 1)"}})j");
    Check(icon.minimapFillColor == white && icon.minimapSizePx == 30 && icon.minimapShape == level.minimapShape &&
              icon.minimapBorderColor == level.minimapBorderColor,
          "an item's icon field keeps its group's and its level's");
    const auto beam = both(R"({"lightBeam":{"width":20}})", R"({"lightBeam":{"height":100}})");
    Check(beam.lightBeam.width == 20 && beam.lightBeam.height == 100 && beam.lightBeam.color == level.lightBeam.color,
          "an item's beam field keeps its group's and its level's");
    const auto glow = both(R"({"lightGlow":{"enabled":true}})", R"j({"lightGlow":{"color":"RGBA(255, 255, 255, 1)"}})j");
    Check(glow.hasLightGlow && glow.lightGlow.enabled && glow.lightGlow.color == white,
          "an item's glow field keeps its group's");

    // null is not a field by field change: it is refused as before.
    (void)Combined(3, Parse(groupLook(R"({"tooltip":null})") + "}"), C::Applied::BadChanges);
}

// A look object that names some of its keys never makes the changes file refused: a level may have none to complete it.
static void CheckPartialLooks(const Schema::FilterRuleTable& groups) {
    const char* const Partial[] = {
        R"("tooltip":{})",
        R"j("tooltip":{"textColor":"RGBA(255, 255, 255, 1)"})j",
        R"j("tooltip":{"backgroundColor":"RGBA(255, 255, 255, 1)"})j",
        R"j("tooltip":{"borderColor":"RGBA(255, 255, 255, 1)"})j",
        R"("minimapIcon":{})",
        R"("minimapIcon":{"size":30})",
        R"("minimapIcon":{"shape":"star"})",
        R"j("minimapIcon":{"borderColor":"RGBA(255, 255, 255, 1)"})j",
        R"j("minimapIcon":{"fillColor":"RGBA(255, 255, 255, 1)"})j",
        R"j("minimapIcon":{"shape":"star","fillColor":"RGBA(255, 255, 255, 1)","size":30})j",
        R"("lightBeam":{})",
        R"("lightBeam":{"width":20})",
        R"("lightBeam":{"height":100})",
        R"j("lightBeam":{"color":"RGBA(255, 255, 255, 1)"})j",
        R"("lightBeam":{"durationMs":1000})",
        R"("lightGlow":{})",
        R"("lightGlow":{"enabled":true})",
        R"j("lightGlow":{"color":"RGBA(255, 255, 255, 1)"})j",
        R"("lightGlow":{"durationMs":1000})",
    };
    for (const std::string part : Partial) {
        const auto entry = R"({"look":{)" + part + "}}";
        std::string all, each;
        for (const auto& group : g_catalog.groups) {
            all += (all.empty() ? "\"" : ",\"") + group.id + "\":" + entry;
            if (!group.items.empty()) each += (each.empty() ? "\"" : ",\"") + group.id + "/" + group.items.front() + "\":" + entry;
        }
        const auto changes = Parse(R"({"version":1,"groups":{)" + all + "}}");
        const auto items = Parse(R"({"version":1,"items":{)" + each + "}}");
        for (std::size_t s = 0; s < C::Strictness; ++s) {
            const int failed = g_failed;
            (void)Combined(s, changes);
            (void)Combined(s, items);
            if (g_failed != failed) Check(false, "partial look " + part + " at strictness " + std::to_string(s));
        }
    }

    const auto* white = g_catalog.Find("white.2");
    Check(white != nullptr && white->levels[4] == "show", "white.2 has the level show at strictness 4");
    if (!white) return;
    const auto g = static_cast<std::size_t>(white - g_catalog.groups.data());
    const auto item = Item(Of(groups, g), Representative(groups, g, white->items.empty() ? std::string{} : white->items.front()));
    const auto shown = Decide(*Combined(4, Parse(R"({"version":1,"groups":{"white.2":{"look":{"minimapIcon":{"size":30}}}}})")), item);
    Check(shown.show && !shown.hasMinimapIcon, "an icon its level cannot complete is left out");

    // null and bad values are still refused.
    for (const std::string part : {R"("minimapIcon":null)", R"("lightGlow":null)", R"("minimapIcon":"star")",
                                   R"j("minimapIcon":{"shape":5,"borderColor":"RGBA(0, 0, 0, 1)","fillColor":"RGBA(0, 0, 0, 1)"})j",
                                   R"("lightGlow":{"enabled":null})"}) {
        (void)Combined(4, Parse(R"({"version":1,"groups":{"white.2":{"look":{)" + part + "}}}}"), C::Applied::BadChanges);
    }
}

int main() {
    std::string text, error;
    const auto data = Root / "companions" / "config" / C::DataFile;
    Check(C::ReadText(data, text) && C::ParseCatalog(text, g_catalog, error), "the category data loads: " + error);
    if (g_failed) return 1;
    for (std::size_t s = 0; s < C::Strictness; ++s) {
        g_profiles[s] = Profile(s);
        Check(g_profiles[s] != nullptr, "profile " + g_catalog.profiles[s]);
    }
    if (g_failed) return 1;
    Check(g_catalog.StrictnessOf("pd2r-strict.json") == 3 && g_catalog.StrictnessOf("mine.json") == -1, "only shipped profiles");
    const auto groups = GroupRules(0);
    if (!groups) return 1;
    CheckData(*groups);
    Json::Value json;
    std::size_t line{};
    Check(Json::Parse(text, json, &line, &error), "the category data parses");
    CheckMixed(*groups, json);
    CheckLooksKeepVisibility(*groups);
    CheckGold();
    CheckNoChanges();
    CheckChanges(*groups);
    CheckNestedLooks(*groups);
    CheckPartialLooks(*groups);
    CheckFiles();
    std::printf(g_failed ? "%d failed\n" : "loot changes check passed\n", g_failed);
    return g_failed != 0;
}
