// pd2rX (BRODIABLO/Diablo#1417): monster AI on D2RLoader 1.4.2 and later (monster_ai.cpp). Built into core-rules and
// core-events, each with its own copy of the state.
#pragma once

#include "d2r.h"

#include <cstdint>

namespace monster_ai {

// An AI table function (init or think), D2R's signature.
using AiFn = void (*)(d2r::Game* game, d2r::Unit* unit, uint8_t* tick) noexcept;

// True when the loader runs its own copy of the AI table, so this plugin's thinks go through the SDK. Known from part
// "aitable" (order 2) on; false on D2RLoader 1.4.1.
auto Active() noexcept -> bool;

// The tick block of the think D2R runs next on this thread. The SDK passes a wrapper none, so each plugin calls this
// from a hook in D2R's AI dispatcher: pet_leash.cpp in core-rules, monster_ai_tick.cpp in core-events.
void NoteTick(d2r::Game* game, d2r::Unit* unit, uint8_t* tick) noexcept;

// D2R's ShadowMaster init (monai row 106) has one hook, summon_ai.cpp's. `after` runs when that hook is done.
void SetAfterShadowMasterInit(AiFn after) noexcept;
struct ShadowMasterInitScope {
	d2r::Game* game;
	d2r::Unit* unit;
	uint8_t* tick;
	~ShadowMasterInitScope() noexcept;
};

}  // namespace monster_ai
