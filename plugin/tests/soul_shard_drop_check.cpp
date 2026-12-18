// Host self-check of common/soul_shard_drop.h (BRODIABLO/Diablo#914, #915): which category and gate a death rolls.
//   cmake -S plugin -B plugin/build -A x64 && cmake --build plugin/build --config Release --target soul_shard_drop_check
#include "soul_shard_drop.h"

#include "placements.h"

#include <iterator>
// The encounter files register their bindings from static initializers; include them to read the real set.
namespace file_bitterdepths {
#include "../placements/bitterdepths.cpp"
}
namespace file_dclone {
#include "../placements/dclone.cpp"
}
namespace file_lucion {
#include "../placements/lucion.cpp"
}
namespace file_miniubers {
#include "../placements/miniubers.cpp"
}
namespace file_rathma {
#include "../placements/rathma.cpp"
}
namespace file_uber_entry {
#include "../placements/uber_entry.cpp"
}

#include <cstdio>
#include <cstring>

int main() {
	using namespace pd2rx::soul;
	int fail = 0;
	const auto check = [&](const char* name, bool ok) { std::printf("%s  %s\n", ok ? "PASS" : "FAIL", name); fail += ok ? 0 : 1; };
	constexpr int32_t Zombie = 20;

	check("Normal and Nightmare roll nothing", Classify(0, true, Zombie, 0) == Category::None && Classify(1, true, Zombie, 0) == Category::None &&
	                                           Classify(0, true, BaalClass, 0) == Category::None && Classify(1, true, DiabloClass, TypeUnique) == Category::None);
	check("a level outside the Hell campaign rolls nothing", Classify(Hell, false, Zombie, 0) == Category::None && Classify(Hell, false, BaalClass, 0) == Category::None);
	check("campaign level: a map, an uber fight and an encounter level are not", CampaignLevel(false, false, false) && !CampaignLevel(true, false, false) && !CampaignLevel(false, true, false) && !CampaignLevel(false, false, true));
	{
		bool excluded = true;
		for (const int32_t level : {133, 134, 135, 136, 170, 224, 225, 226, 227, 228}) {
			excluded = excluded && placements::BindingAt(level) != nullptr;
		}
		check("every Uber encounter level (mini-Ubers 133-135, Rathma 224-226 and the others) is bound, so excluded", excluded);
		check("a normal Hell level (2) is admitted", placements::BindingAt(2) == nullptr && CampaignLevel(false, false, placements::BindingAt(2) != nullptr));
	}
	check("ordinary monster", Classify(Hell, true, Zombie, 0) == Category::Ordinary);
	check("champion", Classify(Hell, true, Zombie, TypeChampion) == Category::Champion);
	check("random unique", Classify(Hell, true, Zombie, TypeUnique) == Category::RandomUnique);
	check("superunique, with or without the unique bit", Classify(Hell, true, Zombie, TypeSuperUnique) == Category::Superunique &&
	                                                    Classify(Hell, true, Zombie, TypeSuperUnique | TypeUnique) == Category::Superunique);
	check("a minion rolls the regular rate whatever else it carries",
	      Classify(Hell, true, Zombie, TypeMinion) == Category::Ordinary && Classify(Hell, true, Zombie, TypeMinion | TypeChampion) == Category::Ordinary &&
	          Classify(Hell, true, Zombie, TypeMinion | TypeUnique) == Category::Ordinary &&
	          Classify(Hell, true, Zombie, TypeMinion | TypeSuperUnique) == Category::Ordinary);
	check("each Act boss, before the flags", Classify(Hell, true, AndarielClass, 0) == Category::Andariel && Classify(Hell, true, DurielClass, TypeUnique) == Category::Duriel &&
	                                         Classify(Hell, true, MephistoClass, TypeSuperUnique) == Category::Mephisto &&
	                                         Classify(Hell, true, DiabloClass, TypeChampion) == Category::Diablo && Classify(Hell, true, BaalClass, TypeMinion) == Category::Baal);
	check("a possessed or ghostly champion is still a champion", Classify(Hell, true, Zombie, TypeChampion | 0x20 | 0x40) == Category::Champion);

	bool gates = true, distinct = true;
	const char* names[CategoryCount * 2] = {};
	int n = 0;
	for (int c = 1; c < CategoryCount; ++c) {
		for (int d = 0; d < 2; ++d) {
			const char* name = GateName(static_cast<Category>(c), d != 0);
			gates = gates && name != nullptr && std::strlen(name) < 32;
			for (int i = 0; i < n; ++i) {
				distinct = distinct && (std::strcmp(names[i], name) != 0 || (d == 1 && std::strcmp(GateName(static_cast<Category>(c), false), name) == 0));
			}
			if (d == 0 || std::strcmp(GateName(static_cast<Category>(c), false), name) != 0) {
				names[n++] = name;
			}
		}
	}
	for (int c = static_cast<int>(Category::MapOrdinary); c < CategoryCount; ++c) {
		for (int tier = FirstTier; tier <= LastTier; ++tier) {
			const char* name = GateName(static_cast<Category>(c), false, tier);
			gates = gates && name != nullptr && std::strlen(name) < 32 && std::strncmp(name, "Soul Gate ", 10) == 0;
		}
	}
	check("every category has a gate name under 32 characters", gates && GateName(Category::None, false) == nullptr);
	check("a map's ordinary and completion gates follow the tier, the others share one",
	      std::strcmp(GateName(Category::MapOrdinary, false, 1), "Soul Gate MapT1") == 0 && std::strcmp(GateName(Category::MapOrdinary, false, 4), "Soul Gate MapT4") == 0 &&
	          std::strcmp(GateName(Category::MapCompletion, false, 2), "Soul Gate DoneT2") == 0 && std::strcmp(GateName(Category::MapCompletion, false, 3), "Soul Gate DoneT3") == 0 &&
	          std::strcmp(GateName(Category::MapChampion, false, 1), GateName(Category::MapChampion, false, 4)) == 0 &&
	          GateName(Category::MapOrdinary, false, 6) == nullptr && GateName(Category::MapCompletion, false, 0) == nullptr);
	check("the unique maps (T5) have their own ordinary and completion gates (#1295)",
	      std::strcmp(GateName(Category::MapOrdinary, false, 5), "Soul Gate MapT5") == 0 && std::strcmp(GateName(Category::MapCompletion, false, 5), "Soul Gate DoneT5") == 0 &&
	          std::strcmp(GateName(Category::MapMiniboss, false, 5), "Soul Gate MapMini") == 0);

	// --- Native maps T1-T4 (#915)
	check("an untiered level and a tier past T5 roll nothing", ClassifyMap(0, Zombie, 0) == Category::None && ClassifyMap(6, Zombie, TypeUnique) == Category::None &&
	                                                        ClassifyMap(6, 760, 0) == Category::None);
	check("a unique map (T5) kill rolls the map categories (#1295)", ClassifyMap(5, Zombie, 0) == Category::MapOrdinary && ClassifyMap(5, Zombie, TypeUnique) == Category::MapRandomUnique &&
	                                                                 ClassifyMap(5, Zombie, TypeChampion) == Category::MapChampion);
	{
		bool minis = true;
		for (const int32_t mini : UniqueMapMinibosses) {
			minis = minis && ClassifyMap(5, mini, TypeUnique) == Category::MapMiniboss;
		}
		check("each unique map miniboss (Zhar's three, the Warlord's two, Kamyr, Ureh's) is the miniboss, any flags", minis && std::size(UniqueMapMinibosses) == 7 &&
		      !IsMiniboss(1075) && !IsMiniboss(1077) && !IsMiniboss(1111) && !IsMiniboss(1183) && !IsMiniboss(1191));
	}
	check("map ordinary, champion, random unique and superunique",
	      ClassifyMap(3, Zombie, 0) == Category::MapOrdinary && ClassifyMap(1, Zombie, TypeChampion) == Category::MapChampion &&
	          ClassifyMap(2, Zombie, TypeUnique) == Category::MapRandomUnique && ClassifyMap(4, Zombie, TypeSuperUnique | TypeUnique) == Category::MapSuperunique);
	check("a map minion rolls the regular rate whatever else it carries", ClassifyMap(2, Zombie, TypeMinion | TypeChampion) == Category::MapOrdinary &&
	                                                                      ClassifyMap(2, Zombie, TypeMinion | TypeSuperUnique) == Category::MapOrdinary);
	check("each Tier 4 entrance boss is the miniboss, any flags", ClassifyMap(4, 760, 0) == Category::MapMiniboss && ClassifyMap(4, 1121, TypeUnique) == Category::MapMiniboss &&
	                                                             ClassifyMap(4, 1122, TypeChampion) == Category::MapMiniboss && !IsMiniboss(764) && !IsMiniboss(Zombie));
	{
		bool unique = true;
		for (size_t i = 0; i < std::size(Encounters); ++i) {
			unique = unique && (i == 0 || Encounters[i].level > Encounters[i - 1].level) && Encounters[i].boss[0] != 0;
		}
		check("the encounter table has one row per level, in level order", unique);
	}
	check("a boss's bit is its slot in the level's row", RequiredBit(172, 900) == 0 && RequiredBit(172, 901) == -1 && RequiredBit(176, 772) == 0 &&
	                                                    RequiredBit(176, 770) == 1 && RequiredBit(190, 764) == 0 && RequiredBit(189, 760) == -1 && RequiredBit(220, 1258) == -1);
	check("the required mask is one bit, two for River of Blood, none where no encounter", RequiredMask(172) == 1 && RequiredMask(176) == 3 && RequiredMask(189) == 0 && RequiredMask(198) == 0);
	check("a unique map completes on its final boss, not on a wing or entrance level (#1295)",
	      RequiredBit(197, 1075) == 0 && RequiredBit(203, 1077) == 0 && RequiredBit(205, 1111) == 0 && RequiredBit(212, 1183) == 0 &&
	          RequiredBit(214, 1191) == 0 && RequiredBit(217, 1212) == 0 && RequiredBit(218, 1211) == 0 && RequiredBit(215, 1212) == -1 &&
	          RequiredBit(204, 1113) == -1 && RequiredBit(210, 1165) == -1 && RequiredMask(OuterVoidLevel) == 0);
	{
		int32_t progress = 0;
		const bool first = Advance(progress, RequiredBit(172, 900), RequiredMask(172));
		const bool repeat = Advance(progress, RequiredBit(172, 900), RequiredMask(172));
		check("a single-boss map completes on that boss, once", first && !repeat && (progress & Consumed) != 0);
	}
	for (const int order : {0, 1}) {
		int32_t progress = 0;
		const int firstBoss = order == 0 ? 772 : 770, secondBoss = order == 0 ? 770 : 772;
		const bool one = Advance(progress, RequiredBit(176, firstBoss), RequiredMask(176));
		const bool twice = Advance(progress, RequiredBit(176, firstBoss), RequiredMask(176));
		const bool two = Advance(progress, RequiredBit(176, secondBoss), RequiredMask(176));
		const bool extra = Advance(progress, RequiredBit(176, secondBoss), RequiredMask(176));
		check(order == 0 ? "River of Blood completes on its second boss (Baal's minion first)" : "River of Blood completes on its second boss (Griswold first)",
		      !one && !twice && two && !extra);
	}
	{
		int32_t progress = 0;
		check("a monster that is no required boss never advances a map", !Advance(progress, RequiredBit(172, Zombie), RequiredMask(172)) && progress == 0 &&
		                                                                !Advance(progress, RequiredBit(189, 760), RequiredMask(189)) && progress == 0);
	}

	// --- Pinnacle encounters (#916)
	{
		const auto at = [](int32_t level) { const auto* b = placements::BindingAt(level); return b != nullptr ? b->encounter : nullptr; };
		check("each mini-Uber boss rolls in its arena (133-135), every class in any of the three",
		      ClassifyPinnacle(Hell, at(133), UberIzualClass) == Category::MiniUber && ClassifyPinnacle(Hell, at(134), UberAndarielClass) == Category::MiniUber &&
		          ClassifyPinnacle(Hell, at(135), UberDurielClass) == Category::MiniUber && ClassifyPinnacle(Hell, at(133), UberDurielClass) == Category::MiniUber &&
		          ClassifyPinnacle(Hell, at(133), Zombie) == Category::None);
		check("every active variant: the Uber Tristram primes, Diablo Clone in both levels, Rathma's clones, Lucion",
		      ClassifyPinnacle(Hell, at(136), UberMephistoClass) == Category::UberTristram && ClassifyPinnacle(Hell, at(136), UberDiabloClass) == Category::UberTristram &&
		          ClassifyPinnacle(Hell, at(136), UberBaalClass) == Category::UberTristram && ClassifyPinnacle(Hell, at(145), DiabloCloneClass) == Category::DiabloClone &&
		          ClassifyPinnacle(Hell, at(170), DiabloCloneClass) == Category::DiabloClone && ClassifyPinnacle(Hell, at(226), RathmaBoneCloneClass) == Category::Rathma &&
		          ClassifyPinnacle(Hell, at(226), RathmaPoisonCloneClass) == Category::Rathma && ClassifyPinnacle(Hell, at(227), LucionClass) == Category::Lucion);
		check("a pinnacle boss out of its own level, its adds and another encounter's boss roll nothing",
		      ClassifyPinnacle(Hell, at(2), DiabloCloneClass) == Category::None && ClassifyPinnacle(Hell, at(224), RathmaBoneCloneClass) == Category::None &&
		          ClassifyPinnacle(Hell, at(227), 1130) == Category::None && ClassifyPinnacle(Hell, at(227), 1131) == Category::None && ClassifyPinnacle(Hell, at(136), Zombie) == Category::None &&
		          ClassifyPinnacle(Hell, at(170), LucionClass) == Category::None && ClassifyPinnacle(Hell, nullptr, LucionClass) == Category::None &&
		          ClassifyPinnacle(Hell, at(228), LucionClass) == Category::None);
		check("Normal and Nightmare pinnacles roll nothing", ClassifyPinnacle(0, at(227), LucionClass) == Category::None && ClassifyPinnacle(1, at(136), UberBaalClass) == Category::None);
		check("each pinnacle has its own gate", std::strcmp(GateName(Category::MiniUber, false), "Soul Gate MiniUber") == 0 &&
		                                        std::strcmp(GateName(Category::UberTristram, false), "Soul Gate Tristram") == 0 && std::strcmp(GateName(Category::DiabloClone, false), "Soul Gate Clone") == 0 &&
		                                        std::strcmp(GateName(Category::Rathma, false), "Soul Gate Rathma") == 0 && std::strcmp(GateName(Category::Lucion, false), "Soul Gate Lucion") == 0);
	}
	for (const int order : {0, 1, 2, 3, 4, 5}) {  // all six death orders of the three primes
		static constexpr int32_t orders[6][3] = {{704, 705, 709}, {704, 709, 705}, {705, 704, 709}, {705, 709, 704}, {709, 704, 705}, {709, 705, 704}};
		int32_t progress = 0;
		bool first = Advance(progress, TristramBit(orders[order][0]), TristramRequired);
		bool repeat = Advance(progress, TristramBit(orders[order][0]), TristramRequired);
		bool second = Advance(progress, TristramBit(orders[order][1]), TristramRequired);
		bool third = Advance(progress, TristramBit(orders[order][2]), TristramRequired);
		bool again = Advance(progress, TristramBit(orders[order][2]), TristramRequired) || Advance(progress, TristramBit(orders[order][0]), TristramRequired);
		check("Uber Tristram rolls once, on the third distinct prime, in any order", !first && !repeat && !second && third && !again);
	}
	for (const int order : {0, 1}) {
		int32_t progress = 0;
		const int32_t one = order == 0 ? RathmaBoneCloneClass : RathmaPoisonCloneClass, two = order == 0 ? RathmaPoisonCloneClass : RathmaBoneCloneClass;
		const bool a = Advance(progress, RathmaBit(one), RathmaRequired), b = Advance(progress, RathmaBit(one), RathmaRequired);
		const bool c = Advance(progress, RathmaBit(two), RathmaRequired), d = Advance(progress, RathmaBit(two), RathmaRequired);
		check(order == 0 ? "Rathma rolls once, on the second clone to die (Bone first)" : "Rathma rolls once, on the second clone to die (Poison first)", !a && !b && c && !d);
	}
	check("neither the first Rathma forms nor a non-prime advance an encounter", RathmaBit(950) == -1 && RathmaBit(951) == -1 && TristramBit(Zombie) == -1 && TristramBit(UberIzualClass) == -1);

	check("the Desecrated gate differs only where the rate does",
	      std::strcmp(GateName(Category::Ordinary, true), GateName(Category::Ordinary, false)) != 0 &&
	          std::strcmp(GateName(Category::Baal, true), GateName(Category::Baal, false)) != 0 &&
	          std::strcmp(GateName(Category::Champion, true), GateName(Category::Champion, false)) == 0 &&
	          std::strcmp(GateName(Category::Superunique, true), GateName(Category::Superunique, false)) == 0 && distinct);
	return fail == 0 ? 0 : 1;
}
