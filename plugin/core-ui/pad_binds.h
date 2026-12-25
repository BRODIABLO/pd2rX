// Pad chords on an item (#1472), SDK only. The SDK has no focused-item read, so a chord is held with A and acts on the item
// A activates (the ItemInteractionService event), as the stack split does.
#pragma once

#include <D2RLPlugin/api.h>
#include <D2RLPlugin/item.h>

namespace pad_binds {

void Install(const D2RL::PluginContext* context, char* report, size_t size) noexcept;

// UI thread. LB + RB + A on a shared stash stack under pd2rX's own Maps or Bossing button, where D2R sends no item event:
// the same Cube move as on any other stash stack (BRODIABLO/Diablo#1620). False when the chord does not move this item.
bool SlotToCube(D2RL::PlayerHandle player, const D2RL::Items::ItemInfo& item) noexcept;

}
