// core-ui: item notes: which boss fights an identified item's stats suit. The limits are the ones of Erazure's boss gear tags,
// used with Erazure's permission (NOTICE.md); the checks are our own, matched by what a stat or a corruption does.
#pragma once

#include "facts.h"

#include <string>
#include <vector>

namespace pd2rx::item_notes::boss {

enum class Boss { DClone, Lucion, Rathma };
enum class Slot { Amulet, Ring, Shield, Belt, BodyArmor, Helm, Circlet, Gloves, None };
enum class S {
	Life, Attributes, AllSkills, Fcr, Frw, Fhr, Ias, AttackRating, DamagePercent, MinDamage, MaxDamage, FireRes, ColdRes, LightRes,
	PoisonRes, ResSum, AllRes, MaxRes, MaxFireRes, MaxLightRes, MaxColdRes, MaxPoisonRes, FireOverMax, ColdOverMax, PoisonOverMax,
	Sockets, ToBlock, PhysicalReduction, LifePercent, PoisonLength, IgnoreDefense, CrushingBlow, DeadlyStrike, CannotBeFrozen,
	LifePerLevel,
};

// One requirement: a stat at least `low`, a skill bonus, the corruption, or a group of requirements
struct Need {
	enum class Kind { Stat, Class, Tab, Uncorrupted, Corrupted, HalfFreeze, All, Any, Of, Group } kind = Kind::All;
	S stat = S::Life;
	int arg = 0;                 // the class id or skill tab layer; for Of, how many points it takes
	int low = 0;
	int weight = 1;              // the points this gives inside an Of
	const char* property = "";   // what the corruption put on (properties.txt code)
	std::vector<Need> parts;
};

enum ClassId { Amazon, Sorceress, Necromancer, Paladin, Barbarian, Druid, Assassin };

inline auto At(S stat, int low) -> Need { return {.kind = Need::Kind::Stat, .stat = stat, .low = low}; }
inline auto ClassSkill(int id, int low) -> Need { return {.kind = Need::Kind::Class, .arg = id, .low = low}; }
inline auto TabSkill(int layer, int low) -> Need { return {.kind = Need::Kind::Tab, .arg = layer, .low = low}; }
inline auto Uncorrupted() -> Need { return {.kind = Need::Kind::Uncorrupted}; }
inline auto Corrupted(const char* property) -> Need { return {.kind = Need::Kind::Corrupted, .property = property}; }
// Half Freeze Duration counts only on an item without Cannot Be Frozen
inline auto HalfFreeze() -> Need { return {.kind = Need::Kind::HalfFreeze}; }
inline auto All(std::vector<Need> parts) -> Need { return {.kind = Need::Kind::All, .parts = std::move(parts)}; }
inline auto Any(std::vector<Need> parts) -> Need { return {.kind = Need::Kind::Any, .parts = std::move(parts)}; }
inline auto Of(int points, std::vector<Need> parts) -> Need { return {.kind = Need::Kind::Of, .arg = points, .parts = std::move(parts)}; }
inline auto Times(int weight, Need need) -> Need {
	need.weight = weight;
	return need;
}
// Each class's skills count on their own
inline auto EveryClass(int low) -> Need {
	Need group {.kind = Need::Kind::Group};
	for (int id = 0; id < Classes; ++id) {
		group.parts.push_back(ClassSkill(id, low));
	}
	return group;
}

enum QualityBits { MagicOnly = 1, RareOnly = 2, RareOrCrafted = 6 };

struct Rule {
	Boss boss;
	Slot slot;
	int qualities;
	Need need;
};

// shortcut: a table built on first use; the note reads it on the UI thread only
inline auto Rules() -> const std::vector<Rule>& {
	static const std::vector<Rule> rules = {
		{Boss::Rathma, Slot::Amulet, RareOrCrafted,
		 All({At(S::PoisonLength, 50),
				Any({Of(6, {At(S::Life, 40), At(S::Attributes, 15), At(S::Attributes, 30), At(S::Attributes, 45),
						Times(2, At(S::AllSkills, 1)), At(S::Fcr, 10), At(S::Frw, 10), At(S::Frw, 20), At(S::ResSum, 30),
						At(S::ResSum, 60), At(S::ResSum, 90), Times(2, At(S::MaxRes, 2)), Times(2, At(S::CannotBeFrozen, 1)),
						HalfFreeze(), Times(2, Uncorrupted()), TabSkill(1, 2), TabSkill(8, 2), TabSkill(9, 2),
						TabSkill(10, 2), TabSkill(17, 2), TabSkill(18, 2), TabSkill(24, 2), TabSkill(32, 2), TabSkill(34, 2),
						TabSkill(40, 2), TabSkill(42, 2), TabSkill(48, 2), TabSkill(49, 2), Times(2, EveryClass(2)),
						Times(2, At(S::MaxRes, 4)), At(S::Fhr, 10)}),
					Of(6, {At(S::Life, 40), At(S::Attributes, 15), At(S::Attributes, 30), At(S::Attributes, 45),
						Times(2, At(S::AllSkills, 1)), At(S::Fhr, 10), At(S::Frw, 10), At(S::Frw, 20), At(S::ToBlock, 10),
						At(S::AttackRating, 80), At(S::DamagePercent, 30), At(S::ResSum, 30), At(S::ResSum, 60),
						At(S::ResSum, 90), Times(2, At(S::MaxRes, 2)), Times(2, At(S::CannotBeFrozen, 1)), HalfFreeze(),
						Times(2, Uncorrupted()), TabSkill(0, 2), TabSkill(2, 2), TabSkill(17, 2), TabSkill(24, 2),
						TabSkill(25, 2), TabSkill(32, 2), TabSkill(33, 2), TabSkill(34, 2), TabSkill(41, 2), TabSkill(48, 2),
						TabSkill(49, 2), TabSkill(50, 2), Times(2, EveryClass(2)), Times(2, At(S::MaxRes, 4)),
						At(S::MinDamage, 10), At(S::MaxDamage, 11)})})})},
		{Boss::Rathma, Slot::Amulet, MagicOnly,
		 All({At(S::PoisonLength, 75),
				Any({TabSkill(0, 3), TabSkill(1, 3), TabSkill(2, 3), TabSkill(8, 3), TabSkill(9, 3), TabSkill(10, 3),
					TabSkill(17, 3), TabSkill(18, 3), TabSkill(24, 3), TabSkill(25, 3), TabSkill(32, 3), TabSkill(33, 3),
					TabSkill(40, 3), TabSkill(41, 3), TabSkill(42, 3), TabSkill(48, 3), TabSkill(49, 3), TabSkill(50, 3),
					ClassSkill(Amazon, 2), ClassSkill(Sorceress, 2), ClassSkill(Necromancer, 2), ClassSkill(Paladin, 2),
					ClassSkill(Barbarian, 2), ClassSkill(Druid, 2), ClassSkill(Assassin, 2)}),
				Any({Uncorrupted(), At(S::AllSkills, 1), At(S::MaxRes, 2), At(S::CannotBeFrozen, 1)})})},
		{Boss::Rathma, Slot::Ring, RareOrCrafted,
		 All({At(S::PoisonLength, 25),
				Any({Of(4, {At(S::Life, 20), At(S::Attributes, 10), At(S::Attributes, 20), At(S::Attributes, 30), At(S::Fcr, 10),
						At(S::Frw, 10), At(S::ResSum, 20), At(S::ResSum, 40), At(S::ResSum, 60),
						Times(2, At(S::CannotBeFrozen, 1)), HalfFreeze(), Uncorrupted()}),
					Of(4, {At(S::Life, 20), At(S::Attributes, 10), At(S::Attributes, 20), At(S::Attributes, 30), At(S::Frw, 10),
						At(S::AttackRating, 60), At(S::MinDamage, 10), At(S::MaxDamage, 11), At(S::ResSum, 20),
						At(S::ResSum, 40), At(S::ResSum, 60), Times(2, At(S::CannotBeFrozen, 1)), HalfFreeze(),
						Uncorrupted()})})})},
		{Boss::Rathma, Slot::Shield, RareOrCrafted,
		 All({At(S::PoisonLength, 75),
				Any({Of(6, {At(S::Life, 50), At(S::Attributes, 15), At(S::Attributes, 30), At(S::LifePerLevel, 1),
						Times(2, EveryClass(2)), At(S::Fcr, 20), At(S::Fhr, 24), At(S::ResSum, 30), At(S::ResSum, 60),
						At(S::ResSum, 90), At(S::LifePercent, 4), Times(2, Uncorrupted()), At(S::LifePercent, 8),
						Times(2, At(S::CannotBeFrozen, 1)), HalfFreeze(), Times(2, Corrupted("allskills")),
						At(S::MaxFireRes, 4), At(S::MaxColdRes, 4), At(S::MaxPoisonRes, 4), At(S::Sockets, 3),
						At(S::Sockets, 4), Corrupted("res-all"), At(S::MaxFireRes, 8), At(S::MaxColdRes, 8),
						At(S::MaxPoisonRes, 8)}),
					All({At(S::DamagePercent, 100),
						Of(6, {At(S::Life, 50), At(S::Attributes, 15), At(S::Attributes, 30), At(S::LifePerLevel, 1),
							Times(2, ClassSkill(Amazon, 2)), Times(2, ClassSkill(Paladin, 2)),
							Times(2, ClassSkill(Barbarian, 2)), Times(2, ClassSkill(Druid, 2)),
							Times(2, ClassSkill(Assassin, 2)), At(S::Fhr, 24), At(S::Sockets, 3), At(S::ResSum, 30),
							At(S::ResSum, 60), At(S::ResSum, 90), At(S::LifePercent, 4), Times(2, Uncorrupted()),
							At(S::LifePercent, 8), Times(2, At(S::CannotBeFrozen, 1)), HalfFreeze(),
							Times(2, Corrupted("allskills")), At(S::MaxFireRes, 4), At(S::MaxColdRes, 4), At(S::MaxPoisonRes, 4),
							At(S::DamagePercent, 100), At(S::Sockets, 4), Corrupted("res-all"), At(S::DamagePercent, 140),
							At(S::MaxFireRes, 8), At(S::MaxColdRes, 8), At(S::MaxPoisonRes, 8)})})})})},
		{Boss::DClone, Slot::Shield, RareOrCrafted,
		 All({At(S::PhysicalReduction, 15),
				Any({Of(7, {At(S::Life, 50), At(S::Attributes, 15), At(S::Attributes, 30), At(S::LifePerLevel, 1),
						Times(2, EveryClass(2)), At(S::Fcr, 20), At(S::AllRes, 15), Times(2, At(S::PhysicalReduction, 15)),
						At(S::LifePercent, 4), Times(2, Uncorrupted()), At(S::LifePercent, 8),
						Times(2, At(S::CannotBeFrozen, 1)), HalfFreeze(), Times(2, Corrupted("allskills")),
						At(S::MaxFireRes, 4), Corrupted("res-all"), At(S::Sockets, 3), At(S::Sockets, 4),
						At(S::PhysicalReduction, 20), At(S::Fhr, 24), At(S::FireRes, 30), At(S::LightRes, 30),
						At(S::MaxFireRes, 8)}),
					All({At(S::DamagePercent, 100),
						Of(7, {At(S::Life, 50), At(S::Attributes, 15), At(S::Attributes, 30), At(S::LifePerLevel, 1),
							Times(2, ClassSkill(Amazon, 2)), Times(2, ClassSkill(Paladin, 2)),
							Times(2, ClassSkill(Barbarian, 2)), Times(2, ClassSkill(Druid, 2)),
							Times(2, ClassSkill(Assassin, 2)), At(S::Fhr, 24), At(S::AllRes, 15), At(S::LifePercent, 4),
							Times(2, Uncorrupted()), At(S::LifePercent, 8), Times(2, At(S::CannotBeFrozen, 1)), HalfFreeze(),
							Times(2, Corrupted("allskills")), At(S::MaxFireRes, 4), Corrupted("res-all"),
							Times(2, At(S::PhysicalReduction, 15)), At(S::PhysicalReduction, 20), At(S::DamagePercent, 100),
							At(S::DamagePercent, 140), At(S::Sockets, 3), At(S::Sockets, 4), At(S::FireRes, 30),
							At(S::LightRes, 30), At(S::MaxFireRes, 8)})})})})},
		{Boss::Lucion, Slot::Shield, RareOrCrafted,
		 All({At(S::PhysicalReduction, 15),
				Any({Of(7, {At(S::Life, 50), At(S::Attributes, 15), At(S::Attributes, 30), At(S::LifePerLevel, 1),
						Times(2, EveryClass(2)), At(S::Fcr, 20), At(S::AllRes, 15), Times(2, At(S::PhysicalReduction, 15)),
						At(S::LifePercent, 4), Times(2, Uncorrupted()), At(S::LifePercent, 8),
						Times(2, At(S::CannotBeFrozen, 1)), HalfFreeze(), Times(2, Corrupted("allskills")),
						At(S::MaxLightRes, 4), Corrupted("res-all"), At(S::Sockets, 3), At(S::Sockets, 4),
						At(S::PhysicalReduction, 20), At(S::Fhr, 24), At(S::LightRes, 30), At(S::MaxLightRes, 8)}),
					All({At(S::DamagePercent, 100),
						Of(7, {At(S::Life, 50), At(S::Attributes, 15), At(S::Attributes, 30), At(S::LifePerLevel, 1),
							Times(2, ClassSkill(Amazon, 2)), Times(2, ClassSkill(Paladin, 2)),
							Times(2, ClassSkill(Barbarian, 2)), Times(2, ClassSkill(Druid, 2)),
							Times(2, ClassSkill(Assassin, 2)), At(S::Fhr, 24), At(S::AllRes, 15), At(S::LifePercent, 4),
							Times(2, Uncorrupted()), At(S::LifePercent, 8), Times(2, At(S::CannotBeFrozen, 1)), HalfFreeze(),
							Times(2, Corrupted("allskills")), At(S::MaxLightRes, 4), Corrupted("res-all"),
							Times(2, At(S::PhysicalReduction, 15)), At(S::PhysicalReduction, 20), At(S::DamagePercent, 100),
							At(S::DamagePercent, 140), At(S::Sockets, 3), At(S::Sockets, 4), At(S::LightRes, 30),
							At(S::MaxLightRes, 8)})})})})},
		{Boss::Rathma, Slot::Belt, RareOrCrafted,
		 All({Any({At(S::MaxRes, 2), At(S::MaxFireRes, 3), At(S::MaxColdRes, 3), At(S::MaxPoisonRes, 3)}),
				Any({At(S::Attributes, 15), At(S::Life, 40), At(S::PoisonLength, 25)}),
				Of(6, {At(S::FireOverMax, 2), At(S::ColdOverMax, 2), At(S::PoisonOverMax, 2), At(S::PoisonLength, 25),
					At(S::Life, 80), At(S::Life, 40), At(S::Attributes, 15), At(S::Fcr, 10), At(S::Fhr, 15),
					At(S::ResSum, 15), At(S::ResSum, 30), At(S::ResSum, 45), Uncorrupted(),
					Times(2, At(S::CannotBeFrozen, 1)), HalfFreeze(), Times(2, At(S::MaxRes, 2))})})},
		{Boss::DClone, Slot::Belt, RareOrCrafted,
		 Any({All({Any({At(S::MaxRes, 2), At(S::MaxFireRes, 3), At(S::PhysicalReduction, 8)}),
					Any({At(S::Life, 50), At(S::Attributes, 15)}),
					Of(6, {Uncorrupted(), At(S::MaxRes, 2), At(S::Life, 50), At(S::Life, 80), At(S::Attributes, 15),
						At(S::Fcr, 10), At(S::Fhr, 15), At(S::FireRes, 21), At(S::LightRes, 21), At(S::PhysicalReduction, 8),
						At(S::AllRes, 5), Times(2, At(S::CannotBeFrozen, 1)), HalfFreeze(), At(S::Frw, 10),
						Corrupted("red-dmg%"), Corrupted("str"), Corrupted("dex"), Corrupted("vit"), Corrupted("block"),
						At(S::MaxFireRes, 3)})}),
				All({Any({At(S::MaxFireRes, 3), At(S::MaxRes, 2), At(S::PhysicalReduction, 8)}),
					Any({At(S::Life, 50), At(S::Attributes, 15)}),
					Of(6, {Uncorrupted(), At(S::MaxRes, 2), At(S::Life, 50), At(S::Life, 80), At(S::Attributes, 15),
						At(S::Fhr, 15), At(S::FireRes, 21), At(S::LightRes, 21), At(S::PhysicalReduction, 8),
						At(S::AllRes, 5), Times(2, At(S::CannotBeFrozen, 1)), HalfFreeze(), At(S::Frw, 10),
						Corrupted("red-dmg%"), At(S::Ias, 10), Corrupted("str"), Corrupted("dex"), Corrupted("vit"),
						Corrupted("block"), At(S::AttackRating, 100), At(S::MaxFireRes, 3)})})})},
		{Boss::Lucion, Slot::Belt, RareOrCrafted,
		 Any({All({Any({At(S::MaxRes, 2), At(S::MaxLightRes, 3), At(S::PhysicalReduction, 8)}),
					Any({At(S::Life, 50), At(S::Attributes, 15)}),
					Of(6, {Uncorrupted(), At(S::MaxRes, 2), At(S::Life, 50), At(S::Life, 80), At(S::Attributes, 15),
						At(S::Fcr, 10), At(S::Fhr, 15), At(S::LightRes, 21), At(S::PhysicalReduction, 8), At(S::AllRes, 5),
						Times(2, At(S::CannotBeFrozen, 1)), HalfFreeze(), At(S::Frw, 10), Corrupted("red-dmg%"),
						Corrupted("str"), Corrupted("dex"), Corrupted("vit"), Corrupted("block"), At(S::MaxLightRes, 3)})}),
				All({Any({At(S::MaxLightRes, 3), At(S::MaxRes, 2), At(S::PhysicalReduction, 8)}),
					Any({At(S::Life, 50), At(S::Attributes, 15)}),
					Of(6, {Uncorrupted(), At(S::MaxRes, 2), At(S::Life, 50), At(S::Life, 80), At(S::Attributes, 15),
						At(S::Fhr, 15), At(S::LightRes, 21), At(S::PhysicalReduction, 8), At(S::AllRes, 5),
						Times(2, At(S::CannotBeFrozen, 1)), HalfFreeze(), At(S::Frw, 10), Corrupted("red-dmg%"),
						At(S::Ias, 10), Corrupted("str"), Corrupted("dex"), Corrupted("vit"), Corrupted("block"),
						At(S::AttackRating, 100), At(S::MaxLightRes, 3)})})})},
		{Boss::Rathma, Slot::BodyArmor, RareOrCrafted,
		 All({At(S::PoisonLength, 75),
				Any({Of(6, {At(S::Life, 50), At(S::Attributes, 15), At(S::Attributes, 30), At(S::LifePerLevel, 1),
						Times(2, EveryClass(2)), At(S::Fcr, 20), At(S::Fhr, 20), At(S::Frw, 20), At(S::ResSum, 60),
						At(S::ResSum, 90), At(S::LifePercent, 4), Times(2, Uncorrupted()), At(S::CannotBeFrozen, 1),
						Times(2, Corrupted("allskills")), At(S::Sockets, 3), At(S::Sockets, 4), At(S::MaxFireRes, 4),
						At(S::MaxColdRes, 4), At(S::MaxPoisonRes, 4), At(S::LifePercent, 8)}),
					All({At(S::DamagePercent, 100),
						Of(5, {At(S::Life, 50), At(S::Attributes, 15), At(S::Attributes, 30), At(S::LifePerLevel, 1),
							Times(2, ClassSkill(Amazon, 2)), Times(2, ClassSkill(Paladin, 2)),
							Times(2, ClassSkill(Barbarian, 2)), Times(2, ClassSkill(Druid, 2)),
							Times(2, ClassSkill(Assassin, 2)), At(S::Fhr, 20), At(S::Frw, 20), At(S::ResSum, 60),
							At(S::ResSum, 90), At(S::LifePercent, 4), Times(2, Uncorrupted()), At(S::CannotBeFrozen, 1),
							Times(2, Corrupted("allskills")), At(S::MaxFireRes, 4), At(S::MaxColdRes, 4), At(S::MaxPoisonRes, 4),
							At(S::DamagePercent, 140), At(S::Sockets, 3), At(S::Sockets, 4), At(S::LifePercent, 8)})})})})},
		{Boss::DClone, Slot::BodyArmor, RareOrCrafted,
		 All({At(S::PhysicalReduction, 15),
				Any({Of(6, {At(S::Life, 50), At(S::Attributes, 15), At(S::Attributes, 30), At(S::LifePerLevel, 1),
						Times(2, EveryClass(2)), At(S::Fcr, 20), At(S::Fhr, 20), At(S::Frw, 20), At(S::AllRes, 20),
						At(S::LifePercent, 4), At(S::LifePercent, 8), Times(2, Uncorrupted()), At(S::CannotBeFrozen, 1),
						Times(2, Corrupted("allskills")), At(S::MaxFireRes, 4), At(S::Sockets, 3), At(S::Sockets, 4),
						At(S::PhysicalReduction, 20), At(S::PhysicalReduction, 15)}),
					All({At(S::DamagePercent, 100),
						Of(5, {At(S::Life, 50), At(S::Attributes, 15), At(S::Attributes, 30), At(S::LifePerLevel, 1),
							Times(2, ClassSkill(Amazon, 2)), Times(2, ClassSkill(Paladin, 2)),
							Times(2, ClassSkill(Barbarian, 2)), Times(2, ClassSkill(Druid, 2)),
							Times(2, ClassSkill(Assassin, 2)), At(S::Fhr, 20), At(S::Frw, 20), At(S::AllRes, 20),
							At(S::PhysicalReduction, 20), At(S::LifePercent, 4), Times(2, Uncorrupted()), At(S::LifePercent, 8),
							At(S::CannotBeFrozen, 1), Times(2, Corrupted("allskills")), At(S::MaxFireRes, 4), At(S::Sockets, 3),
							At(S::Sockets, 4), At(S::DamagePercent, 140), At(S::DamagePercent, 100),
							At(S::PhysicalReduction, 15)})})})})},
		{Boss::Lucion, Slot::BodyArmor, RareOrCrafted,
		 All({At(S::PhysicalReduction, 15),
				Any({Of(6, {At(S::Life, 50), At(S::Attributes, 15), At(S::Attributes, 30), At(S::LifePerLevel, 1),
						Times(2, EveryClass(2)), At(S::Fcr, 20), At(S::Fhr, 20), At(S::Frw, 20), At(S::AllRes, 20),
						At(S::LifePercent, 4), At(S::LifePercent, 8), Times(2, Uncorrupted()), At(S::CannotBeFrozen, 1),
						Times(2, Corrupted("allskills")), At(S::MaxLightRes, 4), At(S::Sockets, 3), At(S::Sockets, 4),
						At(S::PhysicalReduction, 20), At(S::PhysicalReduction, 15)}),
					All({At(S::DamagePercent, 100),
						Of(5, {At(S::Life, 50), At(S::Attributes, 15), At(S::Attributes, 30), At(S::LifePerLevel, 1),
							Times(2, ClassSkill(Amazon, 2)), Times(2, ClassSkill(Paladin, 2)),
							Times(2, ClassSkill(Barbarian, 2)), Times(2, ClassSkill(Druid, 2)),
							Times(2, ClassSkill(Assassin, 2)), At(S::Fhr, 20), At(S::Frw, 20), At(S::AllRes, 20),
							At(S::PhysicalReduction, 20), At(S::LifePercent, 4), Times(2, Uncorrupted()), At(S::LifePercent, 8),
							At(S::CannotBeFrozen, 1), Times(2, Corrupted("allskills")), At(S::MaxLightRes, 4), At(S::Sockets, 3),
							At(S::Sockets, 4), At(S::DamagePercent, 140), At(S::DamagePercent, 100),
							At(S::PhysicalReduction, 15)})})})})},
		{Boss::DClone, Slot::Helm, RareOrCrafted,
		 All({Any({At(S::PhysicalReduction, 5), At(S::MaxFireRes, 4)}),
				Any({Of(7, {At(S::Life, 50), At(S::Attributes, 15), At(S::Attributes, 30), At(S::LifePerLevel, 1),
						Times(2, EveryClass(2)), At(S::Fhr, 20), At(S::AllRes, 15), At(S::PhysicalReduction, 5),
						At(S::LifePercent, 4), Times(2, Uncorrupted()), At(S::PhysicalReduction, 10),
						At(S::CannotBeFrozen, 1), Times(2, Corrupted("allskills")), At(S::MaxFireRes, 4), At(S::Sockets, 3)}),
					All({Any({At(S::PhysicalReduction, 5), At(S::MaxFireRes, 4)}),
						Of(7, {At(S::Life, 50), At(S::Attributes, 15), At(S::Attributes, 30), At(S::LifePerLevel, 1),
							Times(2, ClassSkill(Amazon, 2)), Times(2, ClassSkill(Paladin, 2)),
							Times(2, ClassSkill(Barbarian, 2)), Times(2, ClassSkill(Druid, 2)),
							Times(2, ClassSkill(Assassin, 2)), At(S::Fhr, 20), At(S::AllRes, 15), At(S::PhysicalReduction, 5),
							At(S::LifePercent, 4), Times(2, Uncorrupted()), At(S::PhysicalReduction, 10),
							At(S::CannotBeFrozen, 1), Times(2, Corrupted("allskills")), At(S::MaxFireRes, 4),
							At(S::CrushingBlow, 15), At(S::DeadlyStrike, 15), At(S::DamagePercent, 40), At(S::DamagePercent, 70),
							At(S::MaxDamage, 11), At(S::MinDamage, 10), At(S::Sockets, 3)})})})})},
		{Boss::Lucion, Slot::Helm, RareOrCrafted,
		 All({Any({At(S::PhysicalReduction, 5), At(S::MaxLightRes, 4)}),
				Any({Of(7, {At(S::Life, 50), At(S::Attributes, 15), At(S::Attributes, 30), At(S::LifePerLevel, 1),
						Times(2, EveryClass(2)), At(S::Fhr, 20), At(S::AllRes, 15), At(S::PhysicalReduction, 5),
						At(S::LifePercent, 4), Times(2, Uncorrupted()), At(S::PhysicalReduction, 10),
						At(S::CannotBeFrozen, 1), Times(2, Corrupted("allskills")), At(S::MaxLightRes, 4), At(S::Sockets, 3)}),
					All({Any({At(S::PhysicalReduction, 5), At(S::MaxLightRes, 4)}),
						Of(7, {At(S::Life, 50), At(S::Attributes, 15), At(S::Attributes, 30), At(S::LifePerLevel, 1),
							Times(2, ClassSkill(Amazon, 2)), Times(2, ClassSkill(Paladin, 2)),
							Times(2, ClassSkill(Barbarian, 2)), Times(2, ClassSkill(Druid, 2)),
							Times(2, ClassSkill(Assassin, 2)), At(S::Fhr, 20), At(S::AllRes, 15), At(S::PhysicalReduction, 5),
							At(S::LifePercent, 4), Times(2, Uncorrupted()), At(S::PhysicalReduction, 10),
							At(S::CannotBeFrozen, 1), Times(2, Corrupted("allskills")), At(S::MaxLightRes, 4),
							At(S::CrushingBlow, 15), At(S::DeadlyStrike, 15), At(S::DamagePercent, 40), At(S::DamagePercent, 70),
							At(S::MaxDamage, 11), At(S::MinDamage, 10), At(S::Sockets, 3)})})})})},
		{Boss::Rathma, Slot::Circlet, RareOnly,
		 All({At(S::PoisonLength, 50),
				Of(5, {At(S::Life, 30), At(S::Attributes, 15), At(S::Attributes, 30), At(S::LifePerLevel, 1),
					Times(2, At(S::AllSkills, 1)), At(S::Fcr, 20), At(S::Fhr, 17), At(S::Frw, 20), At(S::Sockets, 3),
					At(S::ResSum, 30), At(S::ResSum, 60), At(S::MaxFireRes, 4), At(S::MaxColdRes, 4),
					At(S::MaxPoisonRes, 4), Times(2, At(S::CannotBeFrozen, 1)), HalfFreeze(), Uncorrupted(),
					At(S::PhysicalReduction, 8), At(S::LifePercent, 5), TabSkill(0, 2), TabSkill(1, 2), TabSkill(2, 2),
					TabSkill(8, 2), TabSkill(9, 2), TabSkill(10, 2), TabSkill(16, 2), TabSkill(17, 2), TabSkill(18, 2),
					TabSkill(24, 2), TabSkill(25, 2), TabSkill(26, 2), TabSkill(32, 2), TabSkill(33, 2), TabSkill(34, 2),
					TabSkill(40, 2), TabSkill(42, 2), TabSkill(48, 2), TabSkill(49, 2), TabSkill(50, 2),
					Times(2, EveryClass(2))})})},
		{Boss::Rathma, Slot::Gloves, RareOrCrafted,
		 All({At(S::PoisonLength, 25), At(S::Ias, 20), Any({TabSkill(0, 2), TabSkill(2, 2), TabSkill(50, 2)}),
				Of(3, {At(S::Life, 20), At(S::Attributes, 10), At(S::Attributes, 20), At(S::Ias, 30),
					At(S::AttackRating, 100), At(S::DamagePercent, 30), At(S::DeadlyStrike, 10), At(S::CrushingBlow, 10),
					At(S::IgnoreDefense, 1), At(S::ResSum, 15), At(S::ResSum, 30), At(S::ResSum, 45),
					Times(2, At(S::CannotBeFrozen, 1)), HalfFreeze(), Uncorrupted()})})},
	};
	return rules;
}

}  // namespace pd2rx::item_notes::boss
