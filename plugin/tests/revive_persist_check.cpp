// Host self-check of core-rules/skill/revive_persist.h (BRODIABLO/Diablo#1115).
//   cmake -S plugin -B plugin/build -A x64 && cmake --build plugin/build --config Release --target revive_persist_check
#include "skill/revive_persist.h"

#include <cstdio>
#include <cstring>

int main() {
	using namespace pd2rx::revive::persist;
	int fail = 0;
	const auto check = [&](const char* name, bool ok) { std::printf("%s  %s\n", ok ? "PASS" : "FAIL", name); fail += ok ? 0 : 1; };
	const auto parse = [](const char* text, Kept* out) { return Parse(text, std::strlen(text), out); };

	Kept out[MaxKept] {};
	char buffer[MaxRecordBytes] {};

	// Keep, then restore: three revives round-trip
	const Kept three[] = {{1, 20}, {437, 85}, {0, 1}};
	const size_t written = Serialize(three, 3, buffer, sizeof(buffer));
	check("three revives are written", written == std::strlen("pd2rx-revives 1\n1 20\n437 85\n0 1\n") &&
	                                       std::strcmp(buffer, "pd2rx-revives 1\n1 20\n437 85\n0 1\n") == 0);
	check("and read back as kept", Parse(buffer, written, out) == 3 && out[0].classId == 1 && out[0].level == 20 &&
	                                   out[1].classId == 437 && out[1].level == 85 && out[2].classId == 0 && out[2].level == 1);

	// Nothing to keep: no record
	check("no revives, no record", Serialize(three, 0, buffer, sizeof(buffer)) == 0);
	const Kept invalid[] = {{-1, 5}, {3, 0}};
	check("only invalid revives, no record", Serialize(invalid, 2, buffer, sizeof(buffer)) == 0);
	const Kept mixed[] = {{-1, 5}, {7, 12}};
	check("an invalid revive is left out of the record", Serialize(mixed, 2, buffer, sizeof(buffer)) > 0 &&
	                                                        std::strcmp(buffer, "pd2rx-revives 1\n7 12\n") == 0);
	check("a buffer too small writes no record", Serialize(three, 3, buffer, 20) == 0);

	// A damaged record is ignored
	check("an empty file", Parse("", 0, out) == 0);
	check("a header alone", parse("pd2rx-revives 1\n", out) == 0);
	check("another header", parse("pd2rx-revives 2\n1 20\n", out) == 0);
	check("a truncated line", parse("pd2rx-revives 1\n1 20\n437", out) == 0);
	check("a missing last newline", parse("pd2rx-revives 1\n1 20", out) == 0);
	check("a letter in a number", parse("pd2rx-revives 1\n1x 20\n", out) == 0);
	check("a negative number", parse("pd2rx-revives 1\n-1 20\n", out) == 0);
	check("level 0", parse("pd2rx-revives 1\n1 0\n", out) == 0);
	check("a level over 255", parse("pd2rx-revives 1\n1 256\n", out) == 0);
	check("a class id over 65535", parse("pd2rx-revives 1\n65536 20\n", out) == 0);
	check("an overlong number", parse("pd2rx-revives 1\n000001 20\n", out) == 0);
	check("a leading zero", parse("pd2rx-revives 1\n01 20\n", out) == 0);
	check("CRLF line ends", parse("pd2rx-revives 1\r\n1 20\r\n", out) == 0);
	check("a damaged line after good ones", parse("pd2rx-revives 1\n1 20\n2 30\nzz\n", out) == 0);
	check("a null text", Parse(nullptr, 10, out) == 0);
	{
		char many[MaxRecordBytes] {};
		size_t used = static_cast<size_t>(std::snprintf(many, sizeof(many), "%s\n", Header));
		for (size_t i = 0; i <= MaxKept; ++i) {
			used += static_cast<size_t>(std::snprintf(many + used, sizeof(many) - used, "1 1\n"));
		}
		check("more lines than MaxKept", Parse(many, used, out) == 0);
	}
	{
		char big[MaxRecordBytes + 2] {};
		std::memset(big, '1', sizeof(big) - 1);
		check("a file over MaxRecordBytes", Parse(big, sizeof(big) - 1, out) == 0);
	}

	// Per character: no record for a name a path cannot safely hold
	check("a D2R name is valid", ValidCharacterName("Necro_Test") && ValidCharacterName("ab") && ValidCharacterName("A-b"));
	check("path characters are refused", !ValidCharacterName("..\\x") && !ValidCharacterName("a/b") && !ValidCharacterName("a.b"));
	check("length bounds", !ValidCharacterName("a") && !ValidCharacterName("abcdefghijklmnop") && !ValidCharacterName(nullptr));
	{
		char file[64] {};
		check("the record file sits beside the character", RecordFileName("Necro_Test", file, sizeof(file)) &&
		                                                     std::strcmp(file, "Necro_Test.pd2rx-revives") == 0);
		check("no record file for an unsafe name", !RecordFileName("..\\x", file, sizeof(file)) && !RecordFileName(nullptr, file, sizeof(file)));
		char small[8] {};
		check("no record file in a short buffer", !RecordFileName("Necro_Test", small, sizeof(small)));
	}

	// Capture at leave: a revive counts while it stepped within StaleFrames of the newest step
	check("a revive stepping now is out", StillOut(1000, 1000) && StillOut(1000 - StaleFrames, 1000));
	check("a revive that stopped stepping is not kept", !StillOut(1000 - StaleFrames - 1, 1000));
	check("a frame after the newest is not trusted", !StillOut(1001, 1000));
	check("a revive killed by the leave's teardown is kept", KeptAtLeave(1000, 1000, 1000) && KeptAtLeave(998, 1003, 1000));
	check("a killerless death before the newest step is not kept", !KeptAtLeave(990, 995, 1000));
	check("a living revive stepping now is kept", KeptAtLeave(1000, NotDead, 1000));
	check("a teardown death of a long-stale revive is not kept", !KeptAtLeave(1000 - StaleFrames - 1, 1000, 1000));
	// Revive level 20: 7500 + 19 * 250 = 12250 frames (490 s).
	check("a revive dying at the end of its duration expired", Expired(100, 100 + 12250 - 10, 12250) && Expired(100, 100 + 12250, 12250));
	check("a revive dying before its duration ends did not expire", !Expired(100, 100 + 12250 - ExpiryMargin - 1, 12250));
	check("an unknown lifetime never expires", !Expired(0, 100000, 0));
	{
		struct E { int32_t frame; int32_t diedFrame; int id; };
		E table[4] = {{1000, NotDead, 1}, {990, 995, 2}, {1000 - StaleFrames - 1, NotDead, 3}, {1000, 1000, 4}};
		const size_t left = Prune(table, 4, 1000);
		bool kept1 = false, kept4 = false;
		for (size_t i = 0; i < left; ++i) {
			kept1 = kept1 || table[i].id == 1;
			kept4 = kept4 || table[i].id == 4;
		}
		check("pruning drops dead and stale entries, keeps the living and the teardown deaths", left == 2 && kept1 && kept4);
		E full[3] = {{5, 6, 1}, {7, 8, 2}, {1, NotDead, 3}};
		check("a table of dead entries empties once another revive steps later", Prune(full, 3, 1000) == 0);
	}

	// Revive's pet cap
	check("all come back under the cap", RestoreCount(3, 0, 5) == 3);
	check("the cap cuts the kept list", RestoreCount(6, 0, 4) == 4);
	check("revives already out count against the cap", RestoreCount(3, 2, 4) == 2);
	check("a full cap restores none", RestoreCount(3, 4, 4) == 0 && RestoreCount(3, 6, 4) == 0);
	check("no Revive skill (cap 0) restores none", RestoreCount(3, 0, 0) == 0 && RestoreCount(3, 0, -1) == 0);
	check("a negative current count is treated as 0", RestoreCount(3, -2, 2) == 2);

	std::printf("%s (%d failed)\n", fail == 0 ? "ALL PASS" : "FAILED", fail);
	return fail == 0 ? 0 : 1;
}
