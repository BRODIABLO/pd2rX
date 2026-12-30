// Host self-check of the item notes of BRODIABLO/Diablo#1540: skill totals, craft level, boss checklist, weapon swap and
// the upgrade note's strength, dexterity and next base, at each limit and just past it, on the committed tables.
#include "item_note_colours.h"
#include "item_notes/notes.h"

#include <cstdio>
#include <fstream>
#include <sstream>

using namespace pd2rx::item_notes;
namespace note = pd2rx::upgrade_note;

static int g_fail = 0;
static void check(const std::string& name, bool ok) {
	if (!ok) {
		std::printf("FAIL  %s\n", name.c_str());
		++g_fail;
	}
}

static auto Read(const char* name) -> std::string {
	std::ifstream in(std::string(PD2RX_EXCEL_DIR) + "/" + name, std::ios::binary);
	std::stringstream s;
	s << in.rdbuf();
	return s.str();
}

static auto Names(const std::string& key, void*) -> std::string {
	if (key == "StrSklTabItem8") {
		return "%+d to Curses";
	}
	return key == "StrSklTabItem7" ? "%+d to Poison and Bone Skills" : std::string {};
}

static SkillData g_skills;

static auto SkillId(const char* name, int classId) -> int {
	for (const ClassSkill& k : g_skills.skills) {
		if (k.classId == classId && k.fallback == name) {
			return k.id;
		}
	}
	return -1;
}

static void Totals() {
	const Strings strings {Names, nullptr};
	const int spear = SkillId("Bone Spear", 2), attract = SkillId("Attract", 2);
	check("necromancer skills are read", spear == 84 && attract == 86);
	Facts f;
	f.stats.classSkills[2] = 2;
	f.singleSkills[spear] = 3;
	f.singleSkills[attract] = 2;
	check("class and single add up, highest first", TotalLine(g_skills, f, 2, strings) == "Total: +5 Bone Spear, +4 Attract");
	f.singleSkills[attract] = 1;
	check("three is under the floor", TotalLine(g_skills, f, 2, strings) == "Total: +5 Bone Spear");
	check("another class gains nothing", TotalLine(g_skills, f, 3, strings).empty());
	check("no class, no line", TotalLine(g_skills, f, -1, strings).empty());
	Facts one;
	one.singleSkills[spear] = 6;
	check("one bonus has nothing to add up", TotalLine(g_skills, one, 2, strings).empty());
	Facts tab;
	tab.stats.allSkills = 1;
	tab.stats.tabSkills[2 * 8 + 1] = 3;
	check("a whole tab is named once", TotalLine(g_skills, tab, 2, strings) == "Total: +4 Poison and Bone skills");
	tab.singleSkills[spear] = 2;
	const std::string split = TotalLine(g_skills, tab, 2, strings);
	check("a tab with unequal totals names skills, three of them", split.rfind("Total: +6 Bone Spear, +4 ", 0) == 0 &&
	                                                                  std::count(split.begin(), split.end(), '+') == 3);
	Facts grant;
	const int teleport = SkillId("Teleport", 1);
	grant.stats.allSkills = 1;
	grant.grantedSkills[teleport] = 3;
	check("another class's granted skill takes all skills", TotalLine(g_skills, grant, 2, strings) == "Total: +4 Teleport");
	Facts capped;
	capped.stats.allSkills = 1;
	capped.grantedSkills[spear] = 5;
	check("an own granted skill counts 3 at most", TotalLine(g_skills, capped, 2, strings) == "Total: +4 Bone Spear");
	Facts fire;
	fire.stats.allSkills = 3;
	fire.elementSkills[1] = 1;
	check("element bonuses add to their element's skills", TotalLine(g_skills, fire, 1, strings).find("+4 ") != std::string::npos);
	Facts warlock;
	warlock.stats.allSkills = 2;
	warlock.stats.classSkills[7] = 2;
	check("the warlock has totals", !TotalLine(g_skills, warlock, 7, strings).empty());
	check("tab name", TabName("%+d to Javelin and Spear Skills") == "Javelin and Spear skills");
	check("a tab the game names without the word gets none", TabName("%+d to Curses") == "Curses" &&
	                                                            TabName("%+d to Warcries") == "Warcries" &&
	                                                            TabName("%+d to Offensive Auras") == "Offensive Auras" &&
	                                                            TabName("+%d to Demon Skills") == "Demon skills");
	Facts curses;
	curses.stats.allSkills = 1;
	curses.stats.tabSkills[2 * 8 + 0] = 3;
	check("a whole curses tab reads as the game names it", TotalLine(g_skills, curses, 2, strings) == "Total: +4 Curses");

	// each skill needs two bonuses of its own, two bonuses somewhere on the item are not enough
	Facts apart;
	apart.singleSkills[spear] = 6;
	apart.singleSkills[attract] = 4;
	check("two unrelated bonuses are no totals", TotalLine(g_skills, apart, 2, strings).empty());
	Facts lone;
	lone.stats.tabSkills[2 * 8 + 1] = 4;
	lone.singleSkills[attract] = 1;
	check("a tab raised by its bonus alone is no total", TotalLine(g_skills, lone, 2, strings).empty());
	Facts granted;
	granted.grantedSkills[teleport] = 4;
	granted.singleSkills[spear] = 1;
	check("a lone granted skill is no total", TotalLine(g_skills, granted, 2, strings).empty());
	Facts mixed;
	mixed.stats.classSkills[2] = 2;
	mixed.singleSkills[spear] = 3;
	mixed.grantedSkills[teleport] = 6;
	check("a real total stands alone beside a single bonus", TotalLine(g_skills, mixed, 2, strings) == "Total: +5 Bone Spear");
}

static auto Typed(const char* code, std::initializer_list<const char*> types) -> Facts {
	Facts f;
	f.code = code;
	f.identified = true;
	f.quality = Magic;
	for (const char* t : types) {
		f.types.insert(t);
	}
	return f;
}

static void CraftLevel() {
	check("amulets want 90, rings 76, circlets none",
	      WantedAffixLevel(Typed("amu", {"amul"})) == 90 && WantedAffixLevel(Typed("rin", {"ring"})) == 76 &&
	          WantedAffixLevel(Typed("ci3", {"circ", "helm"})) == 0);
	// Erazure-Main.filter at dd84bfbde: `clb 9cl spc 9sp` 50, TMACE (item type mace) 75, every other MACE 56
	check("claws and four named clubs want 50", WantedAffixLevel(Typed("9tw", {"h2h"})) == 50 &&
	                                                WantedAffixLevel(Typed("clb", {"club", "blun"})) == 50 &&
	                                                WantedAffixLevel(Typed("9sp", {"club", "blun"})) == 50);
	check("other clubs and hammers want 56", WantedAffixLevel(Typed("7cl", {"club", "blun"})) == 56 &&
	                                             WantedAffixLevel(Typed("7sp", {"club", "blun"})) == 56 &&
	                                             WantedAffixLevel(Typed("whm", {"hamm", "blun"})) == 56 &&
	                                             WantedAffixLevel(Typed("7gm", {"hamm", "blun"})) == 56);
	check("maces want 75", WantedAffixLevel(Typed("mac", {"mace", "blun"})) == 75 &&
	                           WantedAffixLevel(Typed("7fl", {"mace", "blun"})) == 75);
	check("amazon javelins 75, other javelins 56", WantedAffixLevel(Typed("am5", {"ajav", "jave"})) == 75 &&
	                                                  WantedAffixLevel(Typed("jav", {"jave"})) == 56);
	// an item level 87 amulet crafted at 50/50: level L gives L/2 + 43
	const int level = CraftLevelFor(0, 50, 50, 87, 1, 0, 60, 90);
	const auto alvl = [](int character) { return AffixLevel(OutputItemLevel(0, 50, 50, character, 87), 1, 0); };
	check("the shown level reaches the affix level and one level lower does not", level > 60 && alvl(level) >= 90 && alvl(level - 1) < 90);
	check("no line once the craft is there", CraftLevelFor(0, 50, 50, 87, 1, 0, level, 90) == 0);
	check("no line when no level reaches it", CraftLevelFor(0, 50, 50, 10, 1, 0, 60, 90) == 0);
}

static void Boss() {
	check("Voidstone, easiest tier", BossChecklist("rtma", 0) == std::vector<std::string> {"Advised for Rathma:",
	      "Resistances: 34% above the cap", "Poison length reduction: 175%", "Maximum resistances: 80% fire, 80% cold, 90% poison"});
	check("Voidstone, hardest tier", BossChecklist("rtma", 2)[1] == "Resistances: 42% above the cap");
	check("Vision of Terror tiers", BossChecklist("dcma", 0)[1] == "Maximum fire resistance: 85%" &&
	                                    BossChecklist("dcma", 1)[2] == "Physical damage reduction: 50%");
	check("Shadow of Hatred tiers", BossChecklist("luca", 1)[1] == "Lightning absorb: 0-5%" &&
	                                    BossChecklist("luca", 2)[1] == "Lightning absorb: 5-10%");
	for (const char* code : {"ubtm", "uba", "dcbl", "rtmo", "lucb", "rin"}) {
		check(std::string("no list: ") + code, BossChecklist(code, 0).empty());
	}
	for (const char* code : {"rtma", "dcma", "luca"}) {
		for (const std::string& line : BossChecklist(code, 0)) {
			check("colour rule: " + line, note_colours::Keeps(line));
		}
	}
}

static void Swap() {
	const auto item = [](const char* type, int skill, int bonus) {
		Facts f = Typed("x", {type});
		f.singleSkills[skill] = bonus;
		return f;
	};
	const auto at = [](const Facts& f, int classId, int level) { return SwapLine(f, {classId, level, 0}); };
	struct Case {
		const char* type;
		int classId, skill, bonus, below;
	};
	const Case cases[] = {{"scep", 3, 123, 2, 40}, {"scep", 3, 122, 2, 40}, {"scep", 3, 115, 1, 20}, {"scep", 3, 115, 2, 25},
	                      {"scep", 3, 115, 3, 30}, {"scep", 3, 109, 1, 15}, {"scep", 3, 109, 2, 20}, {"scep", 3, 109, 3, 25},
	                      {"scep", 3, 120, 1, 25}, {"scep", 3, 120, 2, 30}, {"scep", 3, 120, 3, 30}, {"wand", 2, 83, 1, 25},
	                      {"head", 2, 83, 3, 25}, {"staf", 1, 40, 2, 10}, {"orb", 1, 40, 3, 30}, {"staf", 1, 52, 2, 25},
	                      {"orb", 1, 52, 3, 30}};
	for (const Case& c : cases) {
		const Facts f = item(c.type, c.skill, c.bonus);
		const std::string what = std::string(c.type) + " skill " + std::to_string(c.skill) + " +" + std::to_string(c.bonus);
		check(what + " shows one level under its limit", !at(f, c.classId, c.below - 1).empty());
		check(what + " not one level later", at(f, c.classId, c.below).empty());
		check(what + " not for another class", at(f, c.classId == 3 ? 1 : 3, 1).empty());
		Facts rare = f;
		rare.quality = Rare;
		check(what + " not on a rare", at(rare, c.classId, 1).empty());
		Facts word = f;
		word.runeword = true;
		check(what + " not on a runeword", at(word, c.classId, 1).empty());
	}
	check("Conviction +1 is too little", at(item("scep", 123, 1), 3, 1).empty());
	check("Cold Enchant +1 is too little", at(item("staf", 40, 1), 1, 1).empty());
	Facts other = item("staf", 40, 3);
	other.stats.tabSkills[1 * 8 + 0] = 1;
	check("another tab's bonus is no matter", !at(other, 1, 1).empty());
	other.stats.tabSkills[1 * 8 + 2] = 1;
	check("the cold tab's bonus is", at(other, 1, 1).empty());
	Facts all = item("staf", 52, 3);
	all.stats.allSkills = 1;
	check("all skills is", at(all, 1, 1).empty());
	check("the line", at(item("wand", 83, 1), 2, 1) == "Weapon swap: Desecrate, creates corpses");
}

static void UpgradeNoteText(const note::Data& data) {
	note::Tier tier = note::Tier::None;
	const note::Base* next = note::Target(data, "xrs", &tier, note::Tier::Elite);
	check("an exceptional base names the elite one with its requirements",
	      next != nullptr && !next->name.empty() && next->reqstr > 0);
	check("requirement", note::Requirement(100, 0, false) == 100 && note::Requirement(100, -30, false) == 70 &&
	                         note::Requirement(100, 0, true) == 90 && note::Requirement(100, -30, true) == 60 &&
	                         note::Requirement(0, -30, true) == 0 && note::Requirement(8, 0, true) == 0);
	const auto c = [](char code) { return std::string(pd2::corruption_lines::Lead) + code; };
	const std::string header = c('4') + "Upgrade: (Req: Lvl:66)" + c('3');
	const std::string above = "+1 Life\n" + c('4') + "This Item, x\n", below = "\n" + c('4') + "----";
	const std::string bottomUp = above + header + below;
	const std::string out = note::Extend(bottomUp, 150, 80, "Sacred Armor");
	check("bottom-up: the next base sits between the recipe and the header",
	      out == above + c('4') + "Next: " + c('0') + "Sacred Armor\n" + c('4') + "Upgrade: (Req: Lvl:66 Str:150 Dex:80)" + c('3') + below);
	check("no dexterity, none shown", note::Extend(bottomUp, 150, 0, "x").find(" Str:150)") != std::string::npos);
	check("no upgrade note, no change", note::Extend("+1 Life\n", 1, 1, "x").empty());
}

int main() {
	g_skills = ParseSkillData(Read("skills.txt"), Read("skilldesc.txt"), Read("charstats.txt"));
	check("eight classes of tabs", g_skills.tabKeys.size() == 24 && g_skills.tabKeys[2 * 3 + 1] == "StrSklTabItem7");
	Totals();
	CraftLevel();
	Boss();
	Swap();
	UpgradeNoteText(note::Parse(Read("cubemain.txt"), Read("itemtypes.txt"), Read("misc.txt"), Read("armor.txt"), Read("weapons.txt")));
	std::printf("%s\n", g_fail == 0 ? "ALL PASS" : "FAILURES");
	return g_fail == 0 ? 0 : 1;
}
