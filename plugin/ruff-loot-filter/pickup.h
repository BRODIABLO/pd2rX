#pragma once
// Which clicks on a ground item the filter stops, and when hidden items show. From Pyre Loot Filter (see LICENSE).

namespace RuffLootFilter::Pickup {

// Alt Pickup Override: Ctrl on mouse and keyboard, LB on a controller.
[[nodiscard]] constexpr bool ShowsHidden(bool overrideOn, bool controller, bool ctrlHeld, bool lbHeld) noexcept {
    return overrideOn && (controller ? lbHeld : ctrlHeld);
}

struct Click {
    bool left;
    bool standStill;
    bool onGroundItem;
    bool controller;
};

// A plain left click never takes an item its rule hides. Gold is always taken, and a controller is left alone.
[[nodiscard]] constexpr bool Stops(const Click& click, bool hidden, bool gold, bool showsHidden) noexcept {
    return click.left && !click.standStill && click.onGroundItem && !click.controller && hidden && !gold && !showsHidden;
}

} // namespace RuffLootFilter::Pickup
