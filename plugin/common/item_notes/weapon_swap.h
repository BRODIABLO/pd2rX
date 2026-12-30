// core-ui: item notes (BRODIABLO/Diablo#1540): a low-level normal or magic item worth carrying as a second weapon for one
// skill. The skills and level limits are numbers of Erazure-Main.filter, used with permission (NOTICE.md). Skills are
// skills.txt rows: 40 Cold Enchant, 52 Enchant Fire, 83 Desecrate, 109 Cleansing, 115 Vigor, 120 Meditation,
// 122 Fanaticism, 123 Conviction.
#pragma once

#include "facts.h"
#include "skill_totals.h"

#include <string>

namespace pd2rx::item_notes {

struct SwapSkill {
	int classId, skill, least;  // the least bonus that counts
	int below[3];               // the character level below which it counts, at +1, +2 and +3 or more
	const char* name;
	const char* why;
};

inline constexpr int Sorceress = 1, Necromancer = 2, Paladin = 3;

inline constexpr SwapSkill SwapSkills[] = {
    {Paladin, 123, 2, {0, 40, 40}, "Conviction", "party aura"},
    {Paladin, 122, 2, {0, 40, 40}, "Fanaticism", "party aura"},
    {Paladin, 115, 1, {20, 25, 30}, "Vigor", "party aura"},
    {Paladin, 109, 1, {15, 20, 25}, "Cleansing", "party aura"},
    {Paladin, 120, 1, {25, 30, 30}, "Meditation", "party aura"},
    {Necromancer, 83, 1, {25, 25, 25}, "Desecrate", "creates corpses"},
    {Sorceress, 40, 2, {0, 10, 30}, "Cold Enchant", "party enchant"},
    {Sorceress, 52, 2, {0, 25, 30}, "Enchant Fire", "party enchant"},
};

// "Weapon swap: Desecrate, creates corpses", or empty
inline auto SwapLine(const Facts& f, const Wearer& w) -> std::string {
	// low, normal, superior and magic quality, not a runeword
	if (!f.identified || f.runeword || f.quality < LowQuality || f.quality > Magic) {
		return {};
	}
	const bool scepter = f.Is("scep"), wand = f.Is("wand") || f.Is("head"), staff = f.Is("staf") || f.Is("orb");
	for (const SwapSkill& s : SwapSkills) {
		if (s.classId != w.classId || !(s.classId == Paladin ? scepter : s.classId == Necromancer ? wand : staff)) {
			continue;
		}
		const int bonus = ValueOf(f.singleSkills, s.skill);
		if (bonus < s.least || w.level >= s.below[std::min(bonus, 3) - 1]) {
			continue;
		}
		// a sorceress staff or orb with all skills, class or the skill's tab (fire 0, cold 2) is worth more than a swap
		if (s.classId == Sorceress && (f.stats.allSkills != 0 || f.stats.classSkills[Sorceress] != 0 ||
		                               ValueOf(f.stats.tabSkills, Sorceress * 8 + (s.skill == 40 ? 2 : 0)) != 0)) {
			continue;
		}
		return std::string("Weapon swap: ") + s.name + ", " + s.why;
	}
	return {};
}

}  // namespace pd2rx::item_notes
