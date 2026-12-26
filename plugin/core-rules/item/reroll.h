// The Demonic Cube reroll of a unique or set item (cube_rules.cpp), for a cube press or any other use of the cube.
#pragma once

#include "pd2_engine.h"

#include <D2RLPlugin/handles.h>

// Remakes `item` from its own row, keeping what PD2 keeps (plugin/common/cube_reroll.h), in its own place, and takes one
// Demonic Cube off `cubes`. False: nothing was taken and the item and its socketed items are as they were. Call it on the
// game thread, outside the cube executor, with the server's game and player unit and handles that player owns; `item` is
// stored in the cube, the inventory or the stash. With no free space for a second one, only an item without filled sockets in
// the cube or the inventory rerolls; the new one is then on the ground until the payment, and stays there if the pickup fails.
auto RerollItem(d2r::Game* game, d2r::Unit* presser, D2RL::PlayerHandle player, D2RL::ItemHandle item, D2RL::ItemHandle cubes) noexcept -> bool;
