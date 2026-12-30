// Bind and Summon (BRODIABLO/Diablo#1455): the pure rules of keeping a character's summons and bound demons between games.
// Host-checked by plugin/tests/bind_and_summon_check.cpp; the engine side is skill/bind_and_summon.cpp.
//
// The kept pets' file and the settings keys are those of synpoox's Bind And Summon plugin (synpoox/d2r-tools, MIT), which
// this replaces, so a player's files and settings go on working: "BAS1", a uint32 count, then 32 bytes per pet.
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string_view>
#include <system_error>

namespace pd2rx::summons {

// skills.txt charclass as D2R compiles it: 0 Amazon to 7 Warlock; a blank one is outside that range
inline constexpr int Classes = 8, NoClass = 8, Warlock = 7;

struct Settings {
	bool severalDemons = true;
	bool demonsForAllClasses = true;
	bool corpseFree = true;
	bool byClass[Classes + 1] = {true, true, true, true, true, true, true, true, true};  // [NoClass]: a blank charclass
};

namespace detail {
constexpr auto Trim(std::string_view text) noexcept -> std::string_view {
	while (!text.empty() && (text.front() == ' ' || text.front() == '\t')) {
		text.remove_prefix(1);
	}
	while (!text.empty() && (text.back() == ' ' || text.back() == '\t' || text.back() == '\r')) {
		text.remove_suffix(1);
	}
	return text;
}
}  // namespace detail

// `key = true|false|1|0` lines; a comment, a section, an unknown key or a bad value changes nothing.
constexpr auto ParseSettings(std::string_view text) noexcept -> Settings {
	Settings settings;
	const struct {
		std::string_view key;
		bool* value;
	} keys[] = {
		{"bind-demon-multiple", &settings.severalDemons},
		{"bind-demon-all-classes", &settings.demonsForAllClasses},
		{"corpse-free-skeleton-summon", &settings.corpseFree},
		{"amazon-summon-persistence", &settings.byClass[0]},
		{"sorceress-summon-persistence", &settings.byClass[1]},
		{"necromancer-summon-persistence", &settings.byClass[2]},
		{"paladin-summon-persistence", &settings.byClass[3]},
		{"barbarian-summon-persistence", &settings.byClass[4]},
		{"druid-summon-persistence", &settings.byClass[5]},
		{"assassin-summon-persistence", &settings.byClass[6]},
		{"warlock-summon-persistence", &settings.byClass[7]},
		{"nonclass-summon-persistence", &settings.byClass[NoClass]},
	};
	while (!text.empty()) {
		const size_t end = text.find('\n');
		std::string_view line = text.substr(0, end);
		text = end == std::string_view::npos ? std::string_view {} : text.substr(end + 1);
		line = line.substr(0, line.find('#'));
		const size_t equals = line.find('=');
		if (equals == std::string_view::npos) {
			continue;
		}
		const std::string_view key = detail::Trim(line.substr(0, equals)), value = detail::Trim(line.substr(equals + 1));
		const bool on = value == "true" || value == "1";
		if (!on && value != "false" && value != "0") {
			continue;
		}
		for (const auto& known : keys) {
			if (known.key == key) {
				*known.value = on;
			}
		}
	}
	return settings;
}

constexpr auto KeepsSummon(const Settings& settings, int skillClass) noexcept -> bool {
	return settings.byClass[skillClass >= 0 && skillClass < Classes ? skillClass : NoClass];
}

constexpr auto KeepsDemon(const Settings& settings, int playerClass) noexcept -> bool {
	return playerClass == Warlock || settings.demonsForAllClasses;
}

// Whether the settings keep this pet: asked at the leave, and again at the join, as they can change between the two
constexpr auto Keeps(const Settings& settings, bool demon, int skillClass, int playerClass) noexcept -> bool {
	return demon ? KeepsDemon(settings, playerClass) : KeepsSummon(settings, skillClass);
}

// How a summon comes back, by its skill's skills.txt srvdofunc (never the loader's number for a function of ours).
// Skeleton: 31 needs a corpse, so its own steps after the corpse are run. Cast: the do itself, which needs no target: 16
// Valkyrie, 49 shadows and item summons, 56 golems and the Warlock's demons, 114 ravens, 115 vines, 119 spirits, wolves
// and the bear. Demon: 158, Bind Demon. None: Iron Golem (57) is D2R's own to keep and Revive (58) is
// revive_persist.cpp's, so each has one owner; any other function is not a summon we know.
enum class Way { None, Skeleton, Cast, Demon };

constexpr auto WayBack(int srvDoFunc) noexcept -> Way {
	switch (srvDoFunc) {
	case 31: return Way::Skeleton;
	case 16: case 49: case 56: case 114: case 115: case 119: return Way::Cast;
	case 158: return Way::Demon;
	default: return Way::None;
	}
}

// Only a pet that follows its owner is kept (pettype.txt warp). A Decoy, a trap, a Hydra or a Blade Sentinel has no warp:
// it stands where it was cast and runs out, so it does not come back.
inline constexpr uint8_t PetTypeWarp = 1;
constexpr auto Follows(uint8_t petTypeFlags) noexcept -> bool {
	return (petTypeFlags & PetTypeWarp) != 0;
}

struct Pet {
	int32_t monster = 0;
	int32_t skill = 0;
	int32_t level = 0;
	int32_t demon = 0;       // 1: a bound demon
	uint8_t look[16] = {};   // the monster's components: a skeleton's gear, a mage's element
};
static_assert(sizeof(Pet) == 32);

inline constexpr size_t MaxPets = 64;
inline constexpr char Magic[4] = {'B', 'A', 'S', '1'};
inline constexpr size_t HeaderBytes = 8;
inline constexpr size_t MaxFileBytes = HeaderBytes + MaxPets * sizeof(Pet);
inline constexpr char FileSuffix[] = ".pets";

constexpr auto ValidPet(const Pet& pet) noexcept -> bool {
	return pet.monster >= 0 && pet.monster <= 0xffff && pet.skill > 0 && pet.skill <= 0xffff && pet.level >= 0 && pet.level <= 0xffff &&
	       (pet.demon == 0 || pet.demon == 1);
}

// Writes up to MaxPets pets into `out` (MaxFileBytes); returns the length.
inline auto Encode(const Pet* pets, size_t count, uint8_t* out) noexcept -> size_t {
	const auto stored = static_cast<uint32_t>(count < MaxPets ? count : MaxPets);
	std::memcpy(out, Magic, sizeof(Magic));
	std::memcpy(out + sizeof(Magic), &stored, sizeof(stored));
	if (stored != 0) {
		std::memcpy(out + HeaderBytes, pets, stored * sizeof(Pet));
	}
	return HeaderBytes + stored * sizeof(Pet);
}

// The pets in a file (`out` holds MaxPets), or -1 for a damaged one: magic, count, length or any pet out of range.
inline auto Decode(const uint8_t* data, size_t size, Pet* out) noexcept -> int {
	uint32_t count = 0;
	if (data == nullptr || size < HeaderBytes || std::memcmp(data, Magic, sizeof(Magic)) != 0) {
		return -1;
	}
	std::memcpy(&count, data + sizeof(Magic), sizeof(count));
	if (count > MaxPets || size != HeaderBytes + count * sizeof(Pet)) {
		return -1;
	}
	for (uint32_t i = 0; i < count; ++i) {
		std::memcpy(&out[i], data + HeaderBytes + i * sizeof(Pet), sizeof(Pet));
		if (!ValidPet(out[i])) {
			return -1;
		}
	}
	return static_cast<int>(count);
}

inline constexpr int Damaged = -1, Unreadable = -2;

// The bytes of the file at `path`; false when it cannot be opened or read (locked by another program). A file longer than any
// we write gives MaxFileBytes + 1.
inline auto ReadBytes(const std::filesystem::path& path, uint8_t (&bytes)[MaxFileBytes + 1], size_t* size) -> bool {
	std::ifstream in(path, std::ios::binary);
	if (!in) {
		return false;
	}
	in.read(reinterpret_cast<char*>(bytes), sizeof(bytes));
	*size = static_cast<size_t>(in.gcount());
	return !in.bad();
}

// Reads the pets in the file at `path` and removes it: how many, or Damaged. One that cannot be opened or read (locked by
// another program) is Unreadable and stays: nothing says it is damaged. One that cannot be removed (held open by another) counts the
// same, or its pets would come back at every join.
inline auto TakeFile(const std::filesystem::path& path, Pet* out) -> int {
	uint8_t bytes[MaxFileBytes + 1];
	size_t size = 0;
	if (!ReadBytes(path, bytes, &size)) {
		return Unreadable;
	}
	std::error_code error;
	std::filesystem::remove(path, error);
	if (error) {
		return Unreadable;
	}
	return Decode(bytes, size, out);
}

// Whether the pets out at leave may replace the character's file, by what the join took (a TakeFile result, or 0 with no
// file). An unreadable file still holds the pets of the last game: this game's would overwrite them.
constexpr auto KeepsAfter(int taken) noexcept -> bool {
	return taken != Unreadable;
}

// How many more pets of a type come back: up to the number kept, within the skill's cap
constexpr auto Due(int out, int kept, int petMax) noexcept -> int {
	const int limit = kept < petMax ? kept : petMax;
	return out < limit ? limit - out : 0;
}

// Marks in `missing` the saved demons to bind again, and returns how many. D2R's own save brings one demon back, so each
// demon already out stands for one saved demon of its class; without `several` one demon in all is the limit.
inline auto MissingDemons(const Pet* pets, size_t count, const int32_t* out, size_t outCount, bool several, bool* missing) noexcept -> size_t {
	for (size_t i = 0; i < count; ++i) {
		missing[i] = pets[i].demon != 0;
	}
	for (size_t o = 0; o < outCount; ++o) {
		for (size_t i = 0; i < count; ++i) {
			if (missing[i] && pets[i].monster == out[o]) {
				missing[i] = false;
				break;
			}
		}
	}
	const size_t limit = several ? MaxPets : (outCount == 0 ? 1 : 0);
	size_t found = 0;
	for (size_t i = 0; i < count; ++i) {
		missing[i] = missing[i] && found < limit;
		found += missing[i] ? 1 : 0;
	}
	return found;
}

// --- A TCP/IP guest's record (BRODIABLO/Diablo#1339) ---
// The record is the guest's own claim: the file's bytes, from another machine. The host takes it only when the skill of
// every pet makes that pet; how many and at what level is then the player's own skill, never the record.
inline constexpr uint8_t ModeWalkBit = 0x04;  // monstats2 modes: D2R's Bind Demon refuses a monster that cannot walk
inline constexpr int32_t NoCalc = -1;         // a blank formula as D2R compiles it

struct GuestFacts {
	Way way = Way::None;        // of the pet's skill, None for no such skill
	bool petType = false;       // the skill's pet type exists and follows its owner
	int32_t summon = -1;        // the monster in the skill's row
	int32_t raised = -1;        // the one its raise would make now
	bool monster = false;       // the class has a row
	uint8_t modes = 0;          // of that class
	int32_t bindChance = NoCalc;  // its monpet row's bindchancecalc, NoCalc with no row: what makes a monster bindable
};

// Null, or why the skill of `pet` could not have made it
constexpr auto WhyNotMade(const Pet& pet, const GuestFacts& facts) noexcept -> const char* {
	if (facts.way == Way::None || !facts.petType || (facts.way == Way::Demon) != (pet.demon != 0)) {
		return "its skill does not summon it";
	}
	if (facts.way == Way::Demon) {
		return !facts.monster                                                      ? "there is no such monster"
		       : facts.bindChance == NoCalc || (facts.modes & ModeWalkBit) == 0 ? "Bind Demon cannot bind this monster"
		                                                                          : nullptr;
	}
	return facts.way == Way::Skeleton && pet.monster != facts.summon && pet.monster != facts.raised ? "its skill summons another monster" : nullptr;
}

// Puts the record's look on a guest's skeleton: only the bytes that name a variation the monster has
constexpr void WearLook(uint8_t* own, const uint8_t (&look)[16], const uint8_t* variations) noexcept {
	for (size_t i = 0; i < sizeof(look); ++i) {
		own[i] = look[i] < variations[i] ? look[i] : own[i];
	}
}

// A kept pet that did not come back stays in the record, so the next join tries again
struct Held {
	Pet pet {};
	bool off = false;   // this host's settings keep it out: not a matter of room
	bool spot = false;  // it found no free spot: it is tried again while its owner plays (BRODIABLO/Diablo#1687)
	int cap = 0;        // the highest cap of its type since the join (revive_persist.h HighestCap)
};

// Whether a held pet is tried again now, with `out` of its type out. Without `several` one demon in all is the limit.
constexpr auto Again(const Held& held, int out, int petMax, bool several) noexcept -> bool {
	return held.spot && !held.off && out < petMax && (held.pet.demon == 0 || several || out == 0);
}

// The held pets left once their owner died, moved to the front: those that wait for a spot die with the ones out, and what
// a host's settings or a cap of 0 keep out does not.
constexpr auto LeftByDeath(Held* held, size_t count) noexcept -> size_t {
	size_t left = 0;
	for (size_t i = 0; i < count; ++i) {
		if (!held[i].spot) {
			held[left++] = held[i];
		}
	}
	return left;
}

// Whether a held pet stays: until the player's own pets of that type take its place under the cap (`out` and those held
// before it). `petMax` is the highest cap since the join, as gear on the other weapon can lower it for a moment. A cap of 0
// says nothing: the skill can be on the other weapon.
constexpr auto Stays(const Held& held, int out, int heldBefore, int petMax) noexcept -> bool {
	return held.off || petMax <= 0 || out + heldBefore < petMax;
}

// What a guest's saved pet does at the join, with `out` of its type out: a cap of 0 now (a Denmother's wolves) or this host's
// one-demon setting keeps it in the record; only one over the player's own cap is dropped, as the local player's.
enum class Place { Return, Hold, HoldOff, Over };

// Before that: a skill the player does not have now (on the other weapon) has no cap, so its pet waits as with a cap of 0
constexpr auto PlaceAtJoin(bool settingsKeep, int level) noexcept -> Place {
	return !settingsKeep ? Place::HoldOff : level <= 0 ? Place::Hold : Place::Return;
}

constexpr auto PlaceFor(int out, int petMax, bool oneOnly) noexcept -> Place {
	return petMax <= 0 ? Place::Hold : out >= petMax ? Place::Over : oneOnly && out > 0 ? Place::HoldOff : Place::Return;
}

}  // namespace pd2rx::summons
