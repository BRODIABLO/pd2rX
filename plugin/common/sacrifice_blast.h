// core-rules: Sacrifice's corpse explosion (#1994, #2043) without engine types, so a host check covers it
// (plugin/tests/sacrifice_blast_check.cpp). The listeners are plugin/core-rules/skill/sacrifice.cpp.
#pragma once

#include <algorithm>
#include <cstdint>

namespace pd2::sacrifice {

inline constexpr int32_t SkillId = 96;

// PD2's 0x1037c530: value x percent / 100 in doubles, truncated, at most INT32_MAX
constexpr auto Percent(int32_t value, int32_t percent) noexcept -> int32_t {
	const double v = static_cast<double>(value) * static_cast<double>(percent) / 100.0;
	return v > 2147483647.0 ? INT32_MAX : static_cast<int32_t>(v);
}

// PD2's delay: the death animation's ticks - 6, from 3 to 30; 3 without animation data
constexpr auto Delay(bool anim, uint32_t frames, uint32_t speed) noexcept -> int32_t {
	if (!anim || speed == 0) {
		return 3;
	}
	const uint32_t ticks = frames / speed - 6;  // unsigned as PD2's: under 6 ticks wraps, so it takes 30
	return ticks < 3 ? 3 : static_cast<int32_t>(std::min(ticks, 30u));
}

// The hit's whole damage less the life it met (1/256 life). HitEvent's total is that damage; HitResultEvent's is only
// the life the hit removed, which holds no overkill.
constexpr auto Overkill(int32_t total, int32_t lifeBefore) noexcept -> int32_t {
	const int64_t over = int64_t{total} - lifeBefore;
	return static_cast<int32_t>(std::clamp<int64_t>(over, 0, INT32_MAX));
}

// The hits on their way from the hit event to their result. Another hit can start and end in between (a reflection, an
// effect of the kill), so each hit has a place until its result takes it. With no place free, the oldest hit goes.
struct Hit {
	uint64_t id;
	int32_t total, lifeBefore;
};
class OpenHits {
public:
	auto Keep(const Hit& hit) noexcept -> void {
		Place* place = &places_[0];
		for (Place& other : places_) {
			if (other.order < place->order) {  // a free place has order 0
				place = &other;
			}
		}
		*place = {hit, ++last_};
	}
	// The hit, or id 0 when it was not kept
	auto Take(uint64_t id) noexcept -> Hit {
		for (Place& place : places_) {
			if (id != 0 && place.order != 0 && place.hit.id == id) {
				place.order = 0;
				return place.hit;
			}
		}
		return {};
	}

private:
	struct Place {
		Hit hit;
		uint64_t order;
	};
	Place places_[32] {};
	uint64_t last_ = 0;
};

// Physical, 1/256: param5 % of the monster's average life ((min + max) / 2 x 256) and param6 % of the overkill
struct Damage {
	int32_t base, extra;
};
constexpr auto BlastDamage(int32_t minLife, int32_t maxLife, int32_t param5, int32_t overkill, int32_t param6) noexcept -> Damage {
	return {Percent((minLife + maxLife) << 7, param5), Percent(overkill, param6)};
}

// Blade Shield (277, and 626 on worn items) launches a missile that only draws: its server do function deals the damage.
// The missile's row does not show that, as Firestorm's and Blessed Hammer's have no server hit function either.
constexpr int32_t SrvDoBladeShield = 54;
constexpr auto MissileOnlyDraws(int32_t srvDoFunc) noexcept -> bool { return srvDoFunc == SrvDoBladeShield; }

// Why a kill explodes or not. PD2 asks the missile in the damage block for its skill, else the attacker for its current
// skill.
struct Kill {
	bool missile;          // HitIdentity names the missile
	bool melee;
	int32_t hitSkill;      // the skill the damage was rolled from, 0 when the game kept none
	bool hitSkillHasMissile;  // a server missile of that skill can damage an area
	int32_t currentSkill;  // the attacker's, 0 for none
	bool ownerHasSacrifice;
};
enum class Verdict : uint8_t { Explodes, MissileOfAnotherSkill, MissileOwnerWithoutSacrifice, AreaOfAnotherSkill, NotSacrifice };

// The loader names the missile of a missile's own collision. For a missile's area damage (a Meteor's landing) it names
// the shooter, where PD2 still has the missile in the block, so the skill the damage was rolled from tells the two apart.
// A skill without a server missile (an aura's pulse, Holy Light, Mind Blast, Static Field) hits the area itself, so its
// kill follows the current skill, as in PD2.
constexpr auto Judge(const Kill& kill) noexcept -> Verdict {
	if (kill.missile) {
		return kill.hitSkill != SkillId  ? Verdict::MissileOfAnotherSkill
		       : !kill.ownerHasSacrifice ? Verdict::MissileOwnerWithoutSacrifice
		                                 : Verdict::Explodes;
	}
	if (kill.currentSkill != SkillId) {
		return Verdict::NotSacrifice;
	}
	const bool area = !kill.melee && kill.hitSkill > 0 && kill.hitSkill != SkillId && kill.hitSkillHasMissile;
	return area ? Verdict::AreaOfAnotherSkill : Verdict::Explodes;
}

constexpr auto Name(Verdict verdict) noexcept -> const char* {
	switch (verdict) {
		case Verdict::Explodes: return "explodes";
		case Verdict::MissileOfAnotherSkill: return "no: a missile of another skill";
		case Verdict::MissileOwnerWithoutSacrifice: return "no: the missile's owner has no Sacrifice";
		case Verdict::AreaOfAnotherSkill: return "no: a missile's area damage, of another skill";
		default: return "no: the attacker is not using Sacrifice";
	}
}

}  // namespace pd2::sacrifice
