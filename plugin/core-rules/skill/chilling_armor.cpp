// Chilling Armor's bolt starts at the attacker, as in PD2 (#2017).
//
// PD2's one patch is 1.13c D2Game +0x435bd (`44` -> `4c`) in aura event func 1 (`hitbymissile`, +0x434e0): the
// missile-create param block's +0x08 (start unit) gets ecx (the missile's owner, the attacker) instead of eax (the
// wearer). The +0x04 owner stays the wearer, so damage and credit are unchanged; only the start point moves.
// chillingarmorbolt has no speed (a Blizzard shard falling in place), so with D2R's start it lands on the wearer.
// pd2rX: the SDK's item effect listener for event function 1 makes the bolt as D2R's function does (93847 0x551d70), with
// that start (BRODIABLO/Diablo#1591). MonChillingArmor and Chilling Armor SelfAura use the same function.
#include "common.h"
#include "registry.h"

#include "../sdk_functions/item_effects.h"
#include "log.h"
#include "sig.h"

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
constexpr uint32_t AtTargetPoint = 0x20;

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
	d2r::MissileParams params {};
	params.flags = AtTargetPoint;
	params.owner = call.unit;
	params.origin = attacker;  // D2R: the wearer
	params.missile = bolt;
	d2r::UnitXY(attacker, &params.targetX, &params.targetY);
	params.skill = call.Skill();
	params.skillLevel = call.arg1 >= 0 ? call.arg1 : 1;
	params.sourceKey = call.arg2;
	d2r::api.createMissile(call.game, &params);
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
	                                &d2r::sig::GetSkillRecord, &d2r::sig::CreateMissile};
	const bool on = std::all_of(std::begin(uses), std::end(uses),
	                            [](const auto* e) { return e->state == sigscan::State::Ok; }) &&
	                item_effects::Add(context, 1, OnHitByMissile);
	plog::Info("chilling-armor: bolt starts at attacker %s", on ? "on" : "FAILED");
	const size_t used = std::strlen(report);
	if (used < reportSize) {
		std::snprintf(report + used, reportSize - used, "; chilling-armor: bolt starts at attacker %s", on ? "on" : "FAILED");
	}
	return on;
}

PD2R_RULE(InstallChillingArmor, 220)
