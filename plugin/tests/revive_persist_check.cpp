// Host self-check of core-rules/skill/revive_persist.h (BRODIABLO/Diablo#1115, elite part #1116).
//   cmake -S plugin -B plugin/build -A x64 && cmake --build plugin/build --config Release --target revive_persist_check
#include "skill/revive_persist.h"

#include <cstdio>
#include <cstring>
#include <initializer_list>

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
	check("three revives are written", written == std::strlen("pd2rx-revives 2\n1 20\n437 85\n0 1\n") &&
	                                       std::strcmp(buffer, "pd2rx-revives 2\n1 20\n437 85\n0 1\n") == 0);
	check("and read back as kept", Parse(buffer, written, out) == 3 && out[0].classId == 1 && out[0].level == 20 &&
	                                   out[1].classId == 437 && out[1].level == 85 && out[2].classId == 0 && out[2].level == 1);

	// Nothing to keep: no record
	check("no revives, no record", Serialize(three, 0, buffer, sizeof(buffer)) == 0);
	const Kept invalid[] = {{-1, 5}, {3, 0}};
	check("only invalid revives, no record", Serialize(invalid, 2, buffer, sizeof(buffer)) == 0);
	const Kept mixed[] = {{-1, 5}, {7, 12}};
	check("an invalid revive is left out of the record", Serialize(mixed, 2, buffer, sizeof(buffer)) > 0 &&
	                                                        std::strcmp(buffer, "pd2rx-revives 2\n7 12\n") == 0);
	check("a buffer too small writes no record", Serialize(three, 3, buffer, 20) == 0);

	// A damaged record is ignored
	check("an empty file", Parse("", 0, out) == 0);
	check("a header alone", parse("pd2rx-revives 1\n", out) == 0);
	check("another header", parse("pd2rx-revives 3\n1 20\n", out) == 0);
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

	// A TCP/IP guest, asked while it plays (BRODIABLO/Diablo#1336)
	check("a stepping guest revive is out", OutNow(1000, NotDead, 1000, 1005));
	check("a guest's revives wait with it", OutNow(1000, NotDead, 1000, 9000));
	check("the teardown of a leaving guest keeps them", OutNow(1000, 1004, 1000, 1004) && OutNow(1000, 1004, 1000, 1004 + GoneAfter));
	check("a guest still there after it: the revive is gone", !OutNow(1000, 1004, 1000, 1005 + GoneAfter));
	check("a killerless death before the others' next step is gone at once", !OutNow(1000, 1004, 1010, 1010));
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
		E boxed[4] = {{1000, NotDead, 1}, {700, NotDead, 2}, {700, NotDead, 3}, {700, 990, 4}};
		SeeAlive(boxed, 4, 1000, [](const E& entry) { return entry.id != 3; });  // 3 is no longer in the game
		check("a revive that cannot step but is still in the game stays, a vanished or dead one does not",
		      Prune(boxed, 4, 1000) == 2 && boxed[0].id == 1 && boxed[1].id == 2 && boxed[1].frame == 1000);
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

	// No free spot at the join (BRODIABLO/Diablo#1687)
	check("held revives stay while the cap has a place for them", HeldStay(2, 6, 8) == 2 && HeldStay(2, 7, 8) == 1 && HeldStay(2, 8, 8) == 0);
	check("a cap of 0 now drops no held revive", HeldStay(2, 0, 0) == 2);
	{
		// The other weapon lowers the cap for a moment: 12, 6, 12, with 4 out and 8 that wait
		size_t held = 8;
		int32_t highest = 0;
		bool all = true;
		for (const int32_t cap : {12, 6, 12}) {
			highest = HighestCap(highest, cap);
			held = HeldStay(held, 4, highest);
			all = all && held == 8;
		}
		check("a weapon swap and back keeps the held revives", all);
		check("one is placed under the cap of now only", RestoreCount(1, 5, 6) == 1 && RestoreCount(1, 6, 6) == 0 && RestoreCount(1, 6, 12) == 1);
		check("new revives still take the place of held ones", HeldStay(8, 7, highest) == 5 && HeldStay(8, 12, highest) == 0);
	}
	{
		Retry retry {.last = 100};
		check("the next search is RetryFrames later", !RetryDue(retry, 100 + RetryFrames - 1) && RetryDue(retry, 100 + RetryFrames));
		int searches = 0, ends = 0;
		for (int32_t frame = 101; frame < 100 + 100 * MaxRetries * RetryFrames; ++frame) {
			if (RetryDue(retry, frame)) {
				++searches;
				ends += RetryEnds(retry, frame, false) ? 1 : 0;
			}
		}
		check("searches end after MaxRetries, and it is said once", searches == MaxRetries && ends == 1);
		Retry lucky {.last = 0};
		check("a found spot is no failed search", !RetryEnds(lucky, 50, true) && lucky.failed == 0 && lucky.last == 50);
	}

	// Elite revives (#1116): type, name, umods and aura round-trip beside a plain revive
	{
		Kept elites[3] {};
		elites[0] = {437, 85, {0x0008, 1234, 0, {5, 9, 30}, 543, 13}};  // unique, Aura Enchanted with Mon Holy Shock 13
		elites[1] = {1, 20, {}};                                        // a plain revive
		elites[2] = {21, 40, {0x0005, 77, 0, {36}, 0, 0}};              // champion, no aura
		const size_t length = Serialize(elites, 3, buffer, sizeof(buffer));
		const char* expected = "pd2rx-revives 2\n437 85 e 8 1234 0 5-9-30 543 13\n1 20\n21 40 e 5 77 0 36 0 0\n";
		check("an elite record is written with its elite part", length == std::strlen(expected) && std::strcmp(buffer, expected) == 0);
		const size_t back = Parse(buffer, length, out);
		const Elite& unique = out[0].elite;
		check("the elite type, name seed and umods read back", back == 3 && unique.typeFlags == 8 && unique.nameSeed == 1234 &&
		                                                          unique.superUnique == 0 && UModCount(unique) == 3 && unique.umods[0] == 5 &&
		                                                          unique.umods[1] == 9 && unique.umods[2] == 30);
		check("the Aura Enchanted aura and its level read back", unique.auraSkill == 543 && unique.auraLevel == 13 &&
		                                                             HasUMod(unique, AuraEnchanted));
		check("a plain line beside elites stays plain", back == 3 && !IsElite(out[1].elite) && out[1].classId == 1);
		check("a champion without aura reads back", back == 3 && out[2].elite.typeFlags == 5 && UModCount(out[2].elite) == 1 &&
		                                               out[2].elite.auraSkill == 0);
		check("a superunique keeps its row", parse("pd2rx-revives 2\n300 30 e 2 9 37 30-17 542 5\n", out) == 1 &&
		                                         out[0].elite.superUnique == 37 && out[0].elite.auraSkill == 542);
		check("an elite with no umods writes 0", parse("pd2rx-revives 2\n300 30 e 4 9 0 0 0 0\n", out) == 1 &&
		                                             UModCount(out[0].elite) == 0);
	}
	// The remake leaves off the Revive's own last umod 21, which the raising Revive appends again
	{
		const Elite revived {0x0009, 1, 0, {30, 21}, 548, 1};
		const Elite earlier21 {0x0008, 1, 0, {21, 5, 21}, 0, 0};
		const Elite no21 {0x0008, 1, 0, {5, 9}, 0, 0};
		check("a kept revive's last umod 21 is not remade", RemadeUModCount(revived) == 1);
		check("only the last umod 21 is left off", RemadeUModCount(earlier21) == 2);
		check("a list without a last 21 is remade whole", RemadeUModCount(no21) == 2 && RemadeUModCount(Elite {}) == 0);
	}
	check("a version 1 record still loads", parse("pd2rx-revives 1\n1 20\n437 85\n", out) == 2 && !IsElite(out[0].elite));
	check("a version 1 record with an elite part is damaged", parse("pd2rx-revives 1\n437 85 e 8 1 0 5 0 0\n", out) == 0);
	check("an elite part without the type flag is damaged", parse("pd2rx-revives 2\n437 85 e 1 1 0 5 0 0\n", out) == 0);
	check("an aura without Aura Enchanted is damaged", parse("pd2rx-revives 2\n437 85 e 8 1 0 5-9 543 13\n", out) == 0);
	check("an aura of level 0 is damaged", parse("pd2rx-revives 2\n437 85 e 8 1 0 5-30 543 0\n", out) == 0);
	check("a level with no aura is damaged", parse("pd2rx-revives 2\n437 85 e 8 1 0 5 0 4\n", out) == 0);
	check("ten umods are damaged", parse("pd2rx-revives 2\n437 85 e 8 1 0 1-2-3-4-5-6-7-8-9-10 0 0\n", out) == 0);
	check("a umod over 255 is damaged", parse("pd2rx-revives 2\n437 85 e 8 1 0 256 0 0\n", out) == 0);
	check("a 0 inside the umod list is damaged", parse("pd2rx-revives 2\n437 85 e 8 1 0 5-0 0 0\n", out) == 0);
	check("a truncated elite part is damaged", parse("pd2rx-revives 2\n437 85 e 8 1 0 5\n", out) == 0);
	check("an unknown tail is damaged", parse("pd2rx-revives 2\n437 85 x\n", out) == 0);
	check("a damaged elite line damages the record", parse("pd2rx-revives 2\n1 20\n437 85 e 8 1 0 5-30 543\n", out) == 0);
	{
		Kept invalidElite[] = {{437, 85, {0x0008, 1, 0, {5}, 543, 13}}};  // aura without umod 30
		check("an invalid elite is left out of the record", Serialize(invalidElite, 1, buffer, sizeof(buffer)) == 0);
	}
	{
		char many[MaxRecordBytes] {};
		size_t used = static_cast<size_t>(std::snprintf(many, sizeof(many), "%s\n", Header));
		for (size_t i = 0; i < MaxKept; ++i) {
			used += static_cast<size_t>(std::snprintf(many + used, sizeof(many) - used, "65535 255 e 65535 65535 65535 1-2-3-4-5-6-7-8-30 65535 255\n"));
		}
		check("MaxKept elite lines of the longest form fit MaxRecordBytes", used < MaxRecordBytes && Parse(many, used, out) == MaxKept);
	}

	std::printf("%s (%d failed)\n", fail == 0 ? "ALL PASS" : "FAILED", fail);
	return fail == 0 ? 0 : 1;
}
