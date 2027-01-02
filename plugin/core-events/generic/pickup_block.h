// core-events: refusing a pickup from the ground. D2RLoader allows a plugin one wrapper per client command, so every
// rule that refuses command 0x16 (pick up from the ground) shares the one here (BRODIABLO/Diablo#2188).
#pragma once

#include <D2RLPlugin/api.h>
#include <D2RLPlugin/item.h>

// True refuses the pickup: the item stays on the ground. Runs on the host game thread, for the host and a TCP/IP client
// alike; `picker` is D2RL::InvalidPlayerHandle when the sender is unknown, `item` the clicked item.
using PickupRefusal = auto (*)(const D2RL::PluginContext* context, D2RL::PlayerHandle picker,
                               const D2RL::Items::ItemInfo& item) noexcept -> bool;

// Adds a rule at plugin load, and wraps 0x16 with the first. Returns nullptr when the rule is on, else why it is off.
auto AddPickupRefusal(const D2RL::PluginContext* context, PickupRefusal rule) noexcept -> const char*;
