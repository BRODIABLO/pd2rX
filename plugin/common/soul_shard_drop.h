// core-events: which Soul Shard gate a Hell monster death rolls (BRODIABLO/Diablo#914, parent #300's P1 odds), with no
// engine types so it builds on the host. One category per kill, resolved in this order: an Act boss by its monstats class,
// then the minion flag (a unique's minion rolls the regular rate), then superunique, champion, random unique, and the
// ordinary monster last. Hell campaign levels only: Normal and Nightmare, the native map levels (#915) and the uber
// fights (#916) have no shard here. A Desecrated Zone is D2R's Terror Zone (InTerrorZone). The gate names are the
// treasureclassex rows pd2rx/tools/soul_drops.py writes ("tables"); #915 and #916 add categories to Category, never
// reorder what is here.
#pragma once

#include <cstdint>

namespace pd2rx::soul {

inline constexpr uint32_t Hell = 2;  // difficulty

// monstats classes of the Act bosses (the *hcIdx column), campaign rows only: the map copies are other classes
inline constexpr int32_t AndarielClass = 156, DurielClass = 211, MephistoClass = 242, DiabloClass = 243, BaalClass = 544;

// The monster's UnitData type flags (rva::MonDataTypeFlags): 0x10 minion is toolkit-proven; the others are D2MOO's
// MONTYPE_ values, which the live check reads back through the status counters.
inline constexpr uint8_t TypeSuperUnique = 0x02, TypeChampion = 0x04, TypeUnique = 0x08, TypeMinion = 0x10;

enum class Category : uint8_t {
	None,
	Ordinary,
	Champion,
	RandomUnique,
	Superunique,
	Andariel,
	Duriel,
	Mephisto,
	Diablo,
	Baal,
	Count
};
inline constexpr int CategoryCount = static_cast<int>(Category::Count);

constexpr const char* CategoryName(Category category) noexcept {
	switch (category) {
	case Category::Ordinary: return "ordinary";
	case Category::Champion: return "champion";
	case Category::RandomUnique: return "random unique";
	case Category::Superunique: return "superunique";
	case Category::Andariel: return "Andariel";
	case Category::Duriel: return "Duriel";
	case Category::Mephisto: return "Mephisto";
	case Category::Diablo: return "Diablo";
	case Category::Baal: return "Baal";
	default: return "none";
	}
}

// The level is a Hell campaign location: not a native map level, not an uber fight level, and not a level any placements
// encounter binds. The `uber` binding flag is false for the mini-Uber arenas (133-135), Rathma's later levels (225, 226) and
// the Lucion temple, so the last test is what keeps every encounter arena out (their rewards are #916's). The caller
// supplies the three tests.
constexpr auto CampaignLevel(bool nativeMap, bool uberFight, bool encounterBound) noexcept -> bool {
	return !nativeMap && !uberFight && !encounterBound;
}

// The category of a death, or None when no shard rolls: difficulty other than Hell, or a level that is not campaign.
constexpr auto Classify(uint32_t difficulty, bool campaign, int32_t monClass, uint8_t typeFlags) noexcept -> Category {
	if (difficulty != Hell || !campaign) {
		return Category::None;
	}
	switch (monClass) {
	case AndarielClass: return Category::Andariel;
	case DurielClass: return Category::Duriel;
	case MephistoClass: return Category::Mephisto;
	case DiabloClass: return Category::Diablo;
	case BaalClass: return Category::Baal;
	default: break;
	}
	if ((typeFlags & TypeMinion) != 0) {
		return Category::Ordinary;
	}
	if ((typeFlags & TypeSuperUnique) != 0) {
		return Category::Superunique;
	}
	if ((typeFlags & TypeChampion) != 0) {
		return Category::Champion;
	}
	if ((typeFlags & TypeUnique) != 0) {
		return Category::RandomUnique;
	}
	return Category::Ordinary;
}

// The gate treasure class of a category outside or inside a Desecrated Zone. Every gate is Picks 1, NoDrop 16 and one
// payload entry of weight 16; its payload rows carry the odds (pd2rx/docs/soul-drops.md).
constexpr auto GateName(Category category, bool desecrated) noexcept -> const char* {
	switch (category) {
	case Category::Ordinary: return desecrated ? "Soul Gate OrdinaryD" : "Soul Gate Ordinary";
	case Category::Champion: return "Soul Gate Champion";
	case Category::RandomUnique: return "Soul Gate Unique";
	case Category::Superunique: return "Soul Gate Super";
	case Category::Andariel: return desecrated ? "Soul Gate AndarielD" : "Soul Gate Andariel";
	case Category::Duriel: return desecrated ? "Soul Gate DurielD" : "Soul Gate Duriel";
	case Category::Mephisto: return desecrated ? "Soul Gate MephistoD" : "Soul Gate Mephisto";
	case Category::Diablo: return desecrated ? "Soul Gate DiabloD" : "Soul Gate Diablo";
	case Category::Baal: return desecrated ? "Soul Gate BaalD" : "Soul Gate Baal";
	default: return nullptr;
	}
}

}  // namespace pd2rx::soul
