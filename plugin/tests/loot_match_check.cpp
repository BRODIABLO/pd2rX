// Ruff Loot Filter's matching: first match, `continue`, hidden items, and the label text.
#include "label_text.h"

#include <cstdio>
#include <string>

using namespace RuffLootFilter;

#include "pickup.h"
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

static void CheckFilterDropdown() {
    namespace H = RuffLootFilter::SettingsHost;
    H::Profiles found(2);
    found[0] = {.path = "a/one.json", .displayName = "One", .shortPath = "filter/one.json"};
    found[1] = {.path = "a/two.json", .displayName = "Two", .shortPath = "filter/two.json"};
    Check(H::OptionTexts(found) == std::vector<std::string>{"None (Off)", "One", "Two"}, "dropdown lists None first");
    Check(H::OptionOf(found, "a/two.json") == 2, "the active filter is selected");
    Check(H::OptionOf(found, {}) == 0 && H::OptionOf(found, "a/gone.json") == 0, "no filter selects None");
    Check(H::SavedName(found, 0) == "none", "None is saved as none");
    Check(H::SavedName(found, 1) == "filter/one.json", "a pick is saved by its path");
    Check(H::SavedName(found, 3).empty() && H::SavedName(found, -1).empty(), "an unknown option saves nothing");
}

int main() {
    CheckPickup();
    CheckFilterDropdown();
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
