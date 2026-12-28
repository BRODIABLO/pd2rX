// Ruff Loot Filter's matching: first match, `continue`, hidden items, and the label text.
#include "label_text.h"

#include <algorithm>
#include <cstdio>
#include <limits>
#include <string>
#include <vector>

using namespace RuffLootFilter;

#include "commands.h"
#include "ground_items.h"
#include "item_stats.h"
#include "join_labels.h"
#include "map_icons.h"
#include "pickup.h"
#include "sell_price.h"
#include "settings_client.h"

static int g_failed = 0;
static void Check(bool ok, const char* name) {
    if (!ok) {
        std::printf("FAIL %s\n", name);
        ++g_failed;
    }
}

static Schema::FilterRule Rule(const char* code, bool show, bool more = false) {
    Schema::FilterRule rule{};
    rule.code = Tables::PackCode(code);
    rule.show = show;
    rule.continueEvaluation = more;
    return rule;
}

static Schema::EvaluatedDecision Decide(std::vector<Schema::FilterRule> rules, const char* code) {
    Schema::FilterRuleTable table{};
    table.rules = std::move(rules);
    Schema::ItemFacts item{};
    item.code = Tables::PackCode(code);
    Schema::EvaluatedDecision out{};
    (void)Schema::ResolveDecision(&table, item, out);
    return out;
}

static std::string Text(const Schema::EvaluatedDecision& d, const char* native, std::uint32_t quantity, bool gold = false) {
    char out[124]{};
    return std::string(out, BuildLabelText(d, native, quantity, gold, out, sizeof(out)));
}

static void CheckPickup() {
    namespace P = RuffLootFilter::Pickup;
    constexpr P::Click plain{.left = true, .standStill = false, .onGroundItem = true, .controller = false};
    Check(P::Stops(plain, true, false, false), "a plain click leaves a hidden item");
    Check(!P::Stops(plain, false, false, false), "a plain click takes a shown item");
    Check(!P::Stops(plain, true, false, P::ShowsHidden(true, false, true, false)), "Ctrl + click takes a hidden item");
    Check(P::Stops(plain, true, false, P::ShowsHidden(false, false, true, false)), "Ctrl does nothing with the setting off");
    Check(!P::Stops(plain, true, true, false), "hidden gold is taken");
    Check(!P::Stops({true, true, true, false}, true, false, false), "a stand-still attack goes on");
    Check(!P::Stops({true, false, false, false}, true, false, false), "only a ground item is guarded");
    Check(!P::Stops({true, false, true, true}, true, false, false), "a controller is left alone");
    Check(P::ShowsHidden(true, true, false, true) && !P::ShowsHidden(true, true, true, false), "LB, not Ctrl, on a controller");
}

static std::uint32_t g_triangles = 0;
static std::uint32_t g_outlinePoints = 0;

static void CheckMapIcons() {
    namespace M = RuffLootFilter::MapIcons;
    using S = Schema::MinimapShape;
    for (const S shape : {S::Diamond, S::Circle, S::Square, S::Triangle, S::TriangleDown, S::Star, S::Spark, S::Kite, S::Hexagon,
                          S::Cross, S::Chevron, S::Bullseye}) {
        const auto o = M::ShapeOutline(shape, 100.0f, 200.0f, 10.0f);
        bool fills = o.count >= 3;
        bool inside = true;
        for (std::uint32_t i = 0; i < o.count; ++i) {
            const auto a = o.points[i];
            const auto b = o.points[(i + 1) % o.count];
            // Every triangle from the center turns the same way: together they cover the shape once.
            fills &= (a.x - o.center.x) * (b.y - o.center.y) - (a.y - o.center.y) * (b.x - o.center.x) > 1.0f;
            inside &= std::fabs(a.x - 100.0f) < 10.01f && std::fabs(a.y - 200.0f) < 10.01f;
        }
        const std::string name = "map shape " + std::to_string(static_cast<int>(shape));
        Check(fills, (name + " is filled once").c_str());
        Check(inside, (name + " keeps its size").c_str());
    }
    Check(M::ShapeOutline(S::Triangle, 0, 0, 10).points[0].y < -9.9f, "a triangle points up");
    Check(M::ShapeOutline(S::TriangleDown, 0, 0, 10).points[0].y > 9.9f, "a triangleDown points down");
    Check(M::OnGround(3) && M::OnGround(5) && !M::OnGround(0) && !M::OnGround(4), "only ground items have icons");

    D2RL::OverlayService overlay{};
    overlay.drawTriangles = [](const D2RL::PluginContext*, D2RL::Overlay::CanvasHandle, D2RL::Overlay::ImageHandle,
                               const D2RL::Overlay::Vertex*, std::uint32_t vertices, const std::uint16_t* indices,
                               std::uint32_t count) noexcept {
        for (std::uint32_t i = 0; i < count; ++i) Check(indices[i] < vertices, "a fill index is in range");
        g_triangles = count / 3;
        return D2RL::Overlay::Result::Success;
    };
    overlay.drawPolyline = [](const D2RL::PluginContext*, D2RL::Overlay::CanvasHandle, const D2RL::Overlay::Point*,
                              std::uint32_t count, const D2RL::Overlay::Color*, float, bool closed) noexcept {
        g_outlinePoints = closed ? count : 0;
        return D2RL::Overlay::Result::Success;
    };
    auto icon = Rule("r01", true);
    icon.hasMinimapIcon = true;
    icon.minimapShape = S::Star;
    icon.minimapFillColor = {1, 0, 0, 1};
    const auto shown = Decide({icon}, "r01");
    M::Draw(nullptr, overlay, {}, 50, 50, shown);
    Check(shown.hasMinimapIcon && g_triangles == 10 && g_outlinePoints == 0, "a clear border is not drawn");
    icon.minimapBorderColor = {1, 1, 1, 1};
    M::Draw(nullptr, overlay, {}, 50, 50, Decide({icon}, "r01"));
    Check(g_outlinePoints == 10, "the border is drawn");
    icon.continueEvaluation = true;
    Check(!Decide({icon, Rule("r01", false)}, "r01").hasMinimapIcon, "a hidden item has no map icon");
}

// A fake unit list that filters as the PluginSDK documents UnitQuery.
static void CheckMapScan() {
    namespace M = RuffLootFilter::MapIcons;
    namespace U = D2RL::Units;
    static bool unreadable, refused;
    unreadable = refused = false;
    D2RL::UnitService units{};
    units.forEachUnit = [](const D2RL::PluginContext* context, const U::UnitQuery* query, U::UnitCallback visit, void* user,
                           std::uint32_t*) noexcept {
        if (refused) return U::Result::WrongThread;
        // A Cap on the ground, a Hand Axe on the ground, a falling Cap, and a Cap in the bag.
        constexpr std::uint32_t list[][2] = {{319, 3}, {0, 3}, {319, 5}, {319, 0}};
        std::uint32_t id = 0;
        for (const auto& [classId, mode] : list) {
            U::UnitInfo unit{};
            unit.identity = U::Identity(D2RL::Lifecycle::UnitType::Item, ++id);
            unit.identity.classId = classId;
            unit.mode = mode;
            unit.x = 5000 + id;
            unit.y = 6000 + id;
            const bool wanted = query->classId == D2RL::Lifecycle::InvalidUnitId || query->classId == classId;
            if ((query->kindMask & U::KindItem) && wanted && visit(context, &unit, user) == U::Visit::Stop) break;
        }
        return U::Result::Success;
    };
    units.handleFromIdentity = [](const D2RL::PluginContext*, const D2RL::Lifecycle::UnitIdentity* unit, D2RL::UnitHandle* handle) noexcept {
        *handle = unit->classId + 1;
        return U::Result::Success;
    };
    D2RL::ItemService items{};
    items.getItemInfoForUnit = [](const D2RL::PluginContext*, D2RL::UnitHandle unit, D2RL::Items::ItemInfo* info) noexcept {
        if (unreadable) return D2RL::Items::Result::WrongThread;
        info->classId = static_cast<std::uint32_t>(unit - 1);
        return D2RL::Items::Result::Success;
    };
    std::vector<M::Icon> icons;
    const auto scan = [&] {
        return M::Scan(nullptr, units, items, AllItems(), icons, [](const D2RL::Items::ItemInfo& info, Schema::EvaluatedDecision& d) {
            d.matched = true;
            d.hasMinimapIcon = info.classId == 319;
        });
    };
    const auto all = scan();
    Check(all.listed == 4 && all.onGround == 3 && all.unread == 0, "a map scan lists items of every class");
    Check(icons.size() == 2 && icons[0].at.x == 5001.0f && icons[0].at.y == 6001.0f, "both caps on the ground get an icon, at their place");
    unreadable = true;
    const auto none = scan();
    Check(icons.empty() && none.unread == 3 && none.step && none.code == static_cast<std::uint32_t>(D2RL::Items::Result::WrongThread),
          "an item that cannot be read is counted");
    unreadable = false;
    (void)scan();
    refused = true;
    Check(scan().result == U::Result::WrongThread && icons.empty(), "a refused scan leaves no old icon");
    M::Once once;
    Check(once.First(9) && !once.First(9) && once.First(12), "each result is told once");
    using R = D2RL::Overlay::Result;
    Check(M::NoMap(R::NotReady, false) == M::Tell::Nothing, "no map at the main menu is not logged");
    Check(M::NoMap(R::NotReady, true) == M::Tell::Info, "no map while an area loads is no warning");
    Check(M::NoMap(R::WrongThread, true) == M::Tell::Warning && M::NoMap(R::Unavailable, true) == M::Tell::Warning,
          "a map that cannot be read in a game is a warning");
    D2RL::OverlayService overlay{};
    overlay.drawTriangles = [](const D2RL::PluginContext*, D2RL::Overlay::CanvasHandle, D2RL::Overlay::ImageHandle, const D2RL::Overlay::Vertex*,
                               std::uint32_t, const std::uint16_t*, std::uint32_t) noexcept { return D2RL::Overlay::Result::StaleCanvas; };
    Schema::EvaluatedDecision style{};
    style.minimapFillColor = {1, 0, 0, 1};
    style.minimapBorderColor = {};
    Check(M::Draw(nullptr, overlay, {}, 50, 50, style) == D2RL::Overlay::Result::StaleCanvas, "a refused drawing is not counted as drawn");
}

static void CheckJoinLabels() {
    using namespace RuffLootFilter::JoinLabels;
    const Update off{.now = 1000, .ready = true, .wanted = true};
    const auto at = [](Update u, std::uint64_t now) { u.now = now; return u; };
    Update on = off;
    on.on = on.panel = true;
    {
        Joiner j;
        Check(j.Next({.now = 900, .wanted = true}) == Step::None, "nothing while loading");
        Check(j.Next(off) == Step::TurnOn, "labels go on at join");
        Check(j.Next(at(off, 1249)) == Step::None && j.Next(at(off, 1250)) == Step::TurnOn, "tried again after 250 ms");
        Check(j.Next(at(on, 1300)) == Step::None && j.Next(at(on, 2299)) == Step::None, "watched for a second");
        Check(j.Next(at(on, 2300)) == Step::Shown && j.Next(at(off, 2400)) == Step::None, "then left to the player");
        Check(j.Next({.now = 3000}) == Step::None && j.Next(at(off, 4000)) == Step::TurnOn, "the next join starts over");
    }
    {
        Joiner j;
        Update unwanted = off;
        unwanted.wanted = false;
        Check(j.Next(unwanted) == Step::None && j.Next(at(off, 1100)) == Step::None, "the setting counts at the join only");
        Update pad = on;
        pad.wanted = pad.panel = false;
        pad.controller = true;
        Update keys = pad;
        keys.controller = false;
        Check(j.Next(at(pad, 1200)) == Step::None && j.Next(at(keys, 1300)) == Step::TurnOn, "from controller to keyboard");
    }
    {
        Joiner j;
        (void)j.Next(off);
        Update alt = off;
        alt.altDown = true;
        Check(j.Next(at(alt, 1300)) == Step::TurnOn, "Alt held since before the try is no choice");
        (void)j.Next(at(off, 1310));
        Check(j.Next(at(alt, 1600)) == Step::None && j.Next(at(off, 1900)) == Step::None, "Alt pressed after it stops us");
    }
    {
        Joiner j;
        int tries = 0;
        Step last = Step::None;
        for (std::uint64_t t = 1000; t <= 12000 && last != Step::GaveUp; t += 50) {
            last = j.Next(at(off, t));
            tries += last == Step::TurnOn;
        }
        Check(last == Step::GaveUp && tries == 40, "given up after 10 s");
    }
    {
        Joiner j;
        (void)j.Next(off);
        int redos = 0;
        Step last = Step::None;
        for (std::uint64_t t = 1010; last != Step::GaveUp && t < 1500; t += 20) {
            (void)j.Next(at(on, t));
            last = j.Next(at(off, t + 10));
            redos += last == Step::TurnOn;
        }
        Check(redos == 4 && last == Step::GaveUp, "four redos at most");
    }
}

static void CheckFilterDropdown() {
    namespace H = RuffLootFilter::SettingsHost;
    H::Profiles found(2);
    found[0] = {.path = "a/one.json", .displayName = "One", .shortPath = "filter/one.json"};
    found[1] = {.path = "a/two.json", .displayName = "Two", .shortPath = "filter/two.json"};
    Check(H::OptionTexts(found) == std::vector<std::string>{"None (Off)", "One", "Two"}, "dropdown lists None first");
    Check(H::OptionOf(found, "a/two.json") == 2, "the active filter is selected");
    Check(H::OptionOf(found, {}) == 0 && H::OptionOf(found, "a/gone.json") == 0, "no filter selects None");
    Check(H::OptionOf(found, "a/two.json", false) == 0, "a filter switched off shows None (Off)");
    Check(H::SavedName(found, 0) == "none", "None is saved as none");
    Check(H::SavedName(found, 1) == "filter/one.json", "a pick is saved by its path");
    Check(H::SavedName(found, 3).empty() && H::SavedName(found, -1).empty(), "an unknown option saves nothing");
}

static void CheckCommands() {
    namespace C = RuffLootFilter::Commands;
    const auto is = [](const char* typed, C::Action action) { return C::Parse(typed).action == action; };
    const auto sets = [](const char* typed, const char* key, C::Want want) {
        const auto c = C::Parse(typed);
        return c.action == C::Action::Setting && std::string_view(c.key) == key && c.want == want;
    };
    Check(is("status", C::Action::Status) && is("reload", C::Action::Reload), "/filter status and reload");
    Check(is("on", C::Action::On) && is(" OFF ", C::Action::Off), "/filter on and off, in any case");
    Check(is("", C::Action::Toggle) && is("toggle", C::Action::Toggle), "/filter alone switches, as in Pyre's");
    Check(sets("minimap", "minimap_icons", C::Want::Flip) && sets("sound  off", "drop_sounds", C::Want::Off), "/filter minimap, sound off");
    Check(sets("sound3d on", "drop_sound_3d_attenuation", C::Want::On) && sets("attenuation", "drop_sound_3d_attenuation", C::Want::Flip),
          "/filter sound3d and attenuation");
    Check(sets("alt off", "alt_pickup_override", C::Want::Off) && sets("ctrl on", "alt_pickup_override", C::Want::On), "/filter alt and ctrl");
    Check(sets("autoreload", "auto_reload", C::Want::Flip), "/filter autoreload");
    for (const char* bad : {"perf", "statuss", "on off", "sound loud", "sound on on"}) Check(is(bad, C::Action::Usage), bad);
    Check(C::Wanted(C::Want::Flip, false) && !C::Wanted(C::Want::Flip, true) && !C::Wanted(C::Want::Off, true), "switch or set");
    Check(std::string_view(C::Usage).size() <= C::MaxLine, "the usage line fits in chat");
    Check(C::StateLine({true, "One", true, 12, 3}) == "Loot filter: on. Filter: One, 12 rules, 3 of them hide items.", "state: on");
    Check(C::StateLine({false, "One", true, 12, 3}).starts_with("Loot filter: off. Filter: One."), "state: off");
    Check(C::StateLine({true, "", false, 0, 0}).starts_with("Loot filter: off. No filter"), "state: no filter chosen");
    Check(C::StateLine({true, "One", false, 0, 0}).ends_with("not loaded."), "state: not loaded");
    const auto cut = C::Line("\xE9\n" + std::string(400, 'x'));
    Check(cut.size() == C::MaxLine && cut.starts_with("??x") && cut.ends_with("x..."), "a long line is cut to plain text");
}

// PluginSDK as its headers document it, for one item on the ground.
struct FakeItem {
    std::vector<D2RL::Stats::StatEntry> totals;
    std::vector<D2RL::Items::ItemStatValue> own;
    D2RL::Items::Result details = D2RL::Items::Result::Success;
    int handlesMade = 0;
};
static FakeItem g_item;
constexpr D2RL::UnitHandle FakeUnit = 77;
constexpr D2RL::ItemHandle FakeHandle = 99;

static D2RL::Stats::Result __cdecl FakeForEachStat(const D2RL::PluginContext* context, D2RL::UnitHandle unit, D2RL::Stats::ValueKind kind,
                                                   D2RL::Stats::StatCallback callback, void* user, std::uint32_t*) noexcept {
    if (kind != D2RL::Stats::ValueKind::Base && kind != D2RL::Stats::ValueKind::Effective) return D2RL::Stats::Result::Unsupported;
    if (unit != FakeUnit) return D2RL::Stats::Result::NotFound;
    for (const auto& entry : g_item.totals) (void)callback(context, &entry, user);
    return D2RL::Stats::Result::Success;
}
static D2RL::Units::Result __cdecl FakeToItemHandle(const D2RL::PluginContext*, D2RL::UnitHandle unit, D2RL::ItemHandle* item) noexcept {
    if (unit != FakeUnit) return D2RL::Units::Result::NotFound;
    ++g_item.handlesMade;
    *item = FakeHandle;
    return D2RL::Units::Result::Success;
}
static D2RL::Items::Result __cdecl FakeDetails(const D2RL::PluginContext*, D2RL::ItemHandle item, D2RL::Items::ItemDetails* details,
                                               D2RL::Items::ItemStatValue* stats, std::uint32_t capacity) noexcept {
    if (item != FakeHandle) return D2RL::Items::Result::InvalidArgument;
    if (g_item.details != D2RL::Items::Result::Success) return g_item.details;
    details->statCount = static_cast<std::uint32_t>(g_item.own.size());
    if (capacity < g_item.own.size()) return D2RL::Items::Result::InvalidArgument;
    std::copy(g_item.own.begin(), g_item.own.end(), stats);
    return D2RL::Items::Result::Success;
}

static void CheckItemStats() {
    using D2RL::Items::Result;
    D2RL::ItemService items{};
    items.serviceSize = sizeof(items);
    items.serviceVersion = items.AbiVersion;
    items.getItemDetails = &FakeDetails;
    D2RL::StatService stats{};
    stats.serviceSize = sizeof(stats);
    stats.serviceVersion = stats.AbiVersion;
    stats.forEachStat = &FakeForEachStat;
    D2RL::UnitService units{};
    units.serviceSize = sizeof(units);
    units.serviceVersion = units.AbiVersion;
    units.toItemHandle = &FakeToItemHandle;
    const ItemStats::Services sdk{nullptr, &items, &stats, &units};

    // Hides an item whose stat is at least `least`.
    const auto hides = [](Schema::StatKind kind, std::uint16_t id, std::int32_t least) {
        Schema::FilterRule rule{};
        rule.usesConditions = true;
        rule.show = false;
        Schema::StatCondition stat{};
        stat.kind = kind;
        stat.statId = id;
        stat.value.enabled = stat.value.hasMin = true;
        stat.value.min = least;
        rule.conditions.stats.push_back(stat);
        Schema::FilterRuleTable table{};
        table.generation = 1;
        table.usesStats = true;
        table.usesEnhancedStats = kind == Schema::StatKind::EnhancedDamage || (id >= 16 && id <= 18);
        table.rules.push_back(rule);
        return table;
    };
    const auto defense = hides(Schema::StatKind::Standard, 16, 15);
    const auto damage = hides(Schema::StatKind::EnhancedDamage, 0, 15);
    const auto life = hides(Schema::StatKind::Standard, 7, 20);

    D2RL::Items::ItemInfo byUnit{};  // as getItemInfoForUnit fills it: no item handle
    byUnit.unit = FakeUnit;
    byUnit.runtimeId = 5;
    byUnit.code = Tables::PackCode("cap");
    byUnit.quality = static_cast<D2RL::Items::Quality>(3);
    auto byHandle = byUnit;
    byHandle.handle = FakeHandle;

    static Cache::UnitEvaluationCache cache;
    ItemStats::Failure failed{};
    const auto hidden = [&](const D2RL::Items::ItemInfo& info, const Schema::FilterRuleTable& table) {
        Schema::ItemFacts facts{};
        Schema::EvaluatedDecision decision{};
        failed = ItemStats::Evaluate(sdk, cache, info, table, 1000, facts, decision);
        return decision.matched && !decision.show;
    };
    const auto fresh = [&](const D2RL::Items::ItemInfo& info, const Schema::FilterRuleTable& table) {
        cache.Clear();
        return hidden(info, table);
    };

    g_item = {.totals = {{31, 0, 5, 0}}, .own = {{16, 0, 15, 0}}};
    Check(fresh(byUnit, defense) && !failed, "enhanced defense is read from a unit handle");
    Check(g_item.handlesMade == 1, "a unit read gets its item handle");
    Check(fresh(byHandle, defense) && g_item.handlesMade == 1, "a label's own item handle is used");
    g_item.own = {{16, 0, 14, 0}};
    Check(!fresh(byUnit, defense) && !failed, "a lower enhanced defense does not match");
    g_item.own = {{16, 0, 10, 0}, {16, 0, 5, 0}};
    Check(fresh(byUnit, defense), "enhanced defense from two lists is added up");
    g_item.own = {{17, 0, 15, 0}, {18, 0, 15, 0}};
    Check(fresh(byUnit, damage), "enhanced damage is read from a unit handle");
    g_item.totals = {{7, 0, 20 * 256, 0}};
    Check(fresh(byUnit, life), "20 life is 20 points");
    g_item.totals = {{7, 0, 19 * 256, 0}};
    Check(!fresh(byUnit, life) && !failed, "19 life is not 20");

    // A failed read shows the item, is not stored, and is tried again.
    g_item = {.own = {{16, 0, 15, 0}}, .details = Result::Unavailable};
    Check(!fresh(byUnit, defense) && failed && std::string(failed.step) == "getItemDetails" &&
              failed.result == static_cast<std::uint32_t>(Result::Unavailable), "a failed read shows the item and says why");
    g_item.details = Result::Success;
    Check(hidden(byUnit, defense) && !failed, "a failed read is not stored");
    g_item.details = Result::Unavailable;
    Check(hidden(byUnit, defense) && !failed, "a good read is stored");
    const auto below = [&] {  // hides an item WITHOUT the stat
        auto table = defense;
        auto& value = table.rules[0].conditions.stats[0].value;
        value.hasMin = false;
        value.hasMax = true;
        value.max = 5;
        return table;
    }();
    Check(!fresh(byUnit, below) && failed, "a failed read never counts as no enhanced defense");
    g_item.own.assign(129, {16, 0, 1, 0});
    g_item.details = Result::Success;
    Check(!fresh(byUnit, below) && failed, "an item with too many entries is shown");
    g_item = {.totals = std::vector<D2RL::Stats::StatEntry>(1)};
    g_item.totals.clear();
    for (std::uint32_t i = 0; i <= Schema::MaximumItemStats; ++i) g_item.totals.push_back({100 + i, 0, 1, 0});
    Check(!fresh(byUnit, below) && failed, "an item with too many totals is shown");

    // Only a rule that asks for enhanced stats needs the second read.
    g_item = {.totals = {{7, 0, 20 * 256, 0}}, .details = Result::Unavailable};
    Check(fresh(byUnit, life) && !failed && g_item.handlesMade == 0, "another stat needs no item handle");
    auto unidentified = byUnit;
    unidentified.quality = static_cast<D2RL::Items::Quality>(4);
    Check(!fresh(unidentified, defense) && !failed && g_item.handlesMade == 0, "an unidentified magic item's stats are not read");
    auto gold = byUnit;
    gold.code = Tables::PackCode("gld");
    Check(fresh(gold, below) && !failed && g_item.handlesMade == 0, "gold has no enhanced defense to read");
}

// The game and PluginSDK for one item's sell price. Each field is one thing the price function must be guarded against.
struct FakeGame {
    std::uint32_t player[4] = {0, 1, 1, 1};
    std::uint32_t item[4] = {4, 319, 5, 3};  // type, class, id, mode
    std::uint32_t difficulty = 2;
    bool session = true, hasPlayer = true, quests = true, held = false, host = false, itemFound = true, itemNull = false;
    std::int32_t gold = 5000;
    int calls = 0;
    bool rightCall = true;
};
static FakeGame g_game;
constexpr D2RL::UnitHandle FakePlayer = 11;

static void CheckSellPrice() {
    namespace P = RuffLootFilter::SellPrice;
    namespace U = D2RL::Units;
    using P::Unit;
    static int questRecord;
    D2RL::UnitService units{};
    units.serviceSize = sizeof(units);
    units.serviceVersion = units.AbiVersion;
    units.toItemHandle = &FakeToItemHandle;
    units.getSessionInfo = [](const D2RL::PluginContext*, U::SessionInfo* info) noexcept {
        info->difficulty = g_game.difficulty;
        return g_game.session ? U::Result::Success : U::Result::Unavailable;
    };
    units.getLocalPlayer = [](const D2RL::PluginContext*, D2RL::UnitHandle* player) noexcept {
        *player = FakePlayer;
        return g_game.hasPlayer ? U::Result::Success : U::Result::NotFound;
    };
    units.withNativeUnit = [](const D2RL::PluginContext* context, D2RL::UnitHandle unit, U::NativeUnitCallback visit, void* user) noexcept {
        if (unit != FakePlayer && !g_game.itemFound) return U::Result::NotFound;
        auto* game = g_game.host ? reinterpret_cast<D2RL::Native::Game*>(&g_game) : nullptr;
        void* const native = unit == FakePlayer ? g_game.player : g_game.itemNull ? nullptr : g_game.item;
        visit(context, game, static_cast<Unit*>(native), user);
        return U::Result::Success;
    };
    D2RL::StatService stats{};
    stats.serviceSize = sizeof(stats);
    stats.serviceVersion = stats.AbiVersion;
    stats.forEachStat = &FakeForEachStat;
    D2RL::ItemService items{};
    items.serviceSize = sizeof(items);
    items.serviceVersion = items.AbiVersion;
    items.getItemDetails = &FakeDetails;

    P::Reader reader{nullptr, &units, {}, true};
    reader.game.questRecord = []() noexcept -> void* { return g_game.quests ? &questRecord : nullptr; };
    reader.game.parentOwner = [](Unit* item, std::int32_t* out) noexcept {
        if (reinterpret_cast<std::uint32_t*>(item) != g_game.item || out) g_game.rightCall = false;
        return g_game.held ? item : nullptr;
    };
    reader.game.price = [](Unit* player, Unit* item, std::uint8_t difficulty, void* quests, std::int32_t npc, std::int32_t kind) noexcept {
        ++g_game.calls;
        if (reinterpret_cast<std::uint32_t*>(player) != g_game.player || reinterpret_cast<std::uint32_t*>(item) != g_game.item ||
            difficulty != g_game.difficulty || quests != &questRecord || npc != 0x201 || kind != 1) {
            g_game.rightCall = false;
        }
        return g_game.gold;
    };

    D2RL::Items::ItemInfo ground{};
    ground.unit = FakeUnit;
    ground.runtimeId = 5;
    ground.classId = 319;
    ground.code = Tables::PackCode("cap");
    ground.quality = static_cast<D2RL::Items::Quality>(4);
    ground.stateFlags = D2RL::Items::ItemStateIdentified;

    // Hides what sells for less than 1000, keeps the rest.
    Schema::FilterRule cheap{};
    cheap.usesConditions = true;
    cheap.show = false;
    cheap.conditions.sellPrice.enabled = cheap.conditions.sellPrice.hasMax = true;
    cheap.conditions.sellPrice.max = 999;
    Schema::FilterRuleTable table{};
    table.generation = 1;
    table.usesSellPrice = true;
    table.rules.push_back(cheap);

    static Cache::UnitEvaluationCache cache;
    const P::Reader* prices = &reader;
    ItemStats::Failure failed{};
    Schema::ItemFacts facts{};
    Schema::EvaluatedDecision decision{};
    const auto look = [&](const D2RL::Items::ItemInfo& info) {
        decision = {};
        failed = ItemStats::Evaluate({nullptr, &items, &stats, &units, prices}, cache, info, table, 1000, facts, decision);
        return decision.matched && !decision.show;
    };
    const auto fresh = [&](const D2RL::Items::ItemInfo& info) {
        cache.Clear();
        return look(info);
    };

    g_game = {};
    Check(!fresh(ground) && !failed && facts.sellPriceKnown && facts.sellPrice == 5000, "a good price is not below 1000");
    Check(g_game.calls == 1 && g_game.rightCall, "the price is asked of Malah, for the local player, once");
    Check(!look(ground) && g_game.calls == 1, "a price is stored");
    g_game = {.gold = 999};
    Check(fresh(ground) && !failed, "a low price matches");
    reader.uiThread = false;
    Check(look(ground) && g_game.calls == 1, "another thread may use the stored decision");
    reader.uiThread = true;
    g_game = {};
    g_game.item[3] = 5;
    Check(!fresh(ground) && g_game.calls == 1, "a falling item has a price");

    // Every guard: no call, the item shows, nothing is stored.
    const auto guarded = [&](FakeGame bad, P::Why why, const char* name) {
        g_game = bad;
        g_game.gold = 1;  // would hide the item
        const bool shows = !fresh(ground);
        const bool asked = g_game.calls != 0;
        Check(shows && !asked && failed && failed.price == why && !facts.sellPriceKnown, name);
        g_game = {.gold = 1};
        Check(look(ground) && g_game.calls == 1, name);  // the next look asks again
    };
    guarded({.session = false}, P::Why::NoGame, "no game: no price");
    guarded({.hasPlayer = false}, P::Why::NoGame, "no player: no price");
    guarded({.difficulty = 3}, P::Why::BadDifficulty, "difficulty 3: no price");
    guarded({.quests = false}, P::Why::NoQuestRecord, "no quest record: no price");
    guarded({.itemFound = false}, P::Why::NoUnit, "item gone: no price");
    guarded({.itemNull = true}, P::Why::NoUnit, "a null item: no price");
    guarded({.host = true}, P::Why::NoUnit, "the host's units: no price");
    guarded({.item = {1, 319, 5, 3}}, P::Why::NotOnGround, "a monster: no price");
    guarded({.item = {4, 319, 5, 0}}, P::Why::NotOnGround, "an item in a bag: no price");
    guarded({.held = true}, P::Why::Held, "a held item: no price");
    reader.uiThread = false;
    g_game = {.gold = 1};
    Check(!fresh(ground) && failed.price == P::Why::OtherThread && g_game.calls == 0, "another thread: no price");
    reader.uiThread = true;
    Check(look(ground) && g_game.calls == 1, "another thread stores nothing");

    for (const std::int32_t odd : {0, -1, (std::numeric_limits<std::int32_t>::max)()}) {
        g_game = {.gold = odd};
        Check(!fresh(ground) && failed.price == P::Why::NoPrice && !facts.sellPriceKnown, "an odd result is no price");
        g_game.gold = 1;
        Check(look(ground), "an odd result is not stored");
    }

    // Lasting: nothing to retry, so the decision is stored with the price unknown.
    auto unidentified = ground;
    unidentified.stateFlags = 0;
    g_game = {.gold = 1};
    Check(!fresh(unidentified) && !failed && !facts.sellPriceKnown && g_game.calls == 0, "an unidentified item shows and is never priced");
    prices = nullptr;
    Check(!fresh(ground) && !failed && !facts.sellPriceKnown, "with sell prices off the item shows");
    prices = &reader;

    // Only when a rule that can still match asks.
    const auto priceRule = table.rules[0];
    auto show = Rule("cap", true);
    g_game = {.gold = 1};
    table.rules = {show, priceRule};
    Check(!fresh(ground) && g_game.calls == 0, "no price when an earlier rule decides");
    table.rules = {priceRule};
    table.rules[0].conditions.qualities = {7};
    Check(!fresh(ground) && !failed && g_game.calls == 0, "no price for a rule that cannot match");
    // Two properties, one after the other.
    Schema::StatCondition stat{};
    stat.kind = Schema::StatKind::Standard;
    stat.statId = 31;
    stat.value.enabled = stat.value.hasMin = true;
    stat.value.min = 10;
    table.usesStats = true;
    table.rules = {priceRule};
    table.rules[0].conditions.stats = {stat};
    g_item = {.totals = {{31, 0, 5, 0}}};
    Check(!fresh(ground) && !failed && g_game.calls == 0, "no price when the stats already fail");
    g_item = {.totals = {{31, 0, 12, 0}}};
    Check(fresh(ground) && !failed && g_game.calls == 1, "a rule can ask for stats and price");
    auto stats2 = priceRule;
    stats2.conditions.sellPrice = {};
    stats2.conditions.stats = {stat};
    table.rules = {priceRule, stats2};
    g_game = {};
    Check(fresh(ground) && !failed && g_game.calls == 1, "stats are read after the price");
    // A price that is not known stops the search: a later rule may not hide the item.
    table.rules = {priceRule, Rule("cap", false)};
    g_game = {.quests = false};
    Check(!fresh(ground), "no later rule hides an item whose price is unknown");
}

int main() {
    CheckItemStats();
    CheckSellPrice();
    CheckPickup();
    CheckMapIcons();
    CheckMapScan();
    CheckJoinLabels();
    CheckFilterDropdown();
    CheckCommands();
    Check(!Decide({Rule("r01", false)}, "r02").matched, "no rule matches");
    Check(Decide({Rule("r01", true), Rule("r01", false)}, "r01").show, "the first match wins");

    auto beam = Rule("r01", true, true);
    beam.hasLightBeam = true;
    beam.lightBeam.width = 20.0f;
    auto color = Rule("r01", true);
    color.hasTextColor = true;
    const auto both = Decide({beam, color}, "r01");
    Check(both.hasLightBeam && both.lightBeam.width == 20.0f && both.hasTextColor, "continue keeps the earlier effects");
    const auto hidden = Decide({beam, Rule("r01", false)}, "r01");
    Check(hidden.matched && !hidden.show && !hidden.hasLightBeam, "a hidden item has no beam");

    auto named = Rule("r01", true);
    named.hasName = true;
    std::memcpy(named.name.data(), "My Rune", 8);
    named.bytes = 8;
    const auto name = Decide({named}, "r01");
    Check(Text({}, "El Rune", 1).empty(), "an unchanged label stays the game's");
    Check(Text(name, "El Rune", 1) == "My Rune", "own name");
    const auto counted = Text(name, "El Rune", 3);
    Check(counted.find("My Rune") != std::string::npos && counted.find('3') != std::string::npos, "own name with count");
    Check(Text({}, "500 Gold", 500, true).empty(), "gold keeps its own amount");
    char tiny[4]{};
    Check(BuildLabelText(name, "El Rune", 1, false, tiny, sizeof(tiny)) == 0, "a name too long for the buffer is left out");

    if (!g_failed) std::printf("loot_match_check: ok\n");
    return g_failed ? 1 : 0;
}
