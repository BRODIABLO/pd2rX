// Host check of common/larzuk_sockets.h (BRODIABLO/Diablo#1495): the refusals, the tooltip lines, the order of the edit and
// the cost, and each material on every base of the committed tables, for every roll of its cubemain row.
#include "item_notes/sockets.h"
#include "larzuk_sockets.h"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>

using namespace pd2rx::sockets;
namespace lines = pd2::corruption_lines;
namespace notes = pd2rx::item_notes;

static int g_fail = 0;
static void Check(bool ok, const std::string& name) {
	std::printf("%s  %s\n", ok ? "PASS" : "FAIL", name.c_str());
	g_fail += ok ? 0 : 1;
}

static std::filesystem::path g_exe;
static auto Read(const char* name) -> std::string {
	for (auto dir = g_exe.parent_path(); !dir.empty() && dir != dir.parent_path(); dir = dir.parent_path()) {
		if (const auto path = dir / "files/data/global/excel" / name; std::filesystem::exists(path)) {
			std::ifstream in(path, std::ios::binary);
			std::stringstream s;
			s << in.rdbuf();
			return s.str();
		}
	}
	return {};
}

using Types = std::set<std::string, std::less<>>;

// The first row that takes an item of `types` and the material, as the plugin reads it off the compiled records
static auto RowFor(const lines::Table& cube, const Types& types, std::string_view material) -> Row {
	for (const auto& r : cube.rows) {
		const auto cell = [&](const char* name) { return lines::Table::Cell(r, cube.Column(name)); };
		if (lines::Number(cell("enabled")) != 1 || lines::Number(cell("numinputs")) != 2) {
			continue;
		}
		const auto second = notes::Tokens(cell("input 2")), first = notes::Tokens(cell("input 1"));
		if (second.empty() || second[0] != material || first.empty() || types.count(first[0]) == 0) {
			continue;
		}
		if (cell("output") != "useitem" || !cell("op").empty() || cell("mod 1") != "sock" || !cell("mod 2").empty()) {
			return {};
		}
		return {lines::Number(cell("mod 1 min")), lines::Number(cell("mod 1 max"))};
	}
	return {};
}

static auto Line(char colour, const char* text) -> std::string { return Coloured(colour, text); }

int main(int argc, char** argv) {
	g_exe = std::filesystem::absolute(argc > 0 ? argv[0] : ".");
	using pd2rx::shard::Gold, pd2rx::shard::White, pd2rx::shard::Red;
	constexpr char Grey = '5';

	const Row oneHand {1, 2}, twoHand {2, 4}, malus {1, 1};
	const Facts helm {.material = Puzzlebox, .quality = 2, .limit = 3, .width = 2, .height = 2};
	const auto text = [](const Row& row, const Facts& facts) { return TargetText(MakePlan(row, facts), facts.material); };
	const std::string gold = Line(Gold, "Click to add sockets") + "\n";
	Facts f = helm;
	Check(text(oneHand, f) == gold + Line(White, "Adds 1-2 sockets"), "a helm");
	f.limit = 6, f.height = 4;
	Check(text(twoHand, f) == gold + Line(White, "Adds 2-4 sockets"), "a two-handed weapon");
	f.limit = 3;
	Check(text(twoHand, f) == gold + Line(White, "Adds 2-3 sockets"), "a two-handed sword that holds 3");
	f.limit = 2;
	Check(text(twoHand, f) == gold + Line(White, "Adds 2 sockets"), "a two-handed weapon that holds 2");
	f.limit = 1;
	Check(text(oneHand, f) == gold + Line(White, "Adds 1 socket"), "a buckler");
	f = helm, f.width = f.height = 1;
	Check(text(oneHand, f) == gold + Line(White, "Adds 1 socket"), "an item of one inventory cell");
	f = helm, f.material = Malus;
	Check(text(malus, f) == Line(Gold, "Click to add a socket") + "\n" + Line(White, "Adds 1 socket"), "the Malus");
	Check(Description(Puzzlebox) == Line(Grey, "Right-click, then click an item to add sockets"), "the Puzzlebox's description");
	Check(Description(Puzzlepiece) == Description(Puzzlebox), "the Puzzlepiece's description");
	Check(Description(Malus) == Line(Grey, "Right-click, then click an item to add a socket"), "the Malus's description");
	const std::string shift = "\n" + Line(White, "Shift + click to keep using it");
	Check(ArmedText(Puzzlebox, 2) == Line(Gold, "Now click an item to add sockets") + shift, "an armed stack");
	Check(ArmedText(Puzzlepiece, 1) == Line(Gold, "Now click an item to add sockets"), "the last one has no Shift line");
	Check(ArmedText(Malus, 0) == Line(Gold, "Now click an item to add a socket"), "the armed Malus");

	const std::pair<Refusal, const char*> refusals[] {{Refusal::HasSockets, "Already has sockets"},
	                                                  {Refusal::UniqueOrSet, "Does not work with uniques and sets"},
	                                                  {Refusal::Never, "This item cannot have sockets"},
	                                                  {Refusal::Mirrored, "Mirrored items cannot be changed"},
	                                                  {Refusal::Locked, "Unlock this inventory row to use this"}};
	for (const auto& [refusal, line] : refusals) {
		Check(TargetText({refusal}, Puzzlebox) == Line(Red, line), line);
	}
	const auto refused = [&](const Facts& facts) { return MakePlan(oneHand, facts).refusal; };
	f = helm, f.hasSockets = true;
	Check(refused(f) == Refusal::HasSockets, "an item with sockets");
	f.mirrored = true;
	Check(refused(f) == Refusal::Mirrored, "a mirrored item, the Cube's rule");
	for (const int quality : {5, 7}) {
		f = helm, f.quality = quality;
		Check(refused(f) == Refusal::None, "the Puzzlebox takes quality " + std::to_string(quality));
		f.material = Malus;
		Check(refused(f) == Refusal::None, "the Malus takes quality " + std::to_string(quality));
		f.material = Puzzlepiece;
		Check(refused(f) == Refusal::UniqueOrSet, "the Puzzlepiece refuses quality " + std::to_string(quality));
	}
	for (const uint32_t material : {Puzzlebox, Puzzlepiece, Malus}) {
		f = helm, f.material = material, f.throwingPotion = true;
		Check(refused(f) == Refusal::Never, "a throwing potion");
	}
	f = helm, f.limit = 0;
	Check(refused(f) == Refusal::Never, "a base with no sockets");
	Check(MakePlan({}, helm).refusal == Refusal::Never, "an item no row takes");

	Check(CountKnown(false, 1, 0), "the Malus does not stack: its native count of 0 is no refusal");
	Check(CountKnown(true, 5, 5) && !CountKnown(true, 5, 3) && !CountKnown(true, 5, -1), "a stack's count must read back");
	Check(!CountKnown(false, 0, 0), "an item that is not there");
	const std::string adds = TargetText({Refusal::None, 1, 2}, Puzzlebox);
	const std::string repair = pd2rx::shard::Coloured(pd2rx::shard::Red, "Repair this item first");
	Check(CountedText(ReadCount(true, 0, 0), false, adds) == repair, "sockets, quantity 0: repair it first");
	Check(CountedText(ReadCount(true, 1, 1), false, adds) == adds, "sockets, quantity 1: the line");
	Check(CountedText(ReadCount(false, 1, 0), false, adds) == adds, "sockets, an item that does not stack: the line");

	// The sockets come first and are read back: no failure costs a material, and no item changes for nothing. `cap`: what the
	// item takes of the 2 asked for; the SDK's editItem gave a set item 1 and reported a failure.
	std::string calls;
	int has = 0;
	const auto commit = [&](int cap, bool takes, bool clears, bool readable = true) {
		calls.clear(), has = 0;
		return Commit(2, [&](int n) { calls += "a", has = std::min(n, cap); }, [&] { return readable ? has : -1; },
		              [&] { calls += "c", has = clears ? 0 : has; return clears; }, [&] { calls += "t"; return takes; });
	};
	Check(commit(2, true, true) == Outcome::Done && calls == "at" && has == 2, "sockets, then the material");
	Check(commit(0, true, true) == Outcome::NotAdded && calls == "a", "refused sockets use nothing");
	Check(commit(1, true, true) == Outcome::NotAdded && calls == "ac" && has == 0, "a set item that takes 1 of 2: the socket goes, nothing is used");
	Check(commit(1, true, false) == Outcome::Done && calls == "act" && has == 1, "a socket that will not go is paid for");
	Check(commit(2, false, true) == Outcome::NotTaken && calls == "atc" && has == 0, "a material that cannot be taken: the sockets go");
	Check(commit(2, false, false) == Outcome::Free && calls == "atc", "sockets that cannot be undone stay");
	Check(commit(2, true, true, false) == Outcome::NotAdded && calls == "ac" && has == 0, "an item that does not read back uses nothing");

	Check(commit(2, true, false, false) == Outcome::Unknown && calls == "ac" && has == 2, "no read-back and a failed undo is not 'nothing was used', and is not paid for");

	const std::string cubeText = Read("cubemain.txt"), types = Read("itemtypes.txt"), armor = Read("armor.txt"), weapons = Read("weapons.txt"),
	                  misc = Read("misc.txt");  // the tables point into these
	const lines::Table cube = lines::ParseTable(cubeText);
	const notes::Tables tables = notes::ParseTables(types, armor, weapons, misc, Read("charstats.txt"));
	int bases = 0, wrong = 0;
	std::set<std::string> ranges;
	for (const auto& [code, base] : tables.bases) {
		const Types of = notes::TypesOf(tables, code);
		const bool large = of.count("2han") + of.count("bow") + of.count("xbow") != 0;
		const bool takes = of.count("weap") + of.count("helm") + of.count("tors") + of.count("shld") + of.count("misl") != 0 && of.count("tpot") == 0;
		for (const char* name : {"lbox", "lpp", "lmal"}) {
			const Row row = RowFor(cube, of, name);
			const uint32_t material = std::string_view(name) == "lpp" ? Puzzlepiece : std::string_view(name) == "lbox" ? Puzzlebox : Malus;
			const Row want = !takes ? Row {} : material == Malus ? malus : large ? twoHand : oneHand;
			bool ok = of.count("tpot") != 0 || (row.least == want.least && row.most == want.most);
			for (const int level : {1, 25, 26, 40, 41, 99}) {
				const Facts facts {.material = material, .quality = 2, .throwingPotion = of.count("tpot") != 0,
				                   .limit = notes::MaxSockets(tables, code, level), .width = base.width, .height = base.height};
				const Plan plan = MakePlan(row, facts);
				if (!takes || facts.limit == 0) {
					ok &= plan.refusal == Refusal::Never;
					continue;
				}
				std::set<int> added;
				for (int roll = row.least; roll <= row.most; ++roll) {
					added.insert(Added(roll, facts));
				}
				ok &= plan.refusal == Refusal::None && *added.begin() == plan.least && *added.rbegin() == plan.most && plan.most <= facts.limit &&
				      static_cast<int>(added.size()) == plan.most - plan.least + 1;
				ranges.insert(std::to_string(plan.least) + "-" + std::to_string(plan.most));
			}
			if (!ok) {
				++wrong;
				std::printf("      wrong: %s %s row %d-%d\n", code.c_str(), name, row.least, row.most);
			}
		}
		bases += takes ? 1 : 0;
	}
	std::string seen;
	for (const auto& range : ranges) {
		seen += " " + range;
	}
	Check(bases > 300 && wrong == 0, "every material on every base: its row's roll, inside the range shown (" + std::to_string(bases) + " bases, ranges" + seen + ")");
	Check(ranges == std::set<std::string> {"1-1", "1-2", "2-2", "2-3", "2-4"}, "every range is one the ticket names, or 2 for a base that holds 2");
	const auto range = [&](const char* code, const char* material, int level) {
		const auto& base = tables.bases.at(code);
		const Facts facts {.quality = 2, .limit = notes::MaxSockets(tables, code, level), .width = base.width, .height = base.height};
		const Plan plan = MakePlan(RowFor(cube, notes::TypesOf(tables, code), material), facts);
		return std::to_string(plan.least) + "-" + std::to_string(plan.most);
	};
	Check(range("2hs", "lbox", 99) == "2-3", "the Two-Handed Sword gives 2-3");
	Check(range("buc", "lbox", 99) == "1-1", "the Buckler gives 1");
	Check(range("aqv", "lpp", 99) == "1-1", "arrows give 1");
	std::printf("%d failure(s)\n", g_fail);
	return g_fail != 0;
}
