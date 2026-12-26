// Host self-check of common/item_notes/'s notes on non-magic items (BRODIABLO/Diablo#1536): runewords that fit, the socket
// recipe and the good base to corrupt, on fixture tables and items.
#include "item_note_colours.h"
#include "item_notes/notes.h"

#include <algorithm>
#include <cstdio>

using namespace pd2rx::item_notes;

static int g_fail = 0;
static void check(const std::string& name, bool ok) {
	if (!ok) {
		std::printf("FAIL  %s\n", name.c_str());
		++g_fail;
	}
}

#define M "\t"

static const char* const ItemTypesText =
    "ItemType\tCode\tEquiv1\tEquiv2\tMaxSockets1\tMaxSocketsLevelThreshold1\tMaxSockets2\tMaxSocketsLevelThreshold2\tMaxSockets3\n"
    "Weapon\tweap\t\t\t0\t0\t0\t0\t0\n"
    "Melee\tmele\tweap\t\t0\t0\t0\t0\t0\n"
    "Sword\tswor\tmele\t\t3\t25\t4\t40\t6\n"
    "Hammer\thamm\tmele\t\t3\t25\t4\t40\t6\n"
    "Spear\tspea\tmele\t\t3\t25\t4\t40\t6\n"
    "Javelin\tjave\tweap\t\t0\t25\t0\t40\t0\n"
    "Armor\tarmo\t\t\t0\t0\t0\t0\t0\n"
    "Body Armor\ttors\tarmo\t\t3\t25\t4\t40\t6\n"
    "Belt\tbelt\tarmo\t\t0\t25\t0\t40\t0\n"
    "Ral Rune Generic\tr08g\t\t\t0\t0\t0\t0\t0\n"
    "Amn Rune Generic\tr11g\t\t\t0\t0\t0\t0\t0\n"
    "Generic P Amethyst\tgg4a\t\t\t0\t0\t0\t0\t0\n"
    "Worldstone Shard\twss\t\t\t0\t0\t0\t0\t0\n";

// code, type, level, levelreq, gemsockets
static auto Weapons() -> std::string {
	std::string out = "name\tcode\ttype\tlevel\tmagic lvl\tlevelreq\tgemsockets\tinvwidth\tinvheight\n";
	const auto row = [&](const char* code, const char* type, int level, int req, int sockets) {
		out += std::string(code) + M + code + M + type + M + std::to_string(level) + "\t\t" + std::to_string(req) + M +
		       std::to_string(sockets) + "\t2\t4\n";
	};
	row("crs", "swor", 11, 0, 6);
	row("7cr", "swor", 85, 62, 6);
	for (const brick::Pick& pick : brick::Picks) {
		// ssp's base level is low enough for the item level to be the limit, 7ga's high enough for elites' affix level
		const char* level = pick.code == "ssp" ? "1" : pick.code == "7ga" ? "82" : "23";
		out += std::string(pick.code) + M + std::string(pick.code) + M + "hamm\t" + level + "\t\t0\t6\t2\t4\n";
	}
	return out;
}
static const char* const ArmorText =
    "name\tcode\ttype\tlevel\tmagic lvl\tlevelreq\tgemsockets\tinvwidth\tinvheight\n"
    "Light Plate\tltp\ttors\t35\t\t0\t3\t2\t3\n"
    "Sash\tlbl\tbelt\t3\t\t0\t0\t2\t1\n";

static const char* const PropertiesText = "code\tstat1\tstat2\nskill\titem_singleskill\t\noskill\titem_nonclassskill\t\nstr\tstrength\t\n";
static const char* const SkillsText = "skill\t*Id\tcharclass\treqlevel\nHoly Shock\t118\tpal\t24\nWhirlwind\t151\tbar\t30\n";

static const std::string RuneHead = "Name" M "*Rune Name" M "complete" M "disallowCraftingInLadder" M "disallowCraftingInNonLadder" M
    "itype1" M "itype2" M "etype1" M "Rune1" M "Rune2" M "Rune3" M "Rune4" M "T1Code1" M "T1Param1\n";

static auto Word(const char* name, const char* itype, const char* runes4, const char* etype = "", const char* complete = "1",
                 const char* grant = "\t", const char* ladder = "\t") -> std::string {
	return std::string(name) + M + name + M + complete + M + ladder + M + itype + "\t\t" + etype + M + runes4 + M + grant + "\n";
}

// Six 4-socket sword words, plus rows that must not show
static auto SixSwordWords() -> std::string {
	return Word("Phoenix", "weap", "r26\tr26\tr28\tr31") + Word("Oath", "swor", "r13\tr21\tr23\tr17") +
	       Word("Fortitude", "weap", "r01\tr12\tr14\tr28") + Word("Passion", "mele", "r14\tr09\tr05\tr20") +
	       Word("Voice", "weap", "r20\tr18\tr01\tr05") + Word("Spirit", "swor", "r07\tr10\tr09\tr11");
}
static auto Extra() -> std::string {
	return Word("Disabled", "swor", "r01\tr01\tr01\tr01", "", "0") + Word("Barred", "swor", "r02\tr02\tr02\tr02", "", "1", "\t", "\t1") +
	       Word("Excluded", "weap", "r03\tr03\tr03\tr03", "swor") + Word("Hammers", "hamm", "r04\tr04\tr04\tr04") +
	       Word("Three", "swor", "r05\tr05\tr05\t") + Word("SameRunes", "swor", "r26\tr26\tr28\tr31");
}

static auto Misc(int vexLevel = 55) -> std::string {
	std::string out = "name\tcode\ttype\tlevel\tlevelreq\n";
	static constexpr std::pair<const char*, int> Runes[] = {
	    {"El", 11}, {"Eld", 11}, {"Tir", 13}, {"Nef", 13}, {"Eth", 15}, {"Ith", 15}, {"Tal", 17}, {"Ral", 19}, {"Ort", 21},
	    {"Thul", 23}, {"Amn", 25}, {"Sol", 27}, {"Shael", 29}, {"Dol", 31}, {"Hel", 0}, {"Io", 35}, {"Lum", 37}, {"Ko", 39},
	    {"Fal", 41}, {"Lem", 43}, {"Pul", 45}, {"Um", 47}, {"Mal", 49}, {"Ist", 51}, {"Gul", 53}, {"Vex", 55}, {"Ohm", 57},
	    {"Lo", 59}, {"Sur", 61}, {"Ber", 63}, {"Jah", 65}};
	int n = 1;
	for (const auto& [name, level] : Runes) {
		char code[8];
		std::snprintf(code, sizeof(code), "r%02d", n++);
		out += std::string(name) + " Rune\t" + code + "\trune\t1\t" + std::to_string(std::string(name) == "Vex" ? vexLevel : level) + "\n";
	}
	out += "Perfect Amethyst\tgpv\tgem\t1\t0\nWorldstone Shard\twss\twss\t1\t0\n";
	return out;
}

static const std::string CubeHead = "description" M "enabled" M "op" M "param" M "value" M "numinputs" M "input 1" M "input 2" M
    "input 3" M "input 4" M "output" M "lvl" M "plvl" M "ilvl" M "mod 1" M "mod 1 min" M "mod 1 max" M "mod 2" M "mod 2 min" M
    "mod 2 max\n";

static auto CubeLine(const char* op, const char* value, int numInputs, const char* inputs4, const char* output,
                     const char* mods = "\t\t\t\t\t") -> std::string {
	return std::string("row") + "\t1\t" + op + "\t414\t" + value + M + std::to_string(numInputs) + M + inputs4 + M + output + "\t\t\t\t" +
	       mods + "\n";
}

static auto Cube(const char* rareValue = "500") -> std::string {
	std::string cube = CubeHead;
	cube += CubeLine("", "", 4, "\"weap,nor,nos\"\tr08g\tr11g\tgg4a", "useitem", "sock\t1\t6\t\t\t");
	cube += CubeLine("", "", 4, "\"weap,hiq,nos\"\tr08g\tr11g\tgg4a", "useitem", "sock\t1\t6\t\t\t");
	cube += CubeLine("", "", 4, "\"weap,nor,nos\"\tr08\tr11\tgpv", "useitem", "sock\t1\t6\t\t\t");  // the loose runes
	cube += CubeLine("", "", 4, "\"tors,nor,nos\"\tr08g\tr11g\tgg4a", "useitem", "sock\t1\t4\t\t\t");
	cube += CubeLine("18", "0", 2, "\"weap,nos\"\twss\t\t", "useitem", "corruptnum\t1\t1000\t\t\t");
	cube += CubeLine("16", rareValue, 2, "\"weap,nos,nor\"\twss\t\t", "\"usetype,rar\"", "corrupt\t100\t100\t\t\t");
	cube += CubeLine("16", "1000", 2, "\"weap,nos,nor\"\twss\t\t", "useitem", "corrupt\t32\t32\tsock\t1\t6");
	cube += CubeLine("16", rareValue, 2, "\"weap,nos,hiq\"\twss\t\t", "\"usetype,rar\"", "corrupt\t100\t100\t\t\t");
	cube += CubeLine("16", "1000", 2, "\"weap,nos,hiq\"\twss\t\t", "useitem", "corrupt\t32\t32\tsock\t1\t6");
	return cube;
}

static auto Make(const std::string& words, int vexLevel = 55, const std::string& cube = Cube()) -> Data {
	const std::string misc = Misc(vexLevel), weapons = Weapons();
	Data data;
	data.tables = ParseTables(ItemTypesText, ArmorText, weapons, misc, "class\tBlockFactor\n");
	data.recipes = ParseRecipes(cube, data.tables);
	data.runewords = ParseRunewords(RuneHead + words, misc, PropertiesText, SkillsText);
	return data;
}

// The matcher: a row takes an item its first input describes
static const Facts* g_item = nullptr;
static std::vector<std::string> g_inputs;  // first input by row

static auto Matches(const Row& row, void*) -> bool {
	bool ok = row.index < g_inputs.size();
	for (const auto t : ok ? Tokens(g_inputs[row.index]) : std::vector<std::string_view> {}) {
		if (const int q = QualityOf(t); q != 0) {
			ok = ok && q == g_item->quality;
		} else if (t == "nos") {
			ok = ok && g_item->sockets == 0;
		} else {
			ok = ok && (t == g_item->code || g_item->Is(t));
		}
	}
	return ok;
}

static auto Run(const Data& data, const Facts& f, int classId = 4, const Namer& namer = {}) -> Lines {
	g_item = &f;
	Context c {data, f, {classId, 90, 0}, {Matches, nullptr}, namer};
	const Lines lines = Collect(c);
	for (const std::string& line : lines) {
		if (!note_colours::Keeps(line)) {
			check("the colour rule: " + line, false);
		}
	}
	return lines;
}

static auto Item(const Data& data, const char* code, int sockets = 0, int quality = Normal) -> Facts {
	Facts f;
	f.code = code;
	f.types = TypesOf(data.tables, code);
	f.quality = quality;
	f.itemLevel = 99;
	f.identified = true;
	f.sockets = sockets;
	return f;
}

static auto Runes(const std::string& list) -> std::string { return pd2rx::shard::Coloured('8', list); }

static auto Starts(const Lines& lines, const std::string& head) -> bool {
	return std::any_of(lines.begin(), lines.end(), [&](const std::string& l) { return l.starts_with(head); });
}

static void Print(const Lines& lines) {
	for (const std::string& line : lines) {
		std::printf("      line: %s\n", line.c_str());
	}
}

static void Fitting() {
	const Data data = Make(SixSwordWords() + Extra());
	const Facts sword = Item(data, "crs", 4);
	const Lines out = Run(data, sword);
	const Lines expected = {"Runewords that fit:",
	                        "Phoenix (65): " + Runes("Vex Vex Lo Jah"),
	                        "Fortitude (59): " + Runes("El Sol Dol Lo"),
	                        "Oath (49): " + Runes("Shael Pul Mal Lum"),
	                        "Passion (43): " + Runes("Dol Ort Eth Lem"),
	                        "Voice (43): " + Runes("Lem Ko El Eth"),
	                        "+1 more in the Cube"};
	check("six fit: five outside the Cube, highest level first, then how many more", out == expected);
	if (out != expected) {
		Print(out);
	}
	Facts inCube = sword;
	inCube.inCube = true;
	const Lines all = Run(data, inCube);
	check("in the Cube the list is complete", all.size() == 7 && all.back() == "Spirit (25): " + Runes("Tal Thul Ort Amn") &&
	                                              !Starts(all, "+"));
	const Data five = Make(Word("Phoenix", "weap", "r26\tr26\tr28\tr31") + Word("Oath", "swor", "r13\tr21\tr23\tr17") +
	                       Word("Fortitude", "weap", "r01\tr12\tr14\tr28") + Word("Passion", "mele", "r14\tr09\tr05\tr20") +
	                       Word("Voice", "weap", "r20\tr18\tr01\tr05"));
	const Lines exact = Run(five, Item(five, "crs", 4));
	check("exactly five: all of them and no more line", exact.size() == 6 && !Starts(exact, "+"));
	check("not disabled, barred, excluded, another type or a second row of the same runes",
	      !Starts(all, "Disabled") && !Starts(all, "Barred") && !Starts(all, "Excluded") && !Starts(all, "Hammers") &&
	          !Starts(all, "SameRunes") && !Starts(all, "Three"));
	const Lines three = Run(data, Item(data, "crs", 3));
	check("the socket count exactly", three == Lines({"Runewords that fit:", "Three (15): " + Runes("Eth Eth Eth")}));
	const Namer coloured {[](const Runeword& word, void*) { return "\xC3\xBF" "c4" + word.fallback + "\xC3\xBF" "c1: the long name"; }};
	const Lines named = Run(data, Item(data, "crs", 3), 4, coloured);
	check("a name with its own codes is shown without them", named.size() == 2 && named[1].starts_with("Three: the long name (15): "));
	check("none for another count", Run(data, Item(data, "crs", 2)).empty());
	const Data higher = Make(SixSwordWords(), 66);
	const Data second = Make(Word("Oath", "hamm", "r13\tr21\tr23\tr17") + "Oath\t\t1\t\t\tswor\t\t\tr13\tr21\tr23\tr17\t\t\n");
	check("a key's second row takes its name", Run(second, Item(second, "crs", 4))[1].starts_with("Oath (49)"));
	check("a changed rune row changes the level and the order", Run(higher, Item(higher, "crs", 4))[1].starts_with("Phoenix (66)"));
	const Data retyped = Make(Word("Phoenix", "hamm", "r26\tr26\tr28\tr31"));
	check("a changed runeword row changes the list", Run(retyped, Item(retyped, "crs", 4)).empty());

	for (const int quality : {LowQuality, Normal, Superior}) {
		check("low quality, normal and superior all list", Starts(Run(data, Item(data, "crs", 4, quality)), "Phoenix"));
	}
	Facts other = sword;
	other.ethereal = true;
	check("an ethereal item lists", Starts(Run(data, other), "Phoenix"));
	other = sword;
	other.corruption = 32;
	check("a corrupted item with sockets lists", Starts(Run(data, other), "Phoenix"));
	other = sword;
	other.filled = true;
	check("an item holding runes lists nothing", Run(data, other).empty());
	other = sword;
	other.runeword = true;
	check("a runeword lists nothing", Run(data, other).empty());
	for (const int quality : {Magic, Set, Rare, Unique, Crafted}) {
		check("only non-magic items list", !Starts(Run(data, Item(data, "crs", 4, quality)), "Runewords"));
	}
}

static void SameLevel() {
	// Both level 11. runes.txt's "Hustle (weapon)" reads "Mania" in game, which sorts after "Leaf"
	const Data data = Make(Word("Hustle (weapon)", "swor", "r01\tr02\t\t") + Word("Leaf", "swor", "r02\tr01\t\t"));
	const Namer mania {[](const Runeword& word, void*) { return word.key == "Leaf" ? word.fallback : std::string("Mania"); }};
	const Lines out = Run(data, Item(data, "crs", 2), 4, mania);
	const bool ok = out.size() == 3 && out[1].starts_with("Leaf (11)") && out[2].starts_with("Mania (11)");
	check("equal levels sort by the name the player sees", ok);
	if (!ok) {
		Print(out);
	}
}

static void Required() {
	const Data data = Make(Word("Low", "swor", "r01\tr02\t\t") + Word("Shock", "swor", "r03\tr04\t\t", "", "1", "skill\t118") +
	                       Word("Spin", "swor", "r05\tr06\t\t", "", "1", "oskill\tWhirlwind"));
	const auto level = [&](const Facts& f, int classId, const std::string& name) {
		for (const Fit& fit : RunewordsFor(data.tables, data.runewords, f, classId)) {
			if (fit.word->key == name) {
				return fit.level;
			}
		}
		return -1;
	};
	const Facts sword = Item(data, "crs", 2), elite = Item(data, "7cr", 2);
	check("the highest rune", level(sword, 4, "Low") == 11);
	check("the base when higher", level(elite, 4, "Low") == 62);
	check("a skill the runeword grants", level(sword, 3, "Shock") == 24 && level(sword, 4, "Shock") == 24);
	check("a classless skill: its level for its own class, 6 more for another",
	      level(sword, 4, "Spin") == 30 && level(sword, 3, "Spin") == 36);
	Facts staffmod = sword;
	staffmod.skills = {151};
	check("a skill the base already has", level(staffmod, 4, "Low") == 30);
	Facts added = elite;
	added.stats.levelReq = 5;
	check("the item's added levels", level(added, 4, "Low") == 67);
}

static void Sockets_() {
	const Data data = Make(SixSwordWords());
	g_inputs = {"weap,nor,nos", "weap,hiq,nos", "weap,nor,nos", "tors,nor,nos", "weap,nos", "weap,nos,nor", "weap,nos,nor",
	            "weap,nos,hiq", "weap,nos,hiq"};
	const Lines sword = Run(data, Item(data, "crs"));
	const std::string lead(pd2::corruption_lines::Lead);
	const std::string recipe = "Socket recipe: " + lead + "8Ral" + lead + "0 + " + lead + "8Amn" + lead + "0 + " + lead + ";" +
	                           std::string(pd2rx::upgrade_note::GemGlyph) + lead + "0";
	check("the runes and gem, once for the stacked and the loose rows", sword == Lines {recipe});
	if (sword != Lines {recipe}) {
		Print(sword);
	}
	check("superior too", Run(data, Item(data, "crs", 0, Superior)) == Lines {recipe});
	check("armor by its own row", Run(data, Item(data, "ltp")) == Lines {recipe});
	check("not low quality: no row takes it", Run(data, Item(data, "crs", 0, LowQuality)).empty());
	check("not a base without sockets", Run(data, Item(data, "lbl")).empty());
	check("not with sockets", !Starts(Run(data, Item(data, "crs", 4)), "Socket recipe"));
	Facts f = Item(data, "crs");
	f.mirrored = true;
	check("not mirrored", Run(data, f).empty());
	f = Item(data, "crs");
	f.runeword = true;
	check("not a runeword", Run(data, f).empty());
	std::string changed = Cube();
	changed.replace(changed.find("r11g"), 4, "r08g");
	const Data other = Make(SixSwordWords(), 55, changed);
	const Lines after = Run(other, Item(other, "crs"));
	check("a changed cube row changes the line",
	      !after.empty() && after[0].starts_with("Socket recipe: " + lead + "8Ral" + lead + "0 + " + lead + "8Ral"));
}

static void Brick() {
	const Data data = Make("");
	g_inputs = {"weap,nor,nos", "weap,hiq,nos", "weap,nor,nos", "tors,nor,nos", "weap,nos", "weap,nos,nor", "weap,nos,nor",
	            "weap,nos,hiq", "weap,nos,hiq"};
	const auto note = [](const char* chance) {
		return "Good base to corrupt: " + std::string(chance) + " to become a " + pd2rx::shard::Coloured('9', "Rare");
	};
	const auto base = [&](std::string_view code, int quality = Normal) {
		Facts f = Item(data, std::string(code).c_str(), 0, quality);
		f.ethereal = true;
		f.itemLevel = code == "ssp" ? 85 : code == "7ga" ? 87 : 86;
		return f;
	};
	for (const brick::Pick& pick : brick::Picks) {
		const std::string name(pick.code);
		const Facts f = base(pick.code);
		const Lines out = Run(data, f, pick.classId);
		check(name + ": shows at the limits", !out.empty() && out[0] == note("50%"));
		Facts under = f;
		--under.itemLevel;
		check(name + ": one item level under", !Starts(Run(data, under, pick.classId), "Good base"));
		for (int other = 0; other < Classes; ++other) {
			check(name + ": only its class", other == pick.classId || !Starts(Run(data, f, other), "Good base"));
		}
	}
	check("27 picks", std::size(brick::Picks) == 27);
	check("the two levels: 84 fails on ssp by item level, 85 and 86 on the others by affix level",
	      AffixLevel(84, 1, 0) == 84 && AffixLevel(85, 23, 0) == 74 && AffixLevel(86, 23, 0) == 75 &&
	          AffixLevel(86, 82, 0) == 73 && AffixLevel(87, 82, 0) == 75);
	check("superior too", Starts(Run(data, base("7ga", Superior), 5), "Good base"));
	check("the chance, then the socket recipe", Run(data, base("7ga"), 5).size() == 2);
	check("not a base that was not picked", !Starts(Run(data, base("crs"), 5), "Good base"));
	const auto none = [&](Facts f, const char* what) { check(what, !Starts(Run(data, f, 5), "Good base")); };
	none(base("7ga", LowQuality), "not low quality");
	for (const int quality : {Magic, Set, Rare, Unique, Crafted}) {
		none(base("7ga", quality), "only non-magic");
	}
	Facts f = base("7ga");
	f.ethereal = false;
	none(f, "only ethereal");
	f = base("7ga");
	f.sockets = 3;
	none(f, "not with sockets");
	f = base("7ga");
	f.corruption = 32;
	none(f, "never corrupted");
	f = base("7ga");
	f.corruptor = 600;
	none(f, "not after the Cube's first corruption row");
	f = base("7ga");
	f.runeword = true;
	none(f, "not a runeword");
	f = base("7ga");
	f.mirrored = true;
	none(f, "not mirrored");
	const Data changed = Make("", 55, Cube("250"));
	const Lines after = Run(changed, base("7ga"), 5);
	check("a changed corruption row changes the chance", !after.empty() && after[0] == note("25%"));
}

int main() {
	Fitting();
	SameLevel();
	Required();
	Sockets_();
	Brick();
	std::printf(g_fail == 0 ? "all passed\n" : "%d failed\n", g_fail);
	return g_fail == 0 ? 0 : 1;
}
