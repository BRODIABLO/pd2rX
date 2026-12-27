// Host self-check of the highlights of BRODIABLO/Diablo#1629 and #1905: every limit at it and one point below, the first
// jewel reason only, unidentified items, and the recoloured lines of an item's text, on the committed tables and English
// strings.
#include "item_notes/highlights.h"
#include "item_notes/stats_read.h"

#include <cstdio>
#include <fstream>
#include <functional>
#include <set>
#include <sstream>

using namespace pd2rx::item_notes;

static int g_fail = 0;
static void check(const std::string& name, bool ok) {
	if (!ok) {
		std::printf("FAIL  %s\n", name.c_str());
		++g_fail;
	}
}

static auto Text(const char* name) -> std::string {
	std::ifstream in(std::string(PD2RX_EXCEL_DIR) + "/" + name, std::ios::binary);
	std::stringstream s;
	s << in.rdbuf();
	return s.str();
}

static Data g_data;
static ProcSkills g_procs;
static StatLines g_lines;
static std::string g_strings;

// The highlighted stats of one item, sorted and joined; `level` is the reader's
static auto Shown(const Facts& f, int level = 90) -> std::string {
	const Context c {.data = g_data, .facts = f, .wearer = {1, level, 0}};
	std::set<std::string> stats;
	for (const Mark& m : Highlights(c, g_procs)) {
		stats.insert(std::string(m.stat));
	}
	std::string out;
	for (const std::string& stat : stats) {
		out += (out.empty() ? "" : "|") + stat;
	}
	return out;
}

static auto Item(const char* code, int quality) -> Facts {
	Facts f;
	f.code = code;
	f.types = TypesOf(g_data.tables, code);
	f.quality = quality;
	f.identified = true;
	return f;
}

// `set` puts `value` on the item: the stat is highlighted from `limit` and not one point below
static void Limit(const std::string& name, Facts item, const std::function<void(Facts&, int)>& set, int limit,
                  const std::string& line, int level = 90) {
	Facts at = item, below = item;
	set(at, limit);
	set(below, limit - 1);
	check(name + " highlights at " + std::to_string(limit), Shown(at, level).find(line) != std::string::npos);
	check(name + " not one below " + std::to_string(limit), Shown(below, level).find(line) == std::string::npos);
}

static const auto Damage = [](Facts& f, int v) { f.stats.damagePercent = v; };
static const auto Pdr = [](Facts& f, int v) { f.stats.physicalReduction = v; };

static const std::string Ed = "item_maxdamage_percent";

static void WeaponDamageLimits() {
	const struct {
		const char* code;
		int quality, any;  // the lowest damage that shows at any level
	} kinds[] = {{"9ls", Rare, 300}, {"9ls", Crafted, 300}, {"8sb", Rare, 315}, {"8sb", Crafted, 315},
	             {"8lx", Rare, 315}, {"9ls", Magic, 300},   {"8sb", Magic, 315}, {"9tk", Magic, 300}};
	for (const auto& kind : kinds) {
		const std::string name = std::string(kind.code) + " quality " + std::to_string(kind.quality);
		Limit(name + " at any level", Item(kind.code, kind.quality), Damage, kind.any, Ed, 80);
		Limit(name + " below level 80", Item(kind.code, kind.quality), Damage, 250, Ed, 79);
		Facts high = Item(kind.code, kind.quality);
		high.stats.damagePercent = 700;
		check(name + " at 700", Shown(high, 99) == Ed);
	}
	Facts magic = Item("lsd", Magic);
	magic.stats.damagePercent = 299;
	check("magic below 300 needs an exceptional or elite base", Shown(magic, 60).empty());
	magic.code = "9ls";
	check("exceptional", !Shown(magic, 60).empty());
	magic = Item("7ls", Magic);
	magic.stats.damagePercent = 250;
	check("elite", !Shown(magic, 60).empty());
	for (const char* code : {"sst", "wnd", "ob1"}) {
		Facts no = Item(code, Rare);
		no.stats.damagePercent = 700;
		check(std::string(code) + " has no damage highlight", Shown(no, 60).empty());
	}
	for (const int quality : {int {Rare}, int {Crafted}}) {
		Limit("a rare or crafted dagger", Item("9dg", quality), Damage, 250, Ed, 60);
	}
	Limit("a magic dagger", Item("9dg", Magic), Damage, 400, Ed, 60);
}

static void Procs() {
	check("the proc curses are read", g_procs.amplify > 0 && g_procs.lowerResist > 0);
	const std::pair<int, const char*> curses[] = {{g_procs.amplify, "Amplify Damage"}, {g_procs.lowerResist, "Lower Resist"}};
	for (const auto& [skill, curse] : curses) {
		const std::string name = curse, hit = "item_skillonhit", casting = "item_skilloncast";
		const auto strike = [skill = skill](Facts& f, int v) { f.strikeProcs[skill] = v; };
		const auto cast = [skill = skill](Facts& f, int v) { f.castProcs[skill] = v; };
		for (const int quality : {int {Magic}, int {Rare}, int {Crafted}}) {
			Limit(name + " strike below 60", Item("9ls", quality), strike, 8, hit, 59);
			Limit(name + " strike", Item("9ls", quality), strike, 10, hit, 60);
			Limit(name + " strike on a staff", Item("sst", quality), strike, 10, hit);
		}
		Limit(name + " cast on a rare staff", Item("sst", Rare), cast, 10, casting);
		Facts staff = Item("sst", Magic);
		staff.castProcs[skill] = 12;
		Limit(name + " magic staff cast rate", staff, [](Facts& f, int v) { f.stats.fcr = v; }, 30, casting);
		Facts sword = Item("9ls", Rare);
		sword.castProcs[skill] = 12;
		check("casting procs are a staff's", Shown(sword).empty());
	}
}

static void ArmorLimits() {
	const std::string damage = Ed;
	Facts chest = Item("xui", Rare);
	Limit("rare armor damage", chest, Damage, 100, damage);
	chest.quality = Crafted;
	Limit("crafted armor damage", chest, Damage, 100, damage);
	chest.quality = Magic;
	chest.stats.damagePercent = 150;
	Limit("magic armor damage wants damage reduction", chest, Pdr, 10, damage);
	chest.stats.damagePercent = 180;
	check("magic armor at 180 needs none", Shown(chest).find(damage) != std::string::npos);
	for (const int quality : {int {Magic}, int {Rare}, int {Crafted}}) {
		Facts shield = Item("xuc", quality);
		shield.stats.physicalReduction = 10;
		Limit("shield damage", shield, Damage, 100, damage);
		shield.stats.damagePercent = 200;
		Limit("shield damage reduction", shield, Pdr, 10, damage);
	}

	const std::string reduction = "damageresist";
	for (const char* code : {"xui", "xuc"}) {
		Limit("magic reduction below 87", Item(code, Magic), Pdr, 14, reduction, 86);
		Limit("magic reduction", Item(code, Magic), Pdr, 20, reduction, 87);
		Facts ed = Item(code, Magic);
		ed.stats.damagePercent = 100;
		Limit("magic reduction with damage", ed, Pdr, 1, reduction, 99);
		ed.stats.damagePercent = 99;
		ed.stats.physicalReduction = 13;
		check("13 and 99 damage: none", Shown(ed, 99).find(reduction) == std::string::npos);
		for (const int quality : {int {Rare}, int {Crafted}}) {
			Limit("rare reduction below 90", Item(code, quality), Pdr, 1, reduction, 89);
			Limit("rare reduction", Item(code, quality), Pdr, 8, reduction, 90);
		}
		for (const int quality : {int {Unique}, int {Set}}) {
			Facts item = Item(code, quality);
			item.stats.physicalReduction = 30;
			check("unique and set need the damage reduction corruption", Shown(item).empty());
			item.corruption = 52;
			Limit("corrupted unique or set", item, Pdr, 1, reduction);
		}
	}
}

static auto Amulet(int quality) -> Facts {
	Facts f = Item("amu", quality);
	f.stats.maxFireRes = f.stats.maxLightRes = f.stats.maxColdRes = f.stats.maxPoisonRes = 2;
	f.stats.life = 40;
	f.stats.fcr = 5;
	f.stats.classSkills[1] = 2;
	return f;
}

static void MaxResLimits() {
	const std::string line = "maxfireresist";
	const auto lowest = [](Facts& f, int v) { f.stats.maxPoisonRes = v; };
	for (const int quality : {int {Rare}, int {Crafted}}) {
		Limit("amulet all four", Amulet(quality), lowest, 2, line);
		check("all four maximum lines, nothing else", Shown(Amulet(quality)) == "maxcoldresist|maxfireresist|maxlightresist|maxpoisonresist");
		Facts base = Amulet(quality);
		Limit("amulet life", base, [](Facts& f, int v) { f.stats.life = v; }, 40, line);
		base.stats.life = 0;
		Limit("amulet strength", base, [](Facts& f, int v) { f.stats.strength = v; }, 15, line);
		Limit("amulet dexterity", base, [](Facts& f, int v) { f.stats.dexterity = v; }, 15, line);
		base = Amulet(quality);
		base.stats.fcr = 0;
		Limit("amulet cast rate", base, [](Facts& f, int v) { f.stats.fcr = v; }, 5, line);
		Limit("amulet all res", base,
		      [](Facts& f, int v) { f.stats.fireRes = f.stats.lightRes = f.stats.coldRes = f.stats.poisonRes = v; }, 10, line);
		for (const auto field : {&Stats::fireRes, &Stats::lightRes, &Stats::coldRes, &Stats::poisonRes}) {
			Limit("amulet one res", base, [field](Facts& f, int v) { f.stats.*field = v; }, 20, line);
		}
		base = Amulet(quality);
		base.stats.classSkills[1] = 0;
		Limit("amulet class skills", base, [](Facts& f, int v) { f.stats.classSkills[1] = v; }, 2, line);
		Limit("amulet tab skills", base, [](Facts& f, int v) { f.stats.tabSkills[9] = v; }, 2, line);

		Facts belt = Item("vbl", quality);
		belt.stats.maxFireRes = belt.stats.maxLightRes = belt.stats.maxColdRes = belt.stats.maxPoisonRes = 2;
		belt.stats.life = 30;
		belt.stats.physicalReduction = 8;
		belt.stats.coldRes = 20;
		Limit("belt all four", belt, lowest, 2, line);
		Limit("belt life", belt, [](Facts& f, int v) { f.stats.life = v; }, 30, line);
		Limit("belt resist", belt, [](Facts& f, int v) { f.stats.coldRes = v; }, 20, line);
		Limit("belt reduction", belt, Pdr, 8, line);
		belt.stats.physicalReduction = 0;
		Limit("belt hit recovery", belt, [](Facts& f, int v) { f.stats.fhr = v; }, 17, line);
		Limit("belt cast rate", belt, [](Facts& f, int v) { f.stats.fcr = v; }, 10, line);
		Limit("belt poison length", belt, [](Facts& f, int v) { f.stats.poisonLengthReduction = v; }, 25, line);
	}
	Facts magic = Amulet(Magic);
	check("no magic amulet", Shown(magic).empty());
}

static auto Jewel(int quality, const std::function<void(Stats&)>& set) -> Facts {
	Facts f = Item("jew", quality);
	set(f.stats);
	return f;
}

static void Jewels() {
	const auto stat = [](int Stats::* field) { return [field](Facts& f, int v) { f.stats.*field = v; }; };
	const auto magic = [](const std::function<void(Stats&)>& set) { return Jewel(Magic, set); };
	const auto rare = [](const std::function<void(Stats&)>& set) { return Jewel(Rare, set); };

	Limit("magic ED with IAS", magic([](Stats& s) { s.ias = 15; }), Damage, 30, Ed);
	Limit("magic min and max", magic([](Stats& s) { s.minDamage = 10; }), stat(&Stats::maxDamage), 15, "maxdamage");
	Limit("magic ED and damage", magic([](Stats& s) { s.maxDamage = 10; }), Damage, 38, Ed);
	Limit("rare ED and two extras", rare([](Stats& s) { s.strength = 5, s.fhr = 7; }), Damage, 30, Ed);
	Limit("rare min and max", rare([](Stats&) {}), stat(&Stats::maxDamage), 25, "maxdamage");
	Limit("rare ED and damage", rare([](Stats& s) { s.maxDamage = 10; }), Damage, 35, Ed);
	Limit("rare with deep wounds", rare([](Stats& s) { s.damagePercent = 34, s.deepWounds = 30; }), Damage, 34, Ed);
	Limit("rare deep wounds limit", rare([](Stats& s) { s.damagePercent = 34; }), stat(&Stats::deepWounds), 30, Ed);
	Limit("rare demon damage", rare([](Stats& s) { s.damagePercent = 34; }), stat(&Stats::demonDamage), 25, Ed);
	Limit("rare undead damage", rare([](Stats& s) { s.damagePercent = 34; }), stat(&Stats::undeadDamage), 25, Ed);
	Limit("rare 80 deep wounds", rare([](Stats& s) { s.damagePercent = 30; }), stat(&Stats::deepWounds), 80, Ed);
	const std::pair<int Stats::*, int> extras[] = {{&Stats::strength, 5},  {&Stats::dexterity, 5}, {&Stats::attackRating, 50},
	                                               {&Stats::coldRes, 20},  {&Stats::magicFind, 15}, {&Stats::maxDamage, 10},
	                                               {&Stats::lifeKill, 3},  {&Stats::manaKill, 3},   {&Stats::goldFind, 25}};
	for (const auto& [field, limit] : extras) {
		Limit("rare ED extra " + std::to_string(limit), rare([](Stats& s) { s.damagePercent = 30, s.fhr = 7; }), stat(field), limit,
		      Ed);
	}

	const std::pair<int Stats::*, const char*> elements[] = {{&Stats::fireMastery, "passive_fire_mastery"},
	                                                         {&Stats::lightMastery, "passive_ltng_mastery"},
	                                                         {&Stats::coldMastery, "passive_cold_mastery"},
	                                                         {&Stats::poisonMastery, "passive_pois_mastery"}};
	for (const auto& [field, line] : elements) {
		Facts m = magic([](Stats& s) { s.ias = 15; });
		Limit(std::string("magic ") + line, m, stat(field), 5, line);
		Facts r = rare([](Stats& s) { s.manaKill = 2; });
		Limit(std::string("rare ") + line, r, stat(field), 5, line);
		Facts plain = magic([](Stats&) {});
		plain.stats.*field = 5;
		check(std::string(line) + " alone is nothing", Shown(plain).empty());
		r.stats.*field = 5;
		check(std::string(line) + " colours its own line only", Shown(r) == line);
		r.stats.manaKill = 0;
		r.stats.energy = 7;
		Limit(std::string("rare extras ") + line, r, stat(&Stats::mana), 20, line);
	}
	Limit("magic magic damage", magic([](Stats& s) { s.fhr = 7; }), stat(&Stats::magicMastery), 5, "passive_mag_mastery");
	Limit("rare magic damage", rare([](Stats&) {}), stat(&Stats::magicMastery), 5, "passive_mag_mastery");

	const auto all = [](Facts& f, int v) { f.stats.fireRes = f.stats.lightRes = f.stats.coldRes = f.stats.poisonRes = v; };
	Limit("magic all res", magic([](Stats& s) { s.fhr = 7; }), all, 10, "fireresist");
	Limit("magic all res with life", magic([](Stats& s) { s.fireRes = s.lightRes = s.coldRes = s.poisonRes = 10; }),
	      stat(&Stats::life), 15, "fireresist");
	Limit("rare all res", rare([](Stats& s) { s.fhr = 7, s.strength = 7; }), all, 9, "fireresist");

	Limit("caster mana", rare([](Stats& s) { s.lifeKill = 2; }), stat(&Stats::manaKill), 3, "item_healafterkill");
	Limit("caster life", rare([](Stats& s) { s.manaKill = 2; }), stat(&Stats::lifeKill), 3, "item_healafterkill");
	check("no magic caster", Shown(magic([](Stats& s) { s.lifeKill = 3, s.manaKill = 3; })).empty());

	// everything at once, then one reason less each time: the first that is left shows, alone
	Facts every = rare([](Stats& s) {
		s.damagePercent = 40, s.maxDamage = 15, s.minDamage = 10;
		s.fireMastery = s.lightMastery = s.coldMastery = s.poisonMastery = s.magicMastery = 5;
		s.fireRes = s.lightRes = s.coldRes = s.poisonRes = 15;
		s.lifeKill = s.manaKill = 3;
		s.fhr = 7;
	});
	check("physical first: the stats of the limits met",
	      Shown(every) == "coldresist|fireresist|item_fastergethitrate|item_healafterkill|item_manaafterkill|"
	                      "item_maxdamage_percent|lightresist|maxdamage|mindamage|poisonresist");
	every.stats.damagePercent = every.stats.maxDamage = every.stats.minDamage = 0;
	check("then fire", Shown(every) == "passive_fire_mastery");
	every.stats.fireMastery = 0;
	check("then light", Shown(every) == "passive_ltng_mastery");
	every.stats.lightMastery = 0;
	check("then cold", Shown(every) == "passive_cold_mastery");
	every.stats.coldMastery = 0;
	check("then poison", Shown(every) == "passive_pois_mastery");
	every.stats.poisonMastery = 0;
	check("then magic", Shown(every) == "passive_mag_mastery");
	every.stats.magicMastery = 0;
	check("then all resist", Shown(every) == "coldresist|fireresist|lightresist|poisonresist");
	every.stats.fireRes = 0;
	check("then caster", Shown(every) == "item_healafterkill|item_manaafterkill");
	check("magic ED and attack speed",
	      Shown(magic([](Stats& s) { s.damagePercent = 30, s.ias = 15, s.strength = 9; })) == "item_fasterattackrate|item_maxdamage_percent");
	check("rare ED and requirements",
	      Shown(rare([](Stats& s) { s.damagePercent = 30, s.requirementPercent = -15, s.strength = 4, s.dexterity = 5; })) ==
	          "dexterity|item_maxdamage_percent|item_req_percent");
}

static auto Coded(char code, const std::string& text) -> std::string { return std::string(lines::Lead) + code + text; }

// The text of a string key in item-modifiers.json or skills.json
static auto String(const std::string& key, const std::string& language = "enUS") -> std::string {
	size_t at = g_strings.find("\"Key\": \"" + key + "\"");
	at = at == std::string::npos ? at : g_strings.find("\"" + language + "\": \"", at);
	if (at == std::string::npos) {
		return {};
	}
	at += 9;
	return g_strings.substr(at, g_strings.find('"', at) - at);
}

// A description line as the game writes it from a string: its numbers and skill name filled in
static auto Written(const std::string& key, const std::string& skill = {}) -> std::string {
	std::string out = String(key);
	check("string " + key, !out.empty());
	const std::pair<std::string_view, std::string> fills[] = {{"%+d", "+12"}, {"%d", "34"}, {"%s", skill}, {"%%", "%"}};
	for (const auto& [from, to] : fills) {
		for (size_t at = out.find(from); at != std::string::npos; at = out.find(from, at + to.size())) {
			out.replace(at, from.size(), to);
		}
	}
	return out;
}

static auto PaintOne(const std::string& body, const Marks& marks) -> Painted { return Paint(body, marks, g_lines, [](const std::string& key) { return String(key); }); }

// `line` is coloured by `mark`, orange and ending on the property blue
static void Coloured(const std::string& name, const std::string& line, const Mark& mark) {
	const Painted out = PaintOne(line, {mark});
	check(name + " colours " + line, out.text == Coded('8', line) + Coded('3', "") && out.lines == 1 && out.missing == 0);
}

static void Recolouring() {
	const std::string amplify = String(g_procs.amplifyName), lower = String(g_procs.lowerResistName);
	check("the curses' names", amplify == "Amplify Damage" && lower == "Lower Resist");
	for (const char* stat : {"item_fasterattackrate", "item_req_percent", "strength", "dexterity", "tohit", "item_fastergethitrate",
	                         "item_magicbonus", "item_healafterkill", "item_manaafterkill", "item_goldbonus", "fireresist",
	                         "lightresist", "coldresist", "poisonresist", "maxfireresist", "maxlightresist", "maxcoldresist",
	                         "maxpoisonresist", "item_demondamage_percent", "item_undeaddamage_percent", "passive_fire_mastery",
	                         "passive_ltng_mastery", "passive_cold_mastery", "passive_pois_mastery"}) {
		const auto keys = g_lines.find(stat);
		check(std::string(stat) + " has a line", keys != g_lines.end());
		for (const std::string& key : keys != g_lines.end() ? keys->second : std::vector<std::string> {}) {
			Coloured(stat, Written(key), {stat});
		}
	}
	// lines whose string has no number: the game adds it
	Coloured("damage reduction", String("ModStr2u_PD2") + " 14%", {"damageresist"});
	Coloured("magic mastery", "+5% " + String("ModitemdamMagisk"), {"passive_mag_mastery"});
	Coloured("deep wounds", "+30 " + String("OpenWoundsItem"), {"deep_wounds"});
	for (const char* key : {"strModEnhancedDamage", "ModStr2j", "ModStr2k"}) {
		Coloured("enhanced damage", Written(key), {"item_maxdamage_percent"});
	}
	for (const char* key : {"ModStr1g", "strModMinDamage", "strModMinDamageRange"}) {
		Coloured("minimum damage", Written(key), {"mindamage"});
	}
	Coloured("maximum damage", Written("ModStr1f"), {"maxdamage"});
	Coloured("strike proc", Written("ItemExpansiveChanc1", amplify), {"item_skillonhit", g_procs.amplifyName});
	// a translation that orders its values by number
	const std::string numbered = "12% de probabilidad de lanzar " + amplify + " de nivel 34 al golpear";
	const Painted spanish = Paint(numbered, {{"item_skillonhit", g_procs.amplifyName}}, g_lines, [](const std::string& key) {
		return String(key, key == g_procs.amplifyName ? "enUS" : "esES");
	});
	check("strike proc, numbered placeholders", spanish.text == Coded('8', numbered) + Coded('3', "") && spanish.missing == 0);
	Coloured("cast proc", Written("ModItemSkOnCast", lower), {"item_skilloncast", g_procs.lowerResistName});
	Coloured("all resistances", Written("strModAllResistances"), {"poisonresist"});

	const auto none = [](const std::string& name, const std::string& line, const Mark& mark) {
		const Painted out = PaintOne(line, {mark});
		check(name, out.text == line && out.lines == 0 && out.missing == 1);
	};
	none("the other curse", Written("ItemExpansiveChanc1", lower), {"item_skillonhit", g_procs.amplifyName});
	none("casting is not striking", Written("ModItemSkOnCast", amplify), {"item_skillonhit", g_procs.amplifyName});
	none("fire damage is not flat damage", Written("strModFireDamageRange"), {"maxdamage"});
	none("a maximum resistance is not the resistance", Written("ModStr5u"), {"fireresist"});
	none("nor the other way", Written("ModStr1j"), {"maxfireresist"});
	none("enhanced defense is not enhanced damage", Written("Modstr2v"), {"item_maxdamage_percent"});
	none("a set bonus line stays", Written("strModEnhancedDamage") + " (2 Items)", {"item_maxdamage_percent"});

	// the loader's stat ranges, shown while Ctrl is held: a rolled number reads as its range, with its own colour codes
	const std::string grey = Coded('5', ""), blue = Coded('3', "");
	const std::pair<std::string, Mark> ranged[] = {
	    {"+(201-350)% Enhanced Damage", {"item_maxdamage_percent"}},
	    {"+" + grey + "(201-350)" + blue + "% Enhanced Damage", {"item_maxdamage_percent"}},
	    {"Physical Damage Taken Reduced by (5-8)%", {"damageresist"}},
	    {"Adds (10-15)-(20-25) damage", {"mindamage"}},
	    {"Adds " + grey + "(10-15)" + blue + "-" + grey + "(20-25)" + blue + " damage", {"maxdamage"}},
	    {"All Resistances +(10-15)", {"poisonresist"}},
	    {"(5-10)% Chance to cast level 19 " + amplify + " on striking", {"item_skillonhit", g_procs.amplifyName}},
	};
	for (const auto& [line, mark] : ranged) {
		std::string bare = line;
		for (const std::string& code : {grey, blue}) {
			for (size_t at = bare.find(code); at != std::string::npos; at = bare.find(code)) {
				bare.erase(at, code.size());
			}
		}
		const Painted range = PaintOne(line, {mark});
		check("with its range, " + bare, range.text == Coded('8', bare) + Coded('3', "") && range.missing == 0);
	}

	// a whole text: only the earning line changes, a corruption's red gives way, the code after a line holds
	const std::string ed = Written("strModEnhancedDamage"), life = "+40 to Life";
	const std::string body = life + "\n" + Coded('1', ed) + Coded('3', "") + "\n" + Coded('4', "Socketed (2)") + "\n+9 to Strength";
	const Painted out = PaintOne(body, {{"item_maxdamage_percent"}});
	check("one line of a text", out.lines == 1 && out.text == life + "\n" + Coded('8', ed) + Coded('3', "") + "\n" +
	                                                          Coded('4', "Socketed (2)") + "\n+9 to Strength");
	const Painted coded = PaintOne(Coded('4', ed) + "\n" + life, {{"item_maxdamage_percent"}});
	check("the next line keeps its colour", coded.text == Coded('8', ed) + Coded('4', "") + "\n" + life);
	check("nothing marked changes nothing", PaintOne(body, {}).text == body && PaintOne(body, {}).lines == 0);

	// a weapon with both: the upgrade note's edit first, then the highlight, in one text
	const std::string note = life + "\n" + ed + "\n" + Coded('4', "This Item") + "\n" + Coded('4', "Upgrade: (Req: Lvl:62)");
	const std::string upgraded = pd2rx::upgrade_note::Extend(note, 100, 50, "Thunder Maul");
	const Painted both = PaintOne(upgraded, {{"item_maxdamage_percent"}});
	check("the upgrade note keeps its additions", both.text.find("Str:100 Dex:50") != std::string::npos &&
	                                                   both.text.find("Thunder Maul") != std::string::npos);
	check("and the damage line is orange", both.lines == 1 && both.text.find(Coded('8', ed)) != std::string::npos);
}

static void StatReads() {
	const StatIds ids = ParseStatIds(Text("itemstatcost.txt"));
	Facts f = Item("9ls", Rare);
	int onHit = -1, mana = -1;
	const std::string text = Text("itemstatcost.txt");
	const lines::Table table = lines::ParseTable(text);
	const int name = table.Column("Stat");
	for (size_t id = 0; id < table.rows.size(); ++id) {
		const std::string_view stat = lines::Table::Cell(table.rows[id], name);
		onHit = stat == "item_skillonhit" ? static_cast<int>(id) : onHit;
		mana = stat == "maxmana" ? static_cast<int>(id) : mana;
	}
	AddStat(ids, f, onHit, (g_procs.amplify << 6) | 19, 10);
	AddStat(ids, f, mana, 0, 20 << 8);
	check("weapon damage is read from the stat lists", ids.enhancedDamage >= 0 && ids.fields.at(ids.enhancedDamage) == &Stats::damagePercent);
	check("a proc is read by its skill", f.strikeProcs[g_procs.amplify] == 10);
	check("mana is in points", f.stats.mana == 20);
	int found = 0;
	for (const auto& [id, field] : ids.fields) {
		for (const auto wanted : {&Stats::energy, &Stats::magicFind, &Stats::goldFind, &Stats::lifeKill, &Stats::manaKill,
		                          &Stats::deepWounds, &Stats::demonDamage, &Stats::undeadDamage, &Stats::fireMastery,
		                          &Stats::lightMastery, &Stats::coldMastery, &Stats::poisonMastery, &Stats::magicMastery}) {
			found += field == wanted;
		}
	}
	check("every jewel stat is in the mod's table", found == 13);
}

int main() {
	const std::string types = Text("itemtypes.txt"), armor = Text("armor.txt"), weapons = Text("weapons.txt"), misc = Text("misc.txt");
	g_data.tables = ParseTables(types, armor, weapons, misc, Text("charstats.txt"));
	g_data.bases = pd2rx::upgrade_note::Parse(Text("cubemain.txt"), types, misc, armor, weapons);
	g_procs = ParseProcSkills(Text("skills.txt"), Text("skilldesc.txt"));
	g_lines = ParseStatLines(Text("itemstatcost.txt"));
	g_strings = Text("../../local/lng/strings/item-modifiers.json") + Text("../../local/lng/strings/skills.json");
	Facts unidentified = Item("9ls", Rare);
	unidentified.stats.damagePercent = 700;
	unidentified.identified = false;
	check("an unidentified item has no highlight", Shown(unidentified).empty());
	WeaponDamageLimits();
	Procs();
	ArmorLimits();
	MaxResLimits();
	Jewels();
	Recolouring();
	StatReads();
	std::printf("%s\n", g_fail == 0 ? "ALL PASS" : "FAILURES");
	return g_fail == 0 ? 0 : 1;
}
