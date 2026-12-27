// Host self-check of the highlights of BRODIABLO/Diablo#1629: every limit at it and one point below, the first jewel
// reason only, unidentified items and the three Item Notes settings, on the committed tables.
#include "item_notes/highlights.h"
#include "item_notes/stats_read.h"

#include <cstdio>
#include <fstream>
#include <functional>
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

// The highlight texts of one item, joined; `level` is the reader's
static auto Shown(const Facts& f, int level = 90) -> std::string {
	const Context c {.data = g_data, .facts = f, .wearer = {1, level, 0}};
	std::string out;
	for (const Highlight& h : Highlights(c, g_procs)) {
		check("never red or purple: " + h.text, h.colour != '1' && h.colour != ';');
		out += (out.empty() ? "" : "|") + h.text;
	}
	return out;
}

static auto Colour(const Facts& f, int level = 90) -> char {
	const Context c {.data = g_data, .facts = f, .wearer = {1, level, 0}};
	const auto all = Highlights(c, g_procs);
	return all.empty() ? 0 : all.front().colour;
}

static auto Item(const char* code, int quality) -> Facts {
	Facts f;
	f.code = code;
	f.types = TypesOf(g_data.tables, code);
	f.quality = quality;
	f.identified = true;
	return f;
}

// `set` puts `value` on the item: the line shows from `limit` and not one point below
static void Limit(const std::string& name, Facts item, const std::function<void(Facts&, int)>& set, int limit,
                  const std::string& line, int level = 90) {
	Facts at = item, below = item;
	set(at, limit);
	set(below, limit - 1);
	check(name + " shows at " + std::to_string(limit), Shown(at, level).find(line) != std::string::npos);
	check(name + " not one below " + std::to_string(limit), Shown(below, level).find(line) == std::string::npos);
}

static const auto Damage = [](Facts& f, int v) { f.stats.damagePercent = v; };
static const auto Pdr = [](Facts& f, int v) { f.stats.physicalReduction = v; };

static void WeaponDamageLimits() {
	const struct {
		const char* code;
		int quality;
		int tiers[6];
	} kinds[] = {{"9ls", Rare, {250, 300, 410, 490, 575, 620}},   {"9ls", Crafted, {250, 300, 400, 470, 555, 596}},
	             {"8sb", Rare, {250, 315, 440, 535, 620, 669}},   {"8sb", Crafted, {250, 315, 420, 515, 599, 643}},
	             {"8lx", Rare, {250, 315, 440, 535, 620, 669}},   {"9ls", Magic, {250, 300, 400}},
	             {"8sb", Magic, {250, 315, 400}}};
	for (const auto& kind : kinds) {
		char last = 0;
		for (int i = 0; i < 6 && kind.tiers[i] > 0; ++i) {
			const int limit = kind.tiers[i];
			const std::string name = std::string(kind.code) + " quality " + std::to_string(kind.quality) + " tier " + std::to_string(limit);
			Facts at = Item(kind.code, kind.quality), below = at;
			at.stats.damagePercent = limit;
			below.stats.damagePercent = limit - 1;
			check(name, Shown(at, 60) == "+" + std::to_string(limit) + "% Enhanced Damage");
			check(name + " has its own colour", Colour(at, 60) != last && Colour(at, 60) != Colour(below, 60));
			check(name + " one below", i == 0 ? Shown(below, 60).empty() : !Shown(below, 60).empty());
			last = Colour(at, 60);
		}
	}
	Facts first = Item("9ls", Rare);
	first.stats.damagePercent = 299;
	check("the first tier below level 80", !Shown(first, 79).empty() && Shown(first, 80).empty());
	first.stats.damagePercent = 300;
	check("the second tier at any level", !Shown(first, 99).empty());
	Facts magic = Item("lsd", Magic);
	magic.stats.damagePercent = 299;
	check("magic first tier needs an exceptional or elite base", Shown(magic, 60).empty());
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
	Facts dagger = Item("9dg", Rare);
	dagger.stats.damagePercent = 299;
	check("a rare dagger has the first", !Shown(dagger, 60).empty());
	Facts crafted = dagger;
	crafted.quality = Crafted;
	check("a crafted dagger has the first", !Shown(crafted, 60).empty());
	Facts blade = dagger;
	blade.quality = Magic;
	check("a magic dagger has no first", Shown(blade, 60).empty());
	dagger.stats.damagePercent = 300;
	check("a rare dagger has the second", !Shown(dagger, 60).empty());
	dagger.quality = Magic;
	check("a magic dagger has not", Shown(dagger, 60).empty());
	dagger.stats.damagePercent = 400;
	check("a magic dagger has the third", !Shown(dagger, 60).empty());
	Facts knife = Item("9tk", Magic);
	knife.stats.damagePercent = 300;
	check("a throwing knife is no dagger here", !Shown(knife, 60).empty());
}

static void Procs() {
	check("the proc curses are read", g_procs.amplify > 0 && g_procs.lowerResist > 0);
	const std::pair<int, const char*> curses[] = {{g_procs.amplify, "Amplify Damage"}, {g_procs.lowerResist, "Lower Resist"}};
	for (const auto& [skill, line] : curses) {
		const auto strike = [skill = skill](Facts& f, int v) { f.strikeProcs[skill] = v; };
		const auto cast = [skill = skill](Facts& f, int v) { f.castProcs[skill] = v; };
		for (const int quality : {int {Magic}, int {Rare}, int {Crafted}}) {
			Limit(std::string(line) + " strike below 60", Item("9ls", quality), strike, 8, line, 59);
			Limit(std::string(line) + " strike", Item("9ls", quality), strike, 10, line, 60);
			Limit(std::string(line) + " strike on a staff", Item("sst", quality), strike, 10, line);
		}
		Limit(std::string(line) + " cast on a rare staff", Item("sst", Rare), cast, 10, line);
		Facts staff = Item("sst", Magic);
		staff.castProcs[skill] = 12;
		Limit(std::string(line) + " magic staff cast rate", staff, [](Facts& f, int v) { f.stats.fcr = v; }, 30, line);
		Facts sword = Item("9ls", Rare);
		sword.castProcs[skill] = 12;
		check("casting procs are a staff's", Shown(sword).empty());
	}
}

static void ArmorLimits() {
	const std::string damage = "Enhanced Damage";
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
		Facts high = Item("xui", quality), mid = high;
		high.stats.damagePercent = 180;
		mid.stats.damagePercent = 179;
		high.stats.physicalReduction = mid.stats.physicalReduction = 10;
		check("armor's two tiers differ", Colour(high) != Colour(mid));
		Facts shield = Item("xuc", quality);
		shield.stats.physicalReduction = 10;
		Limit("shield damage", shield, Damage, 100, damage);
		shield.stats.damagePercent = 200;
		Limit("shield damage reduction", shield, Pdr, 10, damage);
	}

	const std::string reduction = "% Damage Reduction";
	for (const char* code : {"xui", "xuc"}) {
		Limit("magic reduction below 87", Item(code, Magic), Pdr, 14, reduction, 86);
		Limit("magic reduction", Item(code, Magic), Pdr, 20, reduction, 87);
		Facts ed = Item(code, Magic);
		ed.stats.damagePercent = 100;
		Limit("magic reduction with damage", ed, Pdr, 1, reduction, 99);
		ed.stats.damagePercent = 99;
		ed.stats.physicalReduction = 13;
		check("13 and 99 damage: none", Shown(ed, 99).find(reduction) == std::string::npos);
		Facts magic = Item(code, Magic), top = magic;
		magic.stats.physicalReduction = 24;
		top.stats.physicalReduction = 25;
		check("magic 25 is the top tier", Colour(magic) != Colour(top));
		for (const int quality : {int {Rare}, int {Crafted}}) {
			Limit("rare reduction below 90", Item(code, quality), Pdr, 1, reduction, 89);
			Limit("rare reduction", Item(code, quality), Pdr, 8, reduction, 90);
			Facts low = Item(code, quality), high = low;
			low.stats.physicalReduction = 17;
			high.stats.physicalReduction = 18;
			check("rare 18 is the top tier", Colour(low) != Colour(high));
		}
		for (const int quality : {int {Unique}, int {Set}}) {
			Facts item = Item(code, quality);
			item.stats.physicalReduction = 30;
			check("unique and set need the damage reduction corruption", Shown(item).empty());
			item.corruption = 52;
			Limit("corrupted unique or set", item, Pdr, 1, reduction);
			Facts low = item, high = item;
			low.stats.physicalReduction = 7;
			high.stats.physicalReduction = 8;
			check("unique 8 is the top tier", Colour(low) != Colour(high));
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
	const std::string line = "Max Resistances";
	const auto lowest = [](Facts& f, int v) { f.stats.maxPoisonRes = v; };
	for (const int quality : {int {Rare}, int {Crafted}}) {
		Limit("amulet all four", Amulet(quality), lowest, 2, line);
		Facts four = Amulet(quality);
		four.stats.maxFireRes = four.stats.maxLightRes = four.stats.maxColdRes = four.stats.maxPoisonRes = 4;
		check("4 is another tier", Colour(four) != Colour(Amulet(quality)));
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

	Limit("magic ED with IAS", magic([](Stats& s) { s.ias = 15; }), Damage, 30, "Physical");
	Limit("magic min and max", magic([](Stats& s) { s.minDamage = 10; }), stat(&Stats::maxDamage), 15, "Physical");
	Limit("magic ED and damage", magic([](Stats& s) { s.maxDamage = 10; }), Damage, 38, "Physical");
	Limit("rare ED and two extras", rare([](Stats& s) { s.strength = 5, s.fhr = 7; }), Damage, 30, "Physical");
	Limit("rare min and max", rare([](Stats&) {}), stat(&Stats::maxDamage), 25, "Physical");
	Limit("rare ED and damage", rare([](Stats& s) { s.maxDamage = 10; }), Damage, 35, "Physical");
	Limit("rare with deep wounds", rare([](Stats& s) { s.damagePercent = 34, s.deepWounds = 30; }), Damage, 34, "Physical");
	Limit("rare deep wounds limit", rare([](Stats& s) { s.damagePercent = 34; }), stat(&Stats::deepWounds), 30, "Physical");
	Limit("rare demon damage", rare([](Stats& s) { s.damagePercent = 34; }), stat(&Stats::demonDamage), 25, "Physical");
	Limit("rare undead damage", rare([](Stats& s) { s.damagePercent = 34; }), stat(&Stats::undeadDamage), 25, "Physical");
	Limit("rare 80 deep wounds", rare([](Stats& s) { s.damagePercent = 30; }), stat(&Stats::deepWounds), 80, "Physical");
	const std::pair<int Stats::*, int> extras[] = {{&Stats::strength, 5},  {&Stats::dexterity, 5}, {&Stats::attackRating, 50},
	                                               {&Stats::coldRes, 20},  {&Stats::magicFind, 15}, {&Stats::maxDamage, 10},
	                                               {&Stats::lifeKill, 3},  {&Stats::manaKill, 3},   {&Stats::goldFind, 25}};
	for (const auto& [field, limit] : extras) {
		Limit("rare ED extra " + std::to_string(limit), rare([](Stats& s) { s.damagePercent = 30, s.fhr = 7; }), stat(field), limit,
		      "Physical");
	}

	const std::pair<int Stats::*, const char*> elements[] = {{&Stats::fireMastery, "5% Fire Damage"},
	                                                         {&Stats::lightMastery, "5% Light Damage"},
	                                                         {&Stats::coldMastery, "5% Cold Damage"},
	                                                         {&Stats::poisonMastery, "5% Poison Damage"}};
	char last = 0;
	for (const auto& [field, line] : elements) {
		Facts m = magic([](Stats& s) { s.ias = 15; });
		Limit(std::string("magic ") + line, m, stat(field), 5, line);
		Facts r = rare([](Stats& s) { s.manaKill = 2; });
		Limit(std::string("rare ") + line, r, stat(field), 5, line);
		Facts plain = magic([](Stats&) {});
		plain.stats.*field = 5;
		check(std::string(line) + " alone is nothing", Shown(plain).empty());
		r.stats.*field = 5;
		check(std::string(line) + " colour", Colour(r) != last);
		last = Colour(r);
		r.stats.manaKill = 0;
		r.stats.energy = 7;
		Limit(std::string("rare extras ") + line, r, stat(&Stats::mana), 20, line);
	}
	Limit("magic magic damage", magic([](Stats& s) { s.fhr = 7; }), stat(&Stats::magicMastery), 5, "5% Magic Damage");
	Limit("rare magic damage", rare([](Stats&) {}), stat(&Stats::magicMastery), 5, "5% Magic Damage");

	const auto all = [](Facts& f, int v) { f.stats.fireRes = f.stats.lightRes = f.stats.coldRes = f.stats.poisonRes = v; };
	Limit("magic all res", magic([](Stats& s) { s.fhr = 7; }), all, 10, "All Resist");
	Limit("magic all res with life", magic([](Stats& s) { s.fireRes = s.lightRes = s.coldRes = s.poisonRes = 10; }),
	      stat(&Stats::life), 15, "All Resist");
	Limit("rare all res", rare([](Stats& s) { s.fhr = 7, s.strength = 7; }), all, 9, "All Resist");

	Limit("caster mana", rare([](Stats& s) { s.lifeKill = 2; }), stat(&Stats::manaKill), 3, "Caster");
	Limit("caster life", rare([](Stats& s) { s.manaKill = 2; }), stat(&Stats::lifeKill), 3, "Caster");
	check("no magic caster", Shown(magic([](Stats& s) { s.lifeKill = 3, s.manaKill = 3; })).empty());

	// everything at once, then one reason less each time: the first that is left shows, alone
	Facts every = rare([](Stats& s) {
		s.damagePercent = 40, s.maxDamage = 15, s.minDamage = 10;
		s.fireMastery = s.lightMastery = s.coldMastery = s.poisonMastery = s.magicMastery = 5;
		s.fireRes = s.lightRes = s.coldRes = s.poisonRes = 15;
		s.lifeKill = s.manaKill = 3;
		s.fhr = 7;
	});
	check("physical first", Shown(every) == "Physical");
	every.stats.damagePercent = every.stats.maxDamage = every.stats.minDamage = 0;
	check("then fire", Shown(every) == "5% Fire Damage");
	every.stats.fireMastery = 0;
	check("then light", Shown(every) == "5% Light Damage");
	every.stats.lightMastery = 0;
	check("then cold", Shown(every) == "5% Cold Damage");
	every.stats.coldMastery = 0;
	check("then poison", Shown(every) == "5% Poison Damage");
	every.stats.poisonMastery = 0;
	check("then magic", Shown(every) == "5% Magic Damage");
	every.stats.magicMastery = 0;
	check("then all resist", Shown(every) == "All Resist");
	every.stats.fireRes = 0;
	check("then caster", Shown(every) == "Caster");
}

static void Settings() {
	const std::vector<Highlight> one {{'8', "Physical"}};
	const std::string line = HighlightText(one);
	const std::vector<std::string> notes {"Affix Level: 80"};
	const std::string hold = Compose(Mode::Hold, false, notes, false, line);
	check("Hold key shows the highlight without the key", hold.starts_with(line + "\n") && hold.ends_with("Hold Ctrl for item notes"));
	check("and keeps it with the key held", Compose(Mode::Hold, true, notes, false, line).starts_with(line + "\n"));
	check("Always shows it", Compose(Mode::Always, false, notes, false, line).starts_with(line + "\n"));
	check("Off hides it", Compose(Mode::Off, true, notes, false, line).empty());
	check("a highlight alone needs no hint", Compose(Mode::Hold, false, {}, false, line) == line);
	check("nothing is nothing", Compose(Mode::Always, false, {}).empty());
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
	g_procs = ParseProcSkills(Text("skills.txt"));
	Facts unidentified = Item("9ls", Rare);
	unidentified.stats.damagePercent = 700;
	unidentified.identified = false;
	check("an unidentified item has no highlight", Shown(unidentified).empty());
	WeaponDamageLimits();
	Procs();
	ArmorLimits();
	MaxResLimits();
	Jewels();
	Settings();
	StatReads();
	std::printf("%s\n", g_fail == 0 ? "ALL PASS" : "FAILURES");
	return g_fail == 0 ? 0 : 1;
}
