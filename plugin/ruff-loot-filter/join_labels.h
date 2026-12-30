#pragma once
// Turns the item labels on when a game starts, through the game's own Show Items switch, and brings them back when the
// game drops them on a change from controller to keyboard. No PluginSDK service has that switch.

#include "labels.h"

#include <cstdint>

namespace RuffLootFilter::JoinLabels {

// 0x1fae90, void (uint8_t channel, bool on). Channel 0 holds the filtered labels; channel 1 is left alone.
inline constexpr char SetPattern[] =
    "40 53 48 83 ec 30 0f b6 da 0f b6 d1 48 3b 15 ?? ?? ?? ?? 48 89 54 24 50 72 3a 48 8d 44 24 50 48 89 44 24 20 48 8d 4c 24 20 "
    "48 8d 05 ?? ?? ?? ??";
inline sigscan::Entry SetShowItems {"SetShowItems", "join", sigscan::Kind::Code, 0, 0, SetPattern};
// 0x235d368, uint64_t: how many channels there are; 0x235d360: the pointer to their on/off bytes
inline sigscan::Entry ShowItemsCount {"ShowItemsCount", "join", sigscan::Kind::Rip, 15, 19, SetPattern};
inline sigscan::Entry ShowItemsStates {"ShowItemsStates", "join", sigscan::Kind::Rip, 44, 48, SetPattern};
// 0xce450, void ()
inline sigscan::Entry RefreshShowItems {"RefreshShowItems", "join", sigscan::Kind::Code, 0, 0,
                                        "48 83 ec 28 e8 ?? ?? ?? ?? 84 c0 74 54 e8 ?? ?? ?? ?? 84 c0 74 33 48 89 5c 24 20 e8"};
// 0x2a2adac, one byte: the label panel is open
inline sigscan::Entry LabelPanelOpen {"LabelPanelOpen", "join", sigscan::Kind::Rip, 16, 20,
                                      "e8 ?? ?? ?? ?? 84 c0 0f 85 ?? ?? ?? ?? 44 38 25 ?? ?? ?? ?? 0f 85 ?? ?? ?? ?? 48 8b ce e8 "
                                      "?? ?? ?? ?? 48 8b ce 44 8b e0"};
// 0x846190, void* (int): the panel of a UI state
inline sigscan::Entry FindPanel {"FindPanel", "join", sigscan::Kind::Code, 0, 0,
                                 "48 83 ec 28 48 83 3d ?? ?? ?? ?? 00 74 18 e8 ?? ?? ?? ?? 48 8b 0d ?? ?? ?? ?? 48 8b d0 48 83 "
                                 "c4 28 e9"};
// 0x2a233e5, one byte: a loading screen shows
inline sigscan::Entry LoadingScreen {"LoadingScreen", "join", sigscan::Kind::Rip, 6, 11,
                                     "48 83 ec 28 80 3d ?? ?? ?? ?? 00 74 35 33 c9 e8 ?? ?? ?? ?? 33 d2 b1 01 e8"};
inline sigscan::Entry* const Sigs[] = {&SetShowItems, &ShowItemsCount, &ShowItemsStates, &RefreshShowItems,
                                       &LabelPanelOpen, &FindPanel, &LoadingScreen};

inline constexpr int LabelPanel = 12;
inline constexpr std::size_t PanelVisible = 0x51;

struct Switch {
    bool readable{};  // two channels, each on or off, as expected; the game stops itself on a bad channel
    bool on{};
    bool panel{};
};

[[nodiscard]] inline Switch ReadSwitch() noexcept {
    Switch out{};
    std::uint64_t count = 0;
    const std::uint8_t* states = nullptr;
    std::uint8_t values[2]{};
    std::uint8_t open = 0;
    if (!Reader::CopyReadable(reinterpret_cast<const void*>(ShowItemsCount.address), &count, sizeof(count)) || count != 2 ||
        !Reader::CopyReadable(reinterpret_cast<const void*>(ShowItemsStates.address), &states, sizeof(states)) ||
        !Reader::CopyReadable(states, values, sizeof(values)) || values[0] > 1 || values[1] > 1 ||
        !Reader::CopyReadable(reinterpret_cast<const void*>(LabelPanelOpen.address), &open, sizeof(open))) {
        return out;
    }
    out.readable = true;
    out.on = values[0] == 1;
    if (open) {
        const auto* panel = reinterpret_cast<const std::uint8_t*(__fastcall*)(int)>(FindPanel.address)(LabelPanel);
        std::uint8_t visible = 0;
        out.panel = panel && Reader::CopyReadable(panel + PanelVisible, &visible, sizeof(visible)) && visible != 0;
    }
    return out;
}

// Off and on again: the refresh between them makes the game open its label panel.
inline void TurnOn() noexcept {
    const auto set = reinterpret_cast<void(__fastcall*)(std::uint8_t, bool)>(SetShowItems.address);
    const auto refresh = reinterpret_cast<void(__fastcall*)()>(RefreshShowItems.address);
    set(0, false);
    refresh();
    set(0, true);
    refresh();
}

struct Update {
    std::uint64_t now{};
    bool ready{};  // in a game, past the loading screen
    bool wanted{};  // the setting is on and a filter is loaded
    bool on{};  // the switch
    bool panel{};
    bool controller{};
    bool altDown{};
};
enum class Step : std::uint8_t { None, TurnOn, Shown, GaveUp };

// When to turn the labels on. The times are PD2R's own.
class Joiner {
public:
    [[nodiscard]] Step Next(const Update& u) noexcept {
        if (!u.ready) {
            *this = {};
            return Step::None;
        }
        const bool showing = u.on && (u.controller || u.panel);
        if (phase_ == Phase::Waiting) Start(u.wanted ? Phase::Trying : Phase::Done, u.now);
        if (controller_ && !u.controller && u.on && phase_ == Phase::Done) Start(Phase::Trying, u.now);
        controller_ = u.controller;
        if (phase_ == Phase::Done) return Step::None;
        if (tried_) {
            if (altSeenUp_ && u.altDown) {  // the player chose
                phase_ = Phase::Done;
                return Step::None;
            }
            altSeenUp_ |= !u.altDown;
        }
        if (phase_ == Phase::Watching) {
            if (showing) {
                if (u.now - shownMs_ < 1000) return Step::None;
                phase_ = Phase::Done;
                return Step::Shown;
            }
            if (redos_ == 4) {
                phase_ = Phase::Done;
                return Step::GaveUp;
            }
            ++redos_;
            phase_ = Phase::Trying;
            return Try(u.now);
        }
        if (showing) {
            phase_ = Phase::Watching;
            shownMs_ = u.now;
            return Step::None;
        }
        if (u.now - startMs_ >= 10000) {
            phase_ = Phase::Done;
            return Step::GaveUp;
        }
        return tried_ && u.now - tryMs_ < 250 ? Step::None : Try(u.now);
    }

private:
    enum class Phase : std::uint8_t { Waiting, Trying, Watching, Done };

    void Start(Phase phase, std::uint64_t now) noexcept {
        phase_ = phase;
        startMs_ = now;
        redos_ = 0;
        tried_ = altSeenUp_ = false;
    }
    Step Try(std::uint64_t now) noexcept {
        tried_ = true;
        tryMs_ = now;
        return Step::TurnOn;
    }

    Phase phase_{Phase::Waiting};
    std::uint64_t startMs_{};
    std::uint64_t tryMs_{};
    std::uint64_t shownMs_{};
    int redos_{};
    bool tried_{};
    bool altSeenUp_{};
    bool controller_{};
};

} // namespace RuffLootFilter::JoinLabels
