// Host check of common/demonic_reroll.h (BRODIABLO/Diablo#1497): which items a right-clicked Demonic Cube takes, its lines, and
// that the committed cubemain.txt has the rows the ticket lists.
#include "corruption_lines.h"
#include "demonic_reroll.h"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>

using namespace pd2rx::reroll;
namespace lines = pd2::corruption_lines;

static int g_fail = 0;
static void Check(bool ok, const std::string& name) {
	std::printf("%s  %s\n", ok ? "PASS" : "FAIL", name.c_str());
	g_fail += ok ? 0 : 1;
}

static auto L(char code, const std::string& text) -> std::string { return "\xEE\x81\xBE" + std::string(1, code) + text; }

int main(int, char** argv) {
	constexpr int Magic = 4, Set = 5, Rare = 6, Unique = 7;
	const Facts ring {.quality = Unique, .row = true};
	const auto with = [&](auto change) {
		Facts f = ring;
		change(f);
		return Judge(f);
	};
	Check(Judge(ring) == Refusal::None && with([](Facts& f) { f.quality = Set; }) == Refusal::None, "a unique and a set item are taken");
	for (const int quality : {0, 1, 2, 3, Magic, Rare, 8, 9}) {
		Check(with([&](Facts& f) { f.quality = quality; }) == Refusal::Quality, "quality " + std::to_string(quality) + " is refused");
	}
	Check(with([](Facts& f) { f.row = false; }) == Refusal::Never, "a type without a row is refused");
	Check(with([](Facts& f) { f.corrupted = true; }) == Refusal::Corrupted, "a corrupted item is refused");
	Check(with([](Facts& f) { f.mirrored = true; }) == Refusal::Mirrored, "a mirrored item is refused");
	Check(with([](Facts& f) { f.mirrored = f.corrupted = true; }) == Refusal::Mirrored, "mirrored comes first, as in the Cube");
	Check(with([](Facts& f) { f.quality = Rare, f.mirrored = f.corrupted = true; }) == Refusal::Quality, "an unidentified rare does not tell that it is mirrored");
	Check(with([](Facts& f) { f.sockets = f.filled = true; }) == Refusal::NoRoom, "filled sockets need room");
	Check(with([](Facts& f) { f.sockets = f.filled = f.room = true; }) == Refusal::None, "filled sockets with room are taken");
	Check(with([](Facts& f) { f.sockets = true; }) == Refusal::None, "empty sockets need no room");

	const std::string gold = L('4', "Click to reroll this item") + "\n", red = L('1', "Current rolls are lost");
	const std::string bonuses = L('0', "Rerolls its variable bonuses") + "\n", armor = L('0', "Rerolls its variable bonuses, defense is kept") + "\n",
	                  sockets = L('0', "Sockets and socketed items are kept") + "\n";
	Check(TargetText(Refusal::None, ring) == gold + bonuses + red, "the lines of a ring");
	Check(TargetText(Refusal::None, {.quality = Set, .row = true, .armor = true}) == gold + armor + red, "the lines of an armor");
	Check(TargetText(Refusal::None, {.quality = Unique, .row = true, .armor = true, .sockets = true}) == gold + armor + sockets + red, "the lines of a socketed armor");
	const std::pair<Refusal, const char*> refusals[] {{Refusal::Quality, "Needs a unique or set item"},
	                                                  {Refusal::Corrupted, "Corrupted items cannot be rerolled"},
	                                                  {Refusal::Mirrored, "Mirrored items cannot be changed"},
	                                                  {Refusal::Never, "This item cannot be rerolled"},
	                                                  {Refusal::NoRoom, "No room to reroll this item"},
	                                                  {Refusal::Locked, "Unlock this inventory row to use this"}};
	for (const auto& [refusal, text] : refusals) {
		Check(TargetText(refusal, ring) == L('1', text), text);
	}
	Check(Description() == L('5', "Right-click, then click a unique or set item to reroll it"), "the description");
	Check(ArmedText() == L('4', "Now click a unique or set item to reroll") + "\n" + L('0', "Shift + click to keep using it"), "the armed lines");

	std::string cubemain;
	for (auto dir = std::filesystem::absolute(argv[0]).parent_path(); cubemain.empty() && dir != dir.parent_path(); dir = dir.parent_path()) {
		if (std::ifstream in(dir / "files/data/global/excel/cubemain.txt", std::ios::binary); in) {
			std::stringstream s;
			s << in.rdbuf();
			cubemain = s.str();
		}
	}
	const lines::Table table = lines::ParseTable(cubemain);
	const int op = table.Column("op"), count = table.Column("numinputs"), first = table.Column("input 1"), second = table.Column("input 2");
	std::set<std::string> found;
	bool shape = true;
	for (const auto& row : table.rows) {
		bool names = false;
		for (int i = 0; i < 7; ++i) {
			names |= lines::Table::Cell(row, first + i).substr(0, 4) == "imrn";
		}
		if (names) {
			shape &= lines::Table::Cell(row, op) == std::to_string(OpReroll) && lines::Table::Cell(row, count) == "2" && lines::Table::Cell(row, second) == "imrn,qty=1";
			found.emplace(lines::Table::Cell(row, first));
		}
	}
	const std::set<std::string> wanted {"staf,uni", "sshi,uni", "bshi,uni", "misl,uni", "weap,uni", "armo,uni", "amul,uni", "ring,uni",
	                                    "jew,uni",  "cm3,uni",  "cm2,uni",  "cm1,uni",  "weap,set", "armo,set", "amul,set", "ring,set"};
	Check(shape, "every Demonic Cube row is a reroll of one item");
	Check(found == wanted, "the rows take the types the ticket lists, and no other");
	return g_fail == 0 ? 0 : 1;
}
