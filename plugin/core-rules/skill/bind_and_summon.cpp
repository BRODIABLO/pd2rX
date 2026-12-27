// Bind and Summon (BRODIABLO/Diablo#1455): the local player's summons and bound demons come back at the next join, and Raise
// Skeleton and Raise Skeletal Mage need no corpse. It replaces synpoox's bind-and-summon.dll (synpoox/d2r-tools, MIT): the
// file, the settings and the engine facts below follow its bind-and-summon engine notes; the rules are
// bind_and_summon.h. RVAs in comments are 1.4.2's; every one is found by signature.
//
// Keep: D2R frees a leaving player's pet table (0x4feec0) while the pets still exist, before GameLeft; a hook there writes
// the pets that follow the player to "<character>.pets" beside the .d2s. D2R calls it many times as a player leaves, and
// only the first call sees pets.
// Return: LocalPlayerReady queues one game-thread job, as revive_persist.cpp does. It takes the file (read, then removed) and
// brings each pet back at the player's current skill level:
//   - a skeleton or mage by the steps Raise Skeleton's do (srvdo 31, 0x55e440) takes after its corpse checks, then its
//     kept components. The SDK's EncounterService summonPet makes the pet but not the skeleton's own bonuses;
//   - other summons by their skill's own do, read from D2R's table, where the rules of this plugin put theirs. The loader's
//     number for a function of ours is turned back with SkillsTxtNumber. While that do runs, the summon (0x4350e0) puts
//     the pet at the player when the do would use the cast's target;
//   - a bound demon by the steps Bind Demon's do (srvdo 158, 0x520cf0) takes once its roll succeeds.
// Iron Golem and revives are not touched here (WayBack).
//
// TCP/IP guests (BRODIABLO/Diablo#1339): the same file, on the guest's machine; guest_record.cpp carries it. The guest sends it
// at join. The host refuses it whole unless every pet's skill makes that pet (WhyNotMade), brings the pets back as it does the
// local player's but at the guest's own skill level and cap, and sends back what is out, at most once a second. A pet
// that this host's settings keep out stays in the record (Held). The host writes no file for a guest; what the old
// plugin left in a host's config folder for one is neither read nor removed.
//
// No free spot (BRODIABLO/Diablo#1687): a pet that finds none at the join, the local player's or a guest's, stays in the record
// after the pets out (Held), and OnHostFrame tries it again with revive_persist.h's Retry. Held pets go when their owner
// dies, as the ones out do.
#include "common.h"
#include "registry.h"

#include "bind_and_summon.h"
#include "revive_persist.h"
#include "save_folder.h"
#include "spawn_near.h"

#include "../sdk_functions/guest_record.h"
#include "../sdk_functions/sdk_functions.h"
#include "host_game.h"
#include "log.h"
#include "part_registry.h"
#include "sig.h"

#include <D2RLPlugin/data_tables.h>
#include <D2RLPlugin/lifecycle.h>
#include <D2RLPlugin/threads.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <system_error>

namespace {

using d2r::At;
using d2r::Game;
using d2r::Unit;
namespace summons = pd2rx::summons;
using summons::Pet;

constexpr int32_t UnitPlayer = 0, UnitMonster = 1;
constexpr uint32_t NoPlayer = 0xffffffffu;
constexpr int32_t RaiseSkeleton = 70, RaiseSkeletalMage = 80;
constexpr int StartNeedsCorpse = 15, DoRaiseSkeleton = 31, ClientStartNeedsCorpse = 20;
constexpr int32_t ModeDeath = 0, ModeDead = 12;
constexpr uint32_t HostEveryFrames = 5;

// Fields the toolkit has no name for
constexpr int UnitSkillList = 0x100, SkillListFirst = 0x00, SkillNodeRecord = 0x00, SkillNodeNext = 0x08;
constexpr int SkId = 0x00, SkClass = 0x2c;
constexpr int GameMonsterRegions = 0x1d0, UnitGroup = 0xc0;
constexpr int TablesPetTypes = 0x12d8, TablesPetTypeCount = 0x12e0, PetTypeBytes = 200, PetTypeFlags = 4;
constexpr int NodeFlags = 0x00, NodeUnitId = 0x04, NodeNext = 0x18;
constexpr int MonsterLook = 0x08;
constexpr int SkillNodeX = 0x24, SkillNodeY = 0x28;  // where the client do draws the raise
constexpr int PathTargetX = 0x10, PathTargetY = 0x12;
constexpr uint32_t MonStatsPet = 0x60, MonStatsLooks = 0x4c;  // monstats: rows of monpet and monstats2 (word)
constexpr uint32_t LooksVariations = 0x15, LooksModes = 0xf0;  // monstats2: 16 variation counts (0x1403a8db0), modes
constexpr uint32_t MonPetBindChance = 0x74;
constexpr uint32_t SkillDone = 0x40;  // unit +0x124: a do function ran; left set outside a cast, D2R skips the next do (#3360)

// Pet table free (game, player), 14 bytes in
constexpr const char* PetFreePattern = "4C 8B FA 48 8B CA E8 ?? ?? ?? ?? 4C 8B F0 48 85 C0 75 13";
constexpr uint8_t PetFreeEntry[] = {0x40, 0x55, 0x56, 0x41, 0x56, 0x41, 0x57, 0x48, 0x83, 0xEC, 0x38, 0x48, 0x8B, 0xE9, 0x4C, 0x8B, 0xFA};
constexpr uint8_t SummonEntry[] = {0x48, 0x89, 0x5C, 0x24, 0x18, 0x48, 0x89, 0x6C, 0x24, 0x20, 0x56, 0x57, 0x41, 0x54, 0x41, 0x56, 0x41, 0x57};
// Start 15's entry; a second function starts with the same bytes, so it is read through the table's slot, never scanned for
constexpr uint8_t StartEntry[] = {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0xE8};
constexpr uint8_t ClientStartEntry[] = {0x48, 0x89, 0x5C, 0x24, 0x10, 0x56, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0xD9, 0xE8};
// Raise Skeleton's do: the summon class call, then its tail from the petmax calc to the pet AI
constexpr const char* SkeletonClassPattern =
	"33 FF 48 8D 45 E3 48 89 7C 24 30 44 8B CB 48 89 7C 24 28 45 8B C4 33 D2 48 89 44 24 20 49 8B CF E8";
constexpr const char* SkeletonTailPattern =
	"45 8B 85 14 01 00 00 89 7C 24 20 E8 ?? ?? ?? ?? 48 8D 55 EF 89 45 17 49 8B CE E8 ?? ?? ?? ?? 48 8B D8 48 85 C0 0F 84 "
	"?? ?? ?? ?? 45 33 C9 89 7C 24 20 4C 8B C0 49 8B D7 49 8B CE E8 ?? ?? ?? ?? 44 8B 4D D7 4C 8B C3 49 8B D7 89 7C 24 28 "
	"49 8B CE 44 89 64 24 20 E8 ?? ?? ?? ?? 49 8B CF E8 ?? ?? ?? ?? 89 74 24 30 45 8B CC 89 44 24 28 4C 8B C3 49 8B D7 89 "
	"7C 24 20 49 8B CE E8 ?? ?? ?? ?? 48 8B D3 49 8B CF E8 ?? ?? ?? ?? 49 8B CF E8 ?? ?? ?? ?? 44 8B C8 45 33 C0 48 8B D3 "
	"49 8B CE E8 ?? ?? ?? ??";
constexpr uint32_t SkeletonTailFromEntry = 0x2e7;
// Bind Demon's do after its roll, and the summon's call that flags a new pet
constexpr const char* BindPattern =
	"48 8B CF E8 ?? ?? ?? ?? 48 8B 8E D0 01 00 00 48 8B D7 E8 ?? ?? ?? ?? 4C 8B C5 48 8B D7 48 8B CE E8 ?? ?? ?? ?? 48 8B "
	"97 C0 00 00 00 48 8B CE E8 ?? ?? ?? ?? 33 D2 48 8B CF E8 ?? ?? ?? ?? 48 8B CF E8 ?? ?? ?? ?? 48 8B CD E8 ?? ?? ?? ?? "
	"C6 44 24 30 01 45 8B CF 89 44 24 28 4C 8B C7 48 8B D5 44 89 64 24 20 48 8B CE E8 ?? ?? ?? ?? 84 C0 74 26 BA 01 00 00 "
	"00 48 8B CF E8 ?? ?? ?? ?? BA 08 00 00 00 48 8B CF 44 8D 42 F9 E8 ?? ?? ?? ?? 48 8B CF E8 ?? ?? ?? ??";
constexpr const char* PetFlagPattern = "45 8B C7 BA 00 00 00 80 48 8B CE E8";

using PetFreeFn = void (*)(Game*, Unit*) noexcept;
using SummonClassFn = int32_t (*)(Unit*, int32_t, int32_t, int32_t, int32_t*, void*, void*) noexcept;
using SkeletonBonusFn = void (*)(Game*, Unit*, Unit*, int32_t corpse, int32_t skill, int32_t level) noexcept;
using OwnerValueFn = int32_t (*)(Unit*) noexcept;
using OwnerPetFn = void (*)(Unit* owner, Unit* pet) noexcept;
using UnitFn = void (*)(Unit*) noexcept;
using UnitIntFn = void (*)(Unit*, int32_t) noexcept;
using UnitIntIntFn = void (*)(Unit*, int32_t, int32_t) noexcept;
using UnitFlagFn = void (*)(Unit*, uint32_t, int32_t) noexcept;
using PtrUnitFn = void (*)(void*, Unit*) noexcept;
using GamePtrFn = void (*)(Game*, void*) noexcept;
using GameUnitUnitFn = void (*)(Game*, Unit*, Unit*) noexcept;
using BindFn = bool (*)(Game*, Unit* player, Unit* monster, int32_t skill, int32_t level, int32_t ownerValue, uint8_t fresh) noexcept;

struct SkeletonSteps {
	SummonClassFn summonClass = nullptr;
	SkeletonBonusFn bonus = nullptr;
	OwnerValueFn ownerValue = nullptr;  // what the summon stats take from the owner
	OwnerPetFn extra = nullptr;
	OwnerValueFn ownerAi = nullptr;  // what the pet AI takes from the owner
} g_skeleton;

struct BindSteps {  // in the order Bind Demon's do takes them
	UnitFlagFn flag = nullptr;
	UnitFn reset = nullptr;
	PtrUnitFn leaveRegion = nullptr;
	GameUnitUnitFn release = nullptr;
	GamePtrFn leaveGroup = nullptr;
	UnitIntFn clear = nullptr;
	UnitFn cleanse = nullptr;
	OwnerValueFn ownerValue = nullptr;
	BindFn bind = nullptr;
	UnitIntFn afterOne = nullptr;
	UnitIntIntFn afterFlag = nullptr;
	UnitFn afterLast = nullptr;
} g_bind;

const D2RL::ThreadService* g_threads = nullptr;
const D2RL::PluginContext* g_context = nullptr;
const D2RL::DataTableService* g_tables = nullptr;
summons::Settings g_settings;
std::filesystem::path g_folder, g_oldFolder;  // the mod's saves; where the old plugin kept a character without a .d2s
PetFreeFn g_petFree = nullptr;
d2r::SummonPetFn g_summon = nullptr;
SrvDoFn g_start15 = nullptr, g_do31 = nullptr;
pd2r::skills::CltDoFn g_clientStart20 = nullptr;
bool g_skeletonsOn = false, g_castsOn = false, g_demonsOn = false;  // written while the plugin loads
std::atomic<bool> g_keepOn {false}, g_corpseFreeOn {false};
std::atomic<uint32_t> g_localId {NoPlayer};
std::atomic<uint32_t> g_kept {0}, g_restored {0}, g_failed {0}, g_damaged {0}, g_corpseFree {0};

struct Spot {
	Unit* owner;
	int32_t x, y;
	int32_t due = 0;  // pets the do may still make: one Raven cast makes several
};
namespace persist = pd2rx::revive::persist;
// The kept pets that did not come back at the join. Game thread.
struct Waiting {
	std::array<summons::Held, summons::MaxPets> held {};
	size_t heldCount = 0;
	persist::Retry retry {};
};
Waiting g_waiting {};  // the local player's

// A guest between its record's verdict and its leave. Game thread.
struct Guest : Waiting {
	uint32_t id = NoPlayer;
	bool freed = false;  // D2R freed its pet table: `last` is the record of just before
	uint32_t lastSize = 0;
	uint8_t last[summons::MaxFileBytes] {};
};
std::array<Guest, 8> g_guests {};
std::atomic<bool> g_forgetGuests {false};  // the game was left

auto FindGuest(uint32_t id) noexcept -> Guest* {
	if (g_forgetGuests.exchange(false)) {
		for (Guest& guest : g_guests) {
			guest.id = NoPlayer;
		}
	}
	for (Guest& guest : g_guests) {
		if (guest.id == id) {
			return &guest;
		}
	}
	return nullptr;
}

thread_local Spot* t_spot = nullptr;  // set while a kept pet's own do runs

auto SummonHook(Game* game, d2r::SummonParams* params) noexcept -> Unit* {
	Spot* spot = t_spot;
	if (spot == nullptr || params == nullptr || params->owner != spot->owner) {
		return g_summon(game, params);
	}
	if (spot->due <= 0) {
		return nullptr;  // as when D2R finds no room for the pet
	}
	if ((params->flags & 1) == 0) {
		params->flags |= 1;
		params->x = spot->x;
		params->y = spot->y;
	}
	Unit* pet = g_summon(game, params);
	spot->due -= pet != nullptr ? 1 : 0;
	return pet;
}

auto PetTable(Unit* player) noexcept -> void* {
	const uint8_t* data = d2r::Engine<uint8_t* (*)(Unit*) noexcept>(d2r::sig::UnitPlayerData)(player);
	return data != nullptr ? At<void*>(data, d2r::rva::PlayerPets) : nullptr;
}

auto PetTypes(uint32_t dataFlag, int64_t* count) noexcept -> const uint8_t* {
	const uint8_t* tables = d2r::Engine<uint8_t* (*)(uint32_t) noexcept>(d2r::sig::DataTables)(dataFlag);
	*count = tables != nullptr ? At<int64_t>(tables, TablesPetTypeCount) : 0;
	return tables != nullptr ? At<const uint8_t*>(tables, TablesPetTypes) : nullptr;
}

// Calls fn(pet unit) for each living pet of `type`
template <typename Fn>
void ForEachPet(Game* game, Unit* player, int type, Fn fn) noexcept {
	void* pets = PetTable(player);
	const uint8_t* entry =
		pets != nullptr ? d2r::Engine<uint8_t* (*)(uint32_t, void*, int32_t) noexcept>(d2r::sig::PetEntry)(d2r::DataFlag(game), pets, type)
	                    : nullptr;
	const uint8_t* node = entry != nullptr ? At<const uint8_t*>(entry, d2r::rva::PetHead) : nullptr;
	for (int steps = 0; node != nullptr && steps < 256; node = At<const uint8_t*>(node, NodeNext), ++steps) {
		if ((At<uint8_t>(node, NodeFlags) & 1) != 0) {
			continue;
		}
		Unit* pet = d2r::Engine<Unit* (*)(Game*, int32_t, uint32_t) noexcept>(d2r::sig::FindUnit)(game, UnitMonster, At<uint32_t>(node, NodeUnitId));
		const int32_t mode = pet != nullptr ? At<int32_t>(pet, d2r::rva::UnitMode) : ModeDead;
		if (mode != ModeDeath && mode != ModeDead) {
			fn(pet);
		}
	}
}

auto CountPets(Game* game, Unit* player, int type) noexcept -> int {
	int count = 0;
	ForEachPet(game, player, type, [&](Unit*) noexcept { ++count; });
	return count;
}

auto DoFunction(const uint8_t* record) noexcept -> int32_t {
	return sdk_functions::SkillsTxtNumber(At<int16_t>(record, d2r::rva::SkSrvDoFunc));
}

auto PetType(const uint8_t* record) noexcept -> int {
	return At<int8_t>(record, d2r::rva::SkPetType);
}

// The player's skill that summons `monster` as `type`, else their first skill of that pet type (Bind Demon names no monster)
auto SkillFor(Unit* player, int type, int32_t monster) noexcept -> void* {
	const uint8_t* list = At<const uint8_t*>(player, UnitSkillList);
	uint8_t* first = nullptr;
	for (uint8_t* skill = list != nullptr ? At<uint8_t*>(list, SkillListFirst) : nullptr; skill != nullptr; skill = At<uint8_t*>(skill, SkillNodeNext)) {
		const uint8_t* record = At<const uint8_t*>(skill, SkillNodeRecord);
		if (record == nullptr || PetType(record) != type) {
			continue;
		}
		if (At<int16_t>(record, d2r::rva::SkSummon) == monster) {
			return skill;
		}
		first = first == nullptr ? skill : first;
	}
	return first;
}

auto SkillLevel(Unit* player, void* skill) noexcept -> int32_t {
	return skill != nullptr ? d2r::Engine<int32_t (*)(Unit*, void*, int32_t) noexcept>(d2r::sig::UnitSkillLevel)(player, skill, 1) : 0;
}

// The level of `skillId` as the player's skills list has it, items' own included
auto ListedLevel(Unit* player, int32_t skillId) noexcept -> int32_t {
	const uint8_t* list = At<const uint8_t*>(player, UnitSkillList);
	int32_t level = 0;
	for (uint8_t* skill = list != nullptr ? At<uint8_t*>(list, SkillListFirst) : nullptr; skill != nullptr; skill = At<uint8_t*>(skill, SkillNodeNext)) {
		const uint8_t* record = At<const uint8_t*>(skill, SkillNodeRecord);
		if (record != nullptr && At<int16_t>(record, SkId) == skillId) {
			const int32_t now = SkillLevel(player, skill);
			level = now > level ? now : level;
		}
	}
	return level;
}

auto PartOn(summons::Way way) noexcept -> bool {
	return (way == summons::Way::Skeleton && g_skeletonsOn) || (way == summons::Way::Cast && g_castsOn) ||
	       (way == summons::Way::Demon && g_demonsOn);
}

namespace dt = D2RL::DataTables;

// A table of the host's game with rows of at least `bytes`
auto Table(uint32_t dataFlag, dt::TableId id, uint32_t bytes, dt::TableView* view) noexcept -> bool {
	*view = {.structSize = dt::TableViewSize};
	return g_tables->getTable(g_context, static_cast<dt::Bank>(dataFlag), id, view) == dt::Result::Success && view->rows != nullptr &&
	       view->rowSize >= bytes;
}

auto Row(const dt::TableView& table, int32_t row) noexcept -> const uint8_t* {
	return row >= 0 && static_cast<uint32_t>(row) < table.rowCount ? static_cast<const uint8_t*>(table.rows) + static_cast<size_t>(row) * table.rowSize : nullptr;
}

// The monster's monstats2 row
auto Looks(uint32_t dataFlag, int32_t monster) noexcept -> const uint8_t* {
	dt::TableView monsters, looks;
	if (!Table(dataFlag, dt::TableId::MonStats, MonStatsLooks + 2, &monsters) || !Table(dataFlag, dt::TableId::MonStats2, LooksModes + 1, &looks)) {
		return nullptr;
	}
	const uint8_t* record = Row(monsters, monster);
	return record != nullptr ? Row(looks, At<uint16_t>(record, MonStatsLooks)) : nullptr;
}

auto LookVariations(uint32_t dataFlag, int32_t monster) noexcept -> const uint8_t* {
	const uint8_t* looks = Looks(dataFlag, monster);
	return looks != nullptr ? looks + LooksVariations : nullptr;
}

// Lines about guests: 32 per process, as a guest can join again and again
auto GuestLine() noexcept -> bool {
	static std::atomic<uint32_t> lines {0};
	return lines.fetch_add(1, std::memory_order_relaxed) < 32;
}

// The record fields read here, checked on Raise Skeleton: a moved layout keeps nothing instead of the wrong pets
auto LayoutHolds(uint32_t dataFlag) noexcept -> bool {
	const uint8_t* record = d2r::api.getSkillRecord(dataFlag, RaiseSkeleton);
	const bool holds = record != nullptr && At<int16_t>(record, SkId) == RaiseSkeleton && DoFunction(record) == DoRaiseSkeleton &&
	                   PetType(record) > 0 && At<int8_t>(record, SkClass) == 2;
	static std::atomic<bool> said {false};
	if (!holds) {
		LogFirst(said, "bind and summon: the skill record layout is not as expected (Raise Skeleton); summons are not kept or returned");
	}
	return holds;
}

auto Readable(Game* game, Unit* player) noexcept -> bool {
	int64_t types = 0;
	return PetTypes(d2r::DataFlag(game), &types) != nullptr && PetTable(player) != nullptr && LayoutHolds(d2r::DataFlag(game));
}

auto LocalPetMax(Game* game, Unit* player, const Pet& pet) noexcept -> int32_t;
template <typename Fn>
void TrimToCap(Game* game, Unit* player, Waiting& waiting, Fn capOf) noexcept;

auto Collect(Game* game, Unit* player, Pet* out) noexcept -> size_t {
	if (!Readable(game, player)) {
		return 0;
	}
	const uint32_t dataFlag = d2r::DataFlag(game);
	int64_t types = 0;
	const uint8_t* petTypes = PetTypes(dataFlag, &types);
	size_t count = 0;
	for (int type = 1; type < types; ++type) {
		if (!summons::Follows(At<uint8_t>(petTypes, type * PetTypeBytes + PetTypeFlags))) {
			continue;
		}
		ForEachPet(game, player, type, [&](Unit* unit) noexcept {
			const int32_t monster = At<int32_t>(unit, d2r::rva::UnitClassId);
			void* skill = SkillFor(player, type, monster);
			const uint8_t* record = skill != nullptr ? At<const uint8_t*>(skill, SkillNodeRecord) : nullptr;
			if (record == nullptr || count == summons::MaxPets) {
				return;  // a hireling, or a pet no skill of the player's makes
			}
			const summons::Way way = summons::WayBack(DoFunction(record));
			const bool demon = way == summons::Way::Demon;
			if (!PartOn(way) || !summons::Keeps(g_settings, demon, At<int8_t>(record, SkClass), At<int32_t>(player, d2r::rva::UnitClassId))) {
				return;
			}
			Pet& pet = out[count++];
			pet = {monster, At<int16_t>(record, SkId), SkillLevel(player, skill), demon ? 1 : 0, {}};
			if (const uint8_t* data = At<const uint8_t*>(unit, d2r::rva::UnitData); data != nullptr) {
				std::memcpy(pet.look, data + MonsterLook, sizeof(pet.look));
			}
		});
	}
	return count;
}

// "<character>.pets" in `folder`; empty for a name no path is built from
auto PetsPath(const std::filesystem::path& folder, const char* name) -> std::filesystem::path {
	if (folder.empty() || !pd2rx::revive::persist::ValidCharacterName(name)) {
		return {};
	}
	return folder / (std::string(name) + summons::FileSuffix);
}

void PlayerName(Unit* player, char (&name)[16]) noexcept {
	const uint8_t* data = d2r::Engine<uint8_t* (*)(Unit*) noexcept>(d2r::sig::UnitPlayerData)(player);
	std::memset(name, 0, sizeof(name));
	if (data != nullptr) {
		std::memcpy(name, data, sizeof(name) - 1);
	}
}

// `size` bytes become the file at `path`, through a temporary one
auto WriteBytes(const std::filesystem::path& path, const void* bytes, size_t size) -> bool {
	auto temp = path;
	temp += L".tmp";
	bool written = false;
	{
		std::ofstream out(temp, std::ios::binary | std::ios::trunc);
		out.write(static_cast<const char*>(bytes), static_cast<std::streamsize>(size));
		out.close();
		written = !out.fail();
	}
	std::error_code error;
	if (written) {
		std::filesystem::rename(temp, path, error);
	}
	if (!written || error) {
		std::filesystem::remove(temp, error);
		return false;
	}
	return true;
}

void Keep(Game* game, Unit* player) noexcept {
	if (!Readable(game, player)) {
		return;
	}
	Pet pets[summons::MaxPets] {};
	size_t count = Collect(game, player, pets);
	TrimToCap(game, player, g_waiting, [&](const Pet& pet) noexcept { return LocalPetMax(game, player, pet); });
	const size_t out = count;
	for (size_t i = 0; i < g_waiting.heldCount && count < summons::MaxPets; ++i) {
		pets[count++] = g_waiting.held[i].pet;
	}
	g_waiting.heldCount = 0;  // written once: only the first call of a leave sees the pets
	if (count == 0) {
		return;
	}
	char name[16];
	PlayerName(player, name);
	try {
		const auto path = PetsPath(g_folder, name);
		if (path.empty()) {
			return;
		}
		uint8_t bytes[summons::MaxFileBytes];
		if (!WriteBytes(path, bytes, summons::Encode(pets, count, bytes))) {
			plog::Warn("bind and summon: could not write the pets file; %zu pets not kept", count);
			return;
		}
	} catch (...) {
		plog::Warn("bind and summon: could not write the pets file; %zu pets not kept", count);
		return;
	}
	g_kept += static_cast<uint32_t>(count);
	size_t demons = 0;
	for (size_t i = 0; i < count; ++i) {
		demons += pets[i].demon != 0 ? 1 : 0;
	}
	plog::Info("bind and summon: kept %zu summons and %zu bound demons at leave (%zu had no free spot)", count - demons, demons, count - out);
}

void GuestPetsFreed(Game* game, Unit* player) noexcept;
auto Resolved(std::initializer_list<const sigscan::Entry*> entries, const char** why) noexcept -> bool;

void PetFreeHook(Game* game, Unit* player) noexcept {
	if (g_keepOn.load(std::memory_order_acquire) && game != nullptr && player != nullptr && At<int32_t>(player, d2r::rva::UnitType) == UnitPlayer &&
	    At<uint32_t>(player, d2r::rva::UnitIdField) == g_localId.load()) {
		Keep(game, player);
	}
	GuestPetsFreed(game, player);
	g_petFree(game, player);
}

// Takes the character's file: the pets, 0 with no file, summons::Damaged or summons::Unreadable
auto TakePets(const char* name, Pet* out) noexcept -> int {
	try {
		for (const auto* folder : {&g_folder, &g_oldFolder}) {
			const auto path = PetsPath(*folder, name);
			std::error_code error;
			if (path.empty() || !std::filesystem::exists(path, error)) {
				continue;
			}
			return summons::TakeFile(path, out);
		}
		return 0;
	} catch (...) {
		return summons::Unreadable;
	}
}

// Raise Skeleton's steps after its corpse checks: `monster` (-1: the skill's own) at `spot`, or at the cast's target
auto RaiseWithoutCorpse(Game* game, Unit* owner, int32_t skillId, int32_t level, int32_t monster, const Spot* spot) noexcept -> Unit* {
	const uint8_t* record = d2r::api.getSkillRecord(d2r::DataFlag(game), skillId);
	if (record == nullptr || PetType(record) <= 0) {
		return nullptr;
	}
	int32_t mode = 0;
	const int32_t own = g_skeleton.summonClass(owner, 0, skillId, level, &mode, nullptr, nullptr);
	if (own < 0) {
		return nullptr;
	}
	d2r::SummonParams params {};
	params.owner = owner;
	params.monster = static_cast<uint16_t>(monster >= 0 ? monster : own);
	params.mode = mode;
	params.petType = PetType(record);
	params.petMax = d2r::EvalCalc(game, owner, record, d2r::rva::SkPetMaxCalc, skillId, level);
	if (spot != nullptr) {
		params.flags = 1;
		params.x = spot->x;
		params.y = spot->y;
	}
	Unit* pet = params.petMax > 0 ? d2r::api.summonPet(game, &params) : nullptr;
	if (pet == nullptr) {
		return nullptr;
	}
	d2r::api.setPetLevel(game, owner, pet, 0, level);
	g_skeleton.bonus(game, owner, pet, 0, skillId, level);
	d2r::api.petSkillStats(game, owner, pet, skillId, level, g_skeleton.ownerValue(owner), 0);
	g_skeleton.extra(owner, pet);
	d2r::api.addPetToParty(game, pet, 0, g_skeleton.ownerAi(owner));
	return pet;
}

// The skill's do from D2R's table, as a cast calls it: at most `spot.due` pets, put at `spot`
auto RunOwnDo(Game* game, Spot& spot, int32_t skillId, int32_t level, int32_t number) noexcept -> bool {
	if (number <= 0 || number >= d2r::rva::SrvDoSlots) {
		return false;
	}
	const auto function = pd2r::skills::VanillaSlot<SrvDoFn>(d2r::sig::SrvDoTable, number);
	auto* path = At<uint8_t*>(spot.owner, d2r::rva::UnitPath);
	if (function == nullptr || path == nullptr) {
		return false;
	}
	// srvdo 119 gives up while the player's path has no target point, as on a join
	uint16_t aim[2];
	const uint16_t here[2] = {static_cast<uint16_t>(spot.x), static_cast<uint16_t>(spot.y)};
	static_assert(PathTargetY == PathTargetX + 2);
	std::memcpy(aim, path + PathTargetX, sizeof(aim));
	std::memcpy(path + PathTargetX, here, sizeof(here));
	auto* flags = reinterpret_cast<uint32_t*>(reinterpret_cast<uint8_t*>(spot.owner) + d2r::rva::UnitMainFlags);
	const uint32_t done = *flags & SkillDone;
	t_spot = &spot;
	const bool ran = function(game, spot.owner, skillId, level) != 0;
	t_spot = nullptr;
	*flags = (*flags & ~SkillDone) | done;
	std::memcpy(path + PathTargetX, aim, sizeof(aim));
	return ran;
}

auto BindAgain(Game* game, Unit* player, const Pet& pet, int32_t level, bool* noSpot) noexcept -> bool {
	Unit* monster = pd2rx::revive::SpawnNear(game, player, pet.monster);
	*noSpot = monster == nullptr;
	if (monster == nullptr) {
		return false;
	}
	g_bind.flag(monster, 0x80000000u, 1);
	g_bind.reset(monster);
	g_bind.leaveRegion(At<void*>(game, GameMonsterRegions), monster);
	g_bind.release(game, monster, player);
	g_bind.leaveGroup(game, At<void*>(monster, UnitGroup));
	g_bind.clear(monster, 0);
	g_bind.cleanse(monster);
	if (!g_bind.bind(game, player, monster, pet.skill, level, g_bind.ownerValue(player), 1)) {
		pd2rx::revive::RemoveMonster(game, monster);
		return false;
	}
	g_bind.afterOne(monster, 1);
	g_bind.afterFlag(monster, 8, 1);
	g_bind.afterLast(monster);
	return true;
}

auto FindPlayer(Game* game, uint32_t id) noexcept -> Unit* {
	return game != nullptr ? d2r::Engine<Unit* (*)(Game*, int32_t, uint32_t) noexcept>(d2r::sig::FindUnit)(game, UnitPlayer, id) : nullptr;
}

void ReturnPets(Game* game, Unit* player, Spot& spot, Pet* pets, int taken, Guest* guest) noexcept;

// The level the local player's pet comes back at: their skill's now, else the one it was kept with
auto LocalLevel(Unit* player, const Pet& pet) noexcept -> int32_t {
	const int32_t now = SkillLevel(player, d2r::Engine<void* (*)(Unit*, int32_t, int32_t) noexcept>(d2r::sig::GetUnitSkill)(player, pet.skill, 0));
	return now > 0 ? now : pet.level;
}

auto PetMaxAt(Game* game, Unit* player, const Pet& pet, int32_t level) noexcept -> int32_t {
	const uint8_t* record = level > 0 ? d2r::api.getSkillRecord(d2r::DataFlag(game), pet.skill) : nullptr;
	return record != nullptr ? d2r::EvalCalc(game, player, record, d2r::rva::SkPetMaxCalc, pet.skill, level) : 0;
}

auto LocalPetMax(Game* game, Unit* player, const Pet& pet) noexcept -> int32_t {
	return PetMaxAt(game, player, pet, LocalLevel(player, pet));
}

// Drops the held pets that no longer have a place (summons::Stays); limitOf(held) is the most of its type there may be
template <typename Fn>
void TrimHeld(Game* game, Unit* player, Waiting& waiting, Fn limitOf) noexcept {
	const auto typeOf = [&](const Pet& pet) noexcept {
		const uint8_t* record = d2r::api.getSkillRecord(d2r::DataFlag(game), pet.skill);
		return record != nullptr ? PetType(record) : 0;
	};
	size_t stay = 0;
	for (size_t i = 0; i < waiting.heldCount; ++i) {
		const summons::Held held = waiting.held[i];
		const int type = typeOf(held.pet);
		int before = 0;
		for (size_t k = 0; k < stay; ++k) {
			before += typeOf(waiting.held[k].pet) == type ? 1 : 0;
		}
		if (summons::Stays(held, type > 0 ? CountPets(game, player, type) : 0, before, limitOf(held))) {
			waiting.held[stay++] = held;
		}
	}
	waiting.heldCount = stay;
}

// capOf(pet) is the cap of its type now
template <typename Fn>
void SeeCaps(Waiting& waiting, Fn capOf) noexcept {
	for (size_t i = 0; i < waiting.heldCount; ++i) {
		waiting.held[i].cap = persist::HighestCap(waiting.held[i].cap, capOf(waiting.held[i].pet));
	}
}

// Drops the held pets over the highest cap since the join
template <typename Fn>
void TrimToCap(Game* game, Unit* player, Waiting& waiting, Fn capOf) noexcept {
	SeeCaps(waiting, capOf);
	const size_t before = waiting.heldCount;
	TrimHeld(game, player, waiting, [](const summons::Held& held) noexcept { return held.cap; });
	if (waiting.heldCount < before && GuestLine()) {
		plog::Info("bind and summon: %zu waiting pets of player %u over the pet cap, not kept", before - waiting.heldCount,
		           At<uint32_t>(player, d2r::rva::UnitIdField));
	}
}

// Game thread, after LocalPlayerReady
void __cdecl Restore(const D2RL::PluginContext*, void* data) noexcept {
	const auto playerId = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(data));
	Game* game = d2r::FindHostGame().game;
	Unit* player = FindPlayer(game, playerId);
	Spot spot {player, 0, 0, 0};
	if (player == nullptr || !d2r::UnitXY(player, &spot.x, &spot.y)) {
		plog::Warn("bind and summon: local player %u not found on the game thread; summons are not kept this game", playerId);
		return;
	}
	const uint32_t dataFlag = d2r::DataFlag(game);
	int64_t types = 0;
	if (!LayoutHolds(dataFlag) || PetTypes(dataFlag, &types) == nullptr) {
		return;  // the file stays
	}
	char name[16];
	PlayerName(player, name);
	Pet pets[summons::MaxPets] {};
	const int taken = TakePets(name, pets);
	g_waiting.heldCount = 0;
	if (summons::KeepsAfter(taken)) {
		g_localId = playerId;
	}
	if (taken == summons::Unreadable) {
		plog::Warn("bind and summon: the pets file could not be read or removed; it is left as it is for the next join, and no summons are kept this game");
	} else if (taken < 0) {
		++g_damaged;
		plog::Warn("bind and summon: damaged pets file ignored and removed");
	}
	if (taken > 0) {
		ReturnPets(game, player, spot, pets, taken, nullptr);
	}
}

// Makes `pet` again by its own skill at `spot`, at most `spot.due` of them; how many of its type there are more
auto MakeAgain(Game* game, Unit* player, Spot& spot, const Pet& pet, const uint8_t* record, int32_t level, bool guest) noexcept -> int {
	const int type = PetType(record);
	const int before = CountPets(game, player, type);
	const int32_t number = DoFunction(record);
	if (summons::WayBack(number) == summons::Way::Skeleton) {
		Unit* unit = RaiseWithoutCorpse(game, player, pet.skill, level, pet.monster, &spot);
		if (auto* monsterData = unit != nullptr ? At<uint8_t*>(unit, d2r::rva::UnitData) : nullptr; monsterData != nullptr) {
			if (!guest) {
				std::memcpy(monsterData + MonsterLook, pet.look, sizeof(pet.look));
			} else if (const uint8_t* variations = LookVariations(d2r::DataFlag(game), At<int32_t>(unit, d2r::rva::UnitClassId)); variations != nullptr) {
				summons::WearLook(monsterData + MonsterLook, pet.look, variations);
			}
		}
	} else {
		(void)RunOwnDo(game, spot, pet.skill, level, number);
	}
	return CountPets(game, player, type) - before;
}

// Game thread: the first `taken` of `pets` back at `spot`, within each skill's cap. Those with no free spot are held, and
// all of a guest's that do not come back.
void ReturnPets(Game* game, Unit* player, Spot& spot, Pet* pets, int taken, Guest* guest) noexcept {
	const uint32_t dataFlag = d2r::DataFlag(game);
	int64_t types = 0;
	(void)PetTypes(dataFlag, &types);
	Waiting& waiting = guest != nullptr ? *guest : g_waiting;
	waiting.heldCount = 0;
	waiting.retry = {.last = At<int32_t>(game, d2r::rva::GameFrame)};
	const auto hold = [&](const Pet& pet, bool off, bool noSpot = false) noexcept {
		if ((guest != nullptr || noSpot) && waiting.heldCount < waiting.held.size()) {
			waiting.held[waiting.heldCount++] = {pet, off, noSpot};
		}
	};
	const auto recordOf = [&](const Pet& pet) noexcept { return d2r::api.getSkillRecord(dataFlag, pet.skill); };
	Pet all[summons::MaxPets] {};  // the record as it came
	std::memcpy(all, pets, static_cast<size_t>(taken) * sizeof(Pet));
	size_t count = 0;  // the pets the settings still keep
	for (int i = 0; i < taken; ++i) {
		const uint8_t* record = recordOf(pets[i]);
		const bool keeps = record == nullptr ||
		                   summons::Keeps(g_settings, pets[i].demon != 0, At<int8_t>(record, SkClass), At<int32_t>(player, d2r::rva::UnitClassId));
		const summons::Place place = summons::PlaceAtJoin(keeps, guest != nullptr ? ListedLevel(player, pets[i].skill) : 1);
		if (place == summons::Place::Return) {
			pets[count++] = pets[i];
		} else {
			hold(pets[i], place == summons::Place::HoldOff);
		}
	}
	const auto levelOf = [&](const Pet& pet) noexcept {
		return guest != nullptr ? ListedLevel(player, pet.skill) : LocalLevel(player, pet);  // a guest's: never the record's own claim
	};
	uint32_t back = 0, demonsBack = 0, over = 0, failed = 0;
	const auto fail = [&](const Pet& pet, const char* why, bool noSpot = false) noexcept {
		++failed;
		if (guest == nullptr || GuestLine()) {
			plog::Warn("bind and summon: monster %d of skill %d not returned (%s)%s", pet.monster, pet.skill, why,
			           guest != nullptr ? "; the guest keeps it" : noSpot ? "; it stays in the record" : "");
		}
	};
	int demonType = 0;
	for (size_t i = 0; i < count; ++i) {
		const Pet& pet = pets[i];
		const uint8_t* record = recordOf(pet);
		const int type = record != nullptr ? PetType(record) : 0;
		const int32_t number = record != nullptr ? DoFunction(record) : 0;
		const summons::Way way = summons::WayBack(number);
		if (type <= 0 || type >= types || (way == summons::Way::Demon) != (pet.demon != 0) || !PartOn(way)) {
			fail(pet, "its skill does not summon it, or that part is off");
			hold(pet, true);
			pets[i].demon = 0;
			continue;
		}
		if (pet.demon != 0) {
			demonType = type;
			continue;
		}
		const int32_t level = levelOf(pet);
		const int32_t petMax = level > 0 ? d2r::EvalCalc(game, player, record, d2r::rva::SkPetMaxCalc, pet.skill, level) : 0;
		// Skills can share a pet type (the golems, the spirits), and one Raven cast makes several
		int kept = 0;
		for (size_t k = 0; k < count; ++k) {
			const uint8_t* other = pets[k].demon == 0 ? recordOf(pets[k]) : nullptr;
			kept += other != nullptr && PetType(other) == type ? 1 : 0;
		}
		const int before = CountPets(game, player, type);
		spot.due = summons::Due(before, kept, petMax);
		if (guest != nullptr && summons::PlaceFor(before, petMax, false) == summons::Place::Hold) {
			hold(pet, false);
			continue;
		}
		if (spot.due == 0) {
			over += before < kept ? 1 : 0;
			continue;
		}
		const int made = MakeAgain(game, player, spot, pet, record, level, guest != nullptr);
		if (made > 0) {
			back += static_cast<uint32_t>(made);
		} else {
			fail(pet, "no pet was made", true);
			hold(pet, false, true);
		}
	}
	if (demonType > 0) {
		int32_t out[summons::MaxPets];
		size_t outCount = 0;
		ForEachPet(game, player, demonType, [&](Unit* unit) noexcept {
			if (outCount < summons::MaxPets) {
				out[outCount++] = At<int32_t>(unit, d2r::rva::UnitClassId);
			}
		});
		bool missing[summons::MaxPets] {};
		(void)summons::MissingDemons(pets, count, out, outCount, g_settings.severalDemons || guest != nullptr, missing);
		for (size_t i = 0; i < count; ++i) {
			if (!missing[i]) {
				continue;
			}
			const int32_t level = levelOf(pets[i]);
			if (guest != nullptr) {
				const int32_t petMax = level > 0 ? d2r::EvalCalc(game, player, recordOf(pets[i]), d2r::rva::SkPetMaxCalc, pets[i].skill, level) : 0;
				const summons::Place place = summons::PlaceFor(CountPets(game, player, demonType), petMax, !g_settings.severalDemons);
				if (place == summons::Place::Over) {
					++over;
					continue;
				}
				if (place != summons::Place::Return) {
					hold(pets[i], place == summons::Place::HoldOff);
					continue;
				}
			}
			bool noSpot = false;
			if (level > 0 && BindAgain(game, player, pets[i], level, &noSpot)) {
				++demonsBack;
			} else {
				fail(pets[i], "not bound again", noSpot);
				hold(pets[i], false, noSpot);
			}
		}
	}
	const int demonsOut = demonType > 0 ? CountPets(game, player, demonType) : 0;
	g_restored += back + demonsBack;
	g_failed += failed;
	// One Raven cast can have made the pet of a line that failed before it: never more than the record had
	TrimHeld(game, player, waiting, [&](const summons::Held& held) noexcept {
		const uint8_t* record = recordOf(held.pet);
		int kept = 0;
		for (int i = 0; i < taken; ++i) {
			const uint8_t* other = recordOf(all[i]);
			kept += record != nullptr && other != nullptr && PetType(other) == PetType(record) ? 1 : 0;
		}
		return kept;
	});
	SeeCaps(waiting, [&](const Pet& pet) noexcept { return PetMaxAt(game, player, pet, levelOf(pet)); });
	if (guest != nullptr) {
		if (GuestLine()) {
			plog::Info("bind and summon: guest %u: returned %u summons and %u bound demons (%d in its record, %d demons out, %u over the pet cap, %zu still in the "
			           "record)", guest->id, back, demonsBack, taken, demonsOut, over, guest->heldCount);
		}
		return;
	}
	plog::Info("bind and summon: returned %u summons and %u bound demons (%d kept, %d demons out, %u over the pet cap, %u failed, %u off in the settings, %zu wait for a free spot)",
	           back, demonsBack, taken, demonsOut, over, failed, static_cast<uint32_t>(taken - count), waiting.heldCount);
}

auto GuestPetMax(Game* game, Unit* player, const Pet& pet) noexcept -> int32_t {
	return PetMaxAt(game, player, pet, ListedLevel(player, pet.skill));
}

// Game thread: one held pet with no free spot, tried again. `guest` null: the local player's.
void RetryHeld(Game* game, uint32_t id, Guest* guest) noexcept {
	Waiting& waiting = guest != nullptr ? *guest : g_waiting;
	if (id == NoPlayer || waiting.heldCount == 0) {
		return;
	}
	Unit* player = FindPlayer(game, id);
	Spot spot {player, 0, 0, 1};
	if (player == nullptr || !Readable(game, player) || !d2r::UnitXY(player, &spot.x, &spot.y)) {
		return;  // leaving
	}
	if (d2r::Engine<int32_t (*)(Unit*) noexcept>(d2r::sig::UnitDead)(player) != 0) {
		const size_t before = waiting.heldCount;
		waiting.heldCount = summons::LeftByDeath(waiting.held.data(), waiting.heldCount);
		if (waiting.heldCount < before && GuestLine()) {
			plog::Info("bind and summon: player %u died, %zu waiting pets not kept", id, before - waiting.heldCount);
		}
		return;
	}
	const auto capOf = [&](const Pet& pet) noexcept { return guest != nullptr ? GuestPetMax(game, player, pet) : LocalPetMax(game, player, pet); };
	const int32_t now = At<int32_t>(game, d2r::rva::GameFrame);
	if (!persist::RetryDue(waiting.retry, now)) {
		return;
	}
	TrimToCap(game, player, waiting, capOf);
	for (size_t i = 0; i < waiting.heldCount; ++i) {
		const summons::Held held = waiting.held[i];
		const uint8_t* record = d2r::api.getSkillRecord(d2r::DataFlag(game), held.pet.skill);
		if (record == nullptr || !summons::Again(held, CountPets(game, player, PetType(record)), capOf(held.pet), g_settings.severalDemons)) {
			continue;
		}
		const int32_t level = guest != nullptr ? ListedLevel(player, held.pet.skill) : LocalLevel(player, held.pet);
		bool noSpot = true;
		const bool made = held.pet.demon != 0 ? BindAgain(game, player, held.pet, level, &noSpot)
		                                      : MakeAgain(game, player, spot, held.pet, record, level, guest != nullptr) > 0;
		const bool ends = persist::RetryEnds(waiting.retry, now, made || !noSpot);
		// To the end: out of the list, or behind the others for the next search
		std::rotate(waiting.held.begin() + i, waiting.held.begin() + i + 1, waiting.held.begin() + waiting.heldCount);
		if (made || !noSpot) {
			waiting.retry.last = now - persist::RetryFrames;  // the next one at the next call
			--waiting.heldCount;
			++(made ? g_restored : g_failed);
		}
		if ((made || !noSpot || ends) && (guest == nullptr || GuestLine())) {
			plog::Info("bind and summon: monster %d of player %u %s, %zu still in the record", held.pet.monster, id,
			           made      ? "found a free spot"
			           : !noSpot ? "was refused at a free spot"
			                     : "found no free spot; the next join tries again",
			           waiting.heldCount);
		}
		return;
	}
}

void OnHostFrame(const D2RL::PluginContext*, const D2RL::Threads::HostFrameEvent*, void*) noexcept {
	Game* game = g_keepOn.load(std::memory_order_acquire) ? d2r::FindHostGame().game : nullptr;
	if (game == nullptr) {
		return;
	}
	RetryHeld(game, g_localId.load(), nullptr);
	(void)FindGuest(NoPlayer);  // forgets the guests of a game that was left
	for (Guest& guest : g_guests) {
		if (!guest.freed) {
			RetryHeld(game, guest.id, &guest);
		}
	}
}

// --- TCP/IP guests (guest_record.h) ---

namespace guests = pd2rx::guest_record;
static_assert(summons::MaxFileBytes <= guests::MaxSize);

// The record is there but cannot be read (locked by another program): NotNow, so no host's record replaces it
auto GuestLoad(const char* character, void* out, uint32_t capacity) noexcept -> uint32_t {
	try {
		const auto path = PetsPath(g_folder, character);
		std::error_code error;
		if (path.empty() || (!std::filesystem::exists(path, error) && !error)) {
			return 0;
		}
		uint8_t bytes[summons::MaxFileBytes + 1];
		size_t size = 0;
		if (error || !summons::ReadBytes(path, bytes, &size)) {
			return guests::NotNow;
		}
		Pet pets[summons::MaxPets] {};
		if (size > capacity || summons::Decode(bytes, size, pets) <= 0) {
			return 0;  // a damaged file is none; the host's first record replaces it
		}
		std::memcpy(out, bytes, size);
		return static_cast<uint32_t>(size);
	} catch (...) {
		return guests::NotNow;
	}
}

auto GuestStore(const char* character, const void* data, uint32_t size) noexcept -> bool {
	try {
		const auto path = PetsPath(g_folder, character);
		Pet pets[summons::MaxPets] {};
		if (path.empty() || (size != 0 && summons::Decode(static_cast<const uint8_t*>(data), size, pets) <= 0)) {
			return false;
		}
		if (size == 0) {
			std::error_code error;
			std::filesystem::remove(path, error);
			return !error;
		}
		return WriteBytes(path, data, size);
	} catch (...) {
		return false;
	}
}

// Null, or why the host does not take `pet` from a guest. Every number is checked against its table before a lookup.
auto WhyNotTaken(uint32_t dataFlag, Unit* player, const Pet& pet) noexcept -> const char* {
	dt::TableView skills;
	if (!Table(dataFlag, dt::TableId::Skills, SkClass + 1, &skills)) {
		return "the host cannot check it";
	}
	const uint8_t* record = static_cast<uint32_t>(pet.skill) < skills.rowCount ? d2r::api.getSkillRecord(dataFlag, pet.skill) : nullptr;
	if (record == nullptr) {
		return "there is no such skill";
	}
	summons::GuestFacts facts {.way = summons::WayBack(DoFunction(record)), .summon = At<int16_t>(record, d2r::rva::SkSummon)};
	int64_t types = 0;
	const uint8_t* petTypes = PetTypes(dataFlag, &types);
	const int type = PetType(record);
	facts.petType = petTypes != nullptr && type > 0 && type < types && summons::Follows(At<uint8_t>(petTypes, type * PetTypeBytes + PetTypeFlags));
	if (facts.way == summons::Way::Skeleton && g_skeletonsOn) {
		int32_t mode = 0;
		facts.raised = g_skeleton.summonClass(player, 0, pet.skill, 1, &mode, nullptr, nullptr);
	} else if (facts.way == summons::Way::Demon) {
		dt::TableView monsters, rows;
		if (!Table(dataFlag, dt::TableId::MonStats, MonStatsPet + 2, &monsters) || !Table(dataFlag, dt::TableId::MonPet, MonPetBindChance + 4, &rows)) {
			return "the host cannot check it";
		}
		const uint8_t* monster = Row(monsters, pet.monster);
		const uint8_t* looks = Looks(dataFlag, pet.monster);
		facts.monster = monster != nullptr && looks != nullptr;
		facts.modes = looks != nullptr ? looks[LooksModes] : uint8_t {0};
		const uint8_t* row = monster != nullptr ? Row(rows, At<uint16_t>(monster, MonStatsPet)) : nullptr;  // as D2R finds it; 0x7fff is none
		facts.bindChance = row != nullptr ? At<int32_t>(row, MonPetBindChance) : summons::NoCalc;
	}
	return summons::WhyNotMade(pet, facts);
}

auto GuestJoined(uint32_t id, const void* data, uint32_t size, char (&why)[guests::WhySize]) noexcept -> guests::Answer {
	Game* game = d2r::FindHostGame().game;
	Unit* player = FindPlayer(game, id);
	Spot spot {player, 0, 0, 0};
	if (player == nullptr || !d2r::UnitXY(player, &spot.x, &spot.y) || d2r::Engine<void* (*)(Unit*) noexcept>(d2r::sig::UnitRoom)(player) == nullptr ||
	    !Readable(game, player)) {
		return guests::Answer::NotYet;
	}
	Guest* guest = FindGuest(id);
	guest = guest != nullptr ? guest : FindGuest(NoPlayer);
	if (guest == nullptr) {
		std::snprintf(why, sizeof(why), "no room for another guest");
		return guests::Answer::Refused;
	}
	guest->id = id;
	guest->heldCount = 0;
	guest->freed = false;
	if (size == 0) {
		return guests::Answer::Taken;
	}
	Pet pets[summons::MaxPets] {};
	const int count = summons::Decode(static_cast<const uint8_t*>(data), size, pets);
	if (count <= 0) {
		std::snprintf(why, sizeof(why), "the record is damaged");
		return guests::Answer::Refused;
	}
	for (int i = 0; i < count; ++i) {  // all of them before the first comes back
		if (const char* problem = WhyNotTaken(d2r::DataFlag(game), player, pets[i])) {
			std::snprintf(why, sizeof(why), "pet %d, monster %d of skill %d: %s", i + 1, pets[i].monster, pets[i].skill, problem);
			return guests::Answer::Refused;
		}
	}
	ReturnPets(game, player, spot, pets, count, guest);
	return guests::Answer::Taken;
}

// The guest's pets out now, then the held ones that still have a place, as the file's bytes; 0 for none
auto GuestRecord(Game* game, Unit* player, Guest& guest, size_t* out, uint8_t* bytes) noexcept -> uint32_t {
	Pet pets[summons::MaxPets] {};
	size_t count = *out = Collect(game, player, pets);
	TrimToCap(game, player, guest, [&](const Pet& pet) noexcept { return GuestPetMax(game, player, pet); });
	for (size_t i = 0; i < guest.heldCount && count < summons::MaxPets; ++i) {
		pets[count++] = guest.held[i].pet;
	}
	return count != 0 ? static_cast<uint32_t>(summons::Encode(pets, count, bytes)) : 0;
}

auto GuestCurrent(uint32_t id, void* out, uint32_t capacity, uint32_t* size) noexcept -> bool {
	Game* game = d2r::FindHostGame().game;
	Guest* guest = id != NoPlayer ? FindGuest(id) : nullptr;
	if (guest == nullptr || game == nullptr || capacity < summons::MaxFileBytes) {
		return false;
	}
	Unit* player = FindPlayer(game, id);
	const bool readable = player != nullptr && Readable(game, player);
	size_t live = 0;
	if (readable) {
		*size = GuestRecord(game, player, *guest, &live, static_cast<uint8_t*>(out));
	}
	if (guest->freed && live == 0) {  // no pet table any more: its pets are not gone, the player is leaving
		std::memcpy(out, guest->last, guest->lastSize);
		*size = guest->lastSize;
		return true;
	}
	guest->freed = false;
	return readable;
}

void GuestLeft(uint32_t id) noexcept {
	Guest* guest = id != NoPlayer ? FindGuest(id) : nullptr;
	if (guest != nullptr) {
		guest->id = NoPlayer;
	}
}

// D2R is about to free this player's pet table: a guest's record is taken now
void GuestPetsFreed(Game* game, Unit* player) noexcept {
	if (!g_keepOn.load(std::memory_order_acquire) || game == nullptr || player == nullptr || At<int32_t>(player, d2r::rva::UnitType) != UnitPlayer) {
		return;
	}
	Guest* guest = FindGuest(At<uint32_t>(player, d2r::rva::UnitIdField));
	if (guest != nullptr && !guest->freed && Readable(game, player)) {
		size_t live = 0;
		guest->lastSize = GuestRecord(game, player, *guest, &live, guest->last);
		guest->freed = true;
	}
}

constexpr guests::Feature GuestPets {.kind = guests::Kind::BoundPets, .version = 1, .name = "summon", .load = GuestLoad,
                                     .store = GuestStore, .joined = GuestJoined, .current = GuestCurrent, .left = GuestLeft};

auto StartGuests(const D2RL::PluginContext* context) noexcept -> const char* {
	const char* why = nullptr;
	if (!Resolved({&d2r::sig::UnitCoords, &d2r::sig::UnitRoom}, &why)) {
		return why;
	}
	if (context->QueryService(&g_tables) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasDataTableServiceField(g_tables, D2RL::DataTableServiceRequiredSize)) {
		return "data table service";
	}
	g_context = context;
	return guests::Register(context, GuestPets);
}

void __cdecl OnSession(const D2RL::PluginContext* context, const D2RL::Lifecycle::GameplayEvent* event, void*) noexcept {
	if (event == nullptr || !g_keepOn.load(std::memory_order_acquire)) {
		return;
	}
	g_localId = NoPlayer;  // until Restore finds the new game's player; a leave before that keeps the old file
	if (event->kind == D2RL::Lifecycle::GameplayEventKind::LocalPlayerReady) {
		// A guest has no local authoritative game: the queue refuses, and the host returns its pets (GuestJoined)
		(void)g_threads->runOnGameThread(context, Restore, reinterpret_cast<void*>(static_cast<uintptr_t>(event->playerId)));
	} else {
		g_forgetGuests = true;
	}
}

// --- Raise Skeleton and Raise Skeletal Mage without a corpse -------------------------------------------------------------

auto CorpseFree(Unit* unit, int32_t skillId) noexcept -> bool {
	return g_corpseFreeOn.load(std::memory_order_acquire) && (skillId == RaiseSkeleton || skillId == RaiseSkeletalMage) && unit != nullptr &&
	       At<int32_t>(unit, d2r::rva::UnitType) == UnitPlayer;
}

// Start 15 refuses the cast with no corpse under the cursor
auto StartWithoutCorpse(Game* game, Unit* unit, int32_t skillId, int32_t level) noexcept -> int64_t {
	const int64_t started = g_start15(game, unit, skillId, level);
	return started == 0 && CorpseFree(unit, skillId) ? 1 : started;
}

// The client's start 20 (0x2b0fc0) has the same test, and without it the client never asks for the cast. It keeps the
// corpse's place for the raise effect; here that is the cast's target, or the player.
auto ClientStartWithoutCorpse(Unit* unit, int32_t skillId, int32_t level) noexcept -> int32_t {
	const int32_t started = g_clientStart20(unit, skillId, level);
	if (started != 0 || !CorpseFree(unit, skillId)) {
		return started;
	}
	auto* used = d2r::Engine<uint8_t* (*)(Unit*) noexcept>(d2r::sig::CurrentSkill)(unit);
	const uint8_t* path = At<const uint8_t*>(unit, d2r::rva::UnitPath);
	if (used == nullptr || path == nullptr) {
		return 0;
	}
	int32_t x = At<uint16_t>(path, PathTargetX), y = At<uint16_t>(path, PathTargetY);
	if ((x == 0 || y == 0) && !d2r::UnitXY(unit, &x, &y)) {
		return 0;
	}
	std::memcpy(used + SkillNodeX, &x, sizeof(x));
	std::memcpy(used + SkillNodeY, &y, sizeof(y));
	return 1;
}

// With a corpse, D2R's do; the start's own test tells which
auto DoWithoutCorpse(Game* game, Unit* unit, int32_t skillId, int32_t level) noexcept -> int64_t {
	if (game == nullptr || !CorpseFree(unit, skillId) || g_start15(game, unit, skillId, level) != 0) {
		return g_do31(game, unit, skillId, level);
	}
	if (RaiseWithoutCorpse(game, unit, skillId, level, -1, nullptr) == nullptr) {
		return 0;
	}
	++g_corpseFree;
	static std::atomic<bool> seen {false};
	LogFirst(seen, "bind and summon: skill %d raised a skeleton without a corpse", skillId);
	return 1;
}

// --- Install --------------------------------------------------------------------------------------------------------------

auto Found(const char* pattern, int offset, uint64_t* rva) noexcept -> bool {
	return sigscan::ScanUnique(d2r::imageBase, pattern, offset, rva) == 1;
}

// The target of the E8 call at `rva`
template <typename Fn>
auto CallAt(uint64_t rva, Fn* out) noexcept -> bool {
	const auto* call = reinterpret_cast<const uint8_t*>(d2r::imageBase + rva);
	if (*call != 0xE8) {
		return false;
	}
	*out = reinterpret_cast<Fn>(reinterpret_cast<uintptr_t>(call) + 5 + static_cast<int64_t>(At<int32_t>(call, 1)));
	return true;
}

auto Resolved(std::initializer_list<const sigscan::Entry*> entries, const char** why) noexcept -> bool {
	for (const sigscan::Entry* entry : entries) {
		if (entry->state != sigscan::State::Ok) {
			*why = entry->name;
			return false;
		}
	}
	return true;
}

auto FindSkeletonSteps(uint64_t* entry, const char** why) noexcept -> bool {
	uint64_t head = 0, tail = 0;
	SkeletonSteps s;
	if (!Resolved({&d2r::sig::SummonPet, &d2r::sig::SetPetLevel, &d2r::sig::PetSkillStats, &d2r::sig::AddPetToParty, &d2r::sig::GetSkillRecord,
	               &d2r::sig::EvalSkillCalc}, why)) {
		return false;
	}
	*why = "Raise Skeleton's steps";
	if (!Found(SkeletonClassPattern, 0, &head) || !Found(SkeletonTailPattern, 0, &tail) || !CallAt(head + 0x20, &s.summonClass) ||
	    !CallAt(tail + 0x56, &s.bonus) || !CallAt(tail + 0x5e, &s.ownerValue) || !CallAt(tail + 0x86, &s.extra) ||
	    !CallAt(tail + 0x8e, &s.ownerAi)) {
		return false;
	}
	g_skeleton = s;
	*entry = tail - SkeletonTailFromEntry;
	*why = nullptr;
	return true;
}

auto FindBindSteps(const char** why) noexcept -> bool {
	uint64_t at = 0, flag = 0;
	BindSteps b;
	*why = "Bind Demon's steps";
	if (!Found(BindPattern, 0, &at) || !Found(PetFlagPattern, 0, &flag) || !CallAt(flag + 0xb, &b.flag) || !CallAt(at + 0x03, &b.reset) ||
	    !CallAt(at + 0x12, &b.leaveRegion) || !CallAt(at + 0x20, &b.release) || !CallAt(at + 0x2f, &b.leaveGroup) ||
	    !CallAt(at + 0x39, &b.clear) || !CallAt(at + 0x41, &b.cleanse) || !CallAt(at + 0x49, &b.ownerValue) || !CallAt(at + 0x68, &b.bind) ||
	    !CallAt(at + 0x79, &b.afterOne) || !CallAt(at + 0x8a, &b.afterFlag) || !CallAt(at + 0x92, &b.afterLast)) {
		return false;
	}
	*why = nullptr;
	g_bind = b;
	return Resolved({&d2r::sig::UnitCoords, &d2r::sig::UnitRoom, &d2r::sig::RoomAtXY, &d2r::sig::FindFreeSpot, &d2r::sig::SpawnMonster,
	                 &d2r::sig::RoomUnitRemoved, &d2r::sig::RemoveUnit}, why);
}

// The folder of core-rules' own settings file, where the old plugin's settings and fallback pets are
void ReadSettings(const D2RL::PluginContext* context) {
	if (context->pluginConfigPath == nullptr) {
		plog::Warn("bind and summon: no config folder; default settings");
		return;
	}
	const auto folder = std::filesystem::path(context->pluginConfigPath).parent_path();
	g_oldFolder = folder / "bind-and-summon";
	for (const char* file : {"bindandsummon.toml", "bind-and-summon.toml"}) {  // the first one found wins, as before
		std::ifstream in(folder / file, std::ios::binary);
		if (in) {
			const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
			g_settings = summons::ParseSettings(text);
			plog::Info("bind and summon: settings from %s", file);
			return;
		}
	}
}

auto StartKeeping(const D2RL::PluginContext* context, const char** why) -> bool {
	if (!Resolved({&d2r::sig::UnitPlayerData, &d2r::sig::DataTables, &d2r::sig::PetEntry, &d2r::sig::FindUnit, &d2r::sig::GetSkillRecord,
	               &d2r::sig::EvalSkillCalc, &d2r::sig::GetUnitSkill, &d2r::sig::UnitSkillLevel, &d2r::sig::GameKey, &d2r::sig::GameById,
	               &d2r::sig::UnitDead, &d2r::sig::UnitCoords}, why)) {
		return false;
	}
	const D2RL::LifecycleService* lifecycle = nullptr;
	if (context->QueryService(&g_threads) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasThreadServiceField(g_threads, D2RL::ThreadServiceRegisterHostFrameCallbackFieldEnd) ||
	    context->QueryService(&lifecycle) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasLifecycleServiceField(lifecycle, D2RL::LifecycleServiceRequiredSize)) {
		*why = "thread or lifecycle service";
		return false;
	}
	g_folder = pd2::waypoints::ModSaveFolder(context, why);
	if (g_folder.empty()) {
		return false;
	}
	*why = "pet table free";
	uint64_t petFree = 0;
	if (!Found(PetFreePattern, -14, &petFree) ||
	    !context->InstallInlineHook(petFree, PetFreeEntry, sizeof(PetFreeEntry), &PetFreeHook, &g_petFree)) {
		return false;
	}
	*why = "session listener";
	for (const auto kind : {D2RL::Lifecycle::GameplayEventKind::LocalPlayerReady, D2RL::Lifecycle::GameplayEventKind::GameLeft}) {
		const D2RL::Lifecycle::GameplayEventListener listener {
			.structSize = D2RL::Lifecycle::GameplayEventListenerSize, .kind = kind, .callback = OnSession};
		D2RL::Lifecycle::ListenerHandle handle = D2RL::Lifecycle::InvalidHandle;
		if (lifecycle->registerGameplayEventListener(context, &listener, &handle) != D2RL::Lifecycle::Result::Success) {
			return false;
		}
	}
	*why = "host frame callback";
	const D2RL::Threads::HostFrameCallbackRegistration frame {
		.structSize = D2RL::Threads::HostFrameCallbackRegistrationSize, .everyFrames = HostEveryFrames, .callback = OnHostFrame};
	D2RL::Threads::CallbackHandle callback = D2RL::Threads::InvalidCallbackHandle;
	if (g_threads->registerHostFrameCallback(context, &frame, &callback) != D2RL::Threads::Result::Success) {
		return false;
	}
	*why = nullptr;
	return true;
}

// Slots 15 and 31 of D2R's server tables and 20 of its client starts, replaced through sdk_functions.h.
// The client start last: it is what lets a cast begin.
auto WrapCorpseSlots(uint64_t skeletonDo, const char** why) noexcept -> bool {
	if (!Resolved({&d2r::sig::SrvStTable, &d2r::sig::SrvDoTable, &d2r::sig::CltStTable, &d2r::sig::CurrentSkill, &d2r::sig::UnitCoords}, why)) {
		return false;
	}
	const uint64_t start = sdk_functions::SlotFunction(d2r::sig::SrvStTable, StartNeedsCorpse);
	const uint64_t own = d2r::imageBase + skeletonDo;
	*why = "start slot 15 is not D2R's";
	if (start == 0 || std::memcmp(reinterpret_cast<const void*>(start), StartEntry, sizeof(StartEntry)) != 0) {
		return false;
	}
	const uint64_t clientStart = sdk_functions::SlotFunction(d2r::sig::CltStTable, ClientStartNeedsCorpse);
	*why = "client start slot 20 is not D2R's";
	if (clientStart == 0 || std::memcmp(reinterpret_cast<const void*>(clientStart), ClientStartEntry, sizeof(ClientStartEntry)) != 0) {
		return false;
	}
	g_clientStart20 = reinterpret_cast<pd2r::skills::CltDoFn>(clientStart);
	g_start15 = reinterpret_cast<SrvDoFn>(start);
	g_do31 = reinterpret_cast<SrvDoFn>(own);
	*why = "do slot 31 is not D2R's";
	if (!sdk_functions::Replace(d2r::sig::SrvDoTable, DoRaiseSkeleton, own, reinterpret_cast<const void*>(&DoWithoutCorpse))) {
		return false;
	}
	*why = "start slot 15 refused";
	if (!sdk_functions::Replace(d2r::sig::SrvStTable, StartNeedsCorpse, start, reinterpret_cast<const void*>(&StartWithoutCorpse))) {
		return false;
	}
	*why = "client start slot 20 refused";
	if (!sdk_functions::Replace(d2r::sig::CltStTable, ClientStartNeedsCorpse, clientStart, reinterpret_cast<const void*>(&ClientStartWithoutCorpse))) {
		return false;
	}
	*why = nullptr;
	return true;
}

void Counters(char* out, size_t size) noexcept {
	std::snprintf(out, size, "bind and summon: kept %u, returned %u, failed %u, damaged files %u, raised without a corpse %u", g_kept.load(),
	              g_restored.load(), g_failed.load(), g_damaged.load(), g_corpseFree.load());
}

parts::CountersReg g_counters(162, Counters);

auto Off(const char* part, const char* why, char* failed, size_t size) noexcept -> void {
	plog::Warn("bind and summon: %s off (%s)", part, why != nullptr ? why : "unknown");
	const size_t used = std::strlen(failed);
	std::snprintf(failed + used, size - used, "%s%s", used != 0 ? ", " : "", part);
}

}  // namespace

auto InstallBindAndSummon(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> bool {
	char failed[96] = "";
	const char* why = nullptr;
	try {
		ReadSettings(context);
	} catch (...) {
		plog::Warn("bind and summon: settings not readable; defaults");
	}
	uint64_t skeletonDo = 0;
	g_skeletonsOn = FindSkeletonSteps(&skeletonDo, &why);
	if (!g_skeletonsOn) {
		Off("skeletons", why, failed, sizeof(failed));
	}
	if (g_settings.corpseFree) {
		why = "Raise Skeleton's steps";
		const bool on = g_skeletonsOn && WrapCorpseSlots(skeletonDo, &why);
		g_corpseFreeOn.store(on, std::memory_order_release);
		if (!on) {
			Off("corpse-free skeletons", why, failed, sizeof(failed));
		}
	}
	why = nullptr;
	g_castsOn = Resolved({&d2r::sig::SummonPet, &d2r::sig::SrvDoTable}, &why);
	if (g_castsOn) {
		g_castsOn = context->InstallInlineHook(d2r::sig::SummonPet.rva, SummonEntry, sizeof(SummonEntry), &SummonHook, &g_summon);
		why = "summon hook";
	}
	if (!g_castsOn) {
		Off("other summons", why, failed, sizeof(failed));
	}
	g_demonsOn = FindBindSteps(&why);
	if (!g_demonsOn) {
		Off("bound demons", why, failed, sizeof(failed));
	}
	bool keep = false;
	try {
		keep = StartKeeping(context, &why);
	} catch (...) {
		why = "save folder";
	}
	g_keepOn.store(keep, std::memory_order_release);
	if (!keep) {
		Off("keeping", why, failed, sizeof(failed));
	}
	const char* guestWhy = keep ? StartGuests(context) : "keeping is off";
	if (guestWhy != nullptr) {
		plog::Warn("bind and summon: TCP/IP guests keep no summons (%s)", guestWhy);
	}
	plog::Info("bind and summon: keeping %s (skeletons %s, other summons %s, bound demons %s, guests %s), corpse-free skeletons %s", keep ? "on" : "off",
	           g_skeletonsOn ? "on" : "off", g_castsOn ? "on" : "off", g_demonsOn ? "on" : "off", guestWhy == nullptr ? "on" : "off",
	           g_corpseFreeOn.load() ? "on" : g_settings.corpseFree ? "off" : "off in the settings");
	const size_t used = std::strlen(report);
	if (used < reportSize) {
		std::snprintf(report + used, reportSize - used, "%sbind and summon%s%s%s", used != 0 ? "; " : "", failed[0] != '\0' ? " FAILED (" : "", failed,
		              failed[0] != '\0' ? ")" : "");
	}
	return failed[0] == '\0';
}

PD2R_RULE(InstallBindAndSummon, 10080)
