// Prevent Merc Death in Town (BRODIABLO/Diablo#854, decided in #834; ported from the standalone plugin, 1.1.5+v140.2):
// poison and other lingering damage keep ticking on a hireling that walked into town, and a tick that would take its last
// life killed it with no monster near. D2R applies the tick in its monster stat-regen routine (93847 D2Game 0x448c00, game
// and unit); for a hireling in a town room whose projected tick (hpregen stat 74, minus its base value when the life-state
// mask test says the unit is masked, as the original does) is negative and lethal against its current hitpoints, the
// hitpoints are first raised just enough that the tick leaves one life point, then D2R's routine runs as stock.
// BRODIABLO/Diablo#745: the routine is never skipped. Skipping it and queueing its event by hand left the hireling in a
// state that made the act-transition warp send the client an SCMD_WARP_XY move to a tile with no room. The routine
// queues its own next tick (frame + 1), applies the tick, writes the hitpoints and runs the death check, all in one
// call, so the clamp goes before it: after the call the death check has already run. Every other tick, anywhere else,
// is D2R's.
// Hitpoints and regeneration are read through the SDK's StatService (readUnitStat). The raised hitpoints are written
// with D2R's own SetUnitStat, as the routine itself writes them: the StatService's setUnitStat answers Unavailable (3)
// on every call from this hook (run 20261212-745-merc-regen-clamp, attempt-3-diag), so its write never landed. Each
// write is read back, and one that did not land is logged (capped), never retried another way. No SDK service clamps a
// stat-regen tick or says whether a room is in town, so the routine is hooked and D2R's life-state, room, town and
// SetUnitStat functions are called. Each is found by a unique byte signature (the shared UnitRoom and SetUnitStat
// entries, the other three here), and its bytes are checked before the hook goes in, so a game image that differs
// leaves D2R's tick alone.
#include "common.h"
#include "registry.h"

#include "part_registry.h"

#include "log.h"
#include "sig.h"
#include "sig_hook.h"

#include <D2RLPlugin/stats.h>

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstdio>

namespace {

constexpr uint32_t UnitTypeMonster = 1;
constexpr uint32_t StatHitpoints = 6, StatHpRegen = 74;
// Hitpoints are stored in 256ths of a life point: the routine's own town test compares them with 0x100.
constexpr int32_t OneLife = 256;
constexpr uint32_t MaxTownLogs = 16;

// The stat-regen routine (0x448c00), matched from its 5th byte on (past push rbx/rbp/rdi), so the scan still finds it
// under another plugin's entry hook; the hook itself still needs the stock entry bytes below: sub rsp,0x90 / mov rax,[security cookie] / xor rax,rsp / mov [rsp+0x70],rax /
// mov rdi,rdx / xor r8d,r8d / mov rbp,rcx / mov rcx,rdi / lea edx,[r8+0x4a] (stat 74) / call.
constexpr const char* StatRegenPattern =
    "81 ec 90 00 00 00 48 8b 05 ?? ?? ?? ?? 48 33 c4 48 89 44 24 70 48 8b fa 45 33 c0 48 8b e9 48 8b cf 41 8d 50 4a e8";
constexpr int StatRegenAt = -5;  // the match starts 5 bytes into the routine
// The life-state mask test (0x335e80, unit): push rbx / sub rsp,0x20 / mov rbx,rcx / call / movzx ecx,al / call /
// mov rcx,rbx / mov rdx,[rax+0x3d0] / add rsp,0x20 / pop rbx / jmp; the call and jump displacements are masked.
constexpr const char* LifeStateMaskPattern =
    "40 53 48 83 ec 20 48 8b d9 e8 ?? ?? ?? ?? 0f b6 c8 e8 ?? ?? ?? ?? 48 8b cb 48 8b 90 d0 03 00 00 48 83 c4 20 5b e9";
// The room's town test (0x2f0750, room): a null room is not in town, else the test of its level ([room+0x18]).
constexpr const char* RoomInTownPattern =
    "48 83 ec 28 48 85 c9 75 07 33 c0 48 83 c4 28 c3 48 8b 49 18 e8 ?? ?? ?? ?? 8b c8 48 83 c4 28 e9";

constexpr uint8_t StatRegenEntry[] = {0x40, 0x53, 0x55, 0x57, 0x48, 0x81, 0xec, 0x90, 0x00, 0x00, 0x00, 0x48, 0x8b, 0x05, 0xb6, 0x26,
                                      0x58, 0x02, 0x48, 0x33, 0xc4, 0x48, 0x89, 0x44, 0x24, 0x70, 0x48, 0x8b, 0xfa, 0x45, 0x33, 0xc0};
constexpr uint8_t LifeStateMaskEntry[] = {0x40, 0x53, 0x48, 0x83, 0xec, 0x20, 0x48, 0x8b, 0xd9, 0xe8, 0x52, 0x42, 0x01, 0x00, 0x0f, 0xb6,
                                          0xc8, 0xe8, 0xfa, 0xab, 0xfc, 0xff, 0x48, 0x8b, 0xcb, 0x48, 0x8b, 0x90, 0xd0, 0x03, 0x00, 0x00};
constexpr uint8_t UnitRoomEntry[] = {0x40, 0x53, 0x48, 0x83, 0xec, 0x20, 0x48, 0x8b, 0xd9, 0x48, 0x85, 0xc9, 0x75, 0x13, 0x88, 0x4c,
                                     0x24, 0x30, 0x48, 0x8d, 0x4c, 0x24, 0x30, 0xe8, 0x54, 0xa7, 0xff, 0xff, 0x84, 0xc0, 0x74, 0x01};
constexpr uint8_t RoomInTownEntry[] = {0x48, 0x83, 0xec, 0x28, 0x48, 0x85, 0xc9, 0x75, 0x07, 0x33, 0xc0, 0x48, 0x83, 0xc4, 0x28, 0xc3,
                                       0x48, 0x8b, 0x49, 0x18, 0xe8, 0x57, 0x08, 0x07, 0x00, 0x8b, 0xc8, 0x48, 0x83, 0xc4, 0x28, 0xe9};
// SetUnitStat (0x2f7d10, unit, stat, value, layer): its first 14 bytes are the loader's own stat-engine patch (masked in
// loader140_cache.inc), so the check starts after them: push r14 / push r15 / sub rsp,0x40 / 45 0f.
constexpr uint64_t SetUnitStatBodyAt = 14;
constexpr uint8_t SetUnitStatBody[] = {0x41, 0x56, 0x41, 0x57, 0x48, 0x83, 0xec, 0x40, 0x45, 0x0f};

// monstats ids of the hirelings (hireling.txt Class): Rogue, Desert Mercenary, Eastern Sorceror, the two Barbarians, and
// the Ascendant rows Tyrael hires (the Light Ascendant is the second).
constexpr bool IsHirelingClass(uint32_t classId) noexcept {
	return classId == 271 || classId == 338 || classId == 359 || classId == 560 || classId == 561 || classId == 1073 || classId == 1322;
}

// A tick that kills: it lowers life (regeneration < 0) by at least what is left.
constexpr bool IsLethalTick(int32_t hitpoints, int32_t regeneration) noexcept {
	return regeneration < 0 && static_cast<int64_t>(hitpoints) + regeneration <= 0;
}
static_assert(IsLethalTick(10, -10) && IsLethalTick(0, -1) && IsLethalTick(INT32_MIN, -1));
static_assert(!IsLethalTick(10, -9) && !IsLethalTick(10, 0) && !IsLethalTick(10, 5));

// The hitpoints from which a lethal tick (regeneration < 0) leaves exactly one life point; 0 when they do not fit a stat.
constexpr int32_t ClampedHitpoints(int32_t regeneration) noexcept {
	const int64_t raised = static_cast<int64_t>(OneLife) - regeneration;
	return raised > OneLife && raised <= INT32_MAX ? static_cast<int32_t>(raised) : 0;
}
static_assert(ClampedHitpoints(-410) == 666 && ClampedHitpoints(-410) + -410 == OneLife);
static_assert(ClampedHitpoints(-1) == OneLife + 1 && ClampedHitpoints(0) == 0 && ClampedHitpoints(INT32_MIN) == 0);

using StatRegenFn = void (*)(void* game, void* unit, int32_t a3, int32_t a4) noexcept;
using LifeStateMaskFn = int32_t (*)(void* unit) noexcept;
using UnitRoomFn = void* (*)(void* unit) noexcept;
using RoomInTownFn = int32_t (*)(void* room) noexcept;
using SetUnitStatFn = void (*)(void* unit, int32_t stat, int32_t value, int32_t layer) noexcept;

const D2RL::PluginContext* g_context = nullptr;
const D2RL::StatService* g_stats = nullptr;
StatRegenFn g_statRegenOriginal = nullptr;
LifeStateMaskFn g_lifeStateMask = nullptr;
UnitRoomFn g_unitRoom = nullptr;
RoomInTownFn g_roomInTown = nullptr;
SetUnitStatFn g_setUnitStat = nullptr;
std::atomic<uint32_t> g_townClamped {0};
std::atomic<uint32_t> g_writeFailed {0};

struct LethalTick {
	uint32_t classId = 0;
	int32_t hitpoints = 0, regeneration = 0, effective = 0, base = 0, lifeMask = 0;
};

auto ReadStat(void* unit, uint32_t stat, D2RL::Stats::ValueKind kind, int32_t* value) noexcept -> bool {
	return g_stats->readUnitStat(g_context, static_cast<D2RL::Native::Unit*>(unit), stat, 0, kind, value) == D2RL::Stats::Result::Success;
}

// The tick is a hireling's, lethal, and in a town room; any read that fails leaves it to D2R.
auto IsLethalTownTick(void* game, void* unit, LethalTick* tick) noexcept -> bool {
	if (game == nullptr || unit == nullptr) {
		return false;
	}
	__try {
		const auto* header = static_cast<const uint32_t*>(unit);  // unit type, then class id
		if (header[0] != UnitTypeMonster || !IsHirelingClass(header[1])) {
			return false;
		}
		tick->classId = header[1];
		using Kind = D2RL::Stats::ValueKind;
		if (!ReadStat(unit, StatHpRegen, Kind::Effective, &tick->effective)) {
			return false;
		}
		tick->lifeMask = g_lifeStateMask(unit) != 0 ? 1 : 0;
		if (tick->lifeMask != 0 && !ReadStat(unit, StatHpRegen, Kind::Base, &tick->base)) {
			return false;
		}
		tick->regeneration = tick->lifeMask != 0 ? tick->effective - tick->base : tick->effective;
		if (!ReadStat(unit, StatHitpoints, Kind::Effective, &tick->hitpoints) || !IsLethalTick(tick->hitpoints, tick->regeneration)) {
			return false;
		}
		void* room = g_unitRoom(unit);
		return room != nullptr && g_roomInTown(room) != 0;
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		return false;
	}
}

// Writes the hitpoints with D2R's SetUnitStat, on the game thread that runs the routine, and reads them back; false
// (with what was read, -1 when nothing could be) when the write did not land.
auto WriteHitpoints(void* unit, int32_t value, int32_t* readBack) noexcept -> bool {
	*readBack = -1;
	__try {
		g_setUnitStat(unit, static_cast<int32_t>(StatHitpoints), value, 0);
		return ReadStat(unit, StatHitpoints, D2RL::Stats::ValueKind::Effective, readBack) && *readBack == value;
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		return false;
	}
}

// D2R's tick always runs. Before a lethal town tick, the hitpoints are raised so that the tick itself leaves one life
// point; a write that did not land is logged and leaves the tick to D2R unchanged.
void StatRegen(void* game, void* unit, int32_t a3, int32_t a4) noexcept {
	LethalTick tick;
	const int32_t raised = IsLethalTownTick(game, unit, &tick) ? ClampedHitpoints(tick.regeneration) : 0;
	int32_t written = -1;
	const bool clamped = raised != 0 && WriteHitpoints(unit, raised, &written);
	if (raised != 0 && !clamped) {
		const uint32_t failed = ++g_writeFailed;
		if (failed <= MaxTownLogs) {
			plog::Warn("merc town: clamp write did not apply classId=%u hp=%d regen=%d raisedHp=%d readBack=%d failures=%u",
			           tick.classId, tick.hitpoints, tick.regeneration, raised, written, failed);
		}
	}
	g_statRegenOriginal(game, unit, a3, a4);
	if (!clamped) {
		return;
	}
	const uint32_t total = ++g_townClamped;
	if (total <= MaxTownLogs) {
		int32_t after = -1;
		ReadStat(unit, StatHitpoints, D2RL::Stats::ValueKind::Effective, &after);
		plog::Info("merc town: clamped lethal tick classId=%u hp=%d regen=%d effectiveRegen=%d baseRegen=%d lifeMask=%d raisedHp=%d hpAfter=%d total=%u",
		           tick.classId, tick.hitpoints, tick.regeneration, tick.effective, tick.base, tick.lifeMask, raised, after, total);
	}
}

// Finds the four called functions and checks their bytes; null when all are in place, else what is missing.
auto ResolveCallees(const D2RL::PluginContext* context) noexcept -> const char* {
	if (d2r::sig::UnitRoom.state != sigscan::State::Ok) {
		return "UnitRoom signature";
	}
	if (d2r::sig::SetUnitStat.state != sigscan::State::Ok) {
		return "SetUnitStat signature";
	}
	uint64_t lifeStateMask = 0;
	uint64_t roomInTown = 0;
	if (sigscan::ScanUnique(context->exeBase, LifeStateMaskPattern, 0, &lifeStateMask) != 1 ||
	    sigscan::ScanUnique(context->exeBase, RoomInTownPattern, 0, &roomInTown) != 1) {
		return "life-state or town signature";
	}
	if (!context->CheckExpectedBytes(lifeStateMask, LifeStateMaskEntry, sizeof(LifeStateMaskEntry)) ||
	    !context->CheckExpectedBytes(roomInTown, RoomInTownEntry, sizeof(RoomInTownEntry)) ||
	    !context->CheckExpectedBytes(d2r::sig::UnitRoom.rva, UnitRoomEntry, sizeof(UnitRoomEntry))) {
		return "entry bytes differ";
	}
	if (!context->CheckExpectedBytes(d2r::sig::SetUnitStat.rva + SetUnitStatBodyAt, SetUnitStatBody, sizeof(SetUnitStatBody))) {
		return "SetUnitStat bytes differ";
	}
	const D2RL::StatService* stats = nullptr;
	if (context->QueryService(&stats) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasStatServiceField(stats, D2RL::StatServiceRequiredSize) || stats->readUnitStat == nullptr) {
		return "StatService";
	}
	g_stats = stats;
	g_lifeStateMask = reinterpret_cast<LifeStateMaskFn>(context->exeBase + lifeStateMask);
	g_roomInTown = reinterpret_cast<RoomInTownFn>(context->exeBase + roomInTown);
	g_unitRoom = d2r::Engine<UnitRoomFn>(d2r::sig::UnitRoom);
	g_setUnitStat = d2r::Engine<SetUnitStatFn>(d2r::sig::SetUnitStat);
	return nullptr;
}

void MercTownCounters(char* out, size_t size) noexcept {
	std::snprintf(out, size, "merc town ticks clamped %u, clamp writes not applied %u", g_townClamped.load(), g_writeFailed.load());
}

parts::CountersReg g_counters(150, MercTownCounters);

}  // namespace

auto InstallMercTown(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> bool {
	g_context = context;
	const char* why = ResolveCallees(context);
	const bool on = why == nullptr && sigscan::HookBySignature(context, "MercTownStatRegen", StatRegenPattern, StatRegenAt, StatRegenEntry,
	                                                           sizeof(StatRegenEntry), StatRegen, &g_statRegenOriginal);
	if (why == nullptr && !on) {
		why = "stat-regen signature or hook";
	}
	plog::Info("merc town: protection %s%s%s", on ? "on" : "FAILED (", on ? "" : why, on ? "" : ")");
	std::snprintf(report, reportSize, "merc town protection%s%s%s", on ? "" : " FAILED (", on ? "" : why, on ? "" : ")");
	return on;
}

PD2R_RULE(InstallMercTown, 10010)
