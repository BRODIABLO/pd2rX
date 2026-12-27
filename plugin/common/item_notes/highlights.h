// core-ui: item notes (BRODIABLO/Diablo#1629, #1905): the highlights of one identified item, a very high roll or a jewel
// worth keeping. Each colours the item's own description line of the stat that earned it orange; no line is added. They
// show whenever Item Notes is not Off, with no key. The limits are numbers of Erazure-Main.filter (NOTICE.md), where
// PD2's "enhanced damage", "damage reduction" and resistances are the item's own stats; "all resistances" and "maximum
// resistances" are the lowest of the four.
#pragma once

#include "notes.h"

#include <algorithm>
#include <functional>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace pd2rx::item_notes {

// The curses a weapon casts as a proc: skills.txt rows, -1 when the mod has none, and their names' string keys
struct ProcSkills {
	int amplify = -1, lowerResist = -1;
	std::string amplifyName, lowerResistName;
};

inline auto ParseProcSkills(std::string_view skills, std::string_view skilldesc) -> ProcSkills {
	ProcSkills out;
	const lines::Table t = lines::ParseTable(skills), d = lines::ParseTable(skilldesc);
	const int name = t.Column("skill"), desc = t.Column("skilldesc"), key = d.Column("skilldesc"), str = d.Column("str name");
	const auto nameKey = [&](std::string_view of) -> std::string {
		for (const auto& row : d.rows) {
			if (lines::Table::Cell(row, key) == of) {
				return std::string(lines::Table::Cell(row, str));
			}
		}
		return {};
	};
	for (size_t id = 0; id < t.rows.size(); ++id) {  // D2R numbers skills by row
		const std::string_view skill = lines::Table::Cell(t.rows[id], name);
		if (skill == "AmpDmg Proc") {
			out.amplify = static_cast<int>(id);
			out.amplifyName = nameKey(lines::Table::Cell(t.rows[id], desc));
		} else if (skill == "LowRes Proc") {
			out.lowerResist = static_cast<int>(id);
			out.lowerResistName = nameKey(lines::Table::Cell(t.rows[id], desc));
		}
	}
	return out;
}

// One stat that earned a highlight, by its itemstatcost.txt `Stat` name; a proc also names its skill's string key
struct Mark {
	std::string_view stat;
	std::string skill {};
};
using Marks = std::vector<Mark>;

namespace highlight {

// Every highlight's colour: red and purple stay reserved for danger (BRODIABLO/Diablo#1832)
inline constexpr char Colour = pd2rx::upgrade_note::OrangeCode;

// Weapon enhanced damage (BRODIABLO/Diablo#1905: only the lowest limit and its conditions matter)
inline constexpr int FirstDamage = 250;                      // exceptional and elite when magic, below FirstTierBelow
inline constexpr int AnyDamage = 300, AnyBowDamage = 315;    // at any level; crossbows with bows
inline constexpr int MagicDaggerDamage = 400;                // a magic thrusting dagger has no lower limit
inline constexpr int FirstTierBelow = 80;                    // the character level the first limit stops at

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

inline constexpr std::string_view DamageStat = "item_maxdamage_percent", ReductionStat = "damageresist";

// Enhanced damage on weapons; no staves, wands or orbs
inline void WeaponDamage(const Context& c, Marks& out) {
	const Facts& f = c.facts;
	if (!Magical(f.quality) || !f.Is("weap") || f.Is("staf") || f.Is("wand") || f.Is("orb")) {
		return;
	}
	const bool bow = f.Is("bow") || f.Is("xbow"), magic = f.quality == Magic;
	const bool magicDagger = magic && f.Is("knif") && !f.Is("tkni");
	const int damage = f.stats.damagePercent;
	bool shows = damage >= (magicDagger ? MagicDaggerDamage : bow ? AnyBowDamage : AnyDamage);
	if (!shows && damage >= FirstDamage && !magicDagger && c.wearer.level < FirstTierBelow) {
		bool elite = !magic;
		if (magic) {
			const auto base = c.data.bases.bases.find(f.code);
			elite = base != c.data.bases.bases.end() && (f.code == base->second.exceptional || f.code == base->second.elite);
		}
		shows = elite;
	}
	if (shows) {
		out.push_back({DamageStat});
	}
}

inline void Procs(const Context& c, const ProcSkills& skills, Marks& out) {
	const Facts& f = c.facts;
	if (!Magical(f.quality) || !f.Is("weap")) {
		return;
	}
	const bool casts = f.Is("staf") && (f.quality != Magic || f.stats.fcr >= StaffCastRate);
	const auto earns = [&](int chance) { return chance >= ProcStrongChance || (chance >= ProcChance && c.wearer.level < ProcBelow); };
	const std::pair<int, const std::string*> curses[] = {{skills.amplify, &skills.amplifyName},
	                                                     {skills.lowerResist, &skills.lowerResistName}};
	for (const auto& [skill, name] : curses) {
		if (const auto it = f.strikeProcs.find(skill); it != f.strikeProcs.end() && earns(it->second)) {
			out.push_back({"item_skillonhit", *name});
		}
		if (const auto it = f.castProcs.find(skill); casts && it != f.castProcs.end() && earns(it->second)) {
			out.push_back({"item_skilloncast", *name});
		}
	}
}

// Enhanced damage on body armor and shields
inline void ArmorDamageLine(const Context& c, Marks& out) {
	const Facts& f = c.facts;
	const bool chest = f.Is("tors"), shield = f.Is("shld");
	const int damage = f.stats.damagePercent;
	if (!Magical(f.quality) || (!chest && !shield) || damage < ArmorDamage) {
		return;
	}
	const bool reduces = f.stats.physicalReduction >= ArmorReduction;
	if ((shield && !reduces) || (chest && damage < ArmorDamageHigh && f.quality == Magic && !reduces)) {
		return;
	}
	out.push_back({DamageStat});
}

// Damage reduction on body armor and shields
inline void ReductionLine(const Context& c, Marks& out) {
	const Facts& f = c.facts;
	const int pdr = f.stats.physicalReduction, level = c.wearer.level;
	if (pdr <= 0 || (!f.Is("tors") && !f.Is("shld"))) {
		return;
	}
	bool shows = false;
	if (f.quality == Magic) {
		// 20 always; 14-19 below level 87; any below 20 with enhanced damage
		shows = pdr >= 20 || (pdr >= 14 && level < 87) || f.stats.damagePercent >= ArmorDamage;
	} else if (f.quality == Rare || f.quality == Crafted) {
		shows = pdr >= 8 || level < 90;
	} else if (f.quality == Unique || f.quality == Set) {
		shows = f.corruption == PdrCorruption;
	}
	if (shows) {
		out.push_back({ReductionStat});
	}
}

inline void MaxResMarks(Marks& out) {
	for (const std::string_view stat : {"maxfireresist", "maxlightresist", "maxcoldresist", "maxpoisonresist"}) {
		out.push_back({stat});
	}
}

// All four maximum resistances on rare and crafted amulets and belts
inline void MaxResLine(const Context& c, Marks& out) {
	const Facts& f = c.facts;
	const Stats& s = f.stats;
	if ((f.quality != Rare && f.quality != Crafted) || MaxRes(s) < 2) {
		return;
	}
	const bool resist = AnyRes(s) >= 20;
	if (f.Is("amul")) {
		const bool skills = std::any_of(s.classSkills.begin(), s.classSkills.end(), [](int v) { return v >= 2; }) ||
		                    std::any_of(s.tabSkills.begin(), s.tabSkills.end(), [](const auto& t) { return t.second >= 2; });
		if (skills && (s.life >= 40 || s.strength >= 15 || s.dexterity >= 15) && (s.fcr >= 5 || AllRes(s) >= 10 || resist)) {
			MaxResMarks(out);
		}
	} else if (f.Is("belt")) {
		if ((s.life >= 30 || s.strength >= 15) &&
		    (s.physicalReduction >= 8 || s.fhr >= 17 || s.fcr >= 10 || s.poisonLengthReduction >= 25) && resist) {
			MaxResMarks(out);
		}
	}
}

// The resistance lines at `least` or more
inline void ResMarks(const Stats& s, int least, Marks& out) {
	const std::pair<int, std::string_view> resists[] = {
	    {s.fireRes, "fireresist"}, {s.lightRes, "lightresist"}, {s.coldRes, "coldresist"}, {s.poisonRes, "poisonresist"}};
	for (const auto& [value, stat] : resists) {
		if (value >= least) {
			out.push_back({stat});
		}
	}
}

// A physical jewel has no line of its own: the stats of every limit it meets
inline void PhysicalMarks(const Stats& s, bool magic, Marks& out) {
	const int ed = s.damagePercent, flat = s.minDamage + s.maxDamage, sum = ed + flat;
	const bool ease = s.requirementPercent < 0;
	const auto damage = [&] {
		if (ed != 0) {
			out.push_back({DamageStat});
		}
	};
	const auto flats = [&] {
		if (s.minDamage != 0) {
			out.push_back({"mindamage"});
		}
		if (s.maxDamage != 0) {
			out.push_back({"maxdamage"});
		}
	};
	if (magic) {
		if (ed >= 30 && s.ias > 0) {
			damage();
			out.push_back({"item_fasterattackrate"});
		}
		if (flat >= 25) {
			flats();
		}
		if (sum >= 48) {
			damage();
			flats();
		}
		return;
	}
	const auto any = [&] { return AnyRes(s) >= 20; };
	const int extras = Count({ease, s.strength >= 5, s.dexterity >= 5, s.attackRating >= 50, s.fhr > 0, any(),
	                          s.magicFind >= 15, flat >= 10, s.lifeKill >= 3, s.manaKill >= 3, AllRes(s) >= 5, s.goldFind >= 25});
	if (ed >= 30 && extras >= 2) {
		damage();
		const std::pair<bool, std::string_view> met[] = {
		    {ease, "item_req_percent"},          {s.strength >= 5, "strength"},           {s.dexterity >= 5, "dexterity"},
		    {s.attackRating >= 50, "tohit"},     {s.fhr > 0, "item_fastergethitrate"},    {s.magicFind >= 15, "item_magicbonus"},
		    {s.lifeKill >= 3, "item_healafterkill"}, {s.manaKill >= 3, "item_manaafterkill"}, {s.goldFind >= 25, "item_goldbonus"}};
		for (const auto& [yes, stat] : met) {
			if (yes) {
				out.push_back({stat});
			}
		}
		if (flat >= 10) {
			flats();
		}
		if (any()) {
			ResMarks(s, 20, out);
		}
		if (AllRes(s) >= 5) {
			ResMarks(s, 5, out);
		}
	}
	if (flat >= 25) {
		flats();
	}
	if (sum >= 45) {
		damage();
		flats();
	}
	const std::pair<bool, std::string_view> wounding[] = {{s.deepWounds >= 30, "deep_wounds"},
	                                                      {s.demonDamage >= 25, "item_demondamage_percent"},
	                                                      {s.undeadDamage >= 25, "item_undeaddamage_percent"}};
	for (const auto& [yes, stat] : wounding) {
		if (sum >= 34 && yes) {
			damage();
			flats();
			out.push_back({stat});
		}
	}
	if (s.deepWounds >= 80 && sum >= 30) {
		damage();
		flats();
		out.push_back({"deep_wounds"});
	}
}

// The lines of the first reason a magic or rare jewel is worth keeping
inline void Jewel(const Context& c, Marks& out) {
	const Facts& f = c.facts;
	const Stats& s = f.stats;
	if (!f.Is("jewl") || (f.quality != Magic && f.quality != Rare)) {
		return;
	}
	const bool magic = f.quality == Magic;
	const int flat = s.minDamage + s.maxDamage, all = AllRes(s), any = AnyRes(s);
	const bool ease = s.requirementPercent < 0;
	const size_t before = out.size();
	PhysicalMarks(s, magic, out);
	if (out.size() != before) {
		return;
	}
	const std::pair<int, std::string_view> elements[] = {{s.fireMastery, "passive_fire_mastery"},
	                                                     {s.lightMastery, "passive_ltng_mastery"},
	                                                     {s.coldMastery, "passive_cold_mastery"},
	                                                     {s.poisonMastery, "passive_pois_mastery"}};
	const bool rareExtras = Count({s.fhr > 0, s.strength >= 7, s.dexterity >= 7, s.energy >= 7, any >= 25, s.mana >= 20}) >= 2;
	for (const auto& [mastery, stat] : elements) {
		if (mastery >= 5 && (magic ? s.ias > 0 || ease : ease || s.manaKill > 0 || s.lifeKill > 0 || rareExtras)) {
			out.push_back({stat});
			return;
		}
	}
	if (s.magicMastery >= 5 && (!magic || s.ias > 0 || s.fhr > 0 || ease)) {
		out.push_back({"passive_mag_mastery"});
		return;
	}
	const bool resist =
	    magic ? all >= 10 && (s.fhr > 0 || s.life >= 15 || ease || s.strength >= 6 || s.dexterity >= 6 || s.ias > 0 || flat >= 10 ||
	                          s.magicFind > 0)
	          : all >= 9 && Count({s.fhr > 0, s.strength >= 7, s.dexterity >= 7, s.energy >= 7, any >= 25, s.lifeKill >= 2,
	                               s.manaKill >= 2, ease, s.magicFind >= 10, s.goldFind >= 20}) >= 2;
	if (resist) {
		ResMarks(s, 1, out);
		return;
	}
	if (!magic && s.lifeKill > 0 && s.manaKill > 0 && (s.lifeKill >= 3 || s.manaKill >= 3)) {
		out.push_back({"item_healafterkill"});
		out.push_back({"item_manaafterkill"});
	}
}

}  // namespace highlight

// The stats whose lines are highlighted; none for an unidentified item
inline auto Highlights(const Context& c, const ProcSkills& skills) -> Marks {
	Marks out;
	if (!c.facts.identified) {
		return out;
	}
	highlight::WeaponDamage(c, out);
	highlight::Procs(c, skills, out);
	highlight::ArmorDamageLine(c, out);
	highlight::ReductionLine(c, out);
	highlight::MaxResLine(c, out);
	highlight::Jewel(c, out);
	return out;
}

// The string keys of each stat's description line: its own and its grouped one from itemstatcost.txt, and the lines the
// engine builds from two stats (enhanced damage, damage ranges), which the table does not name
using StatLines = std::map<std::string, std::vector<std::string>, std::less<>>;

inline auto ParseStatLines(std::string_view itemstatcost) -> StatLines {
	StatLines out;
	const lines::Table t = lines::ParseTable(itemstatcost);
	const int name = t.Column("Stat"), own = t.Column("descstrpos"), group = t.Column("dgrpstrpos");
	for (const auto& row : t.rows) {
		for (const int column : {own, group}) {
			if (const std::string_view key = lines::Table::Cell(row, column); !key.empty()) {
				out[std::string(lines::Table::Cell(row, name))].emplace_back(key);
			}
		}
	}
	auto& damage = out["item_maxdamage_percent"];
	damage.emplace_back("strModEnhancedDamage");
	const auto& minimum = out["item_mindamage_percent"];
	damage.insert(damage.end(), minimum.begin(), minimum.end());
	for (const char* stat : {"mindamage", "maxdamage"}) {
		out[stat].emplace_back("strModMinDamage");
		out[stat].emplace_back("strModMinDamageRange");
	}
	return out;
}

// A line without its colour codes, numbers, signs and parentheses, so a string and the line the game writes from it compare
// equal, also with the loader's stat range in the number's place
inline auto Shape(std::string_view text) -> std::string {
	const std::string plain = maps::Plain(text);
	std::string out;
	for (size_t i = 0; i < plain.size(); ++i) {
		const char c = plain[i];
		if (c == '%') {
			const size_t d = i + 1 + (i + 1 < plain.size() && plain[i + 1] == '+');
			i = d < plain.size() && plain[d] == 'd' ? d : i;
			continue;
		}
		if ((c >= '0' && c <= '9') || c == '+' || c == '-' || c == '(' || c == ')' || (c == ' ' && (out.empty() || out.back() == ' '))) {
			continue;
		}
		out += c;
	}
	if (!out.empty() && out.back() == ' ') {
		out.pop_back();
	}
	return out;
}

struct Painted {
	std::string text;
	int lines = 0;    // lines coloured
	int missing = 0;  // marks whose line was not found
};

// `body` (the item's text, lines in native order) with each marked stat's line in the highlight colour; every other line
// stays byte-identical. `lookup` gives a string key's text in the game's language, empty when unknown.
inline auto Paint(std::string_view body, const Marks& marks, const StatLines& stats,
                  const std::function<std::string(const std::string&)>& lookup) -> Painted {
	std::vector<std::vector<std::string>> wanted(marks.size());
	for (size_t i = 0; i < marks.size(); ++i) {
		const auto keys = stats.find(marks[i].stat);
		if (keys == stats.end()) {
			continue;
		}
		const std::string skill = marks[i].skill.empty() ? std::string {} : maps::Plain(lookup(marks[i].skill));
		for (const std::string& key : keys->second) {
			std::string text = lookup(key);
			// the skill is %s, or %2 where a translation orders its values by number
			size_t at = text.find("%s");
			at = at != std::string::npos ? at : text.find("%2");
			if (at != std::string::npos) {
				if (skill.empty()) {
					continue;
				}
				text.replace(at, 2, skill);
			}
			if (std::string shape = Shape(text); !shape.empty()) {
				wanted[i].push_back(std::move(shape));
			}
		}
	}
	Painted out;
	std::vector<bool> found(marks.size());
	char code = lines::BlueCode;  // the property colour, where no code came before
	bool first = true;
	for (const std::string_view line : lines::Split(body)) {
		if (!first) {
			out.text += '\n';
		}
		first = false;
		const std::string shape = Shape(line);
		bool paint = false;
		for (size_t i = 0; i < marks.size(); ++i) {
			if (std::find(wanted[i].begin(), wanted[i].end(), shape) != wanted[i].end()) {
				found[i] = paint = true;
			}
		}
		code = lines::LastCode(line, code);
		if (!paint) {
			out.text += line;
			continue;
		}
		++out.lines;
		maps::AppendColoured(out.text, line, highlight::Colour, code);
	}
	out.missing = static_cast<int>(std::count(found.begin(), found.end(), false));
	return out;
}

}  // namespace pd2rx::item_notes
