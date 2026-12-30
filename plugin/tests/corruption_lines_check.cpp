// Host self-check of plugin/common/corruption_lines.h: corruption markers (#2070).
#include "corruption_lines.h"

#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

using namespace pd2::corruption_lines;

static int g_pass = 0, g_fail = 0;
#define CHECK(name, cond) do { if (cond) { ++g_pass; std::printf("PASS  %s\n", name); } else { ++g_fail; std::printf("FAIL  %s\n", name); } } while (0)

static auto Marked(const std::string& with, const std::string& lower, const std::string& higher, size_t size = 1024) -> std::string {
	char buf[1024] = {};
	std::snprintf(buf, sizeof(buf), "%s", with.c_str());
	Mark(buf, size, lower, higher);
	return buf;
}

// BRODIABLO/Diablo#2061: against the committed cubemain.txt, which rows still name a corrupted item's outcome
// The check runs from plugin/build/<config>/: walk up from the executable to the checkout holding files/data.
static void RemovedRollRows(const std::filesystem::path& exe) {
	std::filesystem::path path;
	for (auto dir = exe.parent_path(); dir != dir.parent_path(); dir = dir.parent_path()) {
		if (std::filesystem::exists(dir / "files/data/global/excel/cubemain.txt")) {
			path = dir / "files/data/global/excel/cubemain.txt";
			break;
		}
	}
	std::ifstream file(path, std::ios::binary);
	const std::string text {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
	const Table t = ParseTable(text);
	const std::vector<int32_t> removed = RemovedRolls(text);
	CHECK("cubemain.txt is read", !t.rows.empty() && removed.size() == t.rows.size());
	if (t.rows.empty()) {
		return;
	}
	const int enabled = t.Column("enabled"), value = t.Column("value"), input = t.Column("input 1"), stat = t.Column("mod 3");
	// what the plugin sees: the compiled row has 0 for a written 0 and for a blank cell
	const auto names = [&](size_t i) {
		return NamesOutcome(Number(Table::Cell(t.rows[i], enabled)), Number(Table::Cell(t.rows[i], value)), removed, i);
	};
	const auto find = [&](std::string_view in, std::string_view prop) {
		for (size_t i = 0; i < t.rows.size(); ++i) {
			if (Table::Cell(t.rows[i], input).find(in) != std::string_view::npos && Table::Cell(t.rows[i], stat) == prop) {
				return i;
			}
		}
		return t.rows.size() - 1;
	};
	int off = 0;
	for (const int32_t v : removed) {
		off += v != 0;
	}
	CHECK("the removed rolls are the 49 rows of #2061 and no other", off == 49);
	const size_t gone = find("weap,nos", "heal-kill"), stays = find("weap,nos", "mana-kill"), pd2Off = find("thro", "heal-kill");
	CHECK("a removed roll still names its outcome: an old item's line is marked",
	      Table::Cell(t.rows[gone], enabled) == "0" && names(gone));
	CHECK("a roll that stays names its outcome", Table::Cell(t.rows[stays], enabled) == "1" && names(stays));
	CHECK("a row PD2 had already switched off names nothing",
	      Table::Cell(t.rows[pd2Off], enabled) != "1" && Number(Table::Cell(t.rows[pd2Off], value)) != 0 && !names(pd2Off));
	CHECK("another value at that row is not the removed roll", !NamesOutcome(0, removed[gone] + 1, removed, gone));
	CHECK("no table read: only enabled rows name", !NamesOutcome(0, removed[gone], {}, gone) && NamesOutcome(1, 0, {}, gone));
}

int main(int argc, char** argv) {
	RemovedRollRows(std::filesystem::absolute(argc > 0 ? argv[0] : "."));
	const std::string red = std::string(Lead) + RedCode, blue = std::string(Lead) + BlueCode;
	const auto r = [&](const char* line) { return red + line + blue; };
	CHECK("only the changed line is red, the others stay as they are",
	      Marked("+20% Faster Cast Rate\n+240% Enhanced Damage\n+10 to Strength",
	             "+20% Faster Cast Rate\n+200% Enhanced Damage\n+10 to Strength",
	             "+20% Faster Cast Rate\n+280% Enhanced Damage\n+10 to Strength") ==
	          "+20% Faster Cast Rate\n" + r("+240% Enhanced Damage") + "\n+10 to Strength");
	CHECK("the item's own affix merged with the corruption's roll: the whole line is red",
	      Marked("+8 Life after each Kill", "+5 Life after each Kill", "+11 Life after each Kill") == r("+8 Life after each Kill"));
	CHECK("an added line is red", Marked("a\nb", "a", "a\nc") == "a\n" + r("b"));
	CHECK("a line the corruption did not touch is never red, also when it repeats",
	      Marked("x\nx\ny", "x\nx\ny", "x\nx\ny") == "x\nx\ny");
	CHECK("an equal line counts once", Marked("x\nx", "x", "x\nz") == "x\n" + r("x"));
	CHECK("a group line split by the corruption: only its own line is red",
	      Marked("Fire Resist +30%\nCold Resist +20%\nLightning Resist +20%\nPoison Resist +20%", "All Resistances +20",
	             "Fire Resist +40%\nCold Resist +20%\nLightning Resist +20%\nPoison Resist +20%") ==
	          r("Fire Resist +30%") + "\nCold Resist +20%\nLightning Resist +20%\nPoison Resist +20%");
	CHECK("a group line the corruption completed is red",
	      Marked("All Resistances +30", "Fire Resist +20%\nCold Resist +30%\nLightning Resist +30%\nPoison Resist +30%",
	             "Fire Resist +40%\nCold Resist +30%\nLightning Resist +30%\nPoison Resist +30%") == r("All Resistances +30"));
	CHECK("every line the corruption changed is red (res-all on an item with its own fire resist)",
	      Marked("Fire Resist +30%\nCold Resist +10%", "Fire Resist +20%", "Fire Resist +40%\nCold Resist +20%") ==
	          r("Fire Resist +30%") + "\n" + r("Cold Resist +10%"));
	CHECK("empty lines and the trailing newline stay", Marked("a\n\nb\n", "a\n\n\n", "a\n\nc\n") == "a\n\n" + r("b") + "\n");
	CHECK("no room: left untouched", Marked("a\nb", "a", "a", 8) == "a\nb");
	CHECK("nothing differs: left untouched", Marked("a\nb", "b\na", "a\nb") == "a\nb");
	CHECK("a line with no number the corruption added is red (Cannot Be Frozen)",
	      Marked("a\nCannot Be Frozen", "a", "a") == "a\n" + r("Cannot Be Frozen"));
	const std::string gold = std::string(Lead) + ';';
	CHECK("a red line ends on the colour before it, not always blue",
	      Marked("a" + gold + "\nb", "a" + gold, "a" + gold) == "a" + gold + "\n" + red + "b" + gold);
	{
		char buf[64] = "a\nSocketed (2)\n";
		const size_t from = 2;
		CHECK("MarkTail: the appended line is red, its newline stays",
		      MarkTail(buf, sizeof(buf), from) && std::string(buf) == "a\n" + r("Socketed (2)") + "\n");
		char eth[96] = "a\nEthereal (Cannot be Repaired), Socketed (2)\n";
		CHECK("MarkTail from mid-line: only the Socketed part of the ethereal line is red",
		      MarkTail(eth, sizeof(eth), 33) && std::string(eth) == "a\nEthereal (Cannot be Repaired), " + r("Socketed (2)") + "\n");
		CHECK("MarkTail: nothing appended, untouched", !MarkTail(buf, sizeof(buf), strlen(buf)));
		// the SDK's Sockets line alone (BRODIABLO/Diablo#1596)
		const auto sockets = [](const std::string& text, size_t size = 128) {
			char line[128] = {};
			std::snprintf(line, sizeof(line), "%s", text.c_str());
			return MarkSockets(line, size) ? std::string(line) : "untouched: " + std::string(line);
		};
		CHECK("MarkSockets: the whole Socketed line is red", sockets("Socketed (2)") == r("Socketed (2)"));
		CHECK("MarkSockets: only the Socketed part of the ethereal line is red",
		      sockets("Ethereal (Cannot be Repaired), Socketed (2)\n") == "Ethereal (Cannot be Repaired), " + r("Socketed (2)") + "\n");
		CHECK("MarkSockets: the line's own colour code does not undo the red, and holds after it",
		      sockets(gold + "Socketed (2)") == gold + red + "Socketed (2)" + gold);
		CHECK("MarkSockets: no room, untouched", sockets("Socketed (2)", 16) == "untouched: Socketed (2)");
		char small[12] = "a\nSocketed\n";  // 11 bytes and its terminator: no room for the colour codes
		CHECK("MarkTail: no room, untouched", !MarkTail(small, sizeof(small), 2) && std::string(small) == "a\nSocketed\n");
	}
	const Table t = ParseTable("\xEF\xBB\xBF" "code\tfunc1\tstat1\r\nres-all\t1\tfireresist\r\n\r\ndmg%\t7\t\r\n");
	CHECK("table: header without BOM, blank lines skipped", t.Column("code") == 0 && t.Column("stat1") == 2 && t.rows.size() == 2);
	CHECK("table: cells", Table::Cell(t.rows[0], 2) == "fireresist" && Table::Cell(t.rows[1], 2).empty() && Table::Cell(t.rows[1], 9).empty());
	CHECK("numbers", Number("413") == 413 && Number("-25") == -25 && Number("") == 0);
	std::printf("%d passed, %d failed\n", g_pass, g_fail);
	return g_fail == 0 ? 0 : 1;
}
