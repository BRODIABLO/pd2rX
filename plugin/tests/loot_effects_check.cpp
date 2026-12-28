// Ruff Loot Filter's light beams and glows: what starts, changes and ends, without the game.
#include "effects/plan.h"

#include <cmath>
#include <cstdio>
#include <string>

using namespace RuffLootFilter;
using namespace RuffLootFilter::Effects;

static int g_failed = 0;
static void Check(bool ok, const char* name) {
    if (!ok) {
        std::printf("FAIL %s\n", name);
        ++g_failed;
    }
}
static bool Near(float a, float b) { return std::fabs(a - b) < 0.0005f; }

constexpr Switches Both{true, true};

static Seen Item(std::uint32_t id, std::uint32_t beamMs = 0) {
    Seen s{.unitId = id, .classId = 7, .item = 0x1000, .parent = 50};
    s.look.beam = true;
    s.look.beamStyle.durationMs = beamMs;
    return s;
}

static void AddGlow(Seen& s, bool enabled, std::uint32_t ms = 0) {
    s.look.ownGlow = true;
    s.look.glowStyle.enabled = enabled;
    s.look.glowStyle.durationMs = ms;
}

// Plays the engine: every start gets a new handle.
struct Game {
    Planner plan;
    Handle next = 100;
    std::vector<Step> steps;
    // One letter a step: End, Start, Change, Flash, then b(eam) or g(low).
    std::string Run(std::vector<Seen> seen, std::uint64_t now, Switches on = Both, std::uint64_t age = 0) {
        steps = plan.Update(seen, now - age, on, now);
        std::string out;
        for (const Step& s : steps) {
            out += "ESCF"[static_cast<int>(s.what)];
            out += s.part == Part::Beam ? "b " : "g ";
            if (s.what == Do::Start) plan.Started(s.unitId, s.part, next++, now);
        }
        return out;
    }
};

static void Create() {
    Game g;
    Check(g.Run({Item(1)}, 1000) == "Sb Sg ", "a beam starts with a plain glow");
    Check(g.steps.size() == 2 && g.steps[0].parent == 50 && Near(g.steps[0].params.r, 0.92964f) && Near(g.steps[0].params.width, 3.0f) &&
              Near(g.steps[0].params.height, 1.0f) && g.steps[1].params.tint == 0.0f && Near(g.steps[1].params.fade, 1.0f),
          "the default beam and glow values");
    Check(g.Run({Item(1)}, 1010) == "Fb ", "one flash once the beam is up");
    Check(g.Run({Item(1)}, 1020).empty(), "a shown item needs nothing more");

    Seen off = Item(2);
    AddGlow(off, false);
    Game h;
    Check(h.Run({off}, 1000) == "Sb ", "lightGlow off takes the plain glow away");
    Seen own{.unitId = 3, .parent = 50};
    AddGlow(own, true);
    own.look.glowStyle.hasColor = true;
    own.look.glowStyle.color = {0.2f, 0.4f, 0.6f, 0.5f};
    Check(Game{}.Run({own}, 1000) == "Sg ", "a glow without a beam");
    const Params p = GlowParams(own.look.glowStyle, 0.5f);
    Check(p.tint == 1.0f && Near(p.g, 0.4f) && Near(p.fade, 0.25f), "an own glow color");
    Seen clear = Item(4);
    clear.look.beamStyle.hasColor = true;
    clear.look.beamStyle.color[3] = 0.0f;
    Check(Game{}.Run({clear}, 1000).empty(), "a clear beam shows nothing");
    Seen bare = Item(5);
    bare.parent = None;
    Check(Game{}.Run({bare}, 1000).empty(), "no model yet, no effect");
    Check(Game{}.Run({Item(6)}, 1000, Both, FreshMs + 1).empty(), "an old item list starts nothing");
    Schema::EvaluatedDecision hidden{};
    hidden.matched = true;
    hidden.show = false;
    hidden.hasLightBeam = true;
    Check(!LookOf(hidden).beam, "a hidden item has no beam");
}

static void Change() {
    Game g;
    Seen s = Item(1);
    g.Run({s}, 1000);
    g.Run({s}, 1010);
    s.look.beamStyle.hasColor = true;
    s.look.beamStyle.color = {1.0f, 0.0f, 0.0f, 1.0f};
    Check(g.Run({s}, 1020) == "Cb " && g.steps[0].handle == 100 && g.steps[0].params.g == 0.0f, "a new color changes the live beam");
    s.parent = 51;
    Check(g.Run({s}, 1030) == "Eb Eg Sb Sg " && g.steps[0].handle == 100 && g.steps[2].parent == 51, "a new model gets new effects");
    Check(g.Run({s}, 1040).empty(), "and no second flash");
}

static void Expire() {
    Game g;
    g.Run({Item(1, 1000)}, 5000);
    g.Run({Item(1, 1000)}, 5250);
    Check(g.steps.size() == 3 && g.steps[0].what == Do::Change && Near(g.steps[0].params.fade, 0.75f), "the beam fades in a straight line");
    Check(g.steps.size() == 3 && Near(g.steps[2].params.fade, 0.75f), "the plain glow fades with it");
    Check(g.Run({Item(1, 1000)}, 6000) == "Eb Eg ", "both end when the time is up");
    Check(g.Run({Item(1, 1000)}, 6100).empty(), "and do not come back");
    Seen own = Item(2);
    AddGlow(own, true, 500);
    Game h;
    h.Run({own}, 1000);
    h.Run({own}, 1010);
    Check(h.Run({own}, 1500) == "Eg ", "an own glow has its own time");
}

static void Leave() {
    Game g;
    g.Run({Item(1), Item(2)}, 1000);
    g.Run({Item(1), Item(2)}, 1010);
    Check(g.Run({Item(2)}, 1020) == "Eb Eg " && g.steps[0].unitId == 1, "a picked up item ends its effects");
    Seen other = Item(2);
    other.item = 0x2000;
    Check(g.Run({other}, 1030) == "Eb Eg Sb Sg ", "a unit id used again is another item");
    Check(g.Run({other}, 1040) == "Fb ", "which has its own flash");
}

static void Reset() {
    Game g;
    g.Run({Item(1, 1000)}, 1000);
    g.Run({Item(1, 1000)}, 1010);
    g.plan.ForgetHandles();
    Check(g.Run({}, 1020).empty(), "after a reset no old handle is ended");
    Game h;
    h.Run({Item(1, 1000)}, 1000);
    h.Run({Item(1, 1000)}, 1010);
    h.plan.ForgetHandles();
    Check(h.Run({Item(1, 1000)}, 1500) == "Sb Sg " && Near(h.steps[0].params.fade, 0.5f), "an item still there starts again, its time going on");
    h.plan.Lost(1, Part::Beam, 1510);
    Check(h.Run({Item(1, 1000)}, 1520) == "Cg ", "a lost beam is not touched, and waits");
    Check(h.Run({Item(1, 1000)}, 1510 + RetryMs) == "Sb Cg ", "then starts again");
}

static void Switched() {
    Game g;
    g.Run({Item(1)}, 1000);
    g.Run({Item(1)}, 1010);
    Check(g.Run({Item(1)}, 1020, {false, true}) == "Eb ", "beams off ends the beam and keeps the plain glow");
    Check(g.Run({Item(1)}, 1030) == "Sb ", "beams on brings it back");
    Check(g.Run({Item(1)}, 1040, {true, false}) == "Eg ", "glows off ends the glow only");
    Check(g.Run({Item(1)}, 1050) == "Sg ", "glows on brings it back");
    Check(g.Run({Item(1)}, 1060, {false, false}) == "Eb Eg ", "both off");
}

int main() {
    Create();
    Change();
    Expire();
    Leave();
    Reset();
    Switched();
    if (!g_failed) std::printf("loot_effects_check: ok\n");
    return g_failed ? 1 : 0;
}
