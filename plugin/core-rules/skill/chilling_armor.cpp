// Chilling Armor's bolt starts at the attacker, as in PD2 (#2017).
//
// PD2's one patch is 1.13c D2Game +0x435bd (`44` -> `4c`) in aura event func 1 (`hitbymissile`, +0x434e0): the
// missile-create param block's +0x08 (start unit) gets ecx (the missile's owner, the attacker) instead of eax (the
// wearer). The +0x04 owner stays the wearer, so damage and credit are unchanged; only the start point moves.
// chillingarmorbolt has no speed (a Blizzard shard falling in place), so with D2R's start it lands on the wearer.
// pd2rX: the SDK's item effect listener for event function 1 makes the bolt as D2R's function does (93847 0x551d70), with
// that start (BRODIABLO/Diablo#1591). MonChillingArmor and Chilling Armor SelfAura use the same function.
// D2R's create call sends the bolt to no client, so nobody saw the shard. The SDK's createMissile makes the same missile
// and sends it to the clients that see the attacker (BRODIABLO/Diablo#1855). D2R's client also makes
// its own cltmissilea on the wearer (client event function 1, 1.4.2 0x21f1b0) and asserts when the cell is empty, so
// skills.txt names darkpactaoe there, which draws nothing.
#include "common.h"
#include "registry.h"

#include "../sdk_functions/item_effects.h"
#include "log.h"
#include "log_once.h"
#include "sig.h"

#include <D2RLPlugin/units.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <iterator>

namespace {

using namespace pd2r::skills;

// 0x48e460 (game, wearer, attacker): not 0 when the wearer may hurt it, found in event function 1's call
sigscan::Entry CanHurt {"ChillingArmorCanHurt", "chilling_armor", sigscan::Kind::Rip, 10, 14,
                        "4c 8b c0 49 8b d4 48 8b cf e8 ?? ?? ?? ?? 85 c0 0f 84 ?? ?? ?? ?? 8b 55 58"};

constexpr int MissileFlags25 = 0x25;    // missiles record flag byte event function 1 reads on the missile that hit
constexpr uint8_t SetsOffArmor = 0x02;  // its bit
constexpr int32_t MaxLevel = 255;       // the SDK's highest missile level

const D2RL::PluginContext* g_context = nullptr;
const D2RL::CombatService* g_combat = nullptr;
const D2RL::UnitService* g_units = nullptr;

auto GetServices(const D2RL::PluginContext* context) noexcept -> bool {
	g_context = context;
	return context->QueryService(&g_combat) == D2RL::ServiceQueryResult::Success &&
	       D2RL::HasCombatServiceField(g_combat, D2RL::CombatServiceCreateMissileFieldEnd) &&
	       context->QueryService(&g_units) == D2RL::ServiceQueryResult::Success &&
	       D2RL::HasUnitServiceField(g_units, D2RL::UnitServiceWithNativeUnitFieldEnd);
}

// The cast id D2R's function gives the bolt: a target's next-hit delay is kept per cast id. The SDK's request has no
// field for it.
void SetCastId(D2RL::UnitHandle bolt, int32_t castId) noexcept {
	(void)g_units->withNativeUnit(g_context, bolt, [](const D2RL::PluginContext*, D2RL::Native::Game*, D2RL::Native::Unit* unit, void* id) noexcept {
		d2r::Engine<void (*)(Unit*, int32_t) noexcept>(d2r::sig::SetUnitStateKey)(reinterpret_cast<Unit*>(unit), *static_cast<int32_t*>(id));
	}, &castId);
}

auto Bolt(const item_effects::Call& call) noexcept -> void {
	using namespace d2r::rva;
	if (call.game == nullptr || call.unit == nullptr || call.target == nullptr) {
		return;
	}
	const uint32_t dataFlag = d2r::DataFlag(call.game);
	Unit* attacker = d2r::Engine<Unit* (*)(Game*, Unit*) noexcept>(d2r::sig::MissileOwner)(call.game, call.target);
	if (attacker == nullptr ||
	    d2r::Engine<int32_t (*)(Game*, Unit*, Unit*) noexcept>(CanHurt)(call.game, call.unit, attacker) == 0) {
		return;
	}
	const uint8_t* skill = d2r::api.getSkillRecord(dataFlag, call.Skill());
	const int32_t bolt = skill != nullptr ? At<int16_t>(skill, SkSrvMissileA) : -1;
	const auto* hit = d2r::Engine<const uint8_t* (*)(uint32_t, int32_t) noexcept>(d2r::sig::MissileRecord)(
		dataFlag, At<int32_t>(call.target, UnitClassId));
	if (!d2r::ValidMissile(dataFlag, bolt) || hit == nullptr || (At<uint8_t>(hit, MissileFlags25) & SetsOffArmor) == 0) {
		return;
	}
	D2RL::Combat::MissileRequest request {.structSize = D2RL::Combat::MissileRequestSize};
	if (g_units->handleFromNative(g_context, reinterpret_cast<const D2RL::Native::Unit*>(call.unit), &request.owner) !=
	        D2RL::Units::Result::Success ||
	    !d2r::UnitXY(attacker, &request.x, &request.y)) {  // D2R: at the wearer
		return;
	}
	request.targetUnit = D2RL::InvalidUnitHandle;
	request.missileId = static_cast<uint32_t>(bolt);
	request.skillId = static_cast<uint32_t>(call.Skill());
	request.level = call.arg1 >= 0 ? std::min(call.arg1, MaxLevel) : 1;
	request.targetX = request.x;
	request.targetY = request.y;
	D2RL::UnitHandle made = D2RL::InvalidUnitHandle;
	const auto result = g_combat->createMissile(g_context, &request, &made);
	if (result != D2RL::Combat::Result::Success) {
		static pd2::LogOnce once;  // game thread only; this runs on every hit, so one line per result code
		if (once.First(static_cast<uint32_t>(result))) {  // never Success, the key LogOnce cannot take (0)
			plog::Warn("chilling-armor: no bolt, createMissile failed (%u)", static_cast<uint32_t>(result));
		}
		return;
	}
	SetCastId(made, call.arg2);
}

auto OnHitByMissile(const item_effects::Call& call) noexcept -> bool {
	Bolt(call);
	return true;
}

}  // namespace

auto InstallChillingArmor(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> bool {
	sigscan::Entry* own[] = {&CanHurt};
	sigscan::Resolve(own, std::size(own), context->exeBase, nullptr, 0);
	const sigscan::Entry* uses[] = {&CanHurt, &d2r::sig::MissileOwner, &d2r::sig::MissileRecord, &d2r::sig::MissileCount,
	                                &d2r::sig::GetSkillRecord, &d2r::sig::SetUnitStateKey};
	const bool on = std::all_of(std::begin(uses), std::end(uses),
	                            [](const auto* e) { return e->state == sigscan::State::Ok; }) &&
	                GetServices(context) &&
	                item_effects::Add(context, 1, OnHitByMissile);
	plog::Info("chilling-armor: bolt starts at attacker %s", on ? "on" : "FAILED");
	const size_t used = std::strlen(report);
	if (used < reportSize) {
		std::snprintf(report + used, reportSize - used, "; chilling-armor: bolt starts at attacker %s", on ? "on" : "FAILED");
	}
	return on;
}

PD2R_RULE(InstallChillingArmor, 220)
