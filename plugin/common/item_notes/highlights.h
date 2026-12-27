// core-ui: item notes (BRODIABLO/Diablo#1629): the highlight lines of one identified item, a very high roll or a jewel
// worth keeping. They show whenever Item Notes is not Off, with no key. The limits are numbers of Erazure-Main.filter
// (NOTICE.md), where PD2's "enhanced damage", "damage reduction" and resistances are the item's own stats; "all
// resistances" and "maximum resistances" are the lowest of the four.
#pragma once

#include "notes.h"

#include <algorithm>
#include <string>
#include <string_view>
#include <vector>

namespace pd2rx::item_notes {

// The curses a weapon casts as a proc: skills.txt rows, -1 when the mod has none
struct ProcSkills {
	int amplify = -1, lowerResist = -1;
};

inline auto ParseProcSkills(std::string_view skills) -> ProcSkills {
	ProcSkills out;
	const lines::Table t = lines::ParseTable(skills);
	const int name = t.Column("skill");
	for (size_t id = 0; id < t.rows.size(); ++id) {  // D2R numbers skills by row
		const std::string_view skill = lines::Table::Cell(t.rows[id], name);
		if (skill == "AmpDmg Proc") {
			out.amplify = static_cast<int>(id);
		} else if (skill == "LowRes Proc") {
			out.lowerResist = static_cast<int>(id);
		}
	}
	return out;
}

struct Highlight {
	char colour = '0';  // a tooltip colour code, never red or purple
	std::string text;
};

namespace highlight {

// One colour per tier or kind
inline constexpr char White = '0', Green = '2', Blue = '3', Gold = '4', Tan = '7', Orange = '8', Yellow = '9', Turquoise = 'N';

// Weapon enhanced damage, lowest tier first: rare and crafted, other weapons and bows (crossbows with them)
struct Tier {
	int rare, craft, rareBow, craftBow;
	char colour;
};
inline constexpr Tier WeaponTiers[] = {{250, 250, 250, 250, Tan},    {300, 300, 315, 315, Yellow},    {410, 400, 440, 420, Orange},
                                       {490, 470, 535, 515, Blue},   {575, 555, 620, 599, Turquoise}, {620, 596, 669, 643, Green}};
inline constexpr int MagicTop = 400, MagicTopTier = 2;  // magic weapons: 250, 300 (bows 315) and 400
inline constexpr int FirstTierBelow = 80;                // the character level the first tier stops at

// The proc's chance at which it shows at any character level; a lower one (the first affix) only below level 60
inline constexpr int ProcChance = 8, ProcStrongChance = 10, ProcBelow = 60;
inline constexpr int StaffCastRate = 30;  // a magic staff's casting proc wants this faster cast rate

inline constexpr int ArmorDamage = 100, ArmorDamageHigh = 180, ArmorReduction = 10;
inline constexpr int PdrCorruption = 52;  // the corruption outcome that adds damage reduction

inline auto AllRes(const Stats& s) -> int { return std::min({s.fireRes, s.lightRes, s.coldRes, s.poisonRes}); }
inline auto MaxRes(const Stats& s) -> int { return std::min({s.maxFireRes, s.maxLightRes, s.maxColdRes, s.maxPoisonRes}); }
inline auto AnyRes(const Stats& s) -> int { return std::max({s.fireRes, s.lightRes, s.coldRes, s.poisonRes}); }

inline auto Count(std::initializer_list<bool> facts) -> int {
	return static_cast<int>(std::count(facts.begin(), facts.end(), true));
}

inline auto Magical(int quality) -> bool { return quality == Magic || quality == Rare || quality == Crafted; }

inline auto Damage(int percent) -> std::string { return "+" + std::to_string(percent) + "% Enhanced Damage"; }

// Enhanced damage on weapons; no staves, wands or orbs, and no thrusting daggers in the first tier, nor magic ones in
// the second
inline void WeaponDamage(const Context& c, std::vector<Highlight>& out) {
	const Facts& f = c.facts;
	if (!Magical(f.quality) || !f.Is("weap") || f.Is("staf") || f.Is("wand") || f.Is("orb")) {
		return;
	}
	const bool bow = f.Is("bow") || f.Is("xbow"), dagger = f.Is("knif") && !f.Is("tkni"), magic = f.quality == Magic;
	const int damage = f.stats.damagePercent;
	int tier = -1;
	for (int i = 0; i < static_cast<int>(std::size(WeaponTiers)); ++i) {
		const Tier& t = WeaponTiers[i];
		const int floor = magic           ? (i == 0 ? t.rare : i == 1 ? (bow ? t.rareBow : t.rare) : i == MagicTopTier ? MagicTop : 0)
		                  : f.quality == Rare ? (bow ? t.rareBow : t.rare)
		                                      : (bow ? t.craftBow : t.craft);
		if (floor > 0 && damage >= floor) {
			tier = i;
		}
	}
	if (tier < 0) {
		return;
	}
	if (tier == 0) {
		bool elite = !magic;
		if (magic) {
			const auto base = c.data.bases.bases.find(f.code);
			elite = base != c.data.bases.bases.end() && (f.code == base->second.exceptional || f.code == base->second.elite);
		}
		if (!elite || dagger || c.wearer.level >= FirstTierBelow) {
			return;
		}
	} else if (tier == 1 && dagger && magic) {
		return;
	}
	out.push_back({WeaponTiers[tier].colour, Damage(damage)});
}

inline void Procs(const Context& c, const ProcSkills& skills, std::vector<Highlight>& out) {
	const Facts& f = c.facts;
	if (!Magical(f.quality) || !f.Is("weap")) {
		return;
	}
	const bool casts = f.Is("staf") && (f.quality != Magic || f.stats.fcr >= StaffCastRate);
	const std::pair<int, Highlight> curses[] = {{skills.amplify, {Yellow, "Amplify Damage"}},
	                                            {skills.lowerResist, {Blue, "Lower Resist"}}};
	for (const auto& [skill, line] : curses) {
		int chance = 0;
		if (const auto it = f.strikeProcs.find(skill); it != f.strikeProcs.end()) {
			chance = it->second;
		}
		if (const auto it = f.castProcs.find(skill); casts && it != f.castProcs.end()) {
			chance = std::max(chance, it->second);
		}
		if (chance >= ProcStrongChance || (chance >= ProcChance && c.wearer.level < ProcBelow)) {
			out.push_back(line);
		}
	}
}

// Enhanced damage on body armor and shields
inline void ArmorDamageLine(const Context& c, std::vector<Highlight>& out) {
	const Facts& f = c.facts;
	const bool chest = f.Is("tors"), shield = f.Is("shld");
	const int damage = f.stats.damagePercent;
	if (!Magical(f.quality) || (!chest && !shield) || damage < ArmorDamage) {
		return;
	}
	const bool high = damage >= ArmorDamageHigh;
	const bool reduces = f.stats.physicalReduction >= ArmorReduction;
	if ((shield && !reduces) || (chest && !high && f.quality == Magic && !reduces)) {
		return;
	}
	out.push_back({high ? Orange : Gold, Damage(damage)});
}

// Damage reduction on body armor and shields
inline void ReductionLine(const Context& c, std::vector<Highlight>& out) {
	const Facts& f = c.facts;
	const int pdr = f.stats.physicalReduction, level = c.wearer.level;
	if (pdr <= 0 || (!f.Is("tors") && !f.Is("shld"))) {
		return;
	}
	char colour = 0;
	if (f.quality == Magic) {
		if (pdr >= 25) {
			colour = Orange;
		} else if (pdr >= 20 || (pdr >= 14 && level < 87) || f.stats.damagePercent >= ArmorDamage) {
			// 20-24 always; 14-19 below level 87; any below 20 with enhanced damage
			colour = Yellow;
		}
	} else if (f.quality == Rare || f.quality == Crafted) {
		colour = pdr >= 18 ? Orange : pdr >= 8 || level < 90 ? Yellow : 0;
	} else if ((f.quality == Unique || f.quality == Set) && f.corruption == PdrCorruption) {
		colour = pdr >= 8 ? Orange : Yellow;
	}
	if (colour != 0) {
		out.push_back({colour, std::to_string(pdr) + "% Damage Reduction"});
	}
}

// All four maximum resistances on rare and crafted amulets and belts
inline void MaxResLine(const Context& c, std::vector<Highlight>& out) {
	const Facts& f = c.facts;
	const Stats& s = f.stats;
	const int max = MaxRes(s);
	if ((f.quality != Rare && f.quality != Crafted) || max < 2) {
		return;
	}
	const bool resist = AnyRes(s) >= 20;
	if (f.Is("amul")) {
		const bool skills = std::any_of(s.classSkills.begin(), s.classSkills.end(), [](int v) { return v >= 2; }) ||
		                    std::any_of(s.tabSkills.begin(), s.tabSkills.end(), [](const auto& t) { return t.second >= 2; });
		if (skills && (s.life >= 40 || s.strength >= 15 || s.dexterity >= 15) && (s.fcr >= 5 || AllRes(s) >= 10 || resist)) {
			out.push_back({max >= 4 ? Green : Yellow, "Max Resistances"});
		}
	} else if (f.Is("belt")) {
		if ((s.life >= 30 || s.strength >= 15) &&
		    (s.physicalReduction >= 8 || s.fhr >= 17 || s.fcr >= 10 || s.poisonLengthReduction >= 25) && resist) {
			out.push_back({Yellow, "Max Resistances"});
		}
	}
}

// The first reason a magic or rare jewel is worth keeping
inline auto Jewel(const Context& c) -> Highlight {
	const Facts& f = c.facts;
	const Stats& s = f.stats;
	if (!f.Is("jewl") || (f.quality != Magic && f.quality != Rare)) {
		return {};
	}
	const bool magic = f.quality == Magic;
	const int ed = s.damagePercent, flat = s.minDamage + s.maxDamage, sum = ed + flat, all = AllRes(s), any = AnyRes(s);
	const bool ease = s.requirementPercent < 0;
	const bool physical =
	    magic ? (ed >= 30 && s.ias > 0) || flat >= 25 || sum >= 48
	          : (ed >= 30 && Count({ease, s.strength >= 5, s.dexterity >= 5, s.attackRating >= 50, s.fhr > 0, any >= 20,
	                                s.magicFind >= 15, flat >= 10, s.lifeKill >= 3, s.manaKill >= 3, all >= 5, s.goldFind >= 25}) >= 2) ||
	                flat >= 25 || sum >= 45 || (sum >= 34 && (s.deepWounds >= 30 || s.demonDamage >= 25 || s.undeadDamage >= 25)) ||
	                (s.deepWounds >= 80 && sum >= 30);
	if (physical) {
		return {Tan, "Physical"};
	}
	const std::pair<int, Highlight> elements[] = {{s.fireMastery, {Orange, "5% Fire Damage"}},
	                                              {s.lightMastery, {Yellow, "5% Light Damage"}},
	                                              {s.coldMastery, {Blue, "5% Cold Damage"}},
	                                              {s.poisonMastery, {Green, "5% Poison Damage"}}};
	const bool rareExtras = Count({s.fhr > 0, s.strength >= 7, s.dexterity >= 7, s.energy >= 7, any >= 25, s.mana >= 20}) >= 2;
	for (const auto& [mastery, line] : elements) {
		if (mastery >= 5 && (magic ? s.ias > 0 || ease : ease || s.manaKill > 0 || s.lifeKill > 0 || rareExtras)) {
			return line;
		}
	}
	if (s.magicMastery >= 5 && (!magic || s.ias > 0 || s.fhr > 0 || ease)) {
		return {Turquoise, "5% Magic Damage"};
	}
	const bool resist =
	    magic ? all >= 10 && (s.fhr > 0 || s.life >= 15 || ease || s.strength >= 6 || s.dexterity >= 6 || s.ias > 0 || flat >= 10 ||
	                          s.magicFind > 0)
	          : all >= 9 && Count({s.fhr > 0, s.strength >= 7, s.dexterity >= 7, s.energy >= 7, any >= 25, s.lifeKill >= 2,
	                               s.manaKill >= 2, ease, s.magicFind >= 10, s.goldFind >= 20}) >= 2;
	if (resist) {
		return {Gold, "All Resist"};
	}
	if (!magic && s.lifeKill > 0 && s.manaKill > 0 && (s.lifeKill >= 3 || s.manaKill >= 3)) {
		return {White, "Caster"};
	}
	return {};
}

}  // namespace highlight

// Top to bottom; none for an unidentified item
inline auto Highlights(const Context& c, const ProcSkills& skills) -> std::vector<Highlight> {
	std::vector<Highlight> out;
	if (!c.facts.identified) {
		return out;
	}
	highlight::WeaponDamage(c, out);
	highlight::Procs(c, skills, out);
	highlight::ArmorDamageLine(c, out);
	highlight::ReductionLine(c, out);
	highlight::MaxResLine(c, out);
	if (Highlight jewel = highlight::Jewel(c); !jewel.text.empty()) {
		out.push_back(std::move(jewel));
	}
	return out;
}

// The highlights as tooltip lines in their colours, each ending on white
inline auto HighlightText(const std::vector<Highlight>& highlights) -> std::string {
	const std::string lead(pd2::corruption_lines::Lead);
	std::string out;
	for (const Highlight& h : highlights) {
		out += (out.empty() ? "" : "\n") + lead + h.colour + h.text + lead + pd2rx::upgrade_note::WhiteCode;
	}
	return out;
}

}  // namespace pd2rx::item_notes
