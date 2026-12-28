// Ruff Loot Filter's matching: first match, `continue`, hidden items, and the label text.
#include "label_text.h"

#include <cstdio>
#include <string>

using namespace RuffLootFilter;

#include "join_labels.h"
#include "map_icons.h"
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
    Check(H::SavedName(found, 0) == "none", "None is saved as none");
    Check(H::SavedName(found, 1) == "filter/one.json", "a pick is saved by its path");
    Check(H::SavedName(found, 3).empty() && H::SavedName(found, -1).empty(), "an unknown option saves nothing");
}

int main() {
    CheckPickup();
    CheckMapIcons();
    CheckJoinLabels();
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
