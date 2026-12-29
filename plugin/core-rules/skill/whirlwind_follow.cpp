// Whirlwind follows the cursor (or the left stick) while its button is held, and ends on release (BRODIABLO/Diablo#1430).
// pd2rX's own rule: PD2's Whirlwind runs in a fixed line. Ported from CelestialRayOne's whirlwind-follow-cursor (MIT, the
// notice is in whirlwind_follow.h and NOTICE.md), on PluginSDK 0.6.0.
//
// Client (UI thread): InputService's world actions report the held button and the cursor each frame, also during the spin; on
// a controller, the held buttons and the stick are read each client update. A quick-cast key sends no world action: the key
// events and the outgoing select and cast commands tell which key casts Whirlwind, and that key and the pointer are read
// each client update. Each aim turns the local player's path and goes to the host as the game's own skill-at-point command
// (0x05 left, 0x0C right).
// A Whirlwind whose hold nothing reports (a wheel step, a plugin's cast, a client without this rule) runs its whole line: the
// client leaves it alone, and the host ends a spin only for a client that marked it (WatchedMark) or aimed it.
// The host ends a watched spin when the client says the button was released (ReleasedMark), or after a second of silence.
// Host (game thread): a wrapper of those two commands takes the aim when its sender is spinning. The path commands (0x08,
// 0x0F), which the game sends to start a new spin, pass through.
//
// Holding and ending: srvdo 76 and cltdo 45 are wrapped through the SDK. The game sets the skill's Finishing bit when the
// path ends and calls them, and they end the spin on that bit. The wraps clear it while the button is held and set it when
// the hold lapses, the mana runs out or a killing blow waits for the spin to end.
//
// Other players: the game tells their clients only the cast, so the host sends them each turn and the end (whirlwind_watch.h).
// Their client turns the drawn spin with the same steps and holds it while turns come.
//
// No service (#1428) turns a running path, tells that a skill's path ended, or pays a skill's cost outside a cast. For those
// the game's functions are called with the steps srvst 38 (0x56a540) and cltst 31 (0x230b99) take themselves; nothing is
// patched. Without a service or one of those functions the rule stays off and Whirlwind is PD2's.
#include "whirlwind_follow.h"
#include "whirlwind_watch.h"
#include "common.h"
#include "registry.h"

#include "log.h"
#include "pd2_engine.h"
#include "sig.h"

#include <D2RLPlugin/api.h>
#include <D2RLPlugin/client_commands.h>
#include <D2RLPlugin/input.h>
#include <D2RLPlugin/network.h>
#include <D2RLPlugin/overlay.h>
#include <D2RLPlugin/skills.h>
#include <D2RLPlugin/threads.h>
#include <D2RLPlugin/units.h>

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <array>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string_view>

namespace {

namespace cc = D2RL::ClientCommands;
namespace in = D2RL::Input;
namespace net = D2RL::Network;
namespace units = D2RL::Units;
using namespace pd2r::whirlwind_follow;
namespace watch = pd2r::whirlwind_watch;
using d2r::At;
using d2r::Unit;

constexpr int SrvDoSpinSlot = 76, CltDoSpinSlot = 45;

// The unit's skill: 0x33cc00 reads and 0x33ec20 writes the flags; srvst 38 stores the path's end at +0x24, +0x28. Zero
// there means "remove Whirlwind" to srvdo 76 (0x568fc4).
constexpr int SkillFlags = 0x14, SkillDestX = 0x24, SkillDestY = 0x28;
constexpr int32_t StatMana = 8;
// The dynamic path: 0x341ae0 reads the points, 0x341870 the collision pattern, 0x342740 writes the move mask
constexpr int PathPointCount = 0x34, PathPattern = 0x5c, PathMoveMask = 0x64, PathVelocity = 0xa0, PathPoints = 0xc8;
constexpr uint32_t MaskPathfind = 0xc01, MaskMove = 0x401;  // srvst 38 at 0x56a540 and 0x56a5cc
constexpr int32_t PathTypePlayer = 7;                       // 0x3412e0
constexpr int32_t CollisionPlayer = 0x80;                   // 0x56a62f
constexpr int32_t StateDeathDelay = 92;  // a killing blow on an uninterruptible unit waits in this state (0x44aa57)

// A call in the game's own code that names a function: `call` is its offset in the pattern. -1: `offset` leads to the entry.
struct Native {
	const char* name;
	const char* pattern;
	int call;
	int offset;
	uint64_t address;
};
enum NativeId { SetPathType, ClientPath, ReserveSpot, CanPay, Pay, Rates, NativeCount };
Native g_native[NativeCount] = {
    // srvst 38: mov eax,7 / mov edx,eax / mov rcx,rbx / call SetPathType(path, type) / ... PathSteer's arguments
    {"path type", "b8 07 00 00 00 8b d0 48 8b cb e8 ?? ?? ?? ?? 41 b9 01 00 00 00 45 33 c0 49 8b d6 48 8b cb e8", 10, 0, 0},
    // cltst 31: SetPathType(path, edi) / mov rdx,rbx / mov rcx,r14 / call ClientPath(unit, path) / test al,al
    {"client path", "8b d7 48 8b cb e8 ?? ?? ?? ?? 48 8b d3 49 8b ce e8 ?? ?? ?? ?? 84 c0 0f 84", 16, 0, 0},
    // srvst 38: (room, x, y, pattern, player or monster)
    {"collision", "8b d6 c1 e1 07 89 4c 24 20 48 8b c8 e8 ?? ?? ?? ?? ba 01 00 00 00 49 8b ce e8", 12, 0, 0},
    // 0x436750 (unit) -> 1 when the used skill's mana or charges can be paid, the test of every cast. D2RLoader owns its first
    // ten bytes; calling the entry runs the loader's part.
    {"can pay", "57 48 83 ec 20 48 8b f9 e8 ?? ?? ?? ?? 85 c0 75 2b 48 8b cf e8 ?? ?? ?? ?? 48 8b d8 48 85 c0 0f 84 ?? ?? ?? ?? 48 8b c8 e8 ?? ?? ?? ?? 83 f8 ff 74",
     -1, -10, 0},
    // The cast 0x43b3e0's payment: (game, unit, skill, level), listeners of SkillCostEvent included
    {"pay", "45 8b cc 45 8b c6 48 8b d3 48 8b cd e8 ?? ?? ?? ?? 0f b6 47 24", 12, 0, 0},
    // 0x350b40 (unit, file, line): the unit's rates, and a spinning player's velocity
    {"speed", "48 85 c9 0f 84 ?? ?? ?? ?? 55 56 48 8b ec 48 83 ec 68 8b 01 48 8b f1 89 45 30 83 f8 03 0f 8f", -1, 0, 0},
};

template <typename Fn>
auto Call(NativeId id) noexcept -> Fn {
	return reinterpret_cast<Fn>(g_native[id].address);
}

const D2RL::PluginContext* g_context = nullptr;
const D2RL::InputService* g_input = nullptr;
const D2RL::NetworkService* g_network = nullptr;
const D2RL::OverlayService* g_overlay = nullptr;
const D2RL::SkillService* g_skills = nullptr;
const D2RL::UnitService* g_units = nullptr;
std::atomic<bool> g_on {false};
std::atomic<bool> g_trace {false};
using SrvDoFn = int64_t (*)(d2r::Game*, Unit*, int32_t, int32_t) noexcept;
using CltDoFn = int32_t (*)(Unit*, int32_t, int32_t) noexcept;
SrvDoFn g_srvDo = nullptr;
CltDoFn g_cltDo = nullptr;

template <typename... Args>
void Trace(const char* format, Args... args) noexcept {
	if (g_trace.load(std::memory_order_relaxed)) {
		plog::Info(format, args...);
	}
}

template <typename T>
void Put(void* base, int offset, T value) noexcept {
	std::memcpy(static_cast<uint8_t*>(base) + offset, &value, sizeof(value));
}

void SetFinishing(void* skill, bool on) noexcept {
	const auto flags = At<uint32_t>(skill, SkillFlags);
	Put<uint32_t>(skill, SkillFlags, on ? flags | FlagFinishing : flags & ~FlagFinishing);
}

// The unit's skill when it is a player in a running Whirlwind, else null
auto Spinning(Unit* unit) noexcept -> void* {
	if (unit == nullptr || At<int32_t>(unit, d2r::rva::UnitType) != 0 || At<uint8_t*>(unit, d2r::rva::UnitPath) == nullptr) {
		return nullptr;
	}
	void* skill = d2r::Engine<void* (*)(Unit*) noexcept>(d2r::sig::CurrentSkill)(unit);
	return skill != nullptr && (At<uint32_t>(skill, SkillFlags) & FlagActive) != 0 &&
	               d2r::Engine<int32_t (*)(void*, const char*, int32_t) noexcept>(d2r::sig::UnitSkillId)(skill, __FILE__, __LINE__) ==
	                   WhirlwindSkill
	           ? skill
	           : nullptr;
}

auto Position(Unit* unit) noexcept -> Point {
	Point at;
	d2r::UnitXY(unit, &at.x, &at.y);
	return at;
}

// Turns a running spin toward `aim`, with the steps the start takes: free the old end of the path, find a path to the aim,
// reserve its end and store it. `aim` is Sendable.
void Retarget(Unit* unit, void* skill, Point aim, bool client) noexcept {
	using SpotFn = void (*)(void*, int32_t, int32_t, int32_t, int32_t) noexcept;
	auto* path = At<uint8_t*>(unit, d2r::rva::UnitPath);
	void* room = d2r::Engine<void* (*)(Unit*) noexcept>(d2r::sig::UnitRoom)(unit);
	const int32_t pattern = At<int32_t>(path, PathPattern);
	const int32_t oldX = At<int32_t>(skill, SkillDestX), oldY = At<int32_t>(skill, SkillDestY);
	if (room != nullptr && oldX != 0 && oldY != 0) {
		d2r::Engine<SpotFn>(d2r::sig::ClearSpawnSpot)(room, oldX, oldY, pattern, CollisionPlayer);
	}
	d2r::Engine<void (*)(void*, int32_t, int32_t) noexcept>(d2r::sig::PathSetTargetXY)(path, aim.x, aim.y);
	Put<uint32_t>(path, PathMoveMask, MaskPathfind);
	Call<void (*)(void*, int32_t) noexcept>(SetPathType)(path, PathTypePlayer);
	const bool found = client ? Call<uint8_t (*)(Unit*, void*) noexcept>(ClientPath)(unit, path) != 0
	                          : d2r::Engine<int32_t (*)(void*, Unit*, int32_t, int32_t) noexcept>(d2r::sig::PathSteer)(path, unit, 0, 1) != 0;
	// Reaching the end of a path stops the unit: the game's own rate function gives a spin its speed back
	if (found && At<int32_t>(path, PathVelocity) == 0) {
		Call<void (*)(Unit*, const char*, int32_t) noexcept>(Rates)(unit, __FILE__, __LINE__);
	}
	Put<uint32_t>(path, PathMoveMask, MaskMove);
	Point end;
	if (const int32_t count = At<int32_t>(path, PathPointCount); count > 0) {
		end = {At<uint16_t>(path, PathPoints + (count - 1) * 4), At<uint16_t>(path, PathPoints + (count - 1) * 4 + 2)};
	}
	if (end.x == 0 || end.y == 0) {
		end = Position(unit);  // no way there (a wall): spin in place, and never store a zero
	}
	if (end.x == 0 || end.y == 0) {
		return;
	}
	if (room != nullptr) {
		Call<SpotFn>(ReserveSpot)(room, end.x, end.y, pattern, CollisionPlayer);
	}
	Put<int32_t>(skill, SkillDestX, end.x);
	Put<int32_t>(skill, SkillDestY, end.y);
}

// --- Host (game thread) ----------------------------------------------------------------------------------------------

std::array<HostSpin, 16> g_spins {};

// The unit's entry, else one to reuse
auto EntryOf(const Unit* unit, uint32_t frame) noexcept -> HostSpin& {
	HostSpin* oldest = g_spins.data();
	for (HostSpin& spin : g_spins) {
		if (spin.unit == unit) {
			return spin;
		}
		if (oldest->unit != nullptr && (spin.unit == nullptr || frame - spin.seen > frame - oldest->seen)) {
			oldest = &spin;
		}
	}
	return *oldest;
}

auto SpinOf(const Unit* unit, uint32_t frame) noexcept -> HostSpin& {
	HostSpin& spin = EntryOf(unit, frame);
	if (!spin.Continues(unit, frame)) {
		spin.Start(unit, frame);
		Trace("whirl-trace: host spin starts, frame %u%s", frame, spin.watched ? "" : ", not watched yet");
	}
	return spin;
}

// Pays Whirlwind's cost once more, or false when a cast would be refused
auto PayAgain(d2r::Game* game, Unit* unit, int32_t skillId, int32_t level) noexcept -> bool {
	if (Call<int32_t (*)(Unit*) noexcept>(CanPay)(unit) == 0) {
		return false;
	}
	const auto stat = d2r::Engine<int32_t (*)(Unit*, int32_t, int32_t) noexcept>(d2r::sig::UnitStat);
	const int32_t before = stat(unit, StatMana, 0);
	Call<void (*)(d2r::Game*, Unit*, int32_t, int32_t) noexcept>(Pay)(game, unit, skillId, level);
	Trace("whirl-trace: host paid, mana %.1f to %.1f", before / 256.0, stat(unit, StatMana, 0) / 256.0);
	return true;
}

void TellOthers(const Unit* unit, Point point, bool ended) noexcept {
	watch::Send({.unit = At<uint32_t>(unit, d2r::rva::UnitIdField),
	             .x = static_cast<uint16_t>(point.x),
	             .y = static_cast<uint16_t>(point.y),
	             .ended = ended ? 1U : 0U});
}

// Null while the spin goes on, else why it ends
auto EndReason(d2r::Game* game, Unit* unit, int32_t skillId, int32_t level, HostSpin& spin, uint32_t frame) noexcept -> const char* {
	if (d2r::Engine<int32_t (*)(Unit*, int32_t) noexcept>(d2r::sig::UnitHasState)(unit, StateDeathDelay) != 0) {
		return "killing blow";
	}
	if (!spin.Held(frame)) {
		return spin.released ? "released" : "no word from the client";
	}
	return spin.ChargeDue(frame) && !PayAgain(game, unit, skillId, level) ? "no mana" : nullptr;
}

auto SrvDoSpin(d2r::Game* game, Unit* unit, int32_t skillId, int32_t level) noexcept -> int64_t {
	void* skill = g_on.load(std::memory_order_relaxed) && game != nullptr && skillId == WhirlwindSkill ? Spinning(unit) : nullptr;
	if (skill != nullptr) {
		const auto frame = At<uint32_t>(game, d2r::rva::GameFrame);
		HostSpin& spin = SpinOf(unit, frame);
		spin.seen = frame;
		if (!spin.watched) {
			return g_srvDo(game, unit, skillId, level);  // the game's own line, cost and end
		}
		if (const char* reason = EndReason(game, unit, skillId, level, spin, frame); reason != nullptr) {
			SetFinishing(skill, true);
			spin = {};
			TellOthers(unit, Position(unit), true);
			static std::atomic<bool> seen {false};
			LogFirst(seen, "whirlwind-follow: host ended the first spin (%s)", reason);
			Trace("whirl-trace: host spin ends, frame %u: %s", frame, reason);
		} else {
			SetFinishing(skill, false);
		}
	}
	return g_srvDo(game, unit, skillId, level);
}

struct HostAim {
	Point aim;
	bool taken;
};

void TakeAim(const D2RL::PluginContext*, D2RL::Native::Game* nativeGame, D2RL::Native::Unit* player, void* user) noexcept {
	auto& request = *static_cast<HostAim*>(user);
	auto* unit = reinterpret_cast<Unit*>(player);
	void* skill = nativeGame != nullptr ? Spinning(unit) : nullptr;
	if (skill == nullptr) {
		return;
	}
	request.taken = true;
	const auto frame = At<uint32_t>(reinterpret_cast<d2r::Game*>(nativeGame), d2r::rva::GameFrame);
	HostSpin& spin = SpinOf(unit, frame);
	spin.Aim(frame);
	const Point from = Position(unit);
	if (HostAccepts(from, request.aim)) {
		Retarget(unit, skill, request.aim, false);
		TellOthers(unit, request.aim, false);
	}
	static std::atomic<bool> seen {false};
	LogFirst(seen, "whirlwind-follow: host turned a spin at %d,%d to %d,%d", from.x, from.y, request.aim.x, request.aim.y);
	Trace("whirl-trace: host aim, frame %u: %d,%d to %d,%d", frame, from.x, from.y, request.aim.x, request.aim.y);
}

void TakeMark(const D2RL::PluginContext*, D2RL::Native::Game* nativeGame, D2RL::Native::Unit* player, void*) noexcept {
	auto* unit = reinterpret_cast<Unit*>(player);
	if (nativeGame != nullptr && unit != nullptr) {
		const auto frame = At<uint32_t>(reinterpret_cast<d2r::Game*>(nativeGame), d2r::rva::GameFrame);
		EntryOf(unit, frame).Mark(unit, frame, Spinning(unit) != nullptr);
		Trace("whirl-trace: host mark, frame %u", frame);
	}
}

void TakeRelease(const D2RL::PluginContext*, D2RL::Native::Game* nativeGame, D2RL::Native::Unit* player, void*) noexcept {
	auto* unit = reinterpret_cast<Unit*>(player);
	if (nativeGame == nullptr || unit == nullptr) {
		return;
	}
	const auto frame = At<uint32_t>(reinterpret_cast<d2r::Game*>(nativeGame), d2r::rva::GameFrame);
	if (Spinning(unit) != nullptr) {
		SpinOf(unit, frame).Release();
	} else if (HostSpin& spin = EntryOf(unit, frame); spin.unit == unit) {
		spin.ReleaseEarly(unit);
	}
}

auto __cdecl OnCommand(const D2RL::PluginContext* context, const net::ClientCommandRequest* request, void*) noexcept
    -> net::ClientCommandOutcome {
	cc::SkillAtPointCommand command {};
	units::UnitInfo info {.structSize = units::UnitInfoSize};
	D2RL::Skills::ActiveSkills active {.structSize = D2RL::Skills::ActiveSkillsSize};
	D2RL::UnitHandle unit = D2RL::InvalidUnitHandle;
	if (!g_on.load(std::memory_order_relaxed) || request->size < cc::SkillAtPointCommandSize ||
	    request->player == D2RL::InvalidPlayerHandle) {
		return net::ClientCommandOutcome::PassThrough;
	}
	std::memcpy(&command, request->bytes, cc::SkillAtPointCommandSize);
	if (Point {command.x, command.y} == WatchedMark) {
		g_units->withNativePlayer(context, request->player, TakeMark, nullptr);
		return net::ClientCommandOutcome::Done;
	}
	if (Point {command.x, command.y} == ReleasedMark) {
		g_units->withNativePlayer(context, request->player, TakeRelease, nullptr);
		return net::ClientCommandOutcome::Done;
	}
	if (g_units->handleFromPlayer(context, request->player, &unit) != units::Result::Success ||
	    g_skills->getActiveSkills(context, unit, &active) != units::Result::Success) {
		return net::ClientCommandOutcome::PassThrough;
	}
	const auto& button = request->opcode == cc::LeftSkillXYOpcode ? active.left : active.right;
	if (button.skillId != static_cast<uint32_t>(WhirlwindSkill) || active.inUse.skillId != button.skillId) {
		return net::ClientCommandOutcome::PassThrough;
	}
	HostAim aim {.aim = {command.x, command.y}, .taken = false};
	const auto result = g_units->withNativePlayer(context, request->player, TakeAim, &aim);
	return result == units::Result::Success && aim.taken ? net::ClientCommandOutcome::Done : net::ClientCommandOutcome::PassThrough;
}

// --- Client (UI thread, the local player only) -------------------------------------------------------------------------

struct ClientSpin {
	Unit* unit = nullptr;  // null when the local player does not spin
	Source source = Source::None;  // None: nothing reports a hold, so the spin is the game's
	Hold hold;
	uint64_t sent = 0;
	Point last;
	Heading heading;
};
ClientSpin g_client {};
CastSource g_casts {};
Source g_cast = Source::None;  // what cast the last Whirlwind
bool g_sending = false;        // an aim or a mark of this rule goes out

auto LocalPlayer() noexcept -> Unit* {
	return d2r::Engine<Unit* (*)(uint32_t) noexcept>(d2r::sig::ClientPlayer)(
	    d2r::Engine<uint32_t (*)() noexcept>(d2r::sig::LocalPlayerSlot)());
}

auto Send(uint8_t opcode, Point point) noexcept -> net::Result {
	cc::SkillAtPointCommand command {};
	command.opcode = opcode;
	command.x = static_cast<uint16_t>(point.x);
	command.y = static_cast<uint16_t>(point.y);
	g_sending = true;
	const auto result = g_network->sendClientCommand(g_context, reinterpret_cast<const uint8_t*>(&command), cc::SkillAtPointCommandSize);
	g_sending = false;
	return result;
}

// Ends the spin on the client as the game does when the path ends (0xffd06): the Finishing bit, then the skill's client do
void EndClientSpin(void* skill, const char* reason, uint64_t now) noexcept {
	const ClientSpin spin = g_client;
	g_client = {};
	Trace("whirl-trace: client spin ends, %llu ms after the last hold: %s", static_cast<unsigned long long>(now - spin.hold.at), reason);
	SetFinishing(skill, true);
	g_cltDo(spin.unit, WhirlwindSkill, 1);  // cltdo 45 reads no level
}

// The local player's spin as of now; `skill` is null when there is none
auto LocalSpin(void*& skill, uint64_t now) noexcept -> ClientSpin& {
	Unit* unit = LocalPlayer();
	skill = Spinning(unit);
	if (skill == nullptr) {
		// Looked up again as cltdo 45 does (0x22fdee): the skill goes with the item that gives it (BRODIABLO/Diablo#1907)
		const bool steered = unit != nullptr && g_client.unit == unit && g_client.source != Source::None;
		void* left = steered ? d2r::Engine<void* (*)(Unit*, int32_t, int32_t) noexcept>(d2r::sig::GetUnitSkill)(unit, WhirlwindSkill, 0)
		                     : nullptr;
		const uint32_t flags = left != nullptr ? At<uint32_t>(left, SkillFlags) : 0;
		switch (AfterSpin(steered, left != nullptr ? &flags : nullptr)) {
			case Leftover::Finish: EndClientSpin(left, "the host ended it", now); break;
			case Leftover::Gone: Trace("whirl-trace: client steering ends: the skill is gone"); break;
			case Leftover::Nothing: break;
		}
		g_client = {};
	} else if (g_client.unit != unit) {
		g_client = {.unit = unit, .source = g_cast, .hold = {.at = now}};
		// Until an aim comes, the heading is the cast's
		const Point from = Position(unit);
		const int32_t x = At<int32_t>(skill, SkillDestX), y = At<int32_t>(skill, SkillDestY);
		if (x != 0 && y != 0) {
			g_client.heading.Set(static_cast<float>(x - from.x), static_cast<float>(y - from.y));
		}
		Trace("whirl-trace: client spin starts at %d,%d to %d,%d, source %u", from.x, from.y, x, y, static_cast<unsigned>(g_cast));
		if (g_client.source != Source::None) {
			Send(cc::RightSkillXYOpcode, WatchedMark);
		}
	}
	return g_client;
}

auto HoldLapsed(const ClientSpin& spin, uint64_t now) noexcept -> bool {
	return spin.source != Source::None && spin.hold.Lapsed(now);
}

void Aim(ClientSpin& spin, void* skill, Point aim, bool left, uint64_t now) noexcept {
	aim = Distinct(aim, spin.last);
	if (!Sendable(aim)) {
		return;
	}
	const Point from = Position(spin.unit);
	Retarget(spin.unit, skill, aim, true);
	const uint8_t opcode = left ? cc::LeftSkillXYOpcode : cc::RightSkillXYOpcode;
	const auto result = Send(opcode, aim);
	spin.sent = now;
	spin.last = aim;
	static std::atomic<bool> seen {false};
	LogFirst(seen, "whirlwind-follow: client turned a spin at %d,%d to %d,%d (command 0x%02x, result %u)", from.x, from.y, aim.x, aim.y,
	         opcode, static_cast<unsigned>(result));
	Trace("whirl-trace: client aim 0x%02x at %d,%d to %d,%d, result %u", opcode, from.x, from.y, aim.x, aim.y,
	      static_cast<unsigned>(result));
}

auto PadMode(const D2RL::PluginContext* context) noexcept -> bool {
	in::InputModeInfo mode {.structSize = in::InputModeInfoSize};
	return g_input->getInputMode(context, &mode) == in::Result::Success && mode.mode == in::InputMode::Controller;
}

// Whether a mouse button's skill is Whirlwind
auto Selected(const D2RL::PluginContext* context, bool left) noexcept -> bool {
	D2RL::Skills::ActiveSkills active {.structSize = D2RL::Skills::ActiveSkillsSize};
	D2RL::UnitHandle player = D2RL::InvalidUnitHandle;
	return g_units->getLocalPlayer(context, &player) == units::Result::Success &&
	       g_skills->getActiveSkills(context, player, &active) == units::Result::Success &&
	       (left ? active.left : active.right).skillId == static_cast<uint32_t>(WhirlwindSkill);
}

void __cdecl OnWorldAction(const D2RL::PluginContext* context, in::WorldActionEvent* event, void*) noexcept {
	const bool left = event->button == in::WorldActionButton::Left;
	if (event->phase == in::WorldActionPhase::Release || !g_on.load(std::memory_order_relaxed) || PadMode(context) ||
	    !Selected(context, left)) {
		return;  // the other button is held, not Whirlwind's
	}
	const uint64_t now = GetTickCount64();
	g_casts.ButtonDown(now);
	if (event->phase != in::WorldActionPhase::Held || !watch::HostSteers()) {
		return;
	}
	void* skill = nullptr;
	ClientSpin& spin = LocalSpin(skill, now);
	if (skill == nullptr || HoldLapsed(spin, now)) {
		return;
	}
	spin.source = Source::Button;
	spin.hold.Seen(now);
	if (now - spin.sent >= AimIntervalMs) {
		Aim(spin, skill, CursorAim(Position(spin.unit), {event->worldX, event->worldY}, spin.heading), left, now);
	}
}

// Whether a held controller button has Whirlwind, and on which hand
auto HeldOnPad(const D2RL::PluginContext* context, uint32_t held, bool& left) noexcept -> bool {
	for (uint32_t bits = held; bits != 0; bits &= bits - 1) {
		in::ControllerSkillInfo info {.structSize = in::ControllerSkillInfoSize};
		const auto button = static_cast<in::ControllerButton>(bits & (~bits + 1));
		if (g_input->getControllerSkill(context, button, &info) == in::Result::Success &&
		    (info.flags & static_cast<uint32_t>(in::ControllerSkillFlags::Assigned)) != 0 &&
		    info.skillId == static_cast<uint32_t>(WhirlwindSkill)) {
			left = info.hand == in::SkillHand::Left;
			return true;
		}
	}
	return false;
}

void SteerByStick(const D2RL::PluginContext* context, ClientSpin& spin, void* skill, uint64_t now) noexcept {
	in::ControllerState pad {.structSize = in::ControllerStateSize};
	bool left = false;
	if (g_input->getControllerState(context, in::ControllerView::Effective, &pad) != in::Result::Success ||
	    !HeldOnPad(context, pad.held, left)) {
		return;
	}
	g_casts.ButtonDown(now);
	spin.source = Source::Button;
	spin.hold.Seen(now);
	if (now - spin.sent >= AimIntervalMs) {
		Aim(spin, skill, StickAim(Position(spin.unit), pad.leftX, pad.leftY, spin.heading), left, now);
	}
}

// A mouse button that has no world action, as a key code of its own
constexpr uint32_t MouseCode = 0x100;

auto KeyHeld(const in::InputState& state, uint32_t code) noexcept -> bool {
	return code >= MouseCode ? (state.mouseButtons >> (code - MouseCode - 1) & 1) != 0 : code != 0 && in::IsKeyHeld(state, code);
}

// Keys and side buttons only: a controller button is read from its state
auto __cdecl OnInput(const D2RL::PluginContext*, in::InputEvent* event, void*) noexcept -> in::InputEventResult {
	if (event->kind == in::InputEventKind::Down && g_on.load(std::memory_order_relaxed)) {
		const uint64_t now = GetTickCount64();
		if (event->device == in::InputDevice::Keyboard) {
			g_casts.KeyDown(event->code, now);
		} else if (event->device == in::InputDevice::Mouse) {
			if (event->code > static_cast<uint32_t>(in::MouseButton::Right)) {
				g_casts.KeyDown(MouseCode + event->code, now);
			}
		}
	}
	return in::InputEventResult::Native;
}

// The select (0x3C) and cast commands on their way out
auto __cdecl OnOutgoing(const D2RL::PluginContext* context, const net::OutgoingClientCommandRequest* request, void*) noexcept
    -> net::OutgoingClientCommandOutcome {
	if (g_sending || !g_on.load(std::memory_order_relaxed)) {
		return net::OutgoingClientCommandOutcome::PassThrough;
	}
	const uint64_t now = GetTickCount64();
	if (request->opcode == cc::SetSkillOpcode) {
		uint16_t skill = 0;
		if (request->size >= 1 + sizeof(skill)) {
			std::memcpy(&skill, request->bytes + 1, sizeof(skill));
			g_casts.Selected(skill == WhirlwindSkill, now);
		}
	} else if (Selected(context, request->opcode < cc::AttackSkillXYOpcode)) {
		in::ControllerState pad {.structSize = in::ControllerStateSize};
		if (bool left = false; PadMode(context) &&
		                       g_input->getControllerState(context, in::ControllerView::Effective, &pad) == in::Result::Success &&
		                       HeldOnPad(context, pad.held | pad.pressed, left)) {
			g_casts.ButtonDown(now);
		}
		in::InputState state {.structSize = in::InputStateSize};
		const bool held = g_input->getInputState(context, &state) == in::Result::Success && KeyHeld(state, g_casts.key);
		g_cast = g_casts.Cast(held, now);
	}
	return net::OutgoingClientCommandOutcome::PassThrough;
}

void SteerByKey(const D2RL::PluginContext* context, ClientSpin& spin, void* skill, uint64_t now) noexcept {
	in::InputState state {.structSize = in::InputStateSize};
	const bool left = !Selected(context, false);
	if (g_input->getInputState(context, &state) != in::Result::Success || !KeyHeld(state, g_casts.key) ||
	    (left && !Selected(context, true))) {
		return;
	}
	spin.hold.Seen(now);
	if (now - spin.sent < AimIntervalMs) {
		return;
	}
	const D2RL::Overlay::Point pointer {static_cast<float>(state.pointerX), static_cast<float>(state.pointerY)};
	D2RL::Overlay::WorldPosition ground {};
	bool found = false;
	const Point from = Position(spin.unit);
	const bool hit = g_overlay->screenToWorld(context, &pointer, &ground, &found) == D2RL::Overlay::Result::Success && found;
	// No ground under the pointer: the last heading
	Aim(spin, skill, CursorAim(from, hit ? Point {static_cast<int32_t>(ground.x), static_cast<int32_t>(ground.y)} : from, spin.heading),
	    left, now);
}

// --- Client: the other players' spins ----------------------------------------------------------------------------------

watch::WatchList g_watched {};

auto PlayerById(uint32_t id) noexcept -> Unit* {
	return d2r::Engine<Unit* (*)(uint32_t, int32_t) noexcept>(d2r::sig::ClientFindUnit)(id, 0);
}

void TraceWatched(uint64_t now) noexcept {
	static uint64_t next = 0;
	if (!g_trace.load(std::memory_order_relaxed) || now < next) {
		return;
	}
	next = now + 100;
	for (const watch::Watched& spin : g_watched.spins) {
		if (Unit* unit = spin.unit != 0 ? PlayerById(spin.unit) : nullptr; unit != nullptr) {
			const Point at = Position(unit);
			Trace("whirl-trace: seen player %u at %d,%d%s%s", spin.unit, at.x, at.y, Spinning(unit) != nullptr ? "" : ", not spinning",
			      spin.ended ? ", ended" : "");
		}
	}
}

void WatchOthers(Unit* local, uint64_t now) noexcept {
	for (watch::Turn turn; watch::Take(turn);) {
		Unit* unit = PlayerById(turn.unit);
		if (unit == nullptr || unit == local) {
			continue;  // out of sight, or this client's own spin
		}
		g_watched.Turned(turn, now);
		void* skill = Spinning(unit);
		const Point aim {turn.x, turn.y};
		if (skill == nullptr || !Sendable(aim)) {
			continue;
		}
		if (turn.ended != 0 && aim == Position(unit)) {
			SetFinishing(skill, true);
			g_cltDo(unit, WhirlwindSkill, 1);
		} else {
			Retarget(unit, skill, aim, true);  // the way to an end is short, and the game ends the spin there
		}
	}
	g_watched.Forget(now);
	TraceWatched(now);
}

void __cdecl OnClientUpdate(const D2RL::PluginContext* context, const D2RL::Threads::ClientUpdateEvent*, void*) noexcept {
	if (!g_on.load(std::memory_order_relaxed)) {
		return;
	}
	const uint64_t now = GetTickCount64();
	Unit* local = LocalPlayer();
	watch::Connect(local != nullptr, now);
	WatchOthers(local, now);
	if (!watch::HostSteers()) {
		g_client = {};  // a host without the rule would take each aim for a new cast
		return;
	}
	g_client.hold.Update();
	void* skill = nullptr;
	ClientSpin& spin = LocalSpin(skill, now);
	if (skill == nullptr) {
		return;
	}
	if (!HoldLapsed(spin, now)) {
		if (PadMode(context)) {
			SteerByStick(context, spin, skill, now);
		} else if (spin.source == Source::Key) {
			SteerByKey(context, spin, skill, now);
		}
	}
	if (HoldLapsed(spin, now)) {
		Send(cc::RightSkillXYOpcode, ReleasedMark);
		EndClientSpin(skill, "released", now);
	}
}

// A player's path ended while the button is held: the spin goes on in place until the next aim
auto CltDoSpin(Unit* unit, int32_t skillId, int32_t level) noexcept -> int32_t {
	if (void* skill = g_on.load(std::memory_order_relaxed) && skillId == WhirlwindSkill ? Spinning(unit) : nullptr; skill != nullptr) {
		const uint64_t now = GetTickCount64();
		const bool held = g_client.unit == unit ? g_client.source != Source::None && !HoldLapsed(g_client, now)
		                                        : g_watched.Held(At<uint32_t>(unit, d2r::rva::UnitIdField), now);
		if (held) {
			SetFinishing(skill, false);
		} else if (g_client.unit == unit && g_client.source != Source::None && (At<uint32_t>(skill, SkillFlags) & FlagFinishing) != 0) {
			// Released with the path at its end (a wall): the game ends the drawn spin now, before the next client update can tell
			// the host, which would spin on until its silence limit
			Send(cc::RightSkillXYOpcode, ReleasedMark);
			g_client.source = Source::None;
			Trace("whirl-trace: client spin ends at its path's end: released");
		}
	}
	return g_cltDo(unit, skillId, level);
}

// --- Install ----------------------------------------------------------------------------------------------------------

auto TraceCommand(D2R::Game::Client*, const D2RL::ConsoleCommandContext* command, void*) noexcept -> D2RL::ConsoleCommandResult {
	if (command == nullptr || command->plugin == nullptr) {
		return D2RL::ConsoleCommandResult::Failed;
	}
	const std::string_view args = command->args != nullptr ? std::string_view(command->args, command->argsLength) : "";
	if (args != "on" && args != "off") {
		command->plugin->WriteConsoleMessage("whirl-trace: usage `whirl-trace on|off`");
		return D2RL::ConsoleCommandResult::Failed;
	}
	g_trace.store(args == "on", std::memory_order_relaxed);
	command->plugin->WriteConsoleMessage(args == "on" ? "whirl-trace: on" : "whirl-trace: off");
	return D2RL::ConsoleCommandResult::Handled;
}

// Null when every function is found, else the missing one
auto FindNatives(uint64_t base) noexcept -> const char* {
	using sigscan::State;
	const struct {
		const char* name;
		const sigscan::Entry& entry;
	} shared[] = {{"current skill", d2r::sig::CurrentSkill},   {"unit skill", d2r::sig::GetUnitSkill}, {"skill id", d2r::sig::UnitSkillId},
	              {"unit room", d2r::sig::UnitRoom},           {"clear spot", d2r::sig::ClearSpawnSpot},
	              {"path target", d2r::sig::PathSetTargetXY},  {"host path", d2r::sig::PathSteer},
	              {"unit stat", d2r::sig::UnitStat},           {"unit state", d2r::sig::UnitHasState},      {"client player", d2r::sig::ClientPlayer},
	              {"find player", d2r::sig::ClientFindUnit},
	              {"player slot", d2r::sig::LocalPlayerSlot}};
	for (const auto& [name, entry] : shared) {
		if (entry.state != State::Ok) {
			return name;
		}
	}
	for (Native& native : g_native) {
		uint64_t rva = 0;
		if (sigscan::ScanUnique(base, native.pattern, native.call >= 0 ? native.call : native.offset, &rva) != 1) {
			return native.name;
		}
		native.address = base + rva;
		if (native.call >= 0) {
			int32_t rel = 0;
			std::memcpy(&rel, reinterpret_cast<const void*>(native.address + 1), sizeof(rel));
			native.address += 5 + static_cast<int64_t>(rel);
		}
	}
	return nullptr;
}

// Null when the services are there and the callbacks are registered, else the missing one. The callbacks do nothing before g_on.
auto Register(const D2RL::PluginContext* context) noexcept -> const char* {
	constexpr auto Ok = D2RL::ServiceQueryResult::Success;
	const D2RL::ThreadService* threads = nullptr;
	if (context->QueryService(&g_input) != Ok || !D2RL::HasInputServiceField(g_input, D2RL::InputServiceRegisterWorldActionListenerFieldEnd)) {
		return "input service";
	}
	if (context->QueryService(&g_network) != Ok || !D2RL::HasNetworkServiceField(g_network, D2RL::NetworkServiceWrapOutgoingClientCommandSetFieldEnd)) {
		return "network service";
	}
	if (context->QueryService(&g_overlay) != Ok || !D2RL::HasOverlayServiceField(g_overlay, D2RL::OverlayServiceScreenToWorldFieldEnd)) {
		return "overlay service";
	}
	if (context->QueryService(&g_skills) != Ok || !D2RL::HasSkillServiceField(g_skills, D2RL::SkillServiceGetActiveSkillsFieldEnd)) {
		return "skill service";
	}
	if (context->QueryService(&g_units) != Ok || !D2RL::HasUnitServiceField(g_units, D2RL::UnitServiceWithNativePlayerFieldEnd)) {
		return "unit service";
	}
	if (context->QueryService(&threads) != Ok || !D2RL::HasThreadServiceField(threads, D2RL::ThreadServiceRegisterClientUpdateCallbackFieldEnd)) {
		return "thread service";
	}
	if (const char* missing = FindNatives(context->exeBase); missing != nullptr) {
		return missing;
	}
	const in::WorldActionListenerRegistration action {.structSize = in::WorldActionListenerRegistrationSize, .callback = OnWorldAction};
	in::ListenerHandle listener {};
	if (g_input->registerWorldActionListener(context, &action, &listener) != in::Result::Success) {
		return "world action listener";
	}
	using Device = in::InputDeviceMask;
	using Event = in::InputEventMask;
	const in::InputListenerRegistration input {
	    .structSize = in::InputListenerRegistrationSize,
	    .stage = in::InputStage::First,
	    .devices = static_cast<uint32_t>(Device::Keyboard) | static_cast<uint32_t>(Device::Mouse),
	    .events = static_cast<uint32_t>(Event::Key) | static_cast<uint32_t>(Event::MouseButton),
	    .callback = OnInput};
	if (g_input->registerInputListener(context, &input, &listener) != in::Result::Success) {
		return "input listener";
	}
	const net::OutgoingClientCommandWrapperSetRegistration outgoing {
	    .structSize = net::OutgoingClientCommandWrapperSetRegistrationSize,
	    .opcodes = cc::MakeOpcodeMask(cc::LeftSkillXYOpcode, cc::LeftStartSkillIdOpcode, cc::LeftStartSkillIdShiftOpcode, cc::LeftPathSkillXYOpcode,
	                                  cc::LeftPathSkillIdOpcode, cc::LeftPathSkillIdShiftOpcode, cc::RightSkillXYOpcode, cc::RightStartSkillIdOpcode,
	                                  cc::RightStartSkillIdShiftOpcode, cc::RightPathSkillXYOpcode, cc::RightPathSkillIdOpcode,
	                                  cc::RightPathSkillIdShiftOpcode, cc::SetSkillOpcode),
	    .callback = OnOutgoing};
	net::OutgoingClientCommandWrapperHandle outgoingHandle {};
	if (g_network->wrapOutgoingClientCommandSet(context, &outgoing, &outgoingHandle) != net::Result::Success) {
		return "outgoing command wrapper";
	}
	const D2RL::Threads::ClientUpdateCallbackRegistration update {.structSize = D2RL::Threads::ClientUpdateCallbackRegistrationSize,
	                                                              .callback = OnClientUpdate};
	D2RL::Threads::CallbackHandle callback {};
	if (threads->registerClientUpdateCallback(context, &update, &callback) != D2RL::Threads::Result::Success) {
		return "client update callback";
	}
	const net::ClientCommandWrapperSetRegistration wrap {.structSize = net::ClientCommandWrapperSetRegistrationSize,
	                                                     .opcodes = cc::MakeOpcodeMask(cc::LeftSkillXYOpcode, cc::RightSkillXYOpcode),
	                                                     .callback = OnCommand};
	net::ClientCommandWrapperHandle wrapper {};
	if (g_network->wrapClientCommandSet(context, &wrap, &wrapper) != net::Result::Success) {
		return "client command wrapper";
	}
	if (!sdk_functions::Wrap<SrvDoFn>(d2r::sig::SrvDoTable, SrvDoSpinSlot, g_srvDo, SrvDoSpin)) {
		return "srvdo 76";
	}
	return sdk_functions::Wrap<CltDoFn>(d2r::sig::CltDoTable, CltDoSpinSlot, g_cltDo, CltDoSpin) ? nullptr : "cltdo 45";
}

}  // namespace

auto InstallWhirlwindFollow(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> bool {
	g_context = context;
	const char* missing = Register(context);
	if (missing == nullptr && !watch::Install(context, g_network)) {
		missing = "channel";
	}
	const bool on = missing == nullptr;
	g_on.store(on, std::memory_order_relaxed);
	if (on) {
		plog::Info("whirlwind-follow: on");
		if (!context->RegisterConsoleCommand("whirl-trace", TraceCommand,
		                                     "`whirl-trace on|off` (dev) logs each start, aim and end of a held Whirlwind.")) {
			plog::Warn("whirl-trace: the console command is not registered");
		}
	} else {
		plog::Error("whirlwind-follow: FAILED (%s): Whirlwind keeps its fixed line, every other rule is unchanged", missing);
	}
	const size_t used = std::strlen(report);
	if (used < reportSize) {
		std::snprintf(report + used, reportSize - used, "; whirlwind follow%s", on ? "" : " FAILED");
	}
	return on;
}

PD2R_RULE(InstallWhirlwindFollow, 10160)
