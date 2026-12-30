// Revives come back (BRODIABLO/Diablo#1115, after the Revive Overhaul, #849): when the local player leaves a game, each
// of their revives' monster class and level is kept in a per-character record in the mod's save folder; on the next
// join each kept revive is raised next to the player as their revive, within Revive's pet cap, and the record is
// removed. The record's rules are revive_persist.h (host-checked by plugin/tests/revive_persist_check.cpp).
//
// Capture: the overhaul's minion step (revive_overhaul.cpp StepDistance, game thread) reports every monster in state 96
// with its owner; a revive of the local player is stamped with the game frame (game +0x170), and OnHostFrame stamps one that
// takes no step in a crowd while it is still found alive (SeeAlive). The SDK's monster death
// event drops a revive something killed; leaving kills every pet with no killer before GameLeft, so a killerless death
// is only stamped (KeptAtLeave). At GameLeft (UI thread) the revives still out are written to
// "<character>.pd2rx-revives", or any old record is removed when none is out.
//
// TCP/IP guests (BRODIABLO/Diablo#1336): the same file, on the guest's machine. The host tracks each guest's revives as the
// local player's and guest_record.cpp carries them: the guest sends its file at join, the host refuses it whole unless
// Revive could have made every line (WhyNotRaisable), raises it as Restore does, and sends back what is out, at most once a
// second, so a dropped connection keeps them too.
//
// Restore: LocalPlayerReady (UI thread) queues one game-thread job. It finds the player (FindUnit), reads its name
// (player data +0, 16 bytes), reads and removes the record, and caps the kept list with Revive's petmax at the player's
// Revive level, less the revives already out (the Revive pet type's entry count). Each revive then comes back the way
// D2R's own Revive raises a corpse: the monster is spawned next to the player (RoomAtXY, FindFreeSpot, SpawnMonster, as
// monster_kits.cpp's SummonAt), its level stat (12) set to the kept level, and PD2R's Revive do (SrvDoRevive, srvdo 58)
// runs with that monster as its target. D2R's do (0x55e7e0) reads its target from one call, SkillTargetUnit at
// 0x55e8d2, and checks it only in the server validator (0x55a510, which the overhaul hooks); nothing after the validator
// needs a dead unit (transform 0x55f8e0, life roll, PetSkillStats 0x55ef80, owner, AI event, state 96 at 0x55eb6e, pet
// add 0x58d950 with petmax; D2MOO SkillNec.cpp:1490-1587). So while RestoringRevive() names the monster, that call
// returns it, PD2R's do targets it and the validator admits it. A monster the do does not turn into a revive is
// removed again (RoomUnitRemoved, RemoveUnit, as core-events' invaders.cpp removes a unit).
//
// Elite revives (BRODIABLO/Diablo#1116): when first seen, an elite revive's type flags, name seed, superunique row, umods
// and Aura Enchanted aura are read (revive_overhaul.cpp ReadElite) and kept on its record line; on restore the spawned
// monster is given them back (MakeElite: fields written, D2R's umod inits run, the kept aura added and started) before
// the do, whose CaptureAura / RestoreAura keep the aura through the revive. Nothing is rerolled. Each elite kept or
// restored logs one line; the restored one is read back from the raised revive.
//
// No free spot (BRODIABLO/Diablo#1687): a kept revive SpawnNear finds no spot for is held (Owner::held). It stays in the record,
// after the revives out, and OnHostFrame tries it again (revive_persist.h Retry) up to the pet cap. A cap that is lower for a
// moment (gear on the other weapon) drops none. Held revives go when their owner dies, as the ones out do.
//
// No SDK service spawns a server monster, raises a revive or names a do's target, so the target call is redirected
// (RedirectCall, found by one unique signature) and D2R's functions are called directly.
#include "common.h"
#include "registry.h"

#include "revive_overhaul.h"
#include "revive_persist.h"
#include "save_folder.h"
#include "spawn_near.h"

#include "../item_rules.h"
#include "../sdk_functions/guest_record.h"
#include "host_game.h"
#include "log.h"
#include "part_registry.h"
#include "sig.h"

#include <D2RLPlugin/lifecycle.h>
#include <D2RLPlugin/threads.h>

#include <array>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <system_error>

namespace {

using d2r::At;
using d2r::Game;
using d2r::Unit;
namespace persist = pd2rx::revive::persist;

constexpr int32_t UnitPlayer = 0, UnitMonster = 1;
constexpr int32_t ReviveSkill = 95, StatLevel = 12, StateRevive = 96;
constexpr uint32_t NoPlayer = 0xffffffffu;
constexpr size_t MaxTracked = 64;
constexpr size_t MaxOwners = 9;  // the local player and up to 8 guests
constexpr uint32_t HostEveryFrames = 5;
constexpr size_t NameSize = 16;  // player data +0: the character name

// D2R's Revive do (0x55e7e0): its target call (E8 at +15, 0x55e8d2 -> SkillTargetUnit 0x48fe20), then `mov rbp,rax /
// test rax,rax / jz`, then the server validator call (game, caster, target). One match (0x55e8c3).
constexpr const char* TargetCallPattern =
	"45 33 ED 49 8B D6 3B FB 48 8B CE 44 0F 4C EF E8 ?? ?? ?? ?? 48 8B E8 48 85 C0 0F 84 ?? ?? ?? ?? 4C 8B C0 49 8B D6 48 8B CE E8";
constexpr uint32_t TargetCallAt = 15;

// The spot search, as monster_kits.cpp's SummonAt passes it (D2R's red portal's arguments)
constexpr uint32_t SpotSize = 3, SpotMask = 0x400;
constexpr uint64_t SpotRings = 5;
constexpr int32_t SpotTries = 100;
constexpr int32_t ModeNeutral = 1;
constexpr int16_t SpawnFlags = 0x42;

using TargetFn = Unit* (*)(Game*, Unit*) noexcept;

struct Tracked {
	uint32_t monsterId = 0;
	int32_t classId = -1;
	int32_t level = 0;
	int32_t frame = 0;
	int32_t diedFrame = persist::NotDead;
	int32_t bornFrame = 0;
	int32_t lifetime = 0;  // frames, Revive's calc2 at the owner's level when first seen
	persist::Elite elite {};  // #1116: read when first seen
};

const D2RL::ThreadService* g_threads = nullptr;
TargetFn g_target = nullptr;
std::filesystem::path g_folder;
std::atomic<bool> g_on {false};

// Written by the game thread (step, restore), the server thread (death) and the UI thread (leave)
std::mutex g_lock;
struct Owner {
	uint32_t id = NoPlayer;
	std::array<Tracked, MaxTracked> tracked {};
	size_t count = 0;
	int32_t newestFrame = 0;
	std::array<persist::Kept, persist::MaxKept> held {};  // no free spot yet
	size_t heldCount = 0;
	int32_t highestCap = 0;  // since the join
	persist::Retry retry {};
};
std::array<Owner, MaxOwners> g_owners {};
Owner& g_local = g_owners[0];  // the others are guests, from their record's verdict until they leave
char g_localName[NameSize] {};

std::atomic<uint32_t> g_kept {0}, g_restored {0}, g_failed {0}, g_damaged {0};

thread_local Unit* t_restoring = nullptr;

auto RedirectedTarget(Game* game, Unit* unit) noexcept -> Unit* {
	return t_restoring != nullptr ? t_restoring : g_target(game, unit);
}

constexpr uint32_t MaxLogs = 16;
std::atomic<uint32_t> g_logs {0};
constexpr uint32_t MaxDropLogs = 64;  // a game: why each revive that was out is not kept
std::atomic<uint32_t> g_dropLogs {0};

void LogDrop(const Tracked& revive, const char* why, int32_t newestFrame) noexcept {
	if (++g_dropLogs <= MaxDropLogs) {
		plog::Info("revive persist: revive %u %s, not kept (last seen frame %d, died %d, newest %d)", revive.monsterId, why, revive.frame,
		           revive.diedFrame, newestFrame);
	}
}

// Before Prune and at leave: the revives neither keeps; g_lock is held
void LogUnkept(const Owner& owner) noexcept {
	for (size_t i = 0; i < owner.count; ++i) {
		const Tracked& revive = owner.tracked[i];
		if (!persist::KeptAtLeave(revive.frame, revive.diedFrame, owner.newestFrame)) {
			LogDrop(revive, revive.diedFrame == persist::NotDead ? "no longer found" : "gone", owner.newestFrame);
		}
	}
}

void Reset(Owner& owner, uint32_t id) noexcept {
	owner.id = id;
	owner.count = 0;
	owner.newestFrame = 0;
	owner.heldCount = 0;
	owner.highestCap = 0;
}

// The held revives after the `count` in `kept`; g_lock is held
auto AddHeld(const Owner& owner, persist::Kept* kept, size_t count) noexcept -> size_t {
	for (size_t i = 0; i < owner.heldCount && count < persist::MaxKept; ++i) {
		kept[count++] = owner.held[i];
	}
	return count;
}

auto FindOwner(uint32_t id) noexcept -> Owner* {
	for (Owner& owner : g_owners) {
		if (id != NoPlayer && owner.id == id) {
			return &owner;
		}
	}
	return nullptr;
}

void ForgetGuests() noexcept {
	for (size_t i = 1; i < g_owners.size(); ++i) {
		Reset(g_owners[i], NoPlayer);
	}
}

// Server thread. A death with a killer drops the revive; a killerless one is stamped with the frame: the leave's
// teardown kills every pet that way (KeptAtLeave tells it from Revive's duration running out).
void OnMonsterDeath(const D2RL::PluginContext*, const D2RL::Lifecycle::MonsterDeathEvent* event, void*) noexcept {
	if (event == nullptr) {
		return;
	}
	const bool killerless = event->killer.id == D2RL::Lifecycle::InvalidUnitId;
	Game* game = killerless ? d2r::FindHostGame().game : nullptr;
	const int32_t frame = game != nullptr ? At<int32_t>(game, d2r::rva::GameFrame) : persist::NotDead;
	std::lock_guard lock(g_lock);
	for (Owner& owner : g_owners) {
		for (size_t i = 0; i < owner.count; ++i) {
			Tracked& revive = owner.tracked[i];
			if (revive.monsterId != event->monster.id) {
				continue;
			}
			const bool killed = frame == persist::NotDead;
			if (killed || persist::Expired(revive.bornFrame, frame, revive.lifetime)) {
				LogDrop(revive, killed ? "killed" : "expired", owner.newestFrame);
				revive = owner.tracked[--owner.count];
			} else {
				revive.diedFrame = frame;
			}
			return;
		}
	}
}

// One line per elite revive kept or restored (#1116): the log check matches a restored line to a kept one
void LogElite(const char* what, int32_t classId, const persist::Elite& elite) noexcept {
	if (!persist::IsElite(elite)) {
		return;
	}
	char umods[persist::MaxUMods * 4 + 1] {};
	persist::FormatUMods(elite, umods, sizeof(umods));
	plog::Info("revive persist: %s elite revive classId=%d type=0x%x seed=%u superunique=%u umods=%s aura=%d auraLevel=%d", what, classId,
	           static_cast<unsigned>(elite.typeFlags), static_cast<unsigned>(elite.nameSeed), static_cast<unsigned>(elite.superUnique),
	           umods, elite.auraSkill, elite.auraLevel);
}

auto SameElite(const persist::Elite& a, const persist::Elite& b) noexcept -> bool {
	return a.typeFlags == b.typeFlags && a.nameSeed == b.nameSeed && a.superUnique == b.superUnique &&
	       std::memcmp(a.umods, b.umods, sizeof(a.umods)) == 0 && a.auraSkill == b.auraSkill && a.auraLevel == b.auraLevel;
}

auto RecordPath(const char* name) -> std::filesystem::path {
	char file[NameSize + sizeof(persist::RecordSuffix)] {};
	if (g_folder.empty() || !persist::RecordFileName(name, file, sizeof(file))) {
		return {};
	}
	return g_folder / file;
}

// The character's record becomes `text`, through a temporary file; no text removes it
auto WriteRecord(const char* name, const char* text, size_t length) noexcept -> bool {
	try {
		const auto path = RecordPath(name);
		if (path.empty()) {
			return false;
		}
		std::error_code error;
		if (length == 0) {
			std::filesystem::remove(path, error);
			return !error;
		}
		auto temp = path;
		temp += L".tmp";
		{
			std::ofstream out(temp, std::ios::binary | std::ios::trunc);
			out.write(text, static_cast<std::streamsize>(length));
			out.close();
			if (!out) {
				return false;
			}
		}
		std::filesystem::rename(temp, path, error);
		if (error) {
			std::error_code ignored;
			std::filesystem::remove(temp, ignored);
		}
		return !error;
	} catch (...) {
		return false;
	}
}

// UI thread: the local player's revives still out go to the record; none out removes any old record
void Leave() noexcept {
	persist::Kept kept[persist::MaxKept] {};
	size_t count = 0;
	char name[NameSize] {};
	size_t tracked = 0, held = 0;
	{
		std::lock_guard lock(g_lock);
		ForgetGuests();
		tracked = g_local.count;
		if (g_local.id == NoPlayer) {
			return;  // no local authoritative game this session: a guest's record is Store's
		}
		LogUnkept(g_local);
		for (size_t i = 0; i < g_local.count && count < persist::MaxKept; ++i) {
			const Tracked& revive = g_local.tracked[i];
			if (persist::KeptAtLeave(revive.frame, revive.diedFrame, g_local.newestFrame)) {
				kept[count++] = {revive.classId, revive.level, revive.elite};
			}
		}
		held = count;
		count = AddHeld(g_local, kept, count);
		held = count - held;
		std::memcpy(name, g_localName, sizeof(name));
		Reset(g_local, NoPlayer);
		std::memset(g_localName, 0, sizeof(g_localName));
	}
	if (!persist::ValidCharacterName(name)) {
		return;
	}
	char text[persist::MaxRecordBytes] {};
	const size_t length = persist::Serialize(kept, count, text, sizeof(text));
	if (!WriteRecord(name, text, length)) {
		plog::Warn("revive persist: could not write the record; %zu revives not kept", count);
		return;
	}
	if (length == 0) {
		plog::Info("revive persist: kept 0 revives at leave (%zu tracked, %zu still out)", tracked, count);
		return;
	}
	g_kept += static_cast<uint32_t>(count);
	plog::Info("revive persist: kept %zu revives at leave (%zu tracked, %zu had no free spot)", count, tracked, held);
	for (size_t i = 0; i < count; ++i) {
		LogElite("kept", kept[i].classId, kept[i].elite);
	}
}

// The record's bytes, 0 when there is none; one byte more than MaxRecordBytes for a file that is too long
auto ReadRecord(const char* name, char (&text)[persist::MaxRecordBytes + 1]) noexcept -> size_t {
	try {
		const auto path = RecordPath(name);
		std::error_code error;
		if (path.empty() || !std::filesystem::exists(path, error)) {
			return 0;
		}
		std::ifstream in(path, std::ios::binary);
		in.read(text, sizeof(text));
		return static_cast<size_t>(in.gcount());
	} catch (...) {
		return 0;
	}
}

// Reads and removes the record; 0 when there is none, -1 when it is damaged
auto TakeRecord(const char* name, persist::Kept* out) noexcept -> int {
	char text[persist::MaxRecordBytes + 1] {};
	const size_t length = ReadRecord(name, text);
	if (length == 0) {
		return 0;
	}
	WriteRecord(name, nullptr, 0);
	const size_t count = persist::Parse(text, length, out);
	return count != 0 ? static_cast<int>(count) : -1;
}

// The spot search starts from the player and, when that fails, from points around them: in game the second and third
// spawns from the player's own cell found no spot once the first revive stood there.
constexpr int32_t SpawnStarts[][2] = {{0, 0}, {3, 0}, {-3, 0}, {0, 3}, {0, -3}, {3, 3}, {-3, -3}, {3, -3}, {-3, 3}};

}  // namespace

auto pd2rx::revive::SpawnNear(Game* game, Unit* player, int32_t classId) noexcept -> Unit* {
	int32_t origin[2] = {};
	d2r::Engine<void (*)(Unit*, int32_t*) noexcept>(d2r::sig::UnitCoords)(player, origin);
	void* room = d2r::Engine<void* (*)(Unit*) noexcept>(d2r::sig::UnitRoom)(player);
	for (const auto& start : SpawnStarts) {
		int32_t xy[2] = {origin[0] + start[0], origin[1] + start[1]};
		void* at = room != nullptr ? d2r::Engine<void* (*)(void*, int32_t, int32_t) noexcept>(d2r::sig::RoomAtXY)(room, xy[0], xy[1]) : nullptr;
		if (at == nullptr) {
			continue;
		}
		void* found = nullptr;
		d2r::Engine<void (*)(Game*, void*, int32_t*, uint32_t, uint32_t, void**, uint64_t, int32_t) noexcept>(d2r::sig::FindFreeSpot)(
			game, at, xy, SpotSize, SpotMask, &found, SpotRings, SpotTries);
		Unit* monster = found == nullptr ? nullptr
		                                 : d2r::Engine<Unit* (*)(Game*, void*, int32_t, int32_t, int32_t, int32_t, int32_t, int16_t) noexcept>(
		                                       d2r::sig::SpawnMonster)(game, found, xy[0], xy[1], classId, ModeNeutral, -1, SpawnFlags);
		if (monster != nullptr) {
			return monster;
		}
	}
	return nullptr;
}

void pd2rx::revive::RemoveMonster(Game* game, Unit* monster) noexcept {
	d2r::Engine<void (*)(void*, int32_t, int32_t) noexcept>(d2r::sig::RoomUnitRemoved)(
		d2r::Engine<void* (*)(Unit*) noexcept>(d2r::sig::UnitRoom)(monster), UnitMonster,
		static_cast<int32_t>(At<uint32_t>(monster, d2r::rva::UnitIdField)));
	d2r::Engine<void (*)(Game*, Unit*) noexcept>(d2r::sig::RemoveUnit)(game, monster);
}

namespace {

using pd2rx::revive::RemoveMonster;
using pd2rx::revive::SpawnNear;

auto ReviveLevel(Unit* player) noexcept -> int32_t {
	void* skill = d2r::Engine<void* (*)(Unit*, int32_t, int32_t) noexcept>(d2r::sig::GetUnitSkill)(player, ReviveSkill, 0);
	return skill != nullptr ? d2r::Engine<int32_t (*)(Unit*, void*, int32_t) noexcept>(d2r::sig::UnitSkillLevel)(player, skill, 1) : 0;
}

auto FindPlayer(Game* game, uint32_t id) noexcept -> Unit* {
	return game != nullptr ? d2r::Engine<Unit* (*)(Game*, int32_t, uint32_t) noexcept>(d2r::sig::FindUnit)(game, UnitPlayer, id) : nullptr;
}

void RaiseKept(Game* game, Unit* player, const uint8_t* playerData, const persist::Kept* kept, int taken) noexcept;

// Game thread, after LocalPlayerReady: the local player's name, then the kept revives back
void __cdecl Restore(const D2RL::PluginContext*, void* data) noexcept {
	const auto playerId = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(data));
	Game* game = d2r::FindHostGame().game;
	Unit* player = FindPlayer(game, playerId);
	const uint8_t* playerData = player != nullptr ? d2r::Engine<uint8_t* (*)(Unit*) noexcept>(d2r::sig::UnitPlayerData)(player) : nullptr;
	if (playerData == nullptr) {
		plog::Warn("revive persist: local player %u not found on the game thread; revives are not kept this game", playerId);
		return;
	}
	char name[NameSize] {};
	std::memcpy(name, playerData, NameSize - 1);
	{
		std::lock_guard lock(g_lock);
		Reset(g_local, playerId);
		std::memcpy(g_localName, name, sizeof(g_localName));
	}
	persist::Kept kept[persist::MaxKept] {};
	const int taken = TakeRecord(name, kept);
	if (taken < 0) {
		++g_damaged;
		plog::Warn("revive persist: damaged record ignored and removed");
		return;
	}
	if (taken != 0) {
		RaiseKept(game, player, playerData, kept, taken);
	}
}

struct Room {
	int32_t level = 0;  // the player's Revive level: 0 when they have none now
	int32_t petMax = 0, out = 0;
};

auto ReviveRoom(Game* game, Unit* player, const uint8_t* playerData) noexcept -> Room {
	const uint32_t dataFlag = d2r::DataFlag(game);
	const uint8_t* record = d2r::api.getSkillRecord(dataFlag, ReviveSkill);
	Room room {.level = record != nullptr ? ReviveLevel(player) : 0};
	if (room.level <= 0) {
		return room;
	}
	room.petMax = d2r::EvalCalc(game, player, record, d2r::rva::SkPetMaxCalc, ReviveSkill, room.level);
	void* pets = At<void*>(playerData, d2r::rva::PlayerPets);
	const uint8_t* entry = pets != nullptr ? d2r::Engine<uint8_t* (*)(uint32_t, void*, int32_t) noexcept>(d2r::sig::PetEntry)(
	                                             dataFlag, pets, At<uint8_t>(record, d2r::rva::SkPetType))
	                                       : nullptr;
	room.out = entry != nullptr ? At<int32_t>(entry, d2r::rva::PetCount) : 0;
	return room;
}

enum class Raised { Yes, NoSpot, No };

// Game thread: one kept revive next to the player as their revive
auto RaiseOne(Game* game, Unit* player, int32_t level, const persist::Kept& kept) noexcept -> Raised {
	Unit* monster = SpawnNear(game, player, kept.classId);
	if (monster == nullptr) {
		return Raised::NoSpot;
	}
	const bool elite = persist::IsElite(kept.elite);
	if (elite && !pd2rx::revive::MakeElite(monster, kept.elite)) {
		plog::Warn("revive persist: kept elite revive classId=%d not made elite again; removed", kept.classId);
		RemoveMonster(game, monster);
		return Raised::No;
	}
	// After the umods: a level umod (leveladd) does not move the kept level
	d2r::Engine<void (*)(Unit*, int32_t, int32_t, int32_t) noexcept>(d2r::sig::SetUnitStat)(monster, StatLevel, kept.level, 0);
	t_restoring = monster;
	const int64_t result = pd2r::skills::SrvDoRevive(game, player, ReviveSkill, level);
	t_restoring = nullptr;
	const int32_t revived = d2r::Engine<int32_t (*)(Unit*, int32_t) noexcept>(d2r::sig::UnitHasState)(monster, StateRevive);
	if (result == 0 || revived == 0) {
		plog::Warn("revive persist: kept revive classId=%d not raised (do result %lld, state 96 %d, mode %d); removed", kept.classId,
		           static_cast<long long>(result), revived, At<int32_t>(monster, d2r::rva::UnitMode));
		RemoveMonster(game, monster);
		return Raised::No;
	}
	if (elite) {
		persist::Elite back {};
		pd2rx::revive::ReadElite(monster, &back);
		if (SameElite(back, kept.elite)) {
			LogElite("restored", kept.classId, back);
		} else {
			char want[persist::MaxUMods * 4 + 1] {}, got[persist::MaxUMods * 4 + 1] {};
			persist::FormatUMods(kept.elite, want, sizeof(want));
			persist::FormatUMods(back, got, sizeof(got));
			plog::Warn("revive persist: elite revive classId=%d came back as type=0x%x umods=%s aura=%d, kept type=0x%x umods=%s aura=%d",
			           kept.classId, static_cast<unsigned>(back.typeFlags), got, back.auraSkill,
			           static_cast<unsigned>(kept.elite.typeFlags), want, kept.elite.auraSkill);
		}
	}
	pd2rx::revive::TrackRevive(monster, player);  // out from now on, not from its first step
	return Raised::Yes;
}

// Game thread: the first `taken` of `kept` next to the player as their revives, within Revive's pet cap. Those with no free
// spot are held.
void RaiseKept(Game* game, Unit* player, const uint8_t* playerData, const persist::Kept* kept, int taken) noexcept {
	const Room room = ReviveRoom(game, player, playerData);
	if (room.level <= 0) {
		plog::Info("revive persist: %d kept revives not restored (no Revive level)", taken);
		return;
	}
	const size_t count = persist::RestoreCount(static_cast<size_t>(taken), room.out, room.petMax);
	persist::Kept held[persist::MaxKept] {};
	size_t heldCount = 0;
	uint32_t restored = 0, failed = 0;
	for (size_t i = 0; i < count; ++i) {
		switch (RaiseOne(game, player, room.level, kept[i])) {
		case Raised::Yes: ++restored; break;
		case Raised::NoSpot: held[heldCount++] = kept[i]; break;
		case Raised::No: ++failed; break;
		}
	}
	{
		std::lock_guard lock(g_lock);
		if (Owner* owner = FindOwner(At<uint32_t>(player, d2r::rva::UnitIdField)); owner != nullptr) {
			std::memcpy(owner->held.data(), held, sizeof(held));
			owner->heldCount = heldCount;
			owner->highestCap = room.petMax;
			owner->retry = {.last = At<int32_t>(game, d2r::rva::GameFrame)};
		}
	}
	g_restored += restored;
	g_failed += failed;
	plog::Info("revive persist: restored %u of %d kept revives (Revive level %d, petmax %d, out %d, failed %u, %zu over the pet cap, %zu wait for a free spot)",
	           restored, taken, room.level, room.petMax, room.out, failed, static_cast<size_t>(taken) - count, heldCount);
}

// Drops the revives whose killerless death was not the leave's teardown: their owner still plays GoneAfter frames later.
// True when none died just now. g_lock is held.
auto DropGone(Owner& owner, int32_t now) noexcept -> bool {
	bool settled = true;
	for (size_t i = 0; i < owner.count;) {
		const Tracked& revive = owner.tracked[i];
		if (revive.diedFrame == persist::NotDead || now - revive.diedFrame <= persist::GoneAfter) {
			settled = settled && revive.diedFrame == persist::NotDead;
			++i;
			continue;
		}
		LogDrop(revive, "gone", owner.newestFrame);
		owner.tracked[i] = owner.tracked[--owner.count];
	}
	return settled;
}

// Game thread: the owner's revives still in the game are out, and the held ones follow, one after the other while there is a
// free spot
void RetryHeld(Game* game, Owner& owner) noexcept {
	const int32_t now = At<int32_t>(game, d2r::rva::GameFrame);
	uint32_t id = NoPlayer;
	{
		std::lock_guard lock(g_lock);
		if (owner.id == NoPlayer || (owner.count == 0 && owner.heldCount == 0)) {
			return;
		}
		id = owner.id;
	}
	Unit* player = FindPlayer(game, id);
	const uint8_t* playerData = player != nullptr ? d2r::Engine<uint8_t* (*)(Unit*) noexcept>(d2r::sig::UnitPlayerData)(player) : nullptr;
	if (playerData == nullptr || At<void*>(playerData, d2r::rva::PlayerPets) == nullptr) {
		return;  // leaving
	}
	const auto unitDead = d2r::Engine<int32_t (*)(Unit*) noexcept>(d2r::sig::UnitDead);
	{
		std::lock_guard lock(g_lock);
		if (owner.id != id) {
			return;
		}
		if (unitDead(player) != 0) {  // its revives die with it: their fresh killerless deaths are no leave's teardown
			plog::Info("revive persist: player %u died, %zu revives out and %zu waiting not kept", id, owner.count, owner.heldCount);
			owner.count = owner.heldCount = 0;
			return;
		}
		persist::SeeAlive(owner.tracked.data(), owner.count, owner.newestFrame, [&](const Tracked& revive) noexcept {
			Unit* unit = d2r::Engine<Unit* (*)(Game*, int32_t, uint32_t) noexcept>(d2r::sig::FindUnit)(game, UnitMonster, revive.monsterId);
			return unit != nullptr && unitDead(unit) == 0 &&
			       d2r::Engine<int32_t (*)(Unit*, int32_t) noexcept>(d2r::sig::UnitHasState)(unit, StateRevive) != 0;
		});
		if (!DropGone(owner, now) || owner.heldCount == 0) {
			return;
		}
	}
	const Room room = ReviveRoom(game, player, playerData);
	persist::Kept next {};
	{
		std::lock_guard lock(g_lock);
		if (owner.id != id) {
			return;
		}
		owner.highestCap = persist::HighestCap(owner.highestCap, room.petMax);
		const size_t stay = persist::HeldStay(owner.heldCount, room.out, owner.highestCap);
		if (stay < owner.heldCount) {
			plog::Info("revive persist: %zu waiting revives of player %u over the pet cap %d (%d out), not kept", owner.heldCount - stay, id,
			           owner.highestCap, room.out);
			owner.heldCount = stay;
		}
		if (stay == 0 || room.level <= 0 || persist::RestoreCount(1, room.out, room.petMax) == 0 || !persist::RetryDue(owner.retry, now)) {
			return;
		}
		next = owner.held[0];
	}
	const Raised raised = RaiseOne(game, player, room.level, next);
	size_t left = 0;
	bool ends = false;
	{
		std::lock_guard lock(g_lock);
		if (owner.id != id) {
			return;
		}
		ends = persist::RetryEnds(owner.retry, now, raised != Raised::NoSpot);
		if (raised != Raised::NoSpot) {
			owner.retry.last = now - persist::RetryFrames;  // the next one at the next call
			--owner.heldCount;
			for (size_t i = 0; i < owner.heldCount; ++i) {
				owner.held[i] = owner.held[i + 1];
			}
		}
		left = owner.heldCount;
	}
	if (raised == Raised::NoSpot) {
		if (ends) {
			plog::Info("revive persist: no free spot for %zu revives of player %u; they wait for the next join", left, id);
		}
		return;
	}
	++(raised == Raised::Yes ? g_restored : g_failed);
	plog::Info("revive persist: revive classId=%d of player %u %s, %zu still wait", next.classId, id,
	           raised == Raised::Yes ? "found a free spot" : "could not be raised", left);
}

void OnHostFrame(const D2RL::PluginContext*, const D2RL::Threads::HostFrameEvent*, void*) noexcept {
	Game* game = g_on.load(std::memory_order_acquire) ? d2r::FindHostGame().game : nullptr;
	for (Owner& owner : g_owners) {
		if (game != nullptr) {
			RetryHeld(game, owner);
		}
	}
}

// --- TCP/IP guests (guest_record.h) ---

namespace guests = pd2rx::guest_record;

auto GuestLoad(const char* character, void* out, uint32_t capacity) noexcept -> uint32_t {
	char text[persist::MaxRecordBytes + 1] {};
	const size_t length = ReadRecord(character, text);
	persist::Kept kept[persist::MaxKept] {};
	if (length == 0 || length > capacity || persist::Parse(text, length, kept) == 0) {
		return 0;  // a damaged record is none; the host's first one replaces it
	}
	std::memcpy(out, text, length);
	return static_cast<uint32_t>(length);
}

auto GuestStore(const char* character, const void* data, uint32_t size) noexcept -> bool {
	persist::Kept kept[persist::MaxKept] {};
	const auto* text = static_cast<const char*>(data);
	return (size == 0 || persist::Parse(text, size, kept) != 0) && WriteRecord(character, text, size);
}

auto GuestJoined(uint32_t id, const void* data, uint32_t size, char (&why)[guests::WhySize]) noexcept -> guests::Answer {
	Game* game = d2r::FindHostGame().game;
	Unit* player = FindPlayer(game, id);
	const uint8_t* playerData = player != nullptr ? d2r::Engine<uint8_t* (*)(Unit*) noexcept>(d2r::sig::UnitPlayerData)(player) : nullptr;
	if (playerData == nullptr || d2r::Engine<void* (*)(Unit*) noexcept>(d2r::sig::UnitRoom)(player) == nullptr) {
		return guests::Answer::NotYet;
	}
	{
		std::lock_guard lock(g_lock);
		Owner* owner = FindOwner(id);
		for (size_t i = 1; owner == nullptr && i < g_owners.size(); ++i) {
			owner = g_owners[i].id == NoPlayer ? &g_owners[i] : nullptr;
		}
		if (owner == nullptr || owner == &g_local) {
			std::snprintf(why, sizeof(why), "no room for another guest");
			return guests::Answer::Refused;
		}
		Reset(*owner, id);
	}
	if (size == 0) {
		return guests::Answer::Taken;
	}
	persist::Kept kept[persist::MaxKept] {};
	const size_t count = persist::Parse(static_cast<const char*>(data), size, kept);
	if (count == 0) {
		std::snprintf(why, sizeof(why), "the record is damaged");
		return guests::Answer::Refused;
	}
	if (ReviveLevel(player) <= 0) {
		std::snprintf(why, sizeof(why), "the character has no Revive level");
		return guests::Answer::Refused;
	}
	for (size_t i = 0; i < count; ++i) {  // all of them before the first is raised
		if (const char* problem = pd2rx::revive::WhyNotRaisable(game, kept[i])) {
			std::snprintf(why, sizeof(why), "revive %zu, monster %d: %s", i + 1, kept[i].classId, problem);
			return guests::Answer::Refused;
		}
	}
	RaiseKept(game, player, playerData, kept, static_cast<int>(count));
	return guests::Answer::Taken;
}

auto GuestCurrent(uint32_t id, void* out, uint32_t capacity, uint32_t* size) noexcept -> bool {
	Game* game = d2r::FindHostGame().game;
	persist::Kept kept[persist::MaxKept] {};
	size_t count = 0;
	{
		std::lock_guard lock(g_lock);
		const Owner* owner = FindOwner(id);
		if (owner == nullptr || game == nullptr) {
			return false;
		}
		const int32_t now = At<int32_t>(game, d2r::rva::GameFrame);
		for (size_t i = 0; i < owner->count && count < persist::MaxKept; ++i) {
			const Tracked& revive = owner->tracked[i];
			if (persist::OutNow(revive.frame, revive.diedFrame, owner->newestFrame, now)) {
				kept[count++] = {revive.classId, revive.level, revive.elite};
			}
		}
		count = AddHeld(*owner, kept, count);
	}
	*size = static_cast<uint32_t>(persist::Serialize(kept, count, static_cast<char*>(out), capacity));
	return true;
}

void GuestLeft(uint32_t id) noexcept {
	std::lock_guard lock(g_lock);
	Owner* owner = FindOwner(id);
	if (owner != nullptr && owner != &g_local) {
		Reset(*owner, NoPlayer);
	}
}

constexpr guests::Feature GuestRevives {.kind = guests::Kind::Revives, .version = 2, .name = "revive", .load = GuestLoad,
                                        .store = GuestStore, .joined = GuestJoined, .current = GuestCurrent, .left = GuestLeft};

void __cdecl OnSession(const D2RL::PluginContext* context, const D2RL::Lifecycle::GameplayEvent* event, void*) noexcept {
	if (event == nullptr || !g_on.load(std::memory_order_acquire)) {
		return;
	}
	if (event->kind == D2RL::Lifecycle::GameplayEventKind::GameLeft) {
		Leave();
		return;
	}
	{
		std::lock_guard lock(g_lock);
		Reset(g_local, NoPlayer);
	}
	g_dropLogs = 0;
	// A guest has no local authoritative game: the queue refuses, and the host raises its revives (GuestJoined)
	(void)g_threads->runOnGameThread(context, Restore, reinterpret_cast<void*>(static_cast<uintptr_t>(event->playerId)));
}

void PersistCounters(char* out, size_t size) noexcept {
	std::snprintf(out, size, "revive persist: kept %u, restored %u, failed %u, damaged records %u", g_kept.load(), g_restored.load(),
	              g_failed.load(), g_damaged.load());
}

parts::CountersReg g_counters(161, PersistCounters);

}  // namespace

namespace {

// Revive's duration in frames at the owner's current Revive level (skills.txt calc2), 0 when unknown.
auto ReviveLifetime(Game* game, Unit* player) noexcept -> int32_t {
	if (game == nullptr) {
		return 0;
	}
	const int32_t level = ReviveLevel(player);
	const uint8_t* record = d2r::api.getSkillRecord(d2r::DataFlag(game), ReviveSkill);
	return level > 0 && record != nullptr ? d2r::EvalCalc(game, player, record, d2r::rva::SkCalc2, ReviveSkill, level) : 0;
}

}  // namespace

namespace pd2rx::revive {

void TrackRevive(void* monster, void* owner) noexcept {
	auto* unit = static_cast<Unit*>(monster);
	auto* player = static_cast<Unit*>(owner);
	if (!g_on.load(std::memory_order_relaxed) || unit == nullptr || player == nullptr || At<int32_t>(player, d2r::rva::UnitType) != UnitPlayer) {
		return;
	}
	Game* game = At<Game*>(unit, d2r::rva::UnitGame);
	const int32_t frame = game != nullptr ? At<int32_t>(game, d2r::rva::GameFrame) : 0;
	const uint32_t ownerId = At<uint32_t>(player, d2r::rva::UnitIdField);
	const uint32_t id = At<uint32_t>(unit, d2r::rva::UnitIdField);
	std::lock_guard lock(g_lock);
	Owner* tracking = FindOwner(ownerId);
	if (tracking == nullptr) {
		return;  // a guest whose record has no verdict yet: its next step counts
	}
	if (frame > tracking->newestFrame) {
		tracking->newestFrame = frame;
	}
	Tracked* slot = nullptr;
	for (size_t i = 0; i < tracking->count; ++i) {
		if (tracking->tracked[i].monsterId == id) {
			slot = &tracking->tracked[i];
			break;
		}
	}
	if (slot == nullptr) {
		LogUnkept(*tracking);
		tracking->count = persist::Prune(tracking->tracked.data(), tracking->count, tracking->newestFrame);
		if (tracking->count == tracking->tracked.size()) {
			return;
		}
		slot = &tracking->tracked[tracking->count++];
		slot->monsterId = id;
		slot->diedFrame = persist::NotDead;
		slot->bornFrame = frame;
		slot->lifetime = ReviveLifetime(game, player);
		slot->classId = At<int32_t>(unit, d2r::rva::UnitClassId);
		slot->level = d2r::Engine<int32_t (*)(Unit*, int32_t, int32_t) noexcept>(d2r::sig::UnitStat)(unit, StatLevel, 0);
		pd2rx::revive::ReadElite(unit, &slot->elite);  // cleared for a plain revive
		if (++g_logs <= MaxLogs) {
			plog::Info("revive persist: tracking revive %u of player %u classId=%d level=%d lifetime=%d", id, ownerId, slot->classId,
			           slot->level, slot->lifetime);
		}
	}
	slot->frame = frame;
}

auto RestoringRevive() noexcept -> void* {
	return t_restoring;
}

}  // namespace pd2rx::revive

auto InstallRevivePersist(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> bool {
	const char* why = nullptr;
	const D2RL::LifecycleService* lifecycle = nullptr;
	for (const sigscan::Entry* entry : {&d2r::sig::UnitCoords, &d2r::sig::UnitRoom, &d2r::sig::RoomAtXY, &d2r::sig::FindFreeSpot,
	                                    &d2r::sig::SpawnMonster, &d2r::sig::SetUnitStat, &d2r::sig::UnitStat, &d2r::sig::GetUnitSkill,
	                                    &d2r::sig::UnitSkillLevel, &d2r::sig::PetEntry, &d2r::sig::UnitPlayerData, &d2r::sig::FindUnit,
	                                    &d2r::sig::UnitHasState, &d2r::sig::RoomUnitRemoved, &d2r::sig::RemoveUnit, &d2r::sig::GameKey,
	                                    &d2r::sig::GameById, &d2r::sig::UnitDead}) {
		if (entry->state != sigscan::State::Ok) {
			why = entry->name;
			break;
		}
	}
	if (why == nullptr &&
	    (context->QueryService(&g_threads) != D2RL::ServiceQueryResult::Success ||
	     !D2RL::HasThreadServiceField(g_threads, D2RL::ThreadServiceRegisterHostFrameCallbackFieldEnd) ||
	     context->QueryService(&lifecycle) != D2RL::ServiceQueryResult::Success ||
	     !D2RL::HasLifecycleServiceField(lifecycle, D2RL::LifecycleServiceRequiredSize))) {
		why = "thread or lifecycle service";
	}
	if (why == nullptr) {
		try {
			g_folder = pd2::waypoints::ModSaveFolder(context, &why);
			why = g_folder.empty() ? why : nullptr;
		} catch (...) {
			why = "save folder";
		}
	}
	uint64_t original = 0;
	if (why == nullptr && !RedirectCall(context, TargetCallPattern, TargetCallAt, reinterpret_cast<uint64_t>(&RedirectedTarget), &original)) {
		why = "Revive target call";
	}
	if (why == nullptr) {
		g_target = reinterpret_cast<TargetFn>(original);
		for (const auto kind : {D2RL::Lifecycle::GameplayEventKind::LocalPlayerReady, D2RL::Lifecycle::GameplayEventKind::GameLeft}) {
			const D2RL::Lifecycle::GameplayEventListener listener {
				.structSize = D2RL::Lifecycle::GameplayEventListenerSize, .kind = kind, .callback = OnSession};
			D2RL::Lifecycle::ListenerHandle handle = D2RL::Lifecycle::InvalidHandle;
			if (lifecycle->registerGameplayEventListener(context, &listener, &handle) != D2RL::Lifecycle::Result::Success) {
				why = "session listener";
				break;
			}
		}
	}
	if (why == nullptr) {
		const D2RL::Lifecycle::MonsterDeathListener listener {sizeof(listener), 0, OnMonsterDeath, nullptr};
		D2RL::Lifecycle::ListenerHandle handle = D2RL::Lifecycle::InvalidHandle;
		if (lifecycle->registerMonsterDeathListener == nullptr ||
		    lifecycle->registerMonsterDeathListener(context, &listener, &handle) != D2RL::Lifecycle::Result::Success) {
			why = "monster death listener";
		}
	}
	if (why == nullptr) {
		const D2RL::Threads::HostFrameCallbackRegistration frame {
			.structSize = D2RL::Threads::HostFrameCallbackRegistrationSize, .everyFrames = HostEveryFrames, .callback = OnHostFrame};
		D2RL::Threads::CallbackHandle handle = D2RL::Threads::InvalidCallbackHandle;
		if (g_threads->registerHostFrameCallback(context, &frame, &handle) != D2RL::Threads::Result::Success) {
			why = "host frame callback";
		}
	}
	g_on.store(why == nullptr, std::memory_order_release);
	if (why != nullptr) {
		plog::Warn("revive persist: off (%s)", why);
		std::snprintf(report, reportSize, "revive persist FAILED (%s)", why);
		return false;
	}
	const char* guestWhy = guests::Register(context, GuestRevives);
	if (guestWhy != nullptr) {
		plog::Warn("revive persist: TCP/IP guests keep no revives (%s)", guestWhy);
	}
	plog::Info("revive persist: on, records in the mod's save folder, guests %s", guestWhy == nullptr ? "on" : "off");
	std::snprintf(report, reportSize, "revive persist");
	return true;
}

PD2R_RULE(InstallRevivePersist, 10060)
