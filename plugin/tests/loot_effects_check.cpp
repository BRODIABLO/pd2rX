// Ruff Loot Filter's light beams, glows, hidden models and drop sounds, without the game.
#include "drop_sounds.h"
#include "effects/engine.h"
#include "effects/hidden_models.h"
#include "ground_items.h"

#include <cmath>
#include <cstdio>
#include <stdexcept>
#include <string>
#include <vector>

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
    Seen own{.unitId = 3, .item = 0x1000, .parent = 50};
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
    Check(g.Run({s}, 1020) == "Cb " && g.steps[0].handle == 100 && g.steps[0].params.g == 0.0f && Near(g.steps[0].before.g, 0.90205f), "a new color changes the live beam");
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

static void Pointers() {
    Game g;
    const auto show = [&](std::uintptr_t item, std::uint32_t mode, std::uint64_t now, std::uint64_t age = 0) {
        Seen s = Item(1, 1000);
        s.item = item;
        s.mode = mode;
        return g.Run({s}, now, Both, age);
    };
    show(0x1000, 5, 1000);
    show(0x1000, 5, 1010);
    Check(show(0x2000, 3, 1500) == "Eb Eg Sb Sg " && Near(g.steps[2].params.fade, 0.5f), "landing makes new effects, the time going on");
    Check(show(0x2000, 3, 1500).empty(), "and no second flash");
    Check(show(0, 3, 1600) == "Eb Eg ", "no model hides the effects");
    Check(show(0x2000, 3, 1750) == "Sb Sg " && Near(g.steps[0].params.fade, 0.25f), "the same model again: the time went on");
    Check(show(0x2000, 3, 1750, FreshMs + 1) == "Eb Eg ", "an old item list ends the effects");
    Check(show(0x2000, 3, 1750) == "Sb Sg " && Near(g.steps[0].params.fade, 0.25f), "and keeps the time");
    show(0, 3, 1760);
    Check(show(0x3000, 3, 1770) == "Sb Sg " && Near(g.steps[0].params.fade, 1.0f), "another model on the ground starts over");
    Check(show(0x3000, 3, 1770) == "Fb ", "with a flash");
    Game h;
    h.Run({Item(1, 1000)}, 1000);
    h.Run({Item(1, 1000)}, 1010);
    h.Run({}, 1100);
    Check(h.Run({Item(1, 1000)}, 1500) == "Sb Sg " && Near(h.steps[0].params.fade, 1.0f), "an item missing from one list starts over");
    Check(h.Run({Item(1, 1000)}, 1500) == "Fb ", "with a flash too");
    Seen other = Item(1, 1000);
    other.classId = 8;
    Check(h.Run({other}, 1600) == "Eb Eg Sb Sg " && Near(h.steps[2].params.fade, 1.0f), "another class starts over");
    Game off;
    off.Run({Item(1)}, 1000, {false, true});
    off.Run({Item(1)}, 1010);
    Check(off.Run({Item(1)}, 1020).empty(), "an item first seen with beams off never flashes");
}

// A registry as the game lays it out, with entity 1 for an item and the effects made on it.
struct FakeGame {
    struct Resource { void* none; const char* text; std::uint64_t length; };
    struct Effect { void* none; Resource* resource; std::uint8_t pad[0x18]; std::uint8_t busy; };
    struct Component { Effect* effect; std::uint8_t pad[0x18]; std::uint32_t mode; };
    struct Block { std::uint8_t bytes[0xD0]; };
    std::uint8_t registry[0x118]{};
    std::uint8_t pools[0x28]{};
    std::uint8_t pool[0x48]{};
    std::uint32_t handles[256]{};
    std::uint32_t slots[256]{};
    std::uintptr_t pages[1]{};
    std::vector<Block> blocks = std::vector<Block>(256);
    Resource resources[256]{};
    Effect effects[256]{};
    Component components[256]{};
    std::uint32_t next = 2;
    int ends = 0, bad = 0, texts = 0;
    bool keepText = false, attach = true;
    std::uint8_t busy = 0;
    std::string set;
    void** table = nullptr;
};
static FakeGame* F = nullptr;
template <class T> static void Put(std::uint8_t* at, T value) { std::memcpy(at, &value, sizeof(value)); }
static void Hang(std::uint32_t child, std::uint32_t parent) { Put(F->blocks[child].bytes + 0xC0, parent); }

static void* Allocate(void*, std::uint32_t size, std::uint32_t) { ++F->texts; return ::operator new(size); }
static void Free(void*, void* text) { --F->texts; ::operator delete(text); }
static std::uint32_t FakeSpawn(void*, const char* path, const float*, std::uint32_t parent, const char*, std::uint8_t once) {
    const auto h = F->next++;
    F->handles[h] = F->slots[h] = h;
    Hang(h, F->attach ? parent : 99);
    F->resources[h] = {nullptr, path, std::strlen(path)};
    F->effects[h].resource = &F->resources[h];
    F->effects[h].busy = F->busy;
    F->components[h] = {&F->effects[h], {}, 1U + once};
    return h;
}
static std::uintptr_t FakeComponent(std::uintptr_t, std::uint32_t h) {
    if (F->handles[h & None] != h) { ++F->bad; return 0; }  // the game stops here
    return F->components[h].effect ? reinterpret_cast<std::uintptr_t>(&F->components[h]) : 0;
}
static void FakeEnd(void* object) {
    std::uint32_t h = 0;
    std::memcpy(&h, static_cast<std::uint8_t*>(object) + 0x18, 4);
    if (F->handles[h] != h || static_cast<std::uint8_t*>(object)[0x1C] != 1) ++F->bad;
    F->handles[h] = 0;
    ++F->ends;
}
static bool FakeSet(void*, void** text, float) {
    F->set += std::string(static_cast<const char*>(*text) + 0x18) + " ";
    if (F->keepText) InterlockedIncrement(static_cast<volatile long*>(*text));
    return !F->keepText;
}
static std::uintptr_t FakeRegistry() { return reinterpret_cast<std::uintptr_t>(F->registry); }

static unsigned HardKills(const FakeGame& f) {  // the game stops on each of these when it empties its world
    unsigned n = 0;
    for (std::uint32_t h = 2; h < f.next; ++h) n += f.handles[h] == h && f.components[h].mode == 0;
    return n;
}

static void Calls() {
    void* methods[5] = {nullptr, reinterpret_cast<void*>(&Allocate), nullptr, nullptr, reinterpret_cast<void*>(&Free)};
    static void* renderer = &renderer;
    Natives n{.spawn = &FakeSpawn, .end = &FakeEnd, .set = &FakeSet, .renderer = []() -> void* { return renderer; },
              .rendererPointer = reinterpret_cast<std::uintptr_t>(&renderer), .allocator = []() -> void* { return &F->table; },
              .component = &FakeComponent, .transformType = []() -> std::uint32_t { return 0; }, .registry = &FakeRegistry,
              .thread = []() -> std::uint64_t { return 7; }};
    const auto fresh = [&](FakeGame& f) {
        F = &f;
        f.table = methods;
        for (auto& s : f.slots) s = None;
        f.handles[1] = f.slots[1] = 1;
        f.pages[0] = reinterpret_cast<std::uintptr_t>(f.slots);
        for (std::uint32_t i = 0; i < 256; ++i) Hang(i, None);
        Put(f.registry, f.pools);
        Put(f.registry + 0x08, f.pools + 0x28);
        Put(f.registry + 0x30, f.handles);
        Put(f.registry + 0x38, f.handles + 256);
        Put(f.registry + 0xA0, std::uint64_t{7});
        f.registry[0x110] = 1;
        Put(f.pools + 0x20, f.pool);
        Put(f.pool + 0x08, f.pages);
        Put(f.pool + 0x10, f.pages + 1);
        Put(f.pool + 0x20, f.handles);
        Put(f.pool + 0x28, f.handles + 256);
        Put(f.pool + 0x38, f.blocks.data());
        Put(f.pool + 0x40, f.blocks.data() + 256);
    };
    const Params p{.fade = 1.0f};
    {
        FakeGame f;
        fresh(f);
        Engine e(n);
        f.registry[0x110] = 0;
        Check(!e.Open(FakeRegistry()), "a closed registry is left alone");
        f.registry[0x110] = 1;
        Put(f.registry + 0xA0, std::uint64_t{8});
        Check(!e.Open(FakeRegistry()), "another thread's registry too");
        Put(f.registry + 0xA0, std::uint64_t{7});
        Check(e.Open(FakeRegistry()), "ours is open");
        const Handle beam = e.Start(1, Part::Beam, p);
        Check(beam == 2 && f.components[2].mode == 0, "a beam starts, and goes away with its item");
        Check(f.set == "BeamR BeamG BeamB BeamAlpha BeamWidth BeamHeight Fade " && f.texts == 0, "with every value, no text left behind");
        f.set.clear();
        Params half = p;
        half.fade = 0.5f;
        Check(e.Set(beam, 1, Part::Beam, half, &p) && f.set == "Fade ", "a change sets only what differs");
        f.keepText = true;
        Check(e.Set(beam, 1, Part::Beam, p, &half) && f.texts == 1, "a value kept for later counts as set, its text still used");
        f.keepText = false;
        Check(!e.Set(beam, 1, Part::Glow, p, nullptr), "a beam is not a glow");
        e.End(beam, 1, GlowPath);
        Hang(beam, 9);
        e.End(beam, 1, BeamPath);
        Check(f.ends == 0 && !e.Set(beam, 1, Part::Beam, half, &p), "an effect that is not ours is not touched");
        Hang(beam, None);
        e.End(beam, 1, BeamPath);
        e.End(beam, 1, BeamPath);
        Check(f.ends == 1, "an effect without its item is ended, once");
        Check(!e.Set(beam, 1, Part::Beam, half, &p) && !e.Alive(None) && !e.Alive(4000), "a dead handle is not used");
        Check(e.Flash(1, 1.0f) && f.components[3].mode == 2 && f.ends == 1, "a flash is left to the game");
        f.handles[1] = 0;
        Check(e.Start(1, Part::Glow, p) == None && f.next == 4 && !e.Broken(), "no effect on an item that is gone");
        Check(f.bad == 0, "no call the game would stop on");
    }
    {
        FakeGame f;
        fresh(f);
        f.busy = 1;
        Engine e(n);
        Check(e.Open(FakeRegistry()) && e.Start(1, Part::Beam, p) == None && f.ends == 1 && e.Broken(), "an unexpected effect is ended");
        Check(e.Start(1, Part::Beam, p) == None && f.next == 3 && f.bad == 0, "and none follows");
    }
    {
        FakeGame f;
        fresh(f);
        f.attach = false;
        Engine e(n);
        Check(e.Open(FakeRegistry()) && e.Start(1, Part::Beam, p) == None && f.ends == 0 && e.Broken(), "an effect on another entity is left alone");
    }
    {
        // Save and Exit: the world is emptied before a scan says that the game is over.
        FakeGame f;
        fresh(f);
        Engine e(n);
        Planner plan;
        Check(e.Open(FakeRegistry()), "in game");
        for (const Step& s : plan.Update({Item(1)}, 1000, Both, 1000)) {
            if (s.what == Do::Start) plan.Started(s.unitId, s.part, e.Start(1, s.part, s.params), 1000);
        }
        (void)e.Flash(1, 1.0f);
        Check(HardKills(f) == 2, "a beam and a glow are live");
        f.handles[1] = 0;   // the item is gone already
        Hang(3, 9);         // and the glow hangs on something else
        Check(LeaveWorld(e, plan, FakeRegistry()) == 2U && HardKills(f) == 0 && f.ends == 2, "all are ended before the game looks");
        Check(f.handles[4] == 4, "the flash is left to the game");
        Check(LeaveWorld(e, plan, FakeRegistry()) == 0U && f.ends == 2, "a second cleanup ends nothing");
        Check(plan.Update({}, 1010, Both, 1010).empty() && f.bad == 0, "nothing is ended again afterwards");
    }
    {
        FakeGame f;
        fresh(f);
        Engine e(n);
        Planner plan;
        (void)e.Open(FakeRegistry());
        (void)e.Start(1, Part::Beam, p);
        e.Forget();
        Check(LeaveWorld(e, plan, FakeRegistry()) == 0U && f.ends == 0, "after a registry reset no old handle is used");
        f.registry[0x110] = 0;
        Check(!LeaveWorld(e, plan, FakeRegistry()) && f.bad == 0, "a closed registry is left alone when leaving");
    }
}

static void Places() {
    Placements at;
    at.Note(1, {.item = 0x1000, .parent = 50, .model = 51, .frame = 1});
    at.Note(1, {.item = 0x1000, .parent = 50, .model = 51, .frame = 1});
    Check(at.Find(1) && at.Find(1)->parent == 50 && !at.Find(2), "an item is found where it was placed");
    at.Note(1, {.item = 0x1000, .parent = 60, .model = 51, .frame = 1});
    at.Note(1, {.item = 0x1000, .parent = 60, .model = 51, .frame = 1});
    Check(!at.Find(1), "two entities in one frame are unclear");
    at.Note(1, {.item = 0x1000, .parent = 60, .model = 51, .frame = 2});
    Check(at.Find(1) && at.Find(1)->parent == 60, "until the next frame");
    (void)at.Keep({Item(1)});
    Check(!at.Keep({Item(2)}) && !at.Find(1), "an item that left the list is forgotten");

    // The game's order: a fast model is placed before the scan that names its item, and maybe never again.
    Placements once;
    once.Note(3, {.item = 0x3000, .parent = 70, .model = 70, .frame = 5});
    Check(!once.Keep({}) && once.Find(3), "placed before it is listed: kept");
    const auto late = once.Keep({Item(3)});
    Check(late && late->times == 1 && once.Find(3) && once.Find(3)->parent == 70, "placed once: found when the list names it");
    Check(!once.Keep({Item(3)}), "told once");
    once.Note(3, {.item = 0x3000, .parent = 70, .model = 70, .frame = 6});
    Check(once.Find(3)->times == 2 && !once.Keep({}) && !once.Find(3), "placed again: counted, and forgotten when picked up");
    once.Note(4, {.item = 0x4000, .parent = 71, .model = 71, .frame = 7});
    for (std::uint32_t i = 0; i < Placements::Patience; ++i) (void)once.Keep({});
    Check(!once.Find(4), "an item that no list ever names is forgotten in the end");
}

// What the PluginSDK documents for UnitQuery: the units it hands to the scan.
static bool Selects(const D2RL::Units::UnitQuery& q, std::uint32_t classId) {
    return q.structSize == D2RL::Units::UnitQuerySize && q.flags == 0 && (q.kindMask == 0 || (q.kindMask & D2RL::Units::KindItem)) &&
           (q.classId == D2RL::Units::InvalidUnitId || q.classId == classId) && q.owner == D2RL::InvalidUnitHandle && q.radius == 0;
}

static void Scans() {
    // The first game run: Hand Axe, Short Sword, Cap, Buckler. Only the Hand Axe was seen.
    for (const std::uint32_t classId : {0U, 25U, 319U, 341U}) Check(Selects(AllItems(), classId), "a scan names items of every class");
    Check(AllItems().kindMask == D2RL::Units::KindItem, "and items only");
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

static void Models() {
    namespace H = HiddenModels;
    Schema::EvaluatedDecision rule{};
    rule.show = false;
    Check(!H::Hides(rule), "an item without a rule shows");
    rule.matched = true;
    Check(H::Hides(rule), "a hide rule hides");
    rule.show = true;
    Check(!H::Hides(rule), "a show rule shows");

    const H::List list({{9, 7}, {3, 7}, {5, 8}}, 1000);
    Check(list.Hides({9, 7}, 3, false, 1000) && list.Hides({3, 7}, 3, false, 1000) && list.Hides({5, 8}, 3, false, 1000),
          "listed items lose their model, in any order");
    Check(!list.Hides({4, 7}, 3, false, 1000), "an unknown item shows");
    Check(!list.Hides({9, 8}, 3, false, 1000), "a unit id used again by another class shows");
    Check(!list.Hides({9, 7}, 3, true, 1000), "Ctrl or LB brings the model back");
    Check(!list.Hides({9, 7}, 5, false, 1000) && !list.Hides({9, 7}, 4, false, 1000), "only an item that lies on the ground is hidden");
    Check(list.Hides({9, 7}, 3, false, 3500) && !list.Hides({9, 7}, 3, false, 3501), "an old list hides nothing");
    Check(list.Hides({9, 7}, 3, false, 999), "a clock read just before the list is fine");

    H::Latest latest;
    Check(!latest.Get(), "no list at the start");
    latest.Publish(std::make_shared<const H::List>(std::vector<H::Item>{{1, 7}}, 1000));
    const auto held = latest.Get();
    latest.Publish(std::make_shared<const H::List>(std::vector<H::Item>{}, 1100));
    Check(held && held->Hides({1, 7}, 3, false, 1100), "a reader keeps its list");
    Check(latest.Get() && !latest.Get()->Hides({1, 7}, 3, false, 1100), "a new list without the item shows it again");

    const H::Placement given{{1, 2, 3}, {4, 5, 6, 7}, {8, 9, 10}};
    const H::Placement small = H::Shrunk(&given);
    Check(small.scale[0] == 0.00001f && small.scale[1] == 0.00001f && small.scale[2] == 0.00001f, "every axis shrinks");
    Check(small.position[0] == 1 && small.position[2] == 3 && small.rotation[0] == 4 && small.rotation[3] == 7,
          "position and rotation stay");
    Check(given.scale[0] == 8 && given.scale[1] == 9 && given.scale[2] == 10, "the game's block is not written");
    const H::Placement none = H::Shrunk(nullptr);
    Check(none.position[0] == 0 && none.rotation[0] == 0 && none.rotation[3] == 1 && none.scale[1] == 0.00001f,
          "without a block the copy is neutral and small");
}

// One thread's drops. `want` and `plays` are what the rule and the sound engine answer.
struct DropRun {
    DropSounds::Drops drops;
    DropSounds::Want want = DropSounds::Want::Native;
    bool plays = true;
    int asked = 0, played = 0;
    bool Mutes(std::uint32_t row, std::uint64_t source, std::uint32_t update = 1) {
        return drops.Mutes(row, source, update, [&] { ++asked; return want; }, [&] { ++played; return plays; });
    }
};

static void Sounds() {
    namespace D = DropSounds;
    Schema::EvaluatedDecision rule{};
    rule.hasDropSound = true;
    rule.dropSound[0] = 'F';
    Check(D::WantOf(rule, true) == D::Want::Native, "an item without a rule sounds as always");
    rule.matched = rule.show = true;
    Check(D::WantOf(rule, true) == D::Want::Own, "a rule's sound is wanted");
    Check(D::WantOf(rule, false) == D::Want::Native, "Drop Sounds off: the game's own sound");
    rule.show = false;
    Check(D::WantOf(rule, true) == D::Want::Nothing && D::WantOf(rule, false) == D::Want::Nothing,
          "a hidden item is silent, also with Drop Sounds off");
    rule.show = true;
    rule.dropSound[0] = 0;
    Check(D::WantOf(rule, true) == D::Want::Native, "an empty sound name is no sound");
    rule.dropSound[0] = 'F';
    rule.hasDropSound = false;
    Check(D::WantOf(rule, true) == D::Want::Native, "a rule without a sound keeps the game's own");

    {
        DropRun r{.want = D::Want::Nothing};
        Check(r.Mutes(216, 5) && r.Mutes(40, 5), "hidden: both sounds are muted");
        Check(!r.Mutes(40, 5), "a third sound of the item plays");
        Check(!r.Mutes(40, 0), "a sound without a source plays after a muted drop");
        Check(r.asked == 1 && r.played == 0, "hidden: asked once, nothing played");
    }
    {
        DropRun r{.want = D::Want::Own};
        Check(r.Mutes(216, 5) && r.Mutes(216, 5), "own sound: both are muted, also when the second is row 216 again");
        Check(r.asked == 1 && r.played == 1, "own sound: played once");
        Check(r.Mutes(216, 5) && r.played == 2, "the next drop of the item plays again");
    }
    {
        DropRun r;
        Check(!r.Mutes(216, 5) && !r.Mutes(216, 5) && r.asked == 1 && r.played == 0, "native: both play, asked once");
    }
    {
        DropRun r{.want = D::Want::Own, .plays = false};
        Check(!r.Mutes(216, 5) && !r.Mutes(216, 5), "a sound that fails to play leaves both of the game's");
        Check(r.asked == 1 && r.played == 1, "a sound that fails to play is tried once");
    }
    {
        DropRun r{.want = D::Want::Nothing};
        Check(!r.Mutes(40, 5) && !r.Mutes(216, 0) && !r.Mutes(216, 0) && r.asked == 0, "only row 216 with a source is a drop");
        Check(r.Mutes(216, 5) && r.Mutes(216, 6) && r.Mutes(40, 6), "no second sound: the next item is a new drop");
        Check(r.asked == 2, "each item is asked for");
        Check(r.Mutes(216, 5) && !r.Mutes(40, 6) && !r.Mutes(40, 5), "another source ends the memory");
        Check(r.Mutes(216, 5) && !r.Mutes(40, 0) && !r.Mutes(40, 5), "a sound without a source ends it too");
        Check(r.Mutes(216, 5, 1) && !r.Mutes(40, 5, 2) && !r.Mutes(40, 5, 1), "a client update ends the memory");
        Check(r.Mutes(216, 5, 3) && r.Mutes(40, 5, 3), "a later update has drops of its own");
    }
    {
        D::Drops drops;
        int inner = 0;
        const auto own = [] { return D::Want::Own; };
        const auto play = [&] {
            const auto ask = [&] { ++inner; return D::Want::Nothing; };
            Check(!drops.Mutes(216, 5, 1, ask, [] { return true; }) && !drops.Mutes(12, 9, 1, ask, [] { return true; }),
                  "our own sound is never muted");
            return true;
        };
        Check(drops.Mutes(216, 5, 1, own, play) && inner == 0, "our own sound starts no drop");
        Check(drops.Mutes(40, 5, 1, own, play), "our own sound does not end the memory");
        bool threw = false;
        try {
            (void)drops.Mutes(216, 5, 1, own, []() -> bool { throw std::runtime_error("play"); });
        } catch (const std::runtime_error&) {
            threw = true;
        }
        Check(threw && !drops.Mutes(40, 5, 1, own, play), "a play that throws leaves no memory");
        Check(drops.Mutes(216, 5, 1, own, play), "a play that throws releases the guard");
    }
}

int main() {
    Create();
    Change();
    Expire();
    Leave();
    Reset();
    Switched();
    Pointers();
    Calls();
    Places();
    Scans();
    Models();
    Sounds();
    if (!g_failed) std::printf("loot_effects_check: ok\n");
    return g_failed ? 1 : 0;
}
