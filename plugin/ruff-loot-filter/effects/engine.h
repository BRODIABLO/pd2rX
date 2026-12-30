#pragma once
// Carries out the steps of plan.h with the game's own particle effects (BRODIABLO/Diablo#1932). The game stops itself on
// a dead handle, so every call here comes after a check that the handle lives and is ours; in doubt there is no call.
// Only for the thread that owns the entity registry, while the registry is open for the frame.

#include "../labels.h"
#include "plan.h"

#include <windows.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <optional>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace RuffLootFilter::Effects {

inline constexpr char BeamPath[] = "data/hd/vfx/particles/pd2r_private/beam.particles";
inline constexpr char GlowPath[] = "data/hd/vfx/particles/pd2r_private/aura_fanatic_fade.particles";
inline constexpr char FlashPath[] = "data/hd/vfx/particles/overlays/common/valkyriestart/valkriestart_overlay.particles";

// The RVAs are from the 1.4.2 capture, for reference only.
inline constexpr char RendererPattern[] =
    "48 83 ec 28 65 48 8b 04 25 58 00 00 00 8b 0d ?? ?? ?? ?? ba 6c 12 00 00 48 8b 0c c8 8b 04 0a 39 05 ?? ?? ?? ?? 7f 4c "
    "48 8b 05 ?? ?? ?? ??";
inline constexpr char FrameCallPattern[] = "e8 ?? ?? ?? ?? 33 d2 48 8b c8 e8 ?? ?? ?? ?? e8 ?? ?? ?? ?? b8 03 00 00 00 87 05";
// 0xe37040, uint32_t (renderer, path, matrix, parent, name, once)
inline sigscan::Entry SpawnEffect {"SpawnEffect", "effects", sigscan::Kind::Code, 0, 0,
                                   "48 89 5c 24 10 48 89 6c 24 18 56 57 41 54 41 56 41 57 48 83 ec 40 45 8b f9"};
// 0x7d9250, void (object with the handle at +0x18)
inline sigscan::Entry EndEffect {"EndEffect", "effects", sigscan::Kind::Code, 0, 0,
                                 "48 89 5c 24 08 57 48 83 ec 20 48 8b f9 e8 ?? ?? ?? ?? 48 8b c8 e8 ?? ?? ?? ?? 8b 57 18 48 8b d8 "
                                 "8b c2 25 ff ff 0f 00 48 8b 4b 30 4c 8b 43 38 4c 2b c1 49 c1 f8 02 49 3b c0 73 42"};
// 0xf6a380, bool (effect, text**, float)
inline sigscan::Entry SetEffectValue {"SetEffectValue", "effects", sigscan::Kind::Code, 0, 0,
                                      "40 53 56 48 81 ec 88 00 00 00 48 8b 05 ?? ?? ?? ?? 48 33 c4 48 89 44 24 78 48 8b d9"};
// 0xe21140, void* (); and the pointer it returns, without which it stops the game
inline sigscan::Entry Renderer {"Renderer", "effects", sigscan::Kind::Code, 0, 0, RendererPattern};
inline sigscan::Entry RendererPointer {"RendererPointer", "effects", sigscan::Kind::Rip, 42, 46, RendererPattern};
// 0x12063c0, Allocator* (); unique only through the bytes after its end
inline sigscan::Entry Allocator {"Allocator", "effects", sigscan::Kind::Code, 0, 0,
                                 "48 83 ec 28 65 48 8b 04 25 58 00 00 00 8b 0d ?? ?? ?? ?? ba 6c 12 00 00 48 8b 0c c8 8b 04 0a 39 "
                                 "05 ?? ?? ?? ?? 7f 0c 48 8b 05 ?? ?? ?? ?? 48 83 c4 28 c3 48 8d 0d ?? ?? ?? ?? e8 ?? ?? ?? ?? 83 "
                                 "3d ?? ?? ?? ?? ff 75 df 48 8d 05 ?? ?? ?? ?? 48 8d 0d ?? ?? ?? ?? 48 89 05 ?? ?? ?? ?? e8 ?? ?? "
                                 "?? ?? 48 8b 05 ?? ?? ?? ?? 48 83 c4 28 c3 cc cc 48 89 6c 24 20"};
// 0x96c060: hangs an entity on another one. Only its calls are read, for the number of the transform store.
inline sigscan::Entry AttachEntity {"AttachEntity", "effects", sigscan::Kind::Code, 0, 0,
                                    "48 89 4c 24 08 53 55 56 41 54 41 55 41 57 48 83 ec 38"};
// 0x912c90, void (registry, uint8_t open), and 0x7804c8: where the call that closes the registry for the frame returns to
inline sigscan::Entry FrameClose {"FrameClose", "effects", sigscan::Kind::Code, 0, 0,
                                  "40 53 55 41 57 48 83 ec 20 48 8b e9 88 91 10 01 00 00"};
inline sigscan::Entry FrameCall {"FrameCall", "effects", sigscan::Kind::Rip, 11, 15, FrameCallPattern};
inline sigscan::Entry FrameReturn {"FrameReturn", "effects", sigscan::Kind::Code, 15, 0, FrameCallPattern};
// 0x912620 and 0x912d50: the registry is emptied, or goes away
inline sigscan::Entry RegistryReset {"RegistryReset", "effects", sigscan::Kind::Code, 0, 0,
                                     "48 89 5c 24 10 48 89 6c 24 18 57 48 81 ec b0 00 00 00 48 8d 44 24 48"};
inline sigscan::Entry RegistryTeardown {"RegistryTeardown", "effects", sigscan::Kind::Code, 0, 0,
                                        "48 89 5c 24 08 48 89 6c 24 10 48 89 74 24 18 57 48 83 ec 20 48 8b 51 08"};
// 0x76ba70, 12 arguments: places a model
inline sigscan::Entry PlaceModel {"PlaceModel", "effects", sigscan::Kind::Code, 0, 0,
                                  "48 89 5c 24 08 55 56 57 41 54 41 55 41 56 41 57 48 8d ac 24 20 ff ff ff 48 81 ec e0 01 00 00 48 "
                                  "8b 05 ?? ?? ?? ?? 48 33 c4 48 89 45 30"};
// 0x67fa30, (pool of effects, registry): the game empties its world and deletes every effect that is left. It stops itself on one
// in mode 0, which it calls "Hard Kill". It has waited for its jobs and checked thread and registry just before.
inline sigscan::Entry WorldCleanup {"WorldCleanup", "effects", sigscan::Kind::Code, 0, 0,
                                    "40 55 56 41 55 48 8d 6c 24 b9 48 81 ec a0 00 00 00 48 8b f2 48 8b 11 48 8d 4a 20 4c 8d 42 38"};
inline sigscan::Entry* const Sigs[] = {&SpawnEffect, &EndEffect, &SetEffectValue, &Renderer, &RendererPointer, &Allocator,
                                       &AttachEntity, &FrameClose, &FrameCall, &FrameReturn, &RegistryReset, &RegistryTeardown,
                                       &WorldCleanup};
inline sigscan::Entry* const PlaceSigs[] = {&PlaceModel};  // on its own: hidden models need nothing else

inline constexpr std::array<std::uint8_t, 18> FrameCloseBytes{{0x40, 0x53, 0x55, 0x41, 0x57, 0x48, 0x83, 0xEC, 0x20,
                                                               0x48, 0x8B, 0xE9, 0x88, 0x91, 0x10, 0x01, 0x00, 0x00}};
inline constexpr std::array<std::uint8_t, 18> RegistryResetBytes{{0x48, 0x89, 0x5C, 0x24, 0x10, 0x48, 0x89, 0x6C, 0x24,
                                                                  0x18, 0x57, 0x48, 0x81, 0xEC, 0xB0, 0x00, 0x00, 0x00}};
inline constexpr std::array<std::uint8_t, 20> RegistryTeardownBytes{{0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10,
                                                                     0x48, 0x89, 0x74, 0x24, 0x18, 0x57, 0x48, 0x83, 0xEC, 0x20}};
inline constexpr std::array<std::uint8_t, 17> WorldCleanupBytes{{0x40, 0x55, 0x56, 0x41, 0x55, 0x48, 0x8D, 0x6C, 0x24,
                                                                 0xB9, 0x48, 0x81, 0xEC, 0xA0, 0x00, 0x00, 0x00}};
inline constexpr std::array<std::uint8_t, 24> PlaceModelBytes{{0x48, 0x89, 0x5C, 0x24, 0x08, 0x55, 0x56, 0x57,
                                                               0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57,
                                                               0x48, 0x8D, 0xAC, 0x24, 0x20, 0xFF, 0xFF, 0xFF}};

template <class T>
[[nodiscard]] bool Peek(std::uintptr_t at, T& out) noexcept {
    return Reader::CopyReadable(reinterpret_cast<const void*>(at), &out, sizeof(T));
}

// Where the call instruction at `at` goes, or 0.
[[nodiscard]] inline std::uintptr_t CallTarget(std::uintptr_t at) noexcept {
    std::uint8_t op = 0;
    std::int32_t offset = 0;
    if (!Peek(at, op) || op != 0xE8 || !Peek(at + 1, offset)) return 0;
    return at + 5 + static_cast<std::intptr_t>(offset);
}

struct Natives {
    std::uint32_t(__fastcall* spawn)(void*, const char*, const float*, std::uint32_t, const char*, std::uint8_t){};
    void(__fastcall* end)(void*){};
    bool(__fastcall* set)(void*, void**, float){};
    void*(__fastcall* renderer)(){};
    std::uintptr_t rendererPointer{};
    void*(__fastcall* allocator)(){};
    std::uintptr_t(__fastcall* component)(std::uintptr_t registry, std::uint32_t){};  // 0x6707b0
    std::uint32_t(__fastcall* transformType)(){};                                     // 0x20b8f0
    std::uintptr_t(__fastcall* registry)(){};                                         // 0x9124e0
    std::uint64_t(__fastcall* thread)(){};  // what the game compares with the registry's owner
};

// The functions without a pattern of their own are read from the calls of those that have one.
[[nodiscard]] inline bool Bind(Natives& out) noexcept {
    const auto component = CallTarget(EndEffect.address + 0x43);
    const auto open = CallTarget(EndEffect.address + 0x15);  // 0x9125c0: stops the game on a wrong thread
    const auto thread = open ? CallTarget(open + 9) : 0;
    const auto registry = CallTarget(EndEffect.address + 0xD);
    const auto store = CallTarget(AttachEntity.address + 0x5F);
    const auto type = store ? CallTarget(store + 0x10) : 0;
    constexpr std::array<std::uint8_t, 12> Stride{{0x48, 0x8D, 0x04, 0x40, 0x48, 0xC1, 0xE0, 0x04, 0x48, 0x03, 0x47, 0x38}};
    constexpr std::array<std::uint8_t, 7> Owner{{0x48, 0x3B, 0x83, 0xA0, 0x00, 0x00, 0x00}};
    auto stride = Stride;
    auto owner = Owner;
    if (!component || !thread || !registry || !type || !Peek(component + 0x9F, stride) || stride != Stride ||
        !Peek(open + 14, owner) || owner != Owner || FrameCall.address != FrameClose.address) {
        return false;
    }
    const auto at = [](auto& fn, std::uintptr_t address) { fn = reinterpret_cast<std::remove_reference_t<decltype(fn)>>(address); };
    at(out.spawn, SpawnEffect.address);
    at(out.end, EndEffect.address);
    at(out.set, SetEffectValue.address);
    at(out.renderer, Renderer.address);
    out.rendererPointer = RendererPointer.address;
    at(out.allocator, Allocator.address);
    at(out.component, component);
    at(out.transformType, type);
    at(out.registry, registry);
    at(out.thread, thread);
    return true;
}

// The entities that carry each ground item, noted while the game places the models. Any thread.
struct Placed {
    std::uintptr_t item{};  // unit + 0xd8: names the model of the item
    Handle parent{None};    // effects hang here: the entity given to the game's call
    Handle model{None};     // the model's own entity
    std::uint64_t frame{};
    bool unclear{};         // two entities in one frame
    std::uint32_t times{};  // how often it was placed
    bool listed{};          // a scan has named it
    std::uint32_t missed{}; // the scans since it was first placed that did not name it
};

class Placements {
public:
    static constexpr std::uint32_t Patience = 20;  // scans, two seconds

    void Note(std::uint32_t unitId, Placed now) {
        std::lock_guard lock(mutex_);
        Placed& at = placed_[unitId];
        if (at.item && at.frame == now.frame && (at.unclear || at.item != now.item || at.parent != now.parent)) now.unclear = true;
        now.times = 1;
        if (at.item == now.item) {
            now.times += at.times;
            now.listed = at.listed;
            now.missed = at.missed;
        }
        at = now;
    }
    // Nothing when the item was never placed, or not clearly.
    [[nodiscard]] std::optional<Placed> Find(std::uint32_t unitId) const {
        std::lock_guard lock(mutex_);
        const auto at = placed_.find(unitId);
        if (at == placed_.end() || at->second.unclear) return std::nullopt;
        return at->second;
    }
    // The game can place an item before a scan names it, so an unnamed item stays a while; one that leaves the list goes.
    // Returns an item that this list names for the first time, if there is one.
    std::optional<Placed> Keep(const std::vector<Seen>& seen) {
        std::optional<Placed> late;
        std::lock_guard lock(mutex_);
        std::unordered_map<std::uint32_t, Placed> kept;
        for (const Seen& s : seen) {
            const auto at = placed_.find(s.unitId);
            if (at == placed_.end()) continue;
            if (!at->second.listed) late = at->second;
            at->second.listed = true;
            kept.insert(*at);
        }
        for (auto& [id, item] : placed_) {
            if (!item.listed && ++item.missed < Patience) kept.emplace(id, item);
        }
        placed_.swap(kept);
        return late;
    }
    void Clear() noexcept {
        std::lock_guard lock(mutex_);
        placed_.clear();
    }

private:
    mutable std::mutex mutex_;
    std::unordered_map<std::uint32_t, Placed> placed_;
};

class Engine {
public:
    enum class Mode : std::uint32_t { Kept = 0, Spawned = 1, Once = 2 };

    explicit Engine(const Natives& natives) noexcept : game_(natives) {}

    // False when the game would stop itself on a call: another registry, another thread, or closed.
    [[nodiscard]] bool Open(std::uintptr_t registry) noexcept {
        std::uint64_t owner = 0;
        std::uint8_t open = 0;
        registry_ = registry;
        return registry && registry == game_.registry() && Peek(registry + 0xA0, owner) && owner == game_.thread() &&
               Peek(registry + 0x110, open) && open == 1;
    }

    [[nodiscard]] bool Alive(Handle handle) const noexcept {
        const std::uint64_t index = handle & None;
        std::uintptr_t begin = 0, end = 0;
        std::uint32_t entry = 0;
        return index != None && Peek(registry_ + 0x30, begin) && Peek(registry_ + 0x38, end) && begin && end > begin &&
               index < (end - begin) / 4 && Peek(begin + index * 4, entry) && entry == handle;
    }

    // What the entity hangs on: None for nothing, no value when it cannot be told.
    [[nodiscard]] std::optional<Handle> ParentOf(Handle child) const noexcept {
        std::uintptr_t pools = 0, poolsEnd = 0, pool = 0, page = 0;
        std::uintptr_t at[6]{};  // +0x08 pages, +0x10 end, +0x20 ids, +0x28 end, +0x38 components, +0x40 end
        const std::uint64_t type = game_.transformType();
        if (!Peek(registry_, pools) || !Peek(registry_ + 8, poolsEnd) || !pools || poolsEnd < pools ||
            type >= (poolsEnd - pools) / 0x28 || !Peek(pools + type * 0x28 + 0x20, pool) || !pool ||
            !Peek(pool + 0x08, at[0]) || !Peek(pool + 0x10, at[1]) || !Peek(pool + 0x20, at[2]) || !Peek(pool + 0x28, at[3]) ||
            !Peek(pool + 0x38, at[4]) || !Peek(pool + 0x40, at[5])) {
            return std::nullopt;
        }
        const std::uint64_t number = (child >> 8) & 0xFFF;
        std::uint32_t i = 0, id = 0, parent = 0;
        if (at[1] < at[0] || number >= (at[1] - at[0]) / 8 || !Peek(at[0] + number * 8, page) || !page ||
            !Peek(page + (child & 0xFFU) * 4ULL, i)) {
            return std::nullopt;
        }
        i &= None;
        if (i == None || at[3] < at[2] || i >= (at[3] - at[2]) / 4 || !Peek(at[2] + i * 4ULL, id) || id != child ||
            at[5] < at[4] || i >= (at[5] - at[4]) / 0xD0 || !Peek(at[4] + i * 0xD0ULL + 0xC0, parent)) {
            return std::nullopt;
        }
        return parent;
    }

    // The effect was made by us and still hangs on its item.
    [[nodiscard]] bool Ours(Handle handle, Handle parent, const char* path, Mode mode) const noexcept {
        return Alive(parent) && Alive(handle) && ParentOf(handle) == parent && FindEffect(handle, path, mode).effect != 0;
    }

    // Deletes the effect, unless something says that it is not ours any more: then it is only forgotten.
    void End(Handle handle, Handle parent, const char* path, Mode mode = Mode::Kept) const noexcept {
        if (!Alive(handle) || !FindEffect(handle, path, mode).effect) return;
        const auto on = ParentOf(handle);
        if (!on || (*on != parent && *on != None)) return;
        Delete(handle);
    }

    // Ends every effect in mode 0 that is still there, on whatever it hangs: the game stops itself on one when it empties its
    // world. Returns how many.
    unsigned EndAll() noexcept {
        unsigned ended = 0;
        for (const Made& m : made_) {
            if (!Alive(m.handle) || !FindEffect(m.handle, PathOf(m.part), Mode::Kept).effect) continue;
            Delete(m.handle);
            ++ended;
        }
        made_.clear();
        return ended;
    }

    // The registry was emptied: its numbers start again, so no old handle may be used.
    void Forget() noexcept { made_.clear(); }

private:
    struct Made {
        Handle handle{None};
        Part part{};
    };

    void Delete(Handle handle) const noexcept {
        alignas(16) std::uint8_t object[0x20]{};
        std::memcpy(object + 0x18, &handle, sizeof(handle));
        object[0x1C] = 1;  // delete it; 0 would only stop new particles
        game_.end(object);
    }

public:
    // A beam or glow, or None. A new effect that is not as expected ends all further starts.
    [[nodiscard]] Handle Start(Handle parent, Part part, const Params& params) {
        if (broken_) return None;
        std::erase_if(made_, [&](const Made& m) { return !Alive(m.handle); });
        made_.reserve(made_.size() + 1);  // before the effect is there: it must not be lost
        const char* path = PathOf(part);
        const Handle handle = Spawn(parent, path, 0);
        if (handle == None) return None;
        Component made{};
        std::uint8_t busy = 1;
        if (Alive(handle) && Alive(parent) && ParentOf(handle) == parent) made = FindEffect(handle, path, Mode::Spawned);
        // Mode 0: the effect goes away with its item. In mode 1 the game would leave it on the ground.
        if (made.effect && Peek(made.effect + 0x28, busy) && busy == 0) {
            *reinterpret_cast<std::uint32_t*>(made.at + 0x20) = 0;
            made_.push_back({handle, part});
            if (Ours(handle, parent, path, Mode::Kept) && FindEffect(handle, path, Mode::Kept).effect == made.effect) {
                if (Set(handle, parent, part, params, nullptr)) return handle;
                End(handle, parent, path);
                return None;
            }
        }
        broken_ = true;
        End(handle, parent, path, Mode::Spawned);
        End(handle, parent, path, Mode::Kept);
        return None;
    }

    // Sets the values that differ from `before`, or all. False: the effect is not ours, or it refused a value.
    [[nodiscard]] bool Set(Handle handle, Handle parent, Part part, const Params& now, const Params* before) const noexcept {
        struct Value {
            std::string_view name;
            float Params::* field;
        };
        static constexpr Value Beam[] = {{"BeamR", &Params::r}, {"BeamG", &Params::g}, {"BeamB", &Params::b}, {"BeamAlpha", &Params::alpha},
                                         {"BeamWidth", &Params::width}, {"BeamHeight", &Params::height}, {"Fade", &Params::fade}};
        static constexpr Value Glow[] = {{"GlowR", &Params::r}, {"GlowG", &Params::g}, {"GlowB", &Params::b},
                                         {"GlowTint", &Params::tint}, {"Fade", &Params::fade}};
        const auto all = [&](const auto& values) {
            for (const Value& v : values) {
                if (before && before->*v.field == now.*v.field) continue;
                if (!SetValue(handle, parent, PathOf(part), Mode::Kept, v.name, now.*v.field)) return false;
            }
            return true;
        };
        return part == Part::Beam ? all(Beam) : all(Glow);
    }

    // The game ends the flash itself.
    [[nodiscard]] bool Flash(Handle parent, float fade) noexcept {
        if (broken_) return false;
        const Handle handle = Spawn(parent, FlashPath, 1);
        if (handle == None) return false;
        if (SetValue(handle, parent, FlashPath, Mode::Once, "Fade", fade)) return true;
        End(handle, parent, FlashPath, Mode::Once);
        return false;
    }

    [[nodiscard]] bool Broken() const noexcept { return broken_; }
    [[nodiscard]] static const char* PathOf(Part part) noexcept { return part == Part::Beam ? BeamPath : GlowPath; }

private:
    struct Component {
        std::uintptr_t at{};
        std::uintptr_t effect{};
    };

    // The handle must be alive.
    [[nodiscard]] Component FindEffect(Handle handle, const char* path, Mode mode) const noexcept {
        const std::string_view want = path;
        Component out{.at = game_.component(registry_, handle)};
        std::uintptr_t resource = 0, text = 0;
        std::uint64_t length = 0;
        std::uint32_t is = 0;
        char name[128]{};
        if (!out.at || !Peek(out.at, out.effect) || !out.effect || !Peek(out.at + 0x20, is) || is != static_cast<std::uint32_t>(mode) ||
            !Peek(out.effect + 8, resource) || !resource || !Peek(resource + 8, text) || !Peek(resource + 0x10, length) ||
            length != want.size() || length > sizeof(name) || !Reader::CopyReadable(reinterpret_cast<const void*>(text), name, length)) {
            return {};
        }
        const auto same = [](char c) { return c == '\\' ? '/' : c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c; };
        for (std::size_t i = 0; i < want.size(); ++i) {
            if (same(name[i]) != same(want[i])) return {};
        }
        return out;
    }

    [[nodiscard]] Handle Spawn(Handle parent, const char* path, std::uint8_t once) const noexcept {
        static constexpr float Identity[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
        std::uintptr_t ready = 0;
        if (!Alive(parent) || !Peek(game_.rendererPointer, ready) || !ready) return None;
        void* const renderer = game_.renderer();
        if (!renderer) return None;
        const Handle handle = game_.spawn(renderer, path, Identity, parent, nullptr, once);
        return (handle & None) == None || handle == parent ? None : handle;
    }

    [[nodiscard]] bool SetValue(Handle handle, Handle parent, const char* path, Mode mode, std::string_view name,
                                float value) const noexcept {
        if (!Ours(handle, parent, path, mode)) return false;
        const auto effect = FindEffect(handle, path, mode).effect;
        void* const allocator = effect ? game_.allocator() : nullptr;
        if (!allocator) return false;
        // The effect may keep the text for later, so it comes from the game's allocator and counts its users.
        void** const table = *static_cast<void***>(allocator);
        auto* const text = static_cast<std::uint8_t*>(reinterpret_cast<void*(__fastcall*)(void*, std::uint32_t, std::uint32_t)>(
            table[1])(allocator, static_cast<std::uint32_t>(0x18 + name.size() + 1), 0x10));
        if (!text) return false;
        const std::uint64_t length = name.size();
        std::memset(text, 0, 0x18 + name.size() + 1);
        *reinterpret_cast<volatile long*>(text) = 1;
        std::memcpy(text + 0x08, &length, sizeof(length));
        std::memcpy(text + 0x10, &length, sizeof(length));
        std::memcpy(text + 0x18, name.data(), name.size());
        void* argument = text;
        const bool set = game_.set(reinterpret_cast<void*>(effect), &argument, value);
        const long users = InterlockedExchangeAdd(reinterpret_cast<volatile long*>(text), -1);
        if (users == 1) reinterpret_cast<void(__fastcall*)(void*, void*)>(table[4])(allocator, text);
        return set || users > 1;  // more than one: the effect is not ready and keeps the value for later
    }

    Natives game_;
    std::uintptr_t registry_{};
    bool broken_{};
    std::vector<Made> made_;  // every effect in mode 0, until it is dead
};

// The game is about to empty its world. Returns how many effects were ended, or nothing when the registry was not ours to use.
[[nodiscard]] inline std::optional<unsigned> LeaveWorld(Engine& engine, Planner& planner, std::uintptr_t registry) noexcept {
    std::optional<unsigned> ended;
    if (engine.Open(registry)) ended = engine.EndAll();
    engine.Forget();
    planner.Clear();
    return ended;
}

} // namespace RuffLootFilter::Effects
