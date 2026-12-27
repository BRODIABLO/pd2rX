// Host self-check of plugin/common/upgrade_note.h: the pd2rX upgrade note above the tooltip separator, against
// small tables and against the committed pd2rX tables.
#include "upgrade_note.h"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

using namespace pd2rx::upgrade_note;

static int g_pass = 0, g_fail = 0;
#define CHECK(name, cond) do { if (cond) { ++g_pass; std::printf("PASS  %s\n", name); } else { ++g_fail; std::printf("FAIL  %s\n", name); } } while (0)

static std::filesystem::path g_exe;

// The check runs from plugin/build/<config>/: walk up from the executable to the checkout holding files/data.
static auto ReadExcel(const char* name) -> std::string {
	const auto relative = std::filesystem::path("files") / "data" / "global" / "excel" / name;
	std::filesystem::path path;
	for (auto dir = g_exe.parent_path(); !dir.empty() && dir != dir.parent_path(); dir = dir.parent_path()) {
		if (std::filesystem::exists(dir / relative)) {
			path = dir / relative;
			break;
		}
	}
	std::ifstream in(path, std::ios::binary);
	std::stringstream s;
	s << in.rdbuf();
	return s.str();
}

static auto Code(char c) -> std::string {
	return std::string(lines::Lead) + c;
}

int main(int, char** argv) {
	g_exe = std::filesystem::absolute(argv[0]);
	const std::string cube =
	    "description\tenabled\tnuminputs\tinput 1\tinput 2\tinput 3\tinput 4\toutput\n"
	    "off\t0\t4\t\"armo,exc,rar\"\tr18g\tr21g\tgg4a\t\"useitem,mod,eli\"\n"
	    "elite rare armor\t1\t4\t\"armo,exc,rar\"\tr18g\tr21g\tgg4a\t\"useitem,mod,eli\"\n"
	    "reroll\t1\t2\t\"armo,uni\"\timrn\t\t\tusetype,reg\n"
	    "exc unique armor\t1\t4\tarmo,bas,uni\tr07\tr13\tgpw\tuseitem,mod,exc\n";
	const std::string types = "ItemType\tCode\nKo Rune Generic\tr18g\nPul Rune Generic\tr21g\nGeneric P Amethyst\tgg4a\n";
	const std::string misc = "name\tcode\nTal Rune\tr07\nShael Rune\tr13\nPerfect Diamond\tgpw\n";
	const std::string armor = "name\tlevelreq\tcode\tnormcode\tubercode\tultracode\n"
	                          "Plate Mail\t0\tplt\tplt\txlt\tult\nTemplar Coat\t0\txlt\tplt\txlt\tult\nHellforge Plate\t59\tult\tplt\txlt\tult\n";
	const Data d = Parse(cube, types, misc, armor, "name\tlevelreq\tcode\tnormcode\tubercode\tultracode\n");
	CHECK("only enabled useitem rows that raise one tier are read", d.recipes.size() == 2 && d.recipes[0].row == 1 && d.recipes[1].row == 3);
	const std::string ko = Code(GoldCode) + "This Item" + Code(GoldCode) + ", " + Code(OrangeCode) + "Ko" + Code(GoldCode) + ", " +
	                       Code(OrangeCode) + "Pul" + Code(GoldCode) + ", " + Code(';') + std::string(GemGlyph);
	CHECK("type names give runes in orange and a perfect gem as its glyph in its colour", d.recipes[0].ingredients == ko);
	CHECK("item names label the same way", d.recipes[1].ingredients.find(Code('0') + std::string(GemGlyph)) != std::string::npos &&
	                                           d.recipes[1].ingredients.find(Code(OrangeCode) + "Shael") != std::string::npos);
	CHECK("tiers are the row's", d.recipes[0].from == Tier::Exceptional && d.recipes[0].to == Tier::Elite && d.recipes[1].to == Tier::Exceptional);
	Tier tier = Tier::None;
	const Base* target = Target(d, "xlt", &tier, Tier::Elite);
	CHECK("an exceptional base finds its elite base", tier == Tier::Exceptional && target != nullptr && target->levelreq == 59);
	CHECK("an elite base has no elite upgrade", Target(d, "ult", &tier, Tier::Elite) == nullptr && tier == Tier::Elite);
	CHECK("an unknown code has no tier", Target(d, "zzz", &tier, Tier::Elite) == nullptr && tier == Tier::None);

	char buf[1024] = "+2 to All Skills\nbar";
	CHECK("the lines go after the text, header last (drawn on top), ending on the colour before",
	      Add(buf, sizeof(buf), d.recipes[0], 59) &&
	          std::string(buf) == "+2 to All Skills\nbar\n" + ko + "\n" + Code(GoldCode) + "Upgrade: (Req: Lvl:59)" + Code(lines::BlueCode));
	char nl[1024] = "a\n";
	CHECK("a trailing newline stays last", Add(nl, sizeof(nl), d.recipes[0], 1) && std::string(nl).back() == '\n' &&
	                                           std::string(nl).find("a\n" + ko) == 0);
	char small[16] = "abc";
	CHECK("a result that does not fit leaves the text untouched", !Add(small, sizeof(small), d.recipes[0], 1) && std::string(small) == "abc");
	CHECK("a packed code reads as text", CodeText(0x20737377) == "wss" && CodeText(0x746c7578) == "xult");

	// the committed tables
	const std::string c = ReadExcel("cubemain.txt"), t = ReadExcel("itemtypes.txt"), m = ReadExcel("misc.txt"), a = ReadExcel("armor.txt"),
	                  w = ReadExcel("weapons.txt");
	const Data real = Parse(c, t, m, a, w);
	CHECK("pd2rX's upgrade rows are read", real.recipes.size() >= 40);
	bool labelled = true;
	for (const Recipe& r : real.recipes) {
		labelled = labelled && r.ingredients.find(std::string(GemGlyph).substr(0, 3)) != std::string::npos && r.ingredients.find(Code(OrangeCode)) != std::string::npos;
	}
	CHECK("every pd2rX upgrade row names its runes and perfect gem", labelled);
	bool koPul = false;
	for (const Recipe& r : real.recipes) {
		koPul = koPul || r.ingredients == ko;
	}
	CHECK("exceptional rare armor to elite reads Ko, Pul and the amethyst glyph", koPul);
	target = Target(real, "xth", &tier, Tier::Elite);  // Ornate Plate -> Lacquered Plate
	CHECK("Ornate Plate upgrades to a level 62 base", tier == Tier::Exceptional && target != nullptr && target->levelreq == 62);
	target = Target(real, "aqv", &tier, Tier::Exceptional);  // misc.txt quivers, tiers linked by core-rules
	CHECK("a normal arrow quiver upgrades to a level 25 quiver", tier == Tier::Normal && target != nullptr && target->levelreq == 25);
	target = Target(real, "cqv2", &tier, Tier::Elite);
	CHECK("an exceptional bolt quiver upgrades to a level 45 quiver", tier == Tier::Exceptional && target != nullptr && target->levelreq == 45);
	// the "Next:" line needs the target's name (BRODIABLO/Diablo#1540): no name, no line
	target = Target(real, "aqv", &tier, Tier::Exceptional);
	CHECK("an arrow quiver's target has its name and asks no strength or dexterity",
	      target != nullptr && target->namestr == "aqv2" && target->name == "Arrows2" && target->reqstr == 0 && target->reqdex == 0);
	target = Target(real, "cqv2", &tier, Tier::Elite);
	CHECK("a bolt quiver's target has its name and asks no strength or dexterity",
	      target != nullptr && target->namestr == "cqv3" && target->name == "Bolts3" && target->reqstr == 0 && target->reqdex == 0);
	CHECK("an elite quiver has no upgrade", Target(real, "aqv3", &tier, Tier::Elite) == nullptr && tier == Tier::Elite);
	std::printf("\n%d passed, %d failed\n", g_pass, g_fail);
	return g_fail == 0 ? 0 : 1;
}
