#pragma once
// What a dropping item sounds like: its own two sounds, one from the filter, or nothing (BRODIABLO/Diablo#1932). No game calls.

#include "effects/hidden_models.h"

#include <cstdint>

namespace RuffLootFilter::DropSounds {

// The game starts this Sounds.txt row (item_flippy) for every drop, then the item's own `dropsound` row if it has one.
inline constexpr std::uint32_t FlippyRow = 216;

enum class Want : std::uint8_t { Native, Nothing, Own };

// `own`: the player wants the filter's sounds. A hidden item is silent either way, as in PD2R.
[[nodiscard]] inline Want WantOf(const Schema::EvaluatedDecision& decision, bool own) noexcept {
    if (HiddenModels::Hides(decision)) return Want::Nothing;
    return own && decision.matched && decision.hasDropSound && decision.dropSound[0] ? Want::Own : Want::Native;
}

// Follows the drops that one thread starts: one object a thread.
class Drops {
public:
    // Whether the game must not start this sound. `source` is 0 without a unit. `update` changes at every client update:
    // that callback cannot reach another thread's memory, so an older number is what makes the memory stale.
    // `want()` gives the item's Want. `play()` starts the filter's sound and tells whether it did.
    template <class WantFn, class PlayFn>
    [[nodiscard]] bool Mutes(std::uint32_t row, std::uint64_t source, std::uint32_t update, WantFn&& want, PlayFn&& play) {
        if (playing_) return false;  // our own sound comes back to the listener
        const bool second = source && source == source_ && update == update_;
        source_ = 0;
        if (second) return mute_;
        if (!source || row != FlippyRow) return false;
        bool mute = false;
        switch (want()) {
        case Want::Native: break;
        case Want::Nothing: mute = true; break;
        case Want::Own: {
            const Playing guard(playing_);
            mute = play();
            break;
        }
        }
        source_ = source;
        update_ = update;
        mute_ = mute;
        return mute;
    }

private:
    struct Playing {
        explicit Playing(bool& on) noexcept : on_(on) { on_ = true; }
        ~Playing() { on_ = false; }
        Playing(const Playing&) = delete;
        Playing& operator=(const Playing&) = delete;
        bool& on_;
    };

    std::uint64_t source_ = 0;  // the item whose second sound may still come
    std::uint32_t update_ = 0;
    bool mute_ = false;
    bool playing_ = false;
};

} // namespace RuffLootFilter::DropSounds
