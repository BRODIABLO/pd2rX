#pragma once
// Which light beams and glows start, change and end, by PD2R's rules (BRODIABLO/Diablo#1932). No game calls: engine.h
// carries out the steps and hands back the handles.

#include "../rules/filter_schema.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <unordered_map>
#include <vector>

namespace RuffLootFilter::Effects {

using Handle = std::uint32_t;
inline constexpr Handle None = 0xFFFFF;
inline constexpr std::uint64_t FreshMs = 150;  // an older item list ends every effect
inline constexpr std::uint64_t RetryMs = 120;  // after a refused start

enum class Part : std::uint8_t { Beam, Glow };

// The values of the two particle graphs. A beam reads all but `tint`; a glow reads the color, `tint` and `fade`.
struct Params {
    float r{1.0f}, g{1.0f}, b{1.0f};
    float alpha{1.0f};
    float width{};
    float height{};
    float tint{};
    float fade{};
    bool operator==(const Params&) const = default;
};

// What a rule asks of one item.
struct Look {
    bool beam{};
    Schema::LightBeam beamStyle{};
    bool ownGlow{};
    Schema::LightGlow glowStyle{};
};

[[nodiscard]] inline Look LookOf(const Schema::EvaluatedDecision& decision) noexcept {
    if (!decision.matched || !decision.show) return {};
    return {decision.hasLightBeam, decision.lightBeam, decision.hasLightGlow, decision.lightGlow};
}

// A ground item of the last scan. The unit id alone does not name it: the game uses ids again.
struct Seen {
    std::uint32_t unitId{};
    std::uint32_t classId{};
    std::uint32_t mode{3};
    std::uintptr_t item{};  // names the item's model; 0 while it has none
    Handle parent{None};    // the entity that the effects hang on
    Look look{};
};

struct Switches {
    bool beams{};
    bool glows{};
};

enum class Do : std::uint8_t { End, Start, Change, Flash };

struct Step {
    Do what{};
    Part part{};
    std::uint32_t unitId{};
    Handle parent{None};  // Start and Flash hang the effect here
    Handle handle{None};  // End and Change: check that it is still our effect first
    Params params{};      // Flash reads only `fade`
    Params before{};      // Change: the values it has now
};

// 1 at the start, 0 when the time is up, in a straight line. A duration of 0 stays.
[[nodiscard]] inline float Remaining(std::uint64_t since, std::uint64_t now, std::uint32_t durationMs) noexcept {
    if (durationMs == 0 || now <= since) return 1.0f;
    const auto gone = now - since;
    return gone >= durationMs ? 0.0f : 1.0f - static_cast<float>(gone) / static_cast<float>(durationMs);
}

[[nodiscard]] inline Params BeamParams(const Schema::LightBeam& style, float remaining) noexcept {
    Params out{.r = style.color[0], .g = style.color[1], .b = style.color[2], .alpha = style.color[3],
               .width = style.width * 3.0f / 63.0f, .height = style.height / 610.0f, .fade = remaining};
    if (!style.hasColor || (out.r == 1.0f && out.g == 1.0f && out.b == 1.0f)) {
        out.r = 0.92964f;
        out.g = 0.90205f;
        out.b = 1.0f;
    }
    return out;
}

[[nodiscard]] inline Params GlowParams(const Schema::LightGlow& style, float remaining) noexcept {
    return {.r = style.color[0], .g = style.color[1], .b = style.color[2],
            .tint = style.hasColor ? 1.0f : 0.0f, .fade = style.color[3] * remaining};
}

// One thread only: the one that carries out the steps.
class Planner {
public:
    // `seenMs` is when the list was read. Hand every Start back through Started, with None when the game refused it.
    [[nodiscard]] std::vector<Step> Update(const std::vector<Seen>& seen, std::uint64_t seenMs, Switches on, std::uint64_t now) {
        std::vector<Step> steps;
        ++round_;
        if (now > seenMs && now - seenMs > FreshMs) {
            for (auto& [id, item] : items_) EndBoth(steps, id, item);
            return steps;
        }
        for (const Seen& s : seen) {
            auto at = items_.find(s.unitId);
            // An item that lands gets a new model and stays the same item. No model, now or before, proves nothing.
            if (at != items_.end() && (at->second.classId != s.classId ||
                                       (s.item && at->second.item && at->second.item != s.item && !(at->second.mode == 5 && s.mode == 3)))) {
                EndBoth(steps, at->first, at->second);
                items_.erase(at);
                at = items_.end();
            }
            if (at == items_.end()) {
                at = items_.emplace(s.unitId, Item{.classId = s.classId, .mode = s.mode, .item = s.item, .parent = s.parent}).first;
            }
            Item& item = at->second;
            item.round = round_;
            if (!s.item) {
                EndBoth(steps, s.unitId, item);  // its times go on
                item.parent = None;
                continue;
            }
            if (item.parent != s.parent || item.item != s.item) {
                EndBoth(steps, s.unitId, item);  // the item has a new model; its times go on
                item.parent = s.parent;
            }
            item.item = s.item;
            item.mode = s.mode;
            Plan(steps, s, item, on, now);
        }
        for (auto at = items_.begin(); at != items_.end();) {
            if (at->second.round == round_) {
                ++at;
                continue;
            }
            EndBoth(steps, at->first, at->second);
            at = items_.erase(at);
        }
        return steps;
    }

    void Started(std::uint32_t unitId, Part part, Handle handle, std::uint64_t now) noexcept {
        const auto at = items_.find(unitId);
        if (at == items_.end()) return;
        Live& live = at->second.live[static_cast<std::size_t>(part)];
        live.handle = handle;
        if (handle == None) live.retryMs = now + RetryMs;
    }

    // The effect is gone, or its handle now names another one.
    void Lost(std::uint32_t unitId, Part part, std::uint64_t now) noexcept { Started(unitId, part, None, now); }

    // The game dropped its effects. The old handles must not be used again, not even to end an effect.
    void ForgetHandles() noexcept {
        for (auto& [id, item] : items_) {
            for (Live& live : item.live) live = {};
            item.parent = None;
        }
    }

    void Clear() noexcept { items_.clear(); }

private:
    struct Live {
        Handle handle{None};
        Params params{};
        std::uint64_t retryMs{};
    };
    struct Item {
        std::uint32_t classId{};
        std::uint32_t mode{};
        std::uintptr_t item{};
        Handle parent{None};
        std::uint64_t round{};
        bool beamTimed{};
        bool glowTimed{};
        std::uint64_t beamSince{};
        std::uint64_t glowSince{};
        bool flashed{};
        Live live[2]{};
    };

    static void End(std::vector<Step>& steps, std::uint32_t id, Item& item, Part part) {
        Live& live = item.live[static_cast<std::size_t>(part)];
        if (live.handle != None) steps.push_back({.what = Do::End, .part = part, .unitId = id, .parent = item.parent, .handle = live.handle});
        live = {};
    }

    static void EndBoth(std::vector<Step>& steps, std::uint32_t id, Item& item) {
        End(steps, id, item, Part::Beam);
        End(steps, id, item, Part::Glow);
    }

    static void Show(std::vector<Step>& steps, std::uint32_t id, Item& item, Part part, const Params& params, std::uint64_t now) {
        Live& live = item.live[static_cast<std::size_t>(part)];
        if (live.handle != None) {
            if (live.params == params) return;
            steps.push_back({Do::Change, part, id, item.parent, live.handle, params, live.params});
        } else {
            if (item.parent == None || now < live.retryMs) return;
            steps.push_back({Do::Start, part, id, item.parent, None, params});
        }
        live.params = params;
    }

    static void Plan(std::vector<Step>& steps, const Seen& s, Item& item, Switches on, std::uint64_t now) {
        const Look& look = s.look;
        const float beamLeft = item.beamTimed ? Remaining(item.beamSince, now, look.beamStyle.durationMs) : 1.0f;
        const float glowLeft = item.glowTimed ? Remaining(item.glowSince, now, look.glowStyle.durationMs) : 1.0f;
        // A beam without its own `lightGlow` has a plain glow, which also shows with the beams switched off.
        const bool beamWanted = look.beam && look.beamStyle.color[3] > 0.0f && beamLeft > 0.0f;
        const bool beam = beamWanted && on.beams;
        const bool glow = on.glows && (look.ownGlow ? look.glowStyle.enabled && look.glowStyle.color[3] > 0.0f && glowLeft > 0.0f
                                                    : beamWanted);
        // The time runs from the first showing, not from the drop.
        if (!item.beamTimed && item.parent != None && (beam || (glow && !look.ownGlow))) {
            item.beamTimed = true;
            item.beamSince = now;
        }
        if (!item.glowTimed && item.parent != None && glow && look.ownGlow) {
            item.glowTimed = true;
            item.glowSince = now;
        }
        if (beamWanted && !on.beams) item.flashed = true;  // switching beams on later does not flash
        if (beam) {
            const bool up = item.live[0].handle != None;
            Show(steps, s.unitId, item, Part::Beam, BeamParams(look.beamStyle, beamLeft), now);
            if (up && !item.flashed) {
                item.flashed = true;
                steps.push_back({.what = Do::Flash, .part = Part::Beam, .unitId = s.unitId, .parent = item.parent,
                                 .params = {.fade = look.beamStyle.color[3] * beamLeft}});
            }
        } else {
            End(steps, s.unitId, item, Part::Beam);
        }
        if (glow) {
            Schema::LightGlow plain{};
            plain.color[3] = look.beamStyle.color[3];
            Show(steps, s.unitId, item, Part::Glow,
                 look.ownGlow ? GlowParams(look.glowStyle, glowLeft) : GlowParams(plain, beamLeft), now);
        } else {
            End(steps, s.unitId, item, Part::Glow);
        }
    }

    std::unordered_map<std::uint32_t, Item> items_;
    std::uint64_t round_{};
};

} // namespace RuffLootFilter::Effects
