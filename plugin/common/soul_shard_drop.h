// core-events: which Soul Shard gate a Hell monster death rolls (BRODIABLO/Diablo#914 and #915, parent #300's P1 odds), with
// no engine types so it builds on the host. One category per kill, resolved in this order: an Act boss by its monstats class,
// then the minion flag (a unique's minion rolls the regular rate), then superunique, champion, random unique, and the
// ordinary monster last. Hell campaign levels only: Normal and Nightmare have no shard here, and the uber fights have their own
// pinnacle categories (ClassifyPinnacle, #916). A
// Desecrated Zone is D2R's Terror Zone (InTerrorZone). The native map levels of tier 1-4 (#915) and the unique maps, tier 5
// (#1295), have their own categories (ClassifyMap, Encounters) and a completion roll. The gate names are the treasureclassex rows pd2rx/tools/soul_drops.py
// writes ("tables"); #916 appended the pinnacle categories to Category, never reorder what is here.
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
	// A native map level of tier 1-4 (#915) or a unique map, tier 5 (#1295); the tier picks the ordinary and completion gate
	MapOrdinary,
	MapChampion,
	MapRandomUnique,
	MapSuperunique,
	MapMiniboss,
	MapCompletion,
	// The pinnacle encounters (#916)
	MiniUber,
	UberTristram,
	DiabloClone,
	Rathma,
	Lucion,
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
	case Category::MapOrdinary: return "map ordinary";
	case Category::MapChampion: return "map champion";
	case Category::MapRandomUnique: return "map random unique";
	case Category::MapSuperunique: return "map superunique";
	case Category::MapMiniboss: return "map miniboss";
	case Category::MapCompletion: return "map completion";
	case Category::MiniUber: return "mini-Uber";
	case Category::UberTristram: return "Uber Tristram";
	case Category::DiabloClone: return "Diablo Clone";
	case Category::Rathma: return "Rathma";
	case Category::Lucion: return "Lucion";
	default: return "none";
	}
}

// The level is a Hell campaign location: not a native map level, not an uber fight level, and not a level any placements
// encounter binds. The `uber` binding flag is false for the mini-Uber arenas (133-135), Rathma's later levels (225, 226) and
// the Lucion temple, so the last test is what keeps every encounter arena out of the campaign categories (ClassifyPinnacle rolls them). The caller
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

// --- Native maps T1-T4 (#915) and the unique maps, T5 (#1295) -------------------------------------------------------------

inline constexpr int32_t FirstTier = 1, LastTier = 5;  // T5 is the unique maps m33-m40 (#1295); level 220 has no tier

// The unique maps' minibosses #300's doc names (#1295): Zhar's three (BigHead, Baboon, Cantor), the Warlord's Shaman and
// Defiler, Imperial Palace's Kamyr and City of Ureh's miniboss (monstats ZharMiniBossBigHead ... CityofUrehMiniBoss)
inline constexpr int32_t UniqueMapMinibosses[] = {1078, 1079, 1080, 1109, 1110, 1165, 1192};

// The map minibosses: the three Tier 4 entrance bosses (monstats willowispboss, RadamentBoss, SharpToothBoss;
// native_dungeon.cpp's Dungeons) and the unique maps' minibosses above.
constexpr auto IsMiniboss(int32_t monClass) noexcept -> bool {
	if (monClass == 760 || monClass == 1121 || monClass == 1122) {
		return true;
	}
	for (const int32_t mini : UniqueMapMinibosses) {
		if (mini == monClass) {
			return true;
		}
	}
	return false;
}

// The Outer Void (T5, level 201) has no fixed boss: its third boss step completes it (native_unique::OuterVoidStep), which
// the dispatcher reads from the map's step counter and records as bit 0 of the level's progress.
inline constexpr int32_t OuterVoidLevel = 201;

// The monstats rows whose death completes a T1-T5 map level: its swapped boss (native_area.h Swaps), or the class its preset
// names itself on levels 208 and 209. River of Blood needs both. A Tier 4 map completes on its second level; the entrance
// boss is a miniboss and does not complete it. A unique map completes on the boss whose death opens its gold portal
// (native_unique.cpp). pd2rx/tests/test_soul_drops.py reads each row's name back from monstats.
struct Encounter {
	int16_t level;
	int16_t boss[2];  // 0: none
};
inline constexpr Encounter Encounters[] = {
	{171, {1043, 0}},   // lernaeanhydra2
	{172, {900, 0}},    // SiegeBoss
	{173, {901, 0}},    // SewerBoss
	{174, {817, 0}},    // ArcaneBoss
	{175, {767, 0}},    // unravelerboss
	{176, {772, 770}},  // baalminionboss and griswoldmap
	{177, {763, 0}},    // megademonboss
	{178, {878, 0}},    // IceBoss
	{179, {981, 0}},    // MarketBoss
	{180, {896, 0}},    // torajanBoss
	{181, {826, 0}},    // BastionBoss
	{182, {899, 0}},    // ThroneBoss
	{183, {887, 0}},    // TombBoss
	{184, {843, 0}},    // CowBoss
	{185, {910, 0}},    // act2hireTraitorBoss
	{186, {911, 0}},    // archerBoss
	{187, {932, 0}},    // spiderboss
	{188, {980, 0}},    // CanyonBoss
	{190, {764, 0}},    // fingermageboss (Realm of Terror's second level)
	{191, {1014, 0}},   // doomknight3LibraryBoss
	{192, {1013, 0}},   // westmarchMapBoss
	{193, {1015, 0}},   // leoricMapBoss
	{195, {1017, 0}},   // siegebeastMapBoss (Sanctuary of Sin's second level)
	{196, {1042, 0}},   // AshenBoss
	{197, {1075, 0}},   // ZharTheMad (T5 Zhar's Sanctum: his library, after the three wings)
	{203, {1077, 0}},   // WarlordOfBlood (T5 Warlord of Blood's second level)
	{205, {1111, 0}},   // Iskatu (T5 Fallen Gardens' second level, the Diamond Gate)
	{207, {1120, 0}},   // KanemithBoss (Steppes of Daken-Shar's second level)
	{208, {1139, 0}},   // SkovosBoss (its preset names the class: no swap)
	{209, {1138, 0}},   // DemonRoadBoss (likewise)
	{211, {1166, 0}},   // TortureHallsBoss
	{212, {1183, 0}},   // ImperialPalaceBoss (T5 Imperial Palace's arena, native_area.h ImperialSwaps)
	{214, {1191, 0}},   // CityofUrehBoss (T5 City of Ureh's second level, Nemyr Monastery)
	{217, {1212, 0}},   // DjinnLightBoss (T5 Djinn's Domain's third level; its first level's copy rolls as any boss)
	{218, {1211, 0}},   // NaKrulBoss (T5 Na-Krul's Abyss)
	{219, {1209, 0}},   // KyovoshadBoss
	{221, {1259, 0}},   // PoisonedWellBoss
	{222, {1257, 0}},   // DarkTempleBoss
	{223, {1260, 0}},   // DescentBoss
};

inline constexpr int32_t Consumed = 0x80;  // the encounter's progress bit: its completion roll has been taken

// The bit of `monClass` among the level's required bosses (0 or 1), -1 when it is none
constexpr auto RequiredBit(int32_t level, int32_t monClass) noexcept -> int {
	for (const Encounter& e : Encounters) {
		if (e.level == level) {
			return e.boss[0] == monClass ? 0 : (e.boss[1] != 0 && e.boss[1] == monClass ? 1 : -1);
		}
	}
	return -1;
}

// The bits every required boss of the level sets, 0 when it has no encounter
constexpr auto RequiredMask(int32_t level) noexcept -> int32_t {
	for (const Encounter& e : Encounters) {
		if (e.level == level) {
			return e.boss[1] != 0 ? 3 : 1;
		}
	}
	return 0;
}

// Records a required boss's death in the level's progress and says whether it completes the encounter. True at most once per
// progress value: the last required boss to die takes it, in either order, and the guard bit is set before the roll whether
// it hits or misses, so a repeat death or a second copy of the boss (the extra boss slot) never rolls it again.
constexpr auto Advance(int32_t& progress, int bit, int32_t required) noexcept -> bool {
	if (bit < 0 || required == 0 || (progress & Consumed) != 0) {
		return false;
	}
	progress |= 1 << bit;
	if ((progress & required) != required) {
		return false;
	}
	progress |= Consumed;
	return true;
}

// The category of a death in a T1-T5 native map level, before the completion step: a miniboss class first, then the minion
// flag (a unique's minion rolls the regular rate), superunique, champion, random unique and the ordinary monster.
constexpr auto ClassifyMap(int32_t tier, int32_t monClass, uint8_t typeFlags) noexcept -> Category {
	if (tier < FirstTier || tier > LastTier) {
		return Category::None;
	}
	if (IsMiniboss(monClass)) {
		return Category::MapMiniboss;
	}
	if ((typeFlags & TypeMinion) != 0) {
		return Category::MapOrdinary;
	}
	if ((typeFlags & TypeSuperUnique) != 0) {
		return Category::MapSuperunique;
	}
	if ((typeFlags & TypeChampion) != 0) {
		return Category::MapChampion;
	}
	if ((typeFlags & TypeUnique) != 0) {
		return Category::MapRandomUnique;
	}
	return Category::MapOrdinary;
}

// The gate treasure class of a category outside or inside a Desecrated Zone. The tier picks a map's ordinary and completion
// gate; the other map gates share their rate across tiers. Every gate is Picks 1, NoDrop 16 and one payload entry of
// weight 16; its payload rows carry the odds (pd2rx/docs/soul-drops.md).
constexpr auto GateName(Category category, bool desecrated, int32_t tier = FirstTier) noexcept -> const char* {
	const bool tiered = tier >= FirstTier && tier <= LastTier;
	switch (category) {
	case Category::MapOrdinary:
		return !tiered ? nullptr : tier == 1 ? "Soul Gate MapT1" : tier == 2 ? "Soul Gate MapT2" : tier == 3 ? "Soul Gate MapT3" : tier == 4 ? "Soul Gate MapT4" : "Soul Gate MapT5";
	case Category::MapCompletion:
		return !tiered ? nullptr : tier == 1 ? "Soul Gate DoneT1" : tier == 2 ? "Soul Gate DoneT2" : tier == 3 ? "Soul Gate DoneT3" : tier == 4 ? "Soul Gate DoneT4" : "Soul Gate DoneT5";
	case Category::MapChampion: return "Soul Gate MapChampion";
	case Category::MapRandomUnique: return "Soul Gate MapUnique";
	case Category::MapSuperunique: return "Soul Gate MapSuper";
	case Category::MapMiniboss: return "Soul Gate MapMini";
	case Category::Ordinary: return desecrated ? "Soul Gate OrdinaryD" : "Soul Gate Ordinary";
	case Category::Champion: return "Soul Gate Champion";
	case Category::RandomUnique: return "Soul Gate Unique";
	case Category::Superunique: return "Soul Gate Super";
	case Category::Andariel: return desecrated ? "Soul Gate AndarielD" : "Soul Gate Andariel";
	case Category::Duriel: return desecrated ? "Soul Gate DurielD" : "Soul Gate Duriel";
	case Category::Mephisto: return desecrated ? "Soul Gate MephistoD" : "Soul Gate Mephisto";
	case Category::Diablo: return desecrated ? "Soul Gate DiabloD" : "Soul Gate Diablo";
	case Category::Baal: return desecrated ? "Soul Gate BaalD" : "Soul Gate Baal";
	case Category::MiniUber: return "Soul Gate MiniUber";
	case Category::UberTristram: return "Soul Gate Tristram";
	case Category::DiabloClone: return "Soul Gate Clone";
	case Category::Rathma: return "Soul Gate Rathma";
	case Category::Lucion: return "Soul Gate Lucion";
	default: return nullptr;
	}
}

// --- Pinnacle encounters (#916) -------------------------------------------------------------------------------------------
// One category per pinnacle, by the monster's merged monstats class (*hcIdx) in the encounter's own level (the placements
// binding's name), Hell only. The mini-Uber bosses and Diablo Clone and Lucion roll on their own death. Uber Tristram rolls once,
// on the last of its three primes to die, and Rathma once, on the last of his two final clones: `Advance` over the game
// counter of each, so a repeat or a copy of a boss rolls nothing and either death order takes the roll.
inline constexpr int32_t UberIzualClass = 706, UberAndarielClass = 707, UberDurielClass = 708;  // uberizual, uberandariel, uberduriel
inline constexpr int32_t UberMephistoClass = 704, UberDiabloClass = 705, UberBaalClass = 709;   // the Uber Tristram primes
inline constexpr int32_t DiabloCloneClass = 806;                                              // uberdiablonew
inline constexpr int32_t RathmaBoneCloneClass = 952, RathmaPoisonCloneClass = 953;             // rathmaBoneClone, rathmaPoisonClone
inline constexpr int32_t LucionClass = 1129;                                                  // Lucion

inline constexpr int32_t TristramRequired = 7, RathmaRequired = 3;  // the bits of every required boss

// The bit of `monClass` among Uber Tristram's primes, -1 when it is none
constexpr auto TristramBit(int32_t monClass) noexcept -> int {
	return monClass == UberMephistoClass ? 0 : monClass == UberDiabloClass ? 1 : monClass == UberBaalClass ? 2 : -1;
}
// The bit of `monClass` among Rathma's two final clones, -1 when it is none
constexpr auto RathmaBit(int32_t monClass) noexcept -> int {
	return monClass == RathmaBoneCloneClass ? 0 : monClass == RathmaPoisonCloneClass ? 1 : -1;
}

constexpr auto SameName(const char* a, const char* b) noexcept -> bool {
	while (*a != '\0' && *a == *b) {
		++a;
		++b;
	}
	return *a == *b;
}

// The pinnacle category a death in the placements encounter `encounter` (null: no binding) can roll, before the completion
// step of Uber Tristram and Rathma. None outside Hell, in another level or for any other monster of the encounter.
constexpr auto ClassifyPinnacle(uint32_t difficulty, const char* encounter, int32_t monClass) noexcept -> Category {
	if (difficulty != Hell || encounter == nullptr) {
		return Category::None;
	}
	if ((SameName(encounter, "miniuber1") || SameName(encounter, "miniuber2") || SameName(encounter, "miniuber3")) &&
	    (monClass == UberIzualClass || monClass == UberAndarielClass || monClass == UberDurielClass)) {
		return Category::MiniUber;
	}
	if (SameName(encounter, "tristram") && TristramBit(monClass) >= 0) {
		return Category::UberTristram;
	}
	if ((SameName(encounter, "dclone") || SameName(encounter, "dclonefort")) && monClass == DiabloCloneClass) {
		return Category::DiabloClone;
	}
	if (SameName(encounter, "rathma3") && RathmaBit(monClass) >= 0) {
		return Category::Rathma;
	}
	if (SameName(encounter, "lucion") && monClass == LucionClass) {
		return Category::Lucion;
	}
	return Category::None;
}

}  // namespace pd2rx::soul
