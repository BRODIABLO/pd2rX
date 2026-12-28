// pd2rX (BRODIABLO/Diablo#1591): PD2's item and aura event functions on the SDK's item effect listener.
#pragma once

#include "pd2_engine.h"

#include <D2RLPlugin/api.h>

#include <cstdint>

namespace item_effects {

// One call of a numbered event function (itemeventfunc, auraeventfunc) before D2R's own runs. Server thread only.
struct Call {
	d2r::Game* game;
	d2r::Unit* unit;    // has the item or the skill event
	d2r::Unit* target;  // the other unit; event 0 (hitbymissile): the missile
	void* damage;       // null for event 0
	uint32_t handler;
	int32_t event;
	uint64_t argument;
	int32_t arg1, arg2;
	D2RL::Lifecycle::UnitIdentity targetId;  // `target` for the SDK's services

	// An item stat's node has the stat at bits 32-47 and its layer below; a skill's event has the skill id below.
	[[nodiscard]] auto Stat() const noexcept -> int32_t { return static_cast<int32_t>(argument >> 32 & 0xffff); }
	[[nodiscard]] auto Layer() const noexcept -> int32_t { return static_cast<int32_t>(argument & 0xffff); }
	[[nodiscard]] auto Skill() const noexcept -> int32_t { return static_cast<int32_t>(argument); }
};

// True: the rule stands in for D2R's function, which is skipped for this call. False: D2R's runs.
using Rule = bool (*)(const Call&) noexcept;

// Gives event function `handler` (1-40) to `rule`. One listener carries every rule; one rule per handler.
auto Add(const D2RL::PluginContext* context, uint32_t handler, Rule rule) noexcept -> bool;

// `filter` sees every call before the handler's rule; true skips the call.
auto SetFilter(const D2RL::PluginContext* context, Rule filter) noexcept -> bool;

// The layer of the unit's first node for this event and stat, or -1. A rule that reads the unit's total runs once per
// hit, for the node with this layer, however many layers the items add.
auto FirstLayer(d2r::Unit* unit, int32_t event, int32_t stat) noexcept -> int32_t;

}  // namespace item_effects
