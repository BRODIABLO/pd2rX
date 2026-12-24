// Revives come back (BRODIABLO/Diablo#1115, after the Revive Overhaul, #849): when the local player leaves a game, each
// of their revives' monster class and level is kept in a per-character record in the mod's save folder; on the next
// join each kept revive is raised next to the player as their revive, within Revive's pet cap, and the record is
// removed. The record's rules are revive_persist.h (host-checked by plugin/tests/revive_persist_check.cpp).
//
// Capture: the overhaul's minion step (revive_overhaul.cpp StepDistance, game thread) reports every monster in state 96
// with its owner; a revive of the local player is stamped with the game frame (game +0x170). The SDK's monster death
// event drops a revive something killed; leaving kills every pet with no killer before GameLeft, so a killerless death
// is only stamped (KeptAtLeave). At GameLeft (UI thread) the revives still out are written to
// "<character>.pd2rx-revives", or any old record is removed when none is out. Only the local player's revives are kept:
// a guest leaving a hosted game keeps none (shortcut: the host writes no record for another machine's character).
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
// No SDK service spawns a server monster, raises a revive or names a do's target, so the target call is redirected
// (RedirectCall, found by one unique signature) and D2R's functions are called directly.
#include "common.h"
#include "registry.h"

#include "revive_overhaul.h"
#include "revive_persist.h"
#include "save_folder.h"
#include "spawn_near.h"

#include "../item_rules.h"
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
std::array<Tracked, MaxTracked> g_tracked {};
size_t g_trackedCount = 0;
int32_t g_newestFrame = 0;
uint32_t g_localId = NoPlayer;
char g_localName[NameSize] {};

std::atomic<uint32_t> g_kept {0}, g_restored {0}, g_failed {0}, g_damaged {0};

thread_local Unit* t_restoring = nullptr;

auto RedirectedTarget(Game* game, Unit* unit) noexcept -> Unit* {
	return t_restoring != nullptr ? t_restoring : g_target(game, unit);
}

constexpr uint32_t MaxLogs = 16;
std::atomic<uint32_t> g_logs {0};

auto Forget(uint32_t monsterId) noexcept -> bool {
	for (size_t i = 0; i < g_trackedCount; ++i) {
		if (g_tracked[i].monsterId == monsterId) {
			g_tracked[i] = g_tracked[--g_trackedCount];
			return true;
		}
	}
	return false;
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
	if (frame == persist::NotDead) {
		if (Forget(event->monster.id) && ++g_logs <= MaxLogs) {
			plog::Info("revive persist: revive %u killed, not kept", event->monster.id);
		}
		return;
	}
	for (size_t i = 0; i < g_trackedCount; ++i) {
		if (g_tracked[i].monsterId == event->monster.id) {
			if (persist::Expired(g_tracked[i].bornFrame, frame, g_tracked[i].lifetime)) {
				g_tracked[i] = g_tracked[--g_trackedCount];
				if (++g_logs <= MaxLogs) {
					plog::Info("revive persist: revive %u expired, not kept", event->monster.id);
				}
			} else {
				g_tracked[i].diedFrame = frame;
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

// UI thread: the local player's revives still out go to the record; none out removes any old record
void Leave() noexcept {
	persist::Kept kept[persist::MaxKept] {};
	size_t count = 0;
	char name[NameSize] {};
	size_t tracked = 0;
	{
		std::lock_guard lock(g_lock);
		tracked = g_trackedCount;
		if (g_localId == NoPlayer) {
			g_trackedCount = 0;
			return;  // no local authoritative game this session (a guest): its record stays for the next one
		}
		for (size_t i = 0; i < g_trackedCount && count < persist::MaxKept; ++i) {
			if (persist::KeptAtLeave(g_tracked[i].frame, g_tracked[i].diedFrame, g_newestFrame)) {
				kept[count++] = {g_tracked[i].classId, g_tracked[i].level, g_tracked[i].elite};
			}
		}
		std::memcpy(name, g_localName, sizeof(name));
		g_trackedCount = 0;
		g_newestFrame = 0;
		g_localId = NoPlayer;
		std::memset(g_localName, 0, sizeof(g_localName));
	}
	try {
		const auto path = RecordPath(name);
		if (path.empty()) {
			return;
		}
		char text[persist::MaxRecordBytes] {};
		const size_t length = persist::Serialize(kept, count, text, sizeof(text));
		std::error_code error;
		if (length == 0) {
			std::filesystem::remove(path, error);
			plog::Info("revive persist: kept 0 revives at leave (%zu tracked, %zu still out)", tracked, count);
			return;
		}
		auto temp = path;
		temp += L".tmp";
		{
			std::ofstream out(temp, std::ios::binary | std::ios::trunc);
			out.write(text, static_cast<std::streamsize>(length));
			if (!out) {
				plog::Warn("revive persist: could not write the record; %zu revives not kept", count);
				return;
			}
		}
		std::filesystem::rename(temp, path, error);
		if (error) {
			std::filesystem::remove(temp, error);
			plog::Warn("revive persist: could not write the record; %zu revives not kept", count);
			return;
		}
		g_kept += static_cast<uint32_t>(count);
		plog::Info("revive persist: kept %zu revives at leave (%zu tracked)", count, tracked);
		for (size_t i = 0; i < count; ++i) {
			LogElite("kept", kept[i].classId, kept[i].elite);
		}
	} catch (...) {
		plog::Warn("revive persist: could not write the record");
	}
}

// Reads and removes the record; 0 when there is none, -1 when it is damaged
auto TakeRecord(const char* name, persist::Kept* out) noexcept -> int {
	try {
		const auto path = RecordPath(name);
		std::error_code error;
		if (path.empty() || !std::filesystem::exists(path, error)) {
			return 0;
		}
		char text[persist::MaxRecordBytes + 1] {};
		size_t length = 0;
		{
			std::ifstream in(path, std::ios::binary);
			in.read(text, sizeof(text));
			length = static_cast<size_t>(in.gcount());
		}
		std::filesystem::remove(path, error);
		const size_t count = persist::Parse(text, length, out);
		return count != 0 ? static_cast<int>(count) : -1;
	} catch (...) {
		return -1;
	}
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

// Game thread, after LocalPlayerReady: the local player's name, then the kept revives back
void __cdecl Restore(const D2RL::PluginContext*, void* data) noexcept {
	const auto playerId = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(data));
	Game* game = d2r::FindHostGame().game;
	Unit* player = game != nullptr ? d2r::Engine<Unit* (*)(Game*, int32_t, uint32_t) noexcept>(d2r::sig::FindUnit)(game, UnitPlayer, playerId)
	                               : nullptr;
	const uint8_t* playerData = player != nullptr ? d2r::Engine<uint8_t* (*)(Unit*) noexcept>(d2r::sig::UnitPlayerData)(player) : nullptr;
	if (playerData == nullptr) {
		plog::Warn("revive persist: local player %u not found on the game thread; revives are not kept this game", playerId);
		return;
	}
	char name[NameSize] {};
	std::memcpy(name, playerData, NameSize - 1);
	{
		std::lock_guard lock(g_lock);
		g_localId = playerId;
		std::memcpy(g_localName, name, sizeof(g_localName));
		g_trackedCount = 0;
		g_newestFrame = 0;
	}
	persist::Kept kept[persist::MaxKept] {};
	const int taken = TakeRecord(name, kept);
	if (taken < 0) {
		++g_damaged;
		plog::Warn("revive persist: damaged record ignored and removed");
		return;
	}
	if (taken == 0) {
		return;
	}
	const uint32_t dataFlag = d2r::DataFlag(game);
	void* skill = d2r::Engine<void* (*)(Unit*, int32_t, int32_t) noexcept>(d2r::sig::GetUnitSkill)(player, ReviveSkill, 0);
	const int32_t level = skill != nullptr ? d2r::Engine<int32_t (*)(Unit*, void*, int32_t) noexcept>(d2r::sig::UnitSkillLevel)(player, skill, 1) : 0;
	const uint8_t* record = d2r::api.getSkillRecord(dataFlag, ReviveSkill);
	if (level <= 0 || record == nullptr) {
		plog::Info("revive persist: %d kept revives not restored (no Revive level)", taken);
		return;
	}
	const int32_t petMax = d2r::EvalCalc(game, player, record, d2r::rva::SkPetMaxCalc, ReviveSkill, level);
	void* pets = At<void*>(playerData, d2r::rva::PlayerPets);
	const uint8_t* entry = pets != nullptr ? d2r::Engine<uint8_t* (*)(uint32_t, void*, int32_t) noexcept>(d2r::sig::PetEntry)(
	                                             dataFlag, pets, At<uint8_t>(record, d2r::rva::SkPetType))
	                                       : nullptr;
	const int32_t out = entry != nullptr ? At<int32_t>(entry, d2r::rva::PetCount) : 0;
	const size_t count = persist::RestoreCount(static_cast<size_t>(taken), out, petMax);
	uint32_t restored = 0, failed = 0;
	for (size_t i = 0; i < count; ++i) {
		Unit* monster = SpawnNear(game, player, kept[i].classId);
		if (monster == nullptr) {
			++failed;
			plog::Warn("revive persist: kept revive classId=%d not spawned next to the player", kept[i].classId);
			continue;
		}
		const bool elite = persist::IsElite(kept[i].elite);
		if (elite && !pd2rx::revive::MakeElite(monster, kept[i].elite)) {
			plog::Warn("revive persist: kept elite revive classId=%d not made elite again; removed", kept[i].classId);
			RemoveMonster(game, monster);
			++failed;
			continue;
		}
		// After the umods: a level umod (leveladd) does not move the kept level
		d2r::Engine<void (*)(Unit*, int32_t, int32_t, int32_t) noexcept>(d2r::sig::SetUnitStat)(monster, StatLevel, kept[i].level, 0);
		t_restoring = monster;
		const int64_t result = pd2r::skills::SrvDoRevive(game, player, ReviveSkill, level);
		t_restoring = nullptr;
		const int32_t revived = d2r::Engine<int32_t (*)(Unit*, int32_t) noexcept>(d2r::sig::UnitHasState)(monster, StateRevive);
		if (result == 0 || revived == 0) {
			plog::Warn("revive persist: kept revive classId=%d not raised (do result %lld, state 96 %d, mode %d); removed", kept[i].classId,
			           static_cast<long long>(result), revived, At<int32_t>(monster, d2r::rva::UnitMode));
			RemoveMonster(game, monster);
			++failed;
			continue;
		}
		if (elite) {
			persist::Elite back {};
			pd2rx::revive::ReadElite(monster, &back);
			if (SameElite(back, kept[i].elite)) {
				LogElite("restored", kept[i].classId, back);
			} else {
				char want[persist::MaxUMods * 4 + 1] {}, got[persist::MaxUMods * 4 + 1] {};
				persist::FormatUMods(kept[i].elite, want, sizeof(want));
				persist::FormatUMods(back, got, sizeof(got));
				plog::Warn("revive persist: elite revive classId=%d came back as type=0x%x umods=%s aura=%d, kept type=0x%x umods=%s aura=%d",
				           kept[i].classId, static_cast<unsigned>(back.typeFlags), got, back.auraSkill,
				           static_cast<unsigned>(kept[i].elite.typeFlags), want, kept[i].elite.auraSkill);
			}
		}
		++restored;
	}
	g_restored += restored;
	g_failed += failed;
	plog::Info("revive persist: restored %u of %d kept revives (Revive level %d, petmax %d, out %d, failed %u)", restored, taken, level,
	           petMax, out, failed);
}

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
		g_localId = NoPlayer;
		g_trackedCount = 0;
	}
	// A guest has no local authoritative game: the queue refuses and nothing is kept or restored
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
	void* skill = d2r::Engine<void* (*)(Unit*, int32_t, int32_t) noexcept>(d2r::sig::GetUnitSkill)(player, ReviveSkill, 0);
	const int32_t level = skill != nullptr ? d2r::Engine<int32_t (*)(Unit*, void*, int32_t) noexcept>(d2r::sig::UnitSkillLevel)(player, skill, 1) : 0;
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
	if (ownerId != g_localId) {
		if (++g_logs <= MaxLogs) {
			plog::Info("revive persist: revive %u of player %u, not the local player %u", id, ownerId, g_localId);
		}
		return;
	}
	if (frame > g_newestFrame) {
		g_newestFrame = frame;
	}
	Tracked* slot = nullptr;
	for (size_t i = 0; i < g_trackedCount; ++i) {
		if (g_tracked[i].monsterId == id) {
			slot = &g_tracked[i];
			break;
		}
	}
	if (slot == nullptr) {
		g_trackedCount = persist::Prune(g_tracked.data(), g_trackedCount, g_newestFrame);
		if (g_trackedCount == g_tracked.size()) {
			return;
		}
		slot = &g_tracked[g_trackedCount++];
		slot->monsterId = id;
		slot->diedFrame = persist::NotDead;
		slot->bornFrame = frame;
		slot->lifetime = ReviveLifetime(game, player);
		slot->classId = At<int32_t>(unit, d2r::rva::UnitClassId);
		slot->level = d2r::Engine<int32_t (*)(Unit*, int32_t, int32_t) noexcept>(d2r::sig::UnitStat)(unit, StatLevel, 0);
		pd2rx::revive::ReadElite(unit, &slot->elite);  // cleared for a plain revive
		if (++g_logs <= MaxLogs) {
			plog::Info("revive persist: tracking revive %u classId=%d level=%d lifetime=%d", id, slot->classId, slot->level, slot->lifetime);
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
	                                    &d2r::sig::GameById}) {
		if (entry->state != sigscan::State::Ok) {
			why = entry->name;
			break;
		}
	}
	if (why == nullptr &&
	    (context->QueryService(&g_threads) != D2RL::ServiceQueryResult::Success ||
	     !D2RL::HasThreadServiceField(g_threads, D2RL::ThreadServiceRequiredSize) ||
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
	g_on.store(why == nullptr, std::memory_order_release);
	if (why != nullptr) {
		plog::Warn("revive persist: off (%s)", why);
		std::snprintf(report, reportSize, "revive persist FAILED (%s)", why);
		return false;
	}
	plog::Info("revive persist: on, records in the mod's save folder");
	std::snprintf(report, reportSize, "revive persist");
	return true;
}

PD2R_RULE(InstallRevivePersist, 10060)
