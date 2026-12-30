// core-ui: item notes: reads boss_tags.h's requirements against an item.
#pragma once

#include "boss_tags.h"
#include "recipes.h"

#include <algorithm>

namespace pd2rx::item_notes::boss {

inline auto SlotOf(const Facts& f) -> Slot {
	return f.Is("amul")   ? Slot::Amulet
	       : f.Is("ring") ? Slot::Ring
	       : f.Is("shld") ? Slot::Shield
	       : f.Is("belt") ? Slot::Belt
	       : f.Is("tors") ? Slot::BodyArmor
	       : f.Is("circ") ? Slot::Circlet  // a circlet is a helm too
	       : f.Is("helm") ? Slot::Helm
	       : f.Is("glov") ? Slot::Gloves
	                      : Slot::None;
}

inline auto Value(S stat, const Stats& s) -> int {
	const int maxRes = std::min({s.maxFireRes, s.maxLightRes, s.maxColdRes, s.maxPoisonRes});
	switch (stat) {
	case S::Life: return s.life;
	case S::Attributes: return s.strength + s.dexterity + s.vitality;
	case S::AllSkills: return s.allSkills;
	case S::Fcr: return s.fcr;
	case S::Frw: return s.frw;
	case S::Fhr: return s.fhr;
	case S::Ias: return s.ias;
	case S::AttackRating: return s.attackRating;
	case S::DamagePercent: return s.damagePercent;
	case S::MinDamage: return s.minDamage;
	case S::MaxDamage: return s.maxDamage;
	case S::FireRes: return s.fireRes;
	case S::ColdRes: return s.coldRes;
	case S::LightRes: return s.lightRes;
	case S::PoisonRes: return s.poisonRes;
	case S::ResSum: return s.fireRes + s.coldRes + s.poisonRes;
	case S::AllRes: return std::min({s.fireRes, s.lightRes, s.coldRes, s.poisonRes});
	case S::MaxRes: return maxRes;
	case S::MaxFireRes: return s.maxFireRes;
	case S::MaxLightRes: return s.maxLightRes;
	case S::MaxColdRes: return s.maxColdRes;
	case S::MaxPoisonRes: return s.maxPoisonRes;
	case S::FireOverMax: return s.maxFireRes - maxRes;
	case S::ColdOverMax: return s.maxColdRes - maxRes;
	case S::PoisonOverMax: return s.maxPoisonRes - maxRes;
	case S::Sockets: return s.sockets;
	case S::ToBlock: return s.toBlock;
	case S::PhysicalReduction: return s.physicalReduction;
	case S::LifePercent: return s.lifePercent;
	case S::PoisonLength: return s.poisonLengthReduction;
	case S::IgnoreDefense: return s.ignoreDefense;
	case S::CrushingBlow: return s.crushingBlow;
	case S::DeadlyStrike: return s.deadlyStrike;
	case S::CannotBeFrozen: return s.cannotBeFrozen;
	case S::LifePerLevel: return s.lifePerLevel;
	}
	return 0;
}

inline auto Points(const Need& need, const Facts& f, const Recipes& recipes) -> int;

inline auto Met(const Need& need, const Facts& f, const Recipes& recipes) -> bool {
	using Kind = Need::Kind;
	switch (need.kind) {
	case Kind::Stat: return Value(need.stat, f.stats) >= need.low;
	case Kind::Class: return f.stats.classSkills[static_cast<size_t>(need.arg)] >= need.low;
	case Kind::Tab: {
		const auto it = f.stats.tabSkills.find(need.arg);
		return it != f.stats.tabSkills.end() && it->second >= need.low;
	}
	case Kind::Uncorrupted: return f.corruption == 0;
	case Kind::Corrupted: {
		const auto it = recipes.outcomes.find(f.corruption);
		return it != recipes.outcomes.end() && it->second.contains(need.property);
	}
	case Kind::HalfFreeze: return f.stats.halfFreeze > 0 && f.stats.cannotBeFrozen <= 0;
	case Kind::All:
		return std::all_of(need.parts.begin(), need.parts.end(), [&](const Need& n) { return Met(n, f, recipes); });
	case Kind::Any:
		return std::any_of(need.parts.begin(), need.parts.end(), [&](const Need& n) { return Met(n, f, recipes); });
	case Kind::Of: {
		int points = 0;
		for (const Need& part : need.parts) {
			points += Points(part, f, recipes);
		}
		return points >= need.arg;
	}
	case Kind::Group: return Points(need, f, recipes) > 0;
	}
	return false;
}

// What one requirement counts inside an Of: a group counts each of its parts
inline auto Points(const Need& need, const Facts& f, const Recipes& recipes) -> int {
	if (need.kind == Need::Kind::Group) {
		int points = 0;
		for (const Need& part : need.parts) {
			points += Points(part, f, recipes);
		}
		return points * need.weight;
	}
	return Met(need, f, recipes) ? need.weight : 0;
}

inline auto Suits(Boss boss, const Facts& f, const Recipes& recipes) -> bool {
	const Slot slot = SlotOf(f);
	const int quality = f.quality == Magic ? MagicOnly : f.quality == Rare ? RareOnly : f.quality == Crafted ? 4 : 0;
	if (!f.identified || slot == Slot::None) {
		return false;
	}
	for (const Rule& rule : Rules()) {
		if (rule.boss == boss && rule.slot == slot && (rule.qualities & quality) != 0 && Met(rule.need, f, recipes)) {
			return true;
		}
	}
	return false;
}

}  // namespace pd2rx::item_notes::boss
