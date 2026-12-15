// Host self-check of common/soul_shard_drop.h (BRODIABLO/Diablo#914): which category and gate a death rolls.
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
	check("every category has a gate name under 32 characters", gates && GateName(Category::None, false) == nullptr);
	check("the Desecrated gate differs only where the rate does",
	      std::strcmp(GateName(Category::Ordinary, true), GateName(Category::Ordinary, false)) != 0 &&
	          std::strcmp(GateName(Category::Baal, true), GateName(Category::Baal, false)) != 0 &&
	          std::strcmp(GateName(Category::Champion, true), GateName(Category::Champion, false)) == 0 &&
	          std::strcmp(GateName(Category::Superunique, true), GateName(Category::Superunique, false)) == 0 && distinct);
	return fail == 0 ? 0 : 1;
}
