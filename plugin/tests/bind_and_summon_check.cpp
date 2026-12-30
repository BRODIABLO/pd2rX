// Host self-check of core-rules/skill/bind_and_summon.h (BRODIABLO/Diablo#1455).
//   cmake -S plugin -B plugin/build -A x64 && cmake --build plugin/build --config Release --target bind_and_summon_check
#include "skill/bind_and_summon.h"
#include "skill/revive_persist.h"

#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <string>

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

int main() {
	using namespace pd2rx::summons;
	int fail = 0;
	const auto check = [&](const char* name, bool ok) { std::printf("%s  %s\n", ok ? "PASS" : "FAIL", name); fail += ok ? 0 : 1; };

	// Settings: the old plugin's keys
	const Settings defaults = ParseSettings("");
	check("defaults are all on", defaults.severalDemons && defaults.demonsForAllClasses && defaults.corpseFree && KeepsSummon(defaults, 2) &&
	                                 KeepsSummon(defaults, -1));
	const Settings set = ParseSettings("# Bind And Summon\r\n[bindandsummon]\r\nbind-demon-multiple = false\r\nbind-demon-all-classes=0\n"
	                                   "corpse-free-skeleton-summon = maybe\n# druid-summon-persistence = false\n"
	                                   "amazon-summon-persistence = false  # no Valkyrie\nnonclass-summon-persistence = false");
	check("an old file's values are read", !set.severalDemons && !set.demonsForAllClasses && !KeepsSummon(set, 0));
	check("a bad value and a comment change nothing", set.corpseFree && KeepsSummon(set, 5));
	check("a blank charclass has its own key", !KeepsSummon(set, -1) && !KeepsSummon(set, 8) && KeepsSummon(set, 7));
	check("bound demons by the player's class", KeepsDemon(set, Warlock) && !KeepsDemon(set, 2) && KeepsDemon(defaults, 2));

	// A file the old plugin wrote, byte for byte: "BAS1", 2 pets; a skeleton with gear and a Valkyrie
	uint8_t old[HeaderBytes + 64] = {'B', 'A', 'S', '1', 2, 0, 0, 0, 0x6b, 0x01, 0, 0, 70, 0, 0, 0, 20, 0, 0, 0, 0, 0, 0, 0, 2, 1, 1, 2, 2};
	const uint8_t valkyrie[] = {0x65, 0x01, 0, 0, 32, 0, 0, 0, 18, 0, 0, 0, 0, 0, 0, 0};
	std::memcpy(old + HeaderBytes + 32, valkyrie, sizeof(valkyrie));
	Pet pets[MaxPets] {};
	check("the old plugin's file loads", Decode(old, sizeof(old), pets) == 2 && pets[0].monster == 363 && pets[0].skill == 70 &&
	                                         pets[0].level == 20 && pets[0].look[4] == 2 && pets[1].monster == 357 && pets[1].skill == 32 &&
	                                         pets[1].level == 18 && pets[1].demon == 0);
	uint8_t bytes[MaxFileBytes + 1] {};
	check("and is written back the same", Encode(pets, 2, bytes) == sizeof(old) && std::memcmp(bytes, old, sizeof(old)) == 0);
	static Pet many[MaxPets + 1] {};
	for (Pet& pet : many) {
		pet = {1, 70, 1, 0, {}};
	}
	check("more pets than the file holds", Encode(many, MaxPets + 1, bytes) == MaxFileBytes && Decode(bytes, MaxFileBytes, pets) == static_cast<int>(MaxPets));

	// Damaged files
	Pet out[MaxPets] {};
	const auto damaged = [&](size_t at, uint8_t value) {
		uint8_t copy[sizeof(old)];
		std::memcpy(copy, old, sizeof(old));
		copy[at] = value;
		return Decode(copy, sizeof(copy), out) == -1;
	};
	check("an empty file", Decode(old, 0, out) == -1 && Decode(nullptr, 0, out) == -1);
	check("a cut header or pet", Decode(old, 7, out) == -1 && Decode(old, sizeof(old) - 1, out) == -1);
	check("a wrong magic", damaged(0, 'X'));
	check("a count that does not match, or is huge", damaged(4, 1) && damaged(4, 3) && damaged(7, 0x7f));
	check("a negative monster, skill or level", damaged(HeaderBytes + 3, 0xff) && damaged(HeaderBytes + 7, 0xff) && damaged(HeaderBytes + 11, 0xff));
	check("no skill, or a demon flag of 2", damaged(HeaderBytes + 4, 0) && damaged(HeaderBytes + 12, 2));
	check("a file longer than any we write", Decode(bytes, MaxFileBytes + 1, out) == -1);

	// Taking a file from the disk
	const auto file = std::filesystem::temp_directory_path() / ("bind_and_summon_check_" + std::to_string(GetCurrentProcessId()) + ".pets");
	const auto put = [&](size_t size) {
		std::ofstream(file, std::ios::binary | std::ios::trunc).write(reinterpret_cast<const char*>(old), static_cast<std::streamsize>(size));
	};
	put(sizeof(old));
	const HANDLE lock = CreateFileW(file.c_str(), GENERIC_READ, FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
	check("a file another program holds is left alone", lock != INVALID_HANDLE_VALUE && TakeFile(file, out) == Unreadable);
	CloseHandle(lock);
	check("and is taken once it is free", std::filesystem::exists(file) && TakeFile(file, out) == 2 && !std::filesystem::exists(file));
	put(sizeof(old));
	const HANDLE reader = CreateFileW(file.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
	check("a file that cannot be removed returns no pets, or they would come back at every join",
	      reader != INVALID_HANDLE_VALUE && TakeFile(file, out) == Unreadable && std::filesystem::exists(file));
	CloseHandle(reader);
	check("a leave never overwrites a file the join could not read", !KeepsAfter(Unreadable));
	check("a leave keeps pets after no file, a damaged one or a taken one", KeepsAfter(0) && KeepsAfter(Damaged) && KeepsAfter(2));
	put(sizeof(old) - 1);
	check("a damaged file is removed", TakeFile(file, out) == Damaged && !std::filesystem::exists(file));

	// The settings, asked at the leave and at the join
	const Settings off = ParseSettings("necromancer-summon-persistence = false\nbind-demon-all-classes = false\n");
	check("a class turned off keeps no summons, the others do", !Keeps(off, false, 2, 2) && Keeps(off, false, 5, 2));
	check("a demon goes by the player's class", !Keeps(off, true, Warlock, 2) && Keeps(off, true, Warlock, Warlock));

	// One owner per summon
	check("Iron Golem and Revive are left to their owners", WayBack(57) == Way::None && WayBack(58) == Way::None);
	check("skeletons, casts and demons", WayBack(31) == Way::Skeleton && WayBack(16) == Way::Cast && WayBack(49) == Way::Cast &&
	                                         WayBack(56) == Way::Cast && WayBack(114) == Way::Cast && WayBack(115) == Way::Cast &&
	                                         WayBack(119) == Way::Cast && WayBack(158) == Way::Demon);
	check("a loader's number is no summon", WayBack(256) == Way::None && WayBack(300) == Way::None);
	check("a Decoy (no warp) is not kept", !Follows(0) && !Follows(2) && Follows(1) && Follows(3));
	check("the pet cap", Due(0, 3, 8) == 3 && Due(2, 3, 8) == 1 && Due(3, 3, 8) == 0 && Due(0, 3, 1) == 1 && Due(1, 3, 1) == 0 && Due(0, 3, 0) == 0);
	check("a cast that makes several gives back no more than were kept", Due(0, 1, 5) == 1 && Due(3, 4, 5) == 1);

	// D2R's own save brings one demon back
	const Pet demons[] = {{612, 382, 5, 1, {}}, {363, 70, 5, 0, {}}, {700, 382, 5, 1, {}}, {612, 382, 5, 1, {}}};
	const int32_t present[] = {612};
	bool missing[4] {};
	check("the demon already out counts once", MissingDemons(demons, 4, present, 1, true, missing) == 2 && !missing[0] && !missing[1] &&
	                                               missing[2] && missing[3]);
	check("none out: all return, no summon among them", MissingDemons(demons, 4, nullptr, 0, true, missing) == 3 && !missing[1]);
	check("one demon only, by the setting", MissingDemons(demons, 4, present, 1, false, missing) == 0 &&
	                                            MissingDemons(demons, 4, nullptr, 0, false, missing) == 1 && missing[0]);

	// A guest's record (BRODIABLO/Diablo#1339): the skill of every pet must make that pet
	const auto refused = [](const Pet& pet, const GuestFacts& facts) { return WhyNotMade(pet, facts) != nullptr; };
	const Pet skeleton {363, 70, 99, 0, {}}, demon {612, 382, 5, 1, {}}, bear {441, 247, 5, 0, {}};
	const GuestFacts raise {.way = Way::Skeleton, .petType = true, .summon = 363, .raised = 363};
	const GuestFacts bind {.way = Way::Demon, .petType = true, .monster = true, .modes = 0xff, .bindChance = 40};
	const GuestFacts cast {.way = Way::Cast, .petType = true, .summon = 441};
	check("a guest's own pets are taken", !refused(skeleton, raise) && !refused(demon, bind) && !refused(bear, cast));
	const auto with = [](GuestFacts facts, auto change) { change(facts); return facts; };
	check("a skill that summons nothing we keep", refused(skeleton, GuestFacts {}) &&
	                                                  refused(skeleton, with(raise, [](GuestFacts& f) { f.petType = false; })));
	check("a demon said to be a summon, and a summon said to be a demon", refused({612, 382, 5, 0, {}}, bind) && refused({363, 70, 5, 1, {}}, raise));
	check("another monster than the raise makes", refused({156, 70, 5, 0, {}}, raise) &&
	                                                  !refused({364, 70, 5, 0, {}}, with(raise, [](GuestFacts& f) { f.raised = 364; })));
	check("a boss: no monpet formula, no demon", refused({156, 382, 5, 1, {}}, with(bind, [](GuestFacts& f) { f.bindChance = NoCalc; })));
	check("no such monster, or one that cannot walk", refused(demon, with(bind, [](GuestFacts& f) { f.monster = false; })) &&
	                                                      refused(demon, with(bind, [](GuestFacts& f) { f.modes = 0xfb; })));

	uint8_t own[16] = {1, 1, 1, 1};
	const uint8_t variations[16] = {3, 3, 3, 0};
	WearLook(own, {2, 3, 0xff, 0}, variations);
	check("a look the monster does not have is not worn", own[0] == 2 && own[1] == 1 && own[2] == 1 && own[3] == 1);

	const Held noRoom {skeleton, false}, barred {skeleton, true};
	check("a pet with no room stays while there is a place for it", Stays(noRoom, 6, 1, 8) && !Stays(noRoom, 6, 2, 8) && !Stays(noRoom, 8, 0, 8));
	check("a skill not listed now drops nothing", Stays(noRoom, 0, 0, 0));
	check("what this host's settings keep out always stays", Stays(barred, 8, 0, 8));

	// No free spot at the join (BRODIABLO/Diablo#1687)
	const Held crowded {skeleton, false, true}, crowdedDemon {demon, false, true};
	check("only a pet with no free spot is tried again, under the cap", Again(crowded, 6, 8, true) && !Again(crowded, 8, 8, true) &&
	                                                                        !Again(crowded, 0, 0, true) && !Again(noRoom, 6, 8, true));
	check("one demon only, by the setting, when tried again", Again(crowdedDemon, 0, 3, false) && !Again(crowdedDemon, 1, 3, false) &&
	                                                              Again(crowdedDemon, 1, 3, true));
	{
		// The other weapon lowers the cap for a moment: 12, 6, 12, with 4 out and 8 that wait
		Held held = crowded;
		bool all = true;
		for (const int cap : {12, 6, 12}) {
			held.cap = pd2rx::revive::persist::HighestCap(held.cap, cap);
			all = all && Stays(held, 4, 7, held.cap) && !Stays(held, 4, 8, held.cap);
		}
		check("a weapon swap and back keeps the pets that wait", all);
		check("one is placed under the cap of now only", Again(held, 5, 6, true) && !Again(held, 6, 6, true) && Again(held, 6, 12, true));
	}
	Held afterDeath[] = {crowded, barred, crowdedDemon, noRoom};
	check("the owner's death takes the pets that wait for a spot", LeftByDeath(afterDeath, 4) == 2 && afterDeath[0].off && !afterDeath[1].spot);

	check("a cap of 0 now keeps a guest's pet in the record", PlaceFor(0, 0, false) == Place::Hold && PlaceFor(2, 0, true) == Place::Hold);
	check("the host's one-demon setting keeps the others in the record", PlaceFor(0, 3, true) == Place::Return && PlaceFor(1, 3, true) == Place::HoldOff &&
	                                                                         PlaceFor(1, 3, false) == Place::Return);
	check("a skill the player does not have now is no setting: its pet gives way once replaced",
	      PlaceAtJoin(true, 0) == Place::Hold && PlaceAtJoin(false, 0) == Place::HoldOff && PlaceAtJoin(true, 1) == Place::Return);
	check("over the player's own cap", PlaceFor(1, 1, true) == Place::Over && PlaceFor(3, 3, false) == Place::Over);

	put(sizeof(old));
	uint8_t raw[MaxFileBytes + 1];
	size_t rawSize = 0;
	check("reading a guest's file leaves it there", ReadBytes(file, raw, &rawSize) && rawSize == sizeof(old) && std::memcmp(raw, old, rawSize) == 0 &&
	                                                    std::filesystem::exists(file));
	std::filesystem::remove(file);
	check("no file to read", !ReadBytes(file, raw, &rawSize));

	std::printf("%d failed\n", fail);
	return fail == 0 ? 0 : 1;
}
