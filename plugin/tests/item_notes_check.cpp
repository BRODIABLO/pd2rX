// Host self-check of common/item_notes/ (BRODIABLO/Diablo#1535): the notes' rules on fixture tables and items.
#include "item_note_colours.h"
#include "item_notes/notes.h"
#include "item_notes/stats_read.h"

#include <cstdio>
#include <functional>

using namespace pd2rx::item_notes;
namespace note = pd2rx::upgrade_note;

static int g_fail = 0;
static void check(const std::string& name, bool ok) {
	if (!ok) {
		std::printf("FAIL  %s\n", name.c_str());
		++g_fail;
	}
}

// ---- fixture tables

static const char* const ItemTypesText =
    "ItemType\tCode\tEquiv1\tEquiv2\tMaxSockets1\tMaxSocketsLevelThreshold1\tMaxSockets2\tMaxSocketsLevelThreshold2\tMaxSockets3\n"
    "Armor\tarmo\t\t\t0\t0\t0\t0\t0\n"
    "Shield\tshld\tarmo\t\t2\t25\t3\t40\t4\n"
    "Any Shield\tshie\tshld\t\t2\t25\t3\t40\t4\n"
    "Helm\thelm\tarmo\t\t2\t25\t2\t40\t3\n"
    "Circlet\tcirc\thelm\t\t1\t25\t2\t40\t3\n"
    "Body Armor\ttors\tarmo\t\t3\t25\t4\t40\t6\n"
    "Belt\tbelt\tarmo\t\t0\t25\t0\t40\t0\n"
    "Gloves\tglov\tarmo\t\t0\t25\t0\t40\t0\n"
    "Amulet\tamul\t\t\t0\t0\t0\t0\t0\n"
    "Ring\tring\t\t\t0\t0\t0\t0\t0\n"
    "Ith Rune Generic\tr06g\t\t\t0\t0\t0\t0\t0\n"
    "Ral Rune Generic\tr08g\t\t\t0\t0\t0\t0\t0\n"
    "Generic P Sapphire\tgg4s\t\t\t0\t0\t0\t0\t0\n"
    "Generic P Ruby\tgg4r\t\t\t0\t0\t0\t0\t0\n";

static const char* const ArmorText =
    "name\tcode\ttype\ttype2\tlevel\tmagic lvl\tblock\tgemsockets\tinvwidth\tinvheight\tnormcode\tubercode\tultracode\tlevelreq\n"
    "Kite Shield\tkit\tshld\t\t15\t\t8\t3\t2\t3\tkit\tutk\tuit\t0\n"
    "Dragon Shield\tutk\tshld\t\t42\t\t8\t4\t2\t3\tkit\tutk\tuit\t0\n"
    "Monarch\tuit\tshld\t\t72\t\t15\t4\t2\t3\tkit\tutk\tuit\t0\n"
    "Cap\tcap\thelm\t\t1\t\t\t2\t2\t2\tcap\txap\tuap\t0\n"
    "War Hat\txap\thelm\t\t34\t\t\t2\t2\t2\tcap\txap\tuap\t0\n"
    "Circlet\tci0\tcirc\t\t24\t3\t\t2\t2\t2\t\t\t\t0\n"
    "Light Plate\tltp\ttors\t\t35\t\t\t3\t2\t3\tltp\txtp\t\t0\n"
    "Mage Plate\txtp\ttors\t\t60\t\t\t4\t2\t3\tltp\txtp\t\t0\n";

static const char* const WeaponsText = "name\tcode\ttype\tlevel\tmagic lvl\tgemsockets\tinvwidth\tinvheight\n";
static const char* const MiscText = "name\tcode\ttype\tlevel\tmagic lvl\tlevelreq\nRing\trin\tring\t1\t\t\nAmulet\tamu\tamul\t1\t\t\n";
static const char* const CharText = "class\tBlockFactor\nAmazon\t25\nSorceress\t20\nNecromancer\t20\nPaladin\t30\nBarbarian\t25\n"
                                    "Expansion\t\nDruid\t20\nAssassin\t25\nWarlock\t20\n";

#define M "\t"
static const std::string CubeHead = "description" M "enabled" M "op" M "numinputs" M "input 1" M "input 2" M "input 3" M "input 4" M "output" M
    "lvl" M "plvl" M "ilvl" M "mod 1" M "mod 1 min" M "mod 1 max" M "mod 1 param" M "mod 2" M "mod 2 min" M "mod 2 max" M "mod 2 param\n";

static auto CubeRow(const char* what, const char* inputs4, const char* output, const char* levels, const char* mods = "",
                    int numInputs = 4, const char* op = "") -> std::string {
	return std::string(what) + "\t1\t" + op + "\t" + std::to_string(numInputs) + "\t" + inputs4 + "\t" + output + "\t" + levels + "\t" + mods + "\n";
}

static auto Fixture(const std::string& rune, const char* plvl) -> Data {
	const std::string levels = std::string("\t") + plvl + "\t50";
	std::string cube = CubeHead;
	cube += CubeRow("magic helm -> eth hitpower helm", "\"helm,mag\"\tjewg\tr06g\tgg4s", "\"usetype,crf\"", levels.c_str());
	cube += CubeRow("1 Magic Helm -> Blood Helm", ("\"helm,mag\"\tjewg\t" + rune + "\tgg4r").c_str(), "\"usetype,crf\"", levels.c_str());
	cube += CubeRow("magic helm + craft ingredient -> blood helm", "\"helm,mag\"\tcrfb\t\t", "\"usetype,crf\"", levels.c_str());
	// op 30 rows refuse what their inputs match; the rare map's block takes more gems than the rare reroll
	cube += CubeRow("BLOCK 1 magic map", "\"cmap\"\tgg4s\t\t", "\"usetype,mag\"", "\t\t100", "", 2, "30");
	cube += CubeRow("BLOCK pvp charms", "chap\tgg4s\t\t", "\"usetype,mag\"", "\t\t100", "", 2, "30");
	cube += CubeRow("BLOCK 1 rare map", "\"cmap\"\t\"gg4z,qty=6\"\t\t", "\"usetype,rar\"", "\t40\t40", "", 2, "30");
	cube += CubeRow("3 perfect gems + 1 magic item", "\"any,mag\"\tgg4s\t\t", "\"usetype,mag\"", "\t\t100");
	cube += CubeRow("3 perfect skulls + 1 rare item", "\"any,rar\"\tgg4z\t\t", "\"usetype,rar\"", "\t40\t40");
	cube += CubeRow("kite to dragon", "\"kit,uni\"\t\t\t", "\"useitem,mod,exc\"", "\t\t", "", 3);
	// kit -> utk -> uit: the upgrade rows the note follows
	cube += CubeRow("rare exceptional", "\"armo,rar,bas\"\t\t\t", "\"useitem,mod,exc\"", "\t\t", "", 3);
	cube += CubeRow("corrupt + sockets", "\"shld\"\twss\t\t", "\"useitem\"", "\t\t", "corrupt\t32\t\t\tsock\t1\t4\t", 2);
	cube += CubeRow("corrupt + sockets", "\"helm\"\twss\t\t", "\"useitem\"", "\t\t", "corrupt\t32\t\t\tsock\t1\t3\t", 2);
	cube += CubeRow("corrupt all skills", "\"shld\"\twss\t\t", "\"useitem\"", "\t\t", "corrupt\t50\t\t\tallskills\t1\t1\t", 2);
	cube += CubeRow("corrupt pdr", "\"belt\"\twss\t\t", "\"useitem\"", "\t\t", "corrupt\t52\t\t\tred-dmg%\t3\t4\t", 2);
	cube += CubeRow("corrupt str", "\"belt\"\twss\t\t", "\"useitem\"", "\t\t", "corrupt\t68\t\t\tstr\t7\t10\t", 2);
	// pd2rX's two kinds of + sockets rows: white items get up to six, the rows without a quality give the lower limit
	cube += CubeRow("armour white + sockets", "\"armo,nos,nor\"\twss\t\t", "\"useitem\"", "\t\t", "corrupt\t32\t\t\tsock\t1\t6\t", 2);
	cube += CubeRow("armor + 3 sockets", "\"tors,nos\"\twss\t\t", "\"useitem\"", "\t\t", "corrupt\t32\t\t\tsock\t3\t\t", 2);
	Data data;
	data.tables = ParseTables(ItemTypesText, ArmorText, WeaponsText, MiscText, CharText);
	data.recipes = ParseRecipes(cube, data.tables);
	data.bases = note::Parse(cube, ItemTypesText, MiscText, ArmorText, WeaponsText);
	return data;
}

static auto Item(const Data& data, const char* code, int quality, int itemLevel = 77) -> Facts {
	Facts f;
	f.code = code;
	f.types = TypesOf(data.tables, code);
	f.quality = quality;
	f.itemLevel = itemLevel;
	f.identified = true;
	return f;
}

// The matcher: a row takes every item whose types or code its first input names, with its quality
static const Facts* g_item = nullptr;
static const Data* g_data = nullptr;
static std::vector<std::pair<size_t, std::string>> g_inputs;  // row index, first input

static auto Matches(const Row& row, void*) -> bool {
	for (const auto& [index, input] : g_inputs) {
		if (index != row.index) {
			continue;
		}
		bool ok = true;
		for (const auto t : Tokens(input)) {
			if (const int q = QualityOf(t); q != 0) {
				ok = ok && q == g_item->quality;
			} else if (t != "bas") {
				ok = ok && (t == "any" || t == g_item->code || g_item->Is(t));
			}
		}
		return ok;
	}
	return false;
}

static void SetInputs() {
	g_inputs = {{0, "helm,mag"}, {1, "helm,mag"},  {2, "helm,mag"}, {3, "cmap"},    {4, "chap"},
	            {5, "cmap"},     {6, "any,mag"},   {7, "any,rar"},  {8, "kit,uni"}, {9, "armo,rar,bas"}};
}

static auto Run(const Data& data, const Facts& f, Wearer wearer = {3, 90, 0}) -> Lines {
	g_item = &f;
	const Context c {data, f, wearer, {Matches, nullptr}};
	const Lines lines = Collect(c);
	for (const std::string& line : lines) {
		if (!note_colours::Keeps(line)) {
			check("the colour rule: " + line, false);
		}
	}
	return lines;
}

static auto Has(const Lines& lines, const std::string& line) -> bool {
	return std::find(lines.begin(), lines.end(), line) != lines.end();
}

static void Levels() {
	check("alvl: a plain item keeps its level", AffixLevel(77, 1, 0) == 77);
	check("alvl: the base level raises the item level", AffixLevel(10, 42, 0) == 21);
	check("alvl: half the base level below the knee", AffixLevel(60, 42, 0) == 39 && AffixLevel(60, 72, 0) == 45);
	check("alvl: the knee", AffixLevel(77, 42, 0) == 56 && AffixLevel(78, 42, 0) == 57 && AffixLevel(90, 42, 0) == 81);
	check("alvl: magic level adds", AffixLevel(77, 24, 3) == 80 && AffixLevel(99, 24, 3) == 99);
	check("alvl: at most 99", AffixLevel(120, 1, 0) == 99);
	check("craft output level", OutputItemLevel(0, 50, 50, 90, 77) == 45 + 38);
	// made in game: 88 and 70, where one division of the sum gives 89 and 71
	check("craft output: each part rounds down", OutputItemLevel(0, 50, 50, 99, 79) == 88 && OutputItemLevel(0, 40, 40, 99, 79) == 70);
	check("craft output: a set lvl stands alone", OutputItemLevel(30, 50, 50, 90, 77) == 30);
	check("craft output capped", OutputItemLevel(0, 100, 100, 99, 99) == 99);
}

static void Recipes_() {
	const Data data = Fixture("r06g", "50");
	SetInputs();
	const Facts helm = Item(data, "cap", Magic);
	const Lines lines = Run(data, helm);
	// ilvl 77, clvl 90: crafted ilvl 45 + 38 = 83, a Cap's qlvl 1
	check("affix line with the craft level", Has(lines, "Affix Level: 77 (crafted: 83)"));
	check("a craft base says so", Has(lines, "Cube for crafting recipes"));
	Facts inCube = helm;
	inCube.inCube = true;
	const Lines cube = Run(data, inCube);
	check("in the cube the list replaces the hint", !Has(cube, "Cube for crafting recipes"));
	size_t recipes = 0;
	for (const std::string& line : cube) {
		recipes += line.starts_with("Hit Power: ") || line.starts_with("Blood: ") ? 1 : 0;
	}
	check("one line per rune and gem, the ingredient row is not one", recipes == 2);
	check("runes and gems are named", std::any_of(cube.begin(), cube.end(), [](const std::string& l) {
		      return l.starts_with("Blood: ") && l.find("Ith") != std::string::npos && l.find(note::GemGlyph) != std::string::npos;
	      }));
	const Data changed = Fixture("r08g", "100");
	SetInputs();
	const Lines after = Run(changed, inCube);
	check("a changed recipe row changes the note", std::any_of(after.begin(), after.end(), [](const std::string& l) {
		      return l.starts_with("Blood: ") && l.find("Ral") != std::string::npos;
	      }));
	check("and the craft level", Has(after, "Affix Level: 77 (crafted: 99)"));
	Facts rare = Item(data, "rin", Rare);
	check("a rare no craft takes shows its reroll", Has(Run(data, rare), "Affix Level: 77 (rerolled: 66)"));
	check("and no craft line", !Has(Run(data, rare), "Cube for crafting recipes"));
	const Facts crafted = Item(data, "rin", Crafted);
	check("a crafted item has only its affix level", Run(data, crafted) == Lines {"Affix Level: 77"});
	check("a unique item has no note", Run(data, Item(data, "rin", Unique)).empty());
	for (const int quality : {Magic, Rare}) {
		Facts circlet = Item(data, "ci0", quality);
		circlet.inCube = quality == Magic;
		const Lines got = Run(data, circlet);
		check("a circlet takes no craft: only its reroll's level",
		      got.size() >= 1 && got[0].find("(rerolled: ") != std::string::npos && !Has(got, "Cube for crafting recipes") &&
		          std::none_of(got.begin(), got.end(), [](const std::string& l) { return l.starts_with("Blood: "); }));
	}
	Facts mirrored = helm;
	mirrored.mirrored = true;
	check("a mirrored item has no craft and no reroll", Run(data, mirrored) == Lines {"Affix Level: 77"});
	Facts mirroredRare = rare;
	mirroredRare.mirrored = true;
	check("nor a reroll where no craft takes it", Run(data, mirroredRare) == Lines {"Affix Level: 77"});
	for (const int unread : {0, UnknownLevel}) {
		check("no affix level, crafted or rerolled part where the level is not known",
		      Run(data, Item(data, "rin", Rare, unread)).empty() &&
		          Run(data, Item(data, "cap", Magic, unread)) == Lines {"Cube for crafting recipes"});
	}
	check("the lowest known level has its line", Has(Run(data, Item(data, "rin", Crafted, 2)), "Affix Level: 2"));
	Facts corrupted = rare;
	corrupted.corruption = 7;
	check("a corrupted item has no reroll", Run(data, corrupted) == Lines {"Affix Level: 77"});
	for (const char* type : {"cmap", "chap"}) {
		Facts blocked = Item(data, "rin", Magic);
		blocked.types.insert(type);
		check(std::string("an op 30 row refuses the magic reroll: ") + type, Run(data, blocked) == Lines {"Affix Level: 77"});
	}
	Facts rareMap = rare;
	rareMap.types.insert("cmap");
	check("a block of other ingredients keeps the reroll", Has(Run(data, rareMap), "Affix Level: 77 (rerolled: 66)"));
	check("craft families", CraftFamily("1 Magic Amulet -> Caster Amulet") == "Caster" &&
	                            CraftFamily("rare mask -> eth hitpower helm") == "Hit Power" &&
	                            CraftFamily("1 Magic Amulet -> Hit Power Amulet") == "Hit Power" &&
	                            CraftFamily("magic helm -> safety helm") == "Safety");
}

static void Sockets() {
	const Data data = Fixture("r06g", "50");
	SetInputs();
	const std::string say = "Upgrade before corrupting: more sockets possible";
	Facts shield = Item(data, "kit", Rare, 45);
	// kite: 3 sockets at most, dragon shield: 4
	check("an upgrade that adds sockets", Has(Run(data, shield), say));
	Facts corrupted = shield;
	corrupted.corruption = 50;
	check("not on a corrupted item", !Has(Run(data, corrupted), say));
	Facts socketed = shield;
	socketed.sockets = 1;
	check("not on a socketed item", !Has(Run(data, socketed), say));
	Facts low = Item(data, "kit", Rare, 20);
	check("not when the level holds both at two", !Has(Run(data, low), say));
	Facts hat = Item(data, "cap", Rare, 45);
	check("not when the upgrade allows no more", !Has(Run(data, hat), say));
	Facts elite = Item(data, "uit", Rare, 45);
	check("not on a top tier base", !Has(Run(data, elite), say));
	check("a white item's row does not raise a rare's limit", !Has(Run(data, Item(data, "ltp", Rare, 85)), say));
	Facts mirrored = shield;
	mirrored.mirrored = true;
	check("not on a mirrored item, which the cube refuses", !Has(Run(data, mirrored), say));
	check("max sockets: base, type by level, inventory", MaxSockets(data.tables, "kit", 20) == 2 &&
	                                                        MaxSockets(data.tables, "kit", 45) == 3 &&
	                                                        MaxSockets(data.tables, "uit", 45) == 4 &&
	                                                        MaxSockets(data.tables, "rin", 45) == 0);
}

static void Block() {
	check("block dexterity", MaxBlockDexterity(30 + 8, 90) == 371);
	for (int total = 1; total <= 120; ++total) {
		for (int level = 1; level <= 99; level += 7) {
			const int d = MaxBlockDexterity(total, level);
			check("smallest dexterity for 75", total * (d - 15) / (2 * level) >= 75 && total * (d - 16) / (2 * level) < 75);
		}
	}
	const Data data = Fixture("r06g", "50");
	SetInputs();
	Facts shield = Item(data, "kit", Rare, 45);
	shield.stats.toBlock = 8;  // the game stores armor.txt's block in the item's toblock
	// paladin 30, kite 8, level 90: 150 * 90 / 38 = 355.3
	check("shield line", Has(Run(data, shield, {3, 90, 0}), "Max block: 371 dexterity"));
	check("another class", Has(Run(data, shield, {1, 90, 0}), "Max block: " + std::to_string(MaxBlockDexterity(28, 90)) + " dexterity"));
	shield.stats.toBlock = 20;
	check("the shield's and the character's block count",
	      Has(Run(data, shield, {3, 90, 12}), "Max block: " + std::to_string(MaxBlockDexterity(62, 90)) + " dexterity"));
	// a Gothic Shield's 20 counts once: total 50
	check("the base block counts once", Has(Run(data, shield, {3, 90, 0}), "Max block: 285 dexterity"));
	check("not on a helm", !Has(Run(data, Item(data, "cap", Rare)), "Max block: 371 dexterity"));
}

// ---- boss limits: each case meets its rule exactly, so lowering any one value by one must drop the boss

using Get = std::function<int&(Facts&)>;
static auto F(int Stats::* field) -> Get {
	return [field](Facts& f) -> int& { return f.stats.*field; };
}
static auto Tab(int layer) -> Get {
	return [layer](Facts& f) -> int& { return f.stats.tabSkills[layer]; };
}

struct Case {
	const char* name;
	const char* type;
	int quality;
	boss::Boss boss;
	std::vector<std::pair<Get, int>> limits;
	int corruption = 7;  // an outcome no rule counts, so "uncorrupted" gives nothing
};

static auto Typed(const char* type, int quality) -> Facts {
	Facts f;
	f.types = {type};
	if (std::string(type) == "circ") {
		f.types.insert("helm");
	}
	f.quality = quality;
	f.identified = true;
	return f;
}

static void Bosses() {
	using B = boss::Boss;
	using S = Stats;
	Recipes recipes = Fixture("r06g", "50").recipes;
	const auto plr = F(&S::poisonLengthReduction);
	const auto life = F(&S::life), str = F(&S::strength), pdr = F(&S::physicalReduction), ed = F(&S::damagePercent);
	const auto fcr = F(&S::fcr), fhr = F(&S::fhr), frw = F(&S::frw), sk = F(&S::allSkills), ias = F(&S::ias);
	const auto fr = F(&S::fireRes), lr = F(&S::lightRes), cr = F(&S::coldRes), pr = F(&S::poisonRes);
	const auto maxf = F(&S::maxFireRes), maxl = F(&S::maxLightRes), maxc = F(&S::maxColdRes), maxp = F(&S::maxPoisonRes);
	const std::vector<std::pair<Get, int>> allMax = {{maxf, 2}, {maxl, 2}, {maxc, 2}, {maxp, 2}};
	const auto with = [](std::vector<std::pair<Get, int>> a, const std::vector<std::pair<Get, int>>& b) {
		a.insert(a.end(), b.begin(), b.end());
		return a;
	};
	const std::vector<Case> cases = {
	    {"rathma amulet, caster", "amul", Rare, B::Rathma, {{plr, 50}, {life, 40}, {str, 45}, {sk, 1}}},
	    {"rathma amulet, physical", "amul", Crafted, B::Rathma,
	     {{plr, 50}, {life, 40}, {str, 45}, {F(&S::toBlock), 10}, {F(&S::maxDamage), 11}}},
	    {"rathma amulet, magic, skill tab", "amul", Magic, B::Rathma, {{plr, 75}, {Tab(8), 3}, {sk, 1}}},
	    {"rathma amulet, magic, class", "amul", Magic, B::Rathma,
	     {{plr, 75}, {[](Facts& f) -> int& { return f.stats.classSkills[1]; }, 2}, {maxf, 2}, {maxl, 2}, {maxc, 2}, {maxp, 2}}},
	    {"rathma ring", "ring", Rare, B::Rathma, {{plr, 25}, {life, 20}, {str, 30}}},
	    {"rathma shield, caster", "shld", Rare, B::Rathma, {{plr, 75}, {life, 50}, {str, 30}, {fcr, 20}, {fhr, 24}, {fr, 30}}},
	    {"rathma shield, physical", "shld", Rare, B::Rathma, {{plr, 75}, {ed, 100}, {life, 50}, {str, 30}, {fhr, 24}, {fr, 30}}},
	    {"dclone shield, caster", "shld", Rare, B::DClone, {{pdr, 15}, {life, 50}, {str, 30}, {fcr, 20}, {fr, 30}}},
	    {"dclone shield, physical", "shld", Rare, B::DClone, {{pdr, 15}, {ed, 100}, {life, 50}, {str, 30}, {fhr, 24}}},
	    {"lucion shield, caster", "shld", Rare, B::Lucion, {{pdr, 15}, {life, 50}, {str, 30}, {fcr, 20}, {lr, 30}}},
	    {"lucion shield, physical", "shld", Rare, B::Lucion, {{pdr, 15}, {ed, 100}, {life, 50}, {str, 30}, {fhr, 24}}},
	    {"rathma belt", "belt", Rare, B::Rathma, with({{plr, 25}, {life, 80}, {fcr, 10}}, allMax)},
	    {"dclone belt", "belt", Rare, B::DClone, with({{life, 80}, {str, 15}, {pdr, 8}, {fhr, 15}}, allMax)},
	    {"lucion belt", "belt", Rare, B::Lucion, with({{life, 80}, {str, 15}, {pdr, 8}, {fhr, 15}}, allMax)},
	    {"rathma armor, caster", "tors", Rare, B::Rathma, {{plr, 75}, {life, 50}, {str, 30}, {fcr, 20}, {fhr, 20}, {frw, 20}}},
	    {"rathma armor, physical", "tors", Rare, B::Rathma, {{plr, 75}, {ed, 100}, {life, 50}, {str, 30}, {fhr, 20}, {frw, 20}}},
	    {"dclone armor, caster", "tors", Rare, B::DClone, {{pdr, 15}, {life, 50}, {str, 30}, {fcr, 20}, {fhr, 20}}},
	    {"dclone armor, physical", "tors", Rare, B::DClone, {{pdr, 15}, {ed, 100}, {life, 50}, {str, 30}}},
	    {"lucion armor, caster", "tors", Rare, B::Lucion, {{pdr, 15}, {life, 50}, {str, 30}, {fcr, 20}, {fhr, 20}}},
	    {"lucion armor, physical", "tors", Rare, B::Lucion, {{pdr, 15}, {ed, 100}, {life, 50}, {str, 30}}},
	    {"dclone helm, pdr", "helm", Rare, B::DClone,
	     {{pdr, 10}, {life, 50}, {str, 30}, {fhr, 20}, {fr, 15}, {lr, 15}, {cr, 15}, {pr, 15}}},
	    {"dclone helm, max fire", "helm", Crafted, B::DClone,
	     {{maxf, 4}, {life, 50}, {str, 30}, {fhr, 20}, {fr, 15}, {lr, 15}, {cr, 15}, {pr, 15}, {F(&S::lifePerLevel), 1}}},
	    {"lucion helm", "helm", Rare, B::Lucion,
	     {{pdr, 10}, {life, 50}, {str, 30}, {fhr, 20}, {fr, 15}, {lr, 15}, {cr, 15}, {pr, 15}}},
	    {"rathma circlet", "circ", Rare, B::Rathma, {{plr, 50}, {life, 30}, {str, 30}, {sk, 1}}},
	    {"rathma gloves", "glov", Rare, B::Rathma, {{plr, 25}, {ias, 20}, {Tab(2), 2}, {life, 20}, {str, 20}}},
	};
	for (const Case& c : cases) {
		Facts base = Typed(c.type, c.quality);
		base.corruption = c.corruption;
		for (const auto& [get, value] : c.limits) {
			get(base) = value;
		}
		check(std::string(c.name) + ": at its limits", boss::Suits(c.boss, base, recipes));
		for (size_t i = 0; i < c.limits.size(); ++i) {
			Facts under = base;
			--c.limits[i].first(under);
			check(std::string(c.name) + ": one under limit " + std::to_string(i), !boss::Suits(c.boss, under, recipes));
		}
		Facts unid = base;
		unid.identified = false;
		check(std::string(c.name) + ": only identified", !boss::Suits(c.boss, unid, recipes));
	}
	// quality and slot
	Facts circlet = Typed("circ", Crafted);
	circlet.stats.poisonLengthReduction = 50;
	circlet.stats.life = 30;
	circlet.stats.strength = 30;
	circlet.stats.allSkills = 1;
	circlet.corruption = 7;
	check("a crafted circlet is not tagged", !boss::Suits(boss::Boss::Rathma, circlet, recipes));
	circlet.quality = Unique;
	check("a unique is not tagged", !boss::Suits(boss::Boss::Rathma, circlet, recipes));
	// what a corruption gives, by effect
	Facts shield = Typed("shld", Rare);
	shield.stats.poisonLengthReduction = 75;
	shield.stats.life = 50;
	shield.stats.strength = 30;
	shield.stats.fcr = 20;
	shield.corruption = 50;  // +1 all skills counts twice
	check("corruption all skills counts twice", boss::Suits(boss::Boss::Rathma, shield, recipes));
	shield.corruption = 7;
	check("another outcome gives nothing", !boss::Suits(boss::Boss::Rathma, shield, recipes));
	shield.corruption = 0;  // uncorrupted counts twice too
	check("uncorrupted counts twice", boss::Suits(boss::Boss::Rathma, shield, recipes));
	Facts belt = Typed("belt", Rare);
	belt.stats = {.life = 80, .strength = 15, .maxFireRes = 3, .physicalReduction = 8};
	belt.corruption = 68;  // +str counts
	check("corruption strength counts on a belt", boss::Suits(boss::Boss::DClone, belt, recipes));
	belt.corruption = 7;
	check("and not without it", !boss::Suits(boss::Boss::DClone, belt, recipes));
	// every class counts on its own
	Facts classes = Typed("shld", Rare);
	classes.stats.poisonLengthReduction = 75;
	classes.stats.classSkills = {2, 2, 2, 0, 0, 0, 0};
	classes.corruption = 7;
	check("three classes make six points", boss::Suits(boss::Boss::Rathma, classes, recipes));
	// half freeze counts only without cannot be frozen
	Facts ring = Typed("ring", Rare);
	ring.stats = {.life = 20, .strength = 20, .poisonLengthReduction = 25, .halfFreeze = 1};
	ring.corruption = 7;
	check("half freeze counts", boss::Suits(boss::Boss::Rathma, ring, recipes));
	ring.stats.cannotBeFrozen = 1;
	ring.stats.halfFreeze = 0;
	check("cannot be frozen counts twice", boss::Suits(boss::Boss::Rathma, ring, recipes));
}

static void Lines_() {
	const Data data = Fixture("r06g", "50");
	SetInputs();
	Facts shield = Item(data, "kit", Rare, 45);
	shield.stats = {.life = 50, .strength = 30, .fhr = 24, .damagePercent = 100, .physicalReduction = 15};
	shield.stats.toBlock = 8;
	shield.corruption = 0;
	const Lines lines = Run(data, shield);
	check("the lines and their order",
	      lines.size() == 4 && lines[0] == "Affix Level: 38 (rerolled: 47)" &&
	          lines[1] == "Upgrade before corrupting: more sockets possible" && lines[2] == "Good for: D.Clone / Lucion" &&
	          lines[3].starts_with("Max block: "));
	if (g_fail != 0) {
		for (const std::string& line : lines) {
			std::printf("      line: %s\n", line.c_str());
		}
	}
}

static void Modes() {
	const std::vector<std::string> notes = {"a", "b"};
	const std::string lead(pd2::corruption_lines::Lead);
	check("off shows nothing", Compose(Mode::Off, true, notes).empty());
	// every line ends on white, as before the rule: no note's colour reaches the next line or the item's own text
	check("always shows all", Compose(Mode::Always, false, notes) == lead + "5a" + lead + "0\n" + lead + "5b" + lead + "0");
	check("hold without the key shows the grey hint", Compose(Mode::Hold, false, notes) == lead + "5Hold Ctrl for item notes");
	check("hold with the key shows all", Compose(Mode::Hold, true, notes) == Compose(Mode::Always, false, notes));
	check("no notes, no hint", Compose(Mode::Hold, false, {}).empty() && Compose(Mode::Always, true, {}).empty());
	check("a new install holds", ParseMode("") == Mode::Hold && DefaultMode == Mode::Hold);
	for (const Mode mode : {Mode::Off, Mode::Hold, Mode::Always}) {
		check("the saved mode reads back", ParseMode(FileText(mode)) == mode);
	}
	check("a commented value is not read", ParseMode("# item_notes = \"off\"\n") == Mode::Hold);
	check("labels follow the modes", ModeOf(0) == Mode::Off && ModeOf(1) == Mode::Hold && ModeOf(2) == Mode::Always && ModeOf(9) == Mode::Hold);
}

// BRODIABLO/Diablo#1832: each line of the ticket's table as shown
static void Colours() {
	const std::string lead(pd2::corruption_lines::Lead);
	const auto c = [&](char code, const char* text) { return lead + code + text; };
	const auto gold = [&](const char* text) { return c('4', text); };
	const auto white = [&](const char* text) { return c('0', text); };
	const auto is = [](const std::string& note, const std::string& shown) {
		check("colours: " + note, Styled(note) == shown && note_colours::Keeps(note));
	};
	is("Affix Level: 85", gold("Affix Level:") + white(" 85"));
	is("Affix Level: 85 (crafted: 91)", gold("Affix Level:") + white(" 85 (") + gold("crafted:") + white(" 91)"));
	is("Affix Level: 38 (rerolled: 47)", gold("Affix Level:") + white(" 38 (") + gold("rerolled:") + white(" 47)"));
	is("Upgrade before corrupting: more sockets possible", gold("Upgrade before corrupting:") + white(" more sockets possible"));
	is("Good for: D.Clone / Lucion", gold("Good for:") + white(" D.Clone / Lucion"));
	is("Max block: 90 dexterity", gold("Max block:") + white(" 90 dexterity"));
	is("Runewords that fit:", gold("Runewords that fit:") + white(""));
	is("Enigma (65): " + c('8', "Jah Ith Ber"), gold("Enigma (65):") + white(" ") + c('8', "Jah Ith Ber"));
	is("Blood: " + c('8', "Ith"), gold("Blood:") + white(" ") + c('8', "Ith"));
	is("1.48x Experience", white("1.48x ") + gold("Experience"));
	is("~1.2x at Level 98", white("~1.2x ") + gold("at Level 98"));
	is("~ about", c('5', "~ about"));
	for (const char* hint : {"Cube for crafting recipes", "+3 more in the Cube"}) {
		is(hint, c('5', hint));
	}
	check("the hint is grey", note_colours::FollowsRule(Compose(Mode::Hold, false, {"a"})));
	for (const std::string& broken : {c('1', "Good for: Lucion"), "Good for: " + gold("Lucion"), "Good for" + white(": Lucion"),
	                                  c('0', "Cube for crafting recipes"), c('5', "~1.2x at Level 98")}) {
		check("a note that breaks the rule fails: " + broken, !note_colours::Keeps(broken));
	}
}

static void StatReading() {
	const StatIds ids = ParseStatIds("Stat\tValShift\nstrength\t\nmaxhp\t8\nitem_addclassskills\t\nitem_addskill_tab\t\ncorrupted\t\ntoblock\t\nmirrored\t\n");
	Facts f;
	AddStat(ids, f, 0, 0, 12);
	AddStat(ids, f, 1, 0, 40 << 8);
	AddStat(ids, f, 2, 3, 2);
	AddStat(ids, f, 2, 7, 2);  // the warlock: no requirement counts it
	AddStat(ids, f, 3, 25, 1);
	AddStat(ids, f, 4, 0, 50);
	AddStat(ids, f, 5, 0, 10);
	AddStat(ids, f, 99, 0, 5);
	check("not mirrored without the stat", !f.mirrored);
	AddStat(ids, f, 6, 0, 1);
	check("mirrored", f.mirrored);
	check("stats by name, life in points", f.stats.strength == 12 && f.stats.life == 40 && f.stats.toBlock == 10);
	check("skill layers and corruption", f.stats.classSkills[3] == 2 && f.stats.tabSkills[25] == 1 && f.corruption == 50);
}

int main() {
	Levels();
	Recipes_();
	Sockets();
	Block();
	Bosses();
	Lines_();
	Colours();
	Modes();
	StatReading();
	std::printf(g_fail == 0 ? "all passed\n" : "%d failed\n", g_fail);
	return g_fail == 0 ? 0 : 1;
}
