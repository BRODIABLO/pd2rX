// Weapon Swap Queue (BRODIABLO/Diablo#860, decided in #834), ported from CelestialRayOne's weapon-swap-queue plugin (MIT, the
// notice is in weapon_swap_queue.h and NOTICE.md). Why native hooks: D2R's Swap Weapons action asks a gate that refuses while
// the character is busy and drops the press; no SDK service sees or changes that. The rule, the byte tables and the timing
// are in weapon_swap_queue.h. Two hooks: the swap gate (a press the gate refuses in a busy mode is queued, and the queue runs
// the game's own action again when the mode allows it) and the mouse action dispatcher (a held attack button stops repeating
// while a swap waits). Every range is checked against its bytes first: on another game image the part turns itself off and
// logs the range that differs. pd2rX has no move-only DLL (its Move Only is the data-only Force Move skill), so the upstream
// compat shim is not ported. The log lines "swap queued", "swap request sent" and "swap confirmed" are the check's proof.
#include "weapon_swap_queue.h"
#include "part_registry.h"

#include "log.h"

#include <D2RLPlugin/api.h>
#include <D2RLPlugin/threads.h>

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <intrin.h>

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstdio>

#pragma intrinsic(_ReturnAddress)

namespace weapon_swap_queue {

namespace {

static_assert(IsBusyMode(7) && IsBusyMode(8) && IsBusyMode(18) && !IsBusyMode(1) && !IsBusyMode(9) && !IsBusyMode(17));

using SwapGateFn = uint8_t (*)(void* inputManager, uint32_t localContext) noexcept;
using SwapActionFn = void (*)() noexcept;
using MouseActionFn = int64_t (*)(void* player, int32_t kind, uint32_t x, uint32_t y, uint16_t flags) noexcept;
using GetPointerFn = void* (*)() noexcept;
using GetContextFn = uint32_t (*)() noexcept;
using GetLocalPlayerFn = void* (*)(uint32_t localContext) noexcept;
using GetUnitModeFn = int32_t (*)(void* unit) noexcept;
using ReadUiModelBoolFn = uint8_t (*)(void* model, uint64_t key) noexcept;

struct Globals {
	const D2RL::PluginContext* ctx = nullptr;
	const D2RL::ThreadService* threads = nullptr;
	uintptr_t exeBase = 0;

	SwapGateFn originalGate = nullptr;
	MouseActionFn originalMouseAction = nullptr;
	SwapActionFn swapAction = nullptr;
	GetPointerFn getInputManager = nullptr;
	GetContextFn getLocalContext = nullptr;
	GetLocalPlayerFn getLocalPlayer = nullptr;
	GetUnitModeFn getUnitMode = nullptr;
	GetPointerFn getUiModel = nullptr;
	ReadUiModelBoolFn readUiModelBool = nullptr;

	std::atomic<bool> pollScheduled {false};
	bool firing = false;  // the queue itself is running the action
	QueuedSwap queue;

	uintptr_t loggedCallers[8] = {};
};

Globals g;
std::atomic<uint32_t> g_queued {0}, g_sent {0}, g_confirmed {0}, g_dropped {0}, g_heldPauses {0};

auto ReadHeldInput(void* inputManager, uint32_t localContext) noexcept -> int32_t {
	if (inputManager == nullptr || localContext >= MaxLocalContexts) {
		return HeldInputUnknown;
	}
	const auto address = reinterpret_cast<uintptr_t>(inputManager) + static_cast<uintptr_t>(localContext) * InputRecordStride + HeldInputOffset;
	return *reinterpret_cast<const int32_t*>(address);
}

auto LocalPlayer(uint32_t localContext) noexcept -> void* {
	return localContext < MaxLocalContexts ? g.getLocalPlayer(localContext) : nullptr;
}

auto ReadWeaponSet(uint8_t& weaponSet) noexcept -> bool {
	void* model = g.getUiModel();
	if (model == nullptr) {
		return false;
	}
	weaponSet = g.readUiModelBool(model, WeaponSetKey);
	return true;
}

void __cdecl PollQueuedSwap(const D2RL::PluginContext* context, void* userData) noexcept;

void Clear() noexcept {
	g.queue = QueuedSwap {};
}

void SchedulePoll() noexcept {
	if (g.pollScheduled.exchange(true)) {
		return;
	}
	if (g.threads->runOnUiThread(g.ctx, PollQueuedSwap, nullptr) != D2RL::Threads::Result::Success) {
		g.pollScheduled.store(false);
		Clear();
		plog::Error("weapon swap queue: could not schedule the per-frame check; queued swap dropped");
	}
}

void Drop(const char* reason) noexcept {
	g_dropped.fetch_add(1, std::memory_order_relaxed);
	plog::Info("weapon swap queue: swap dropped: %s", reason);
	Clear();
}

// Advances a pending swap: drops or finishes it, or runs the stock Swap Weapons action when a (re)send is due. Returns true
// while it stays pending. Called from the UI-thread poll and from the held mouse button hook, both on the client's main
// thread.
auto ServiceQueue() noexcept -> bool {
	QueuedSwap& q = g.queue;
	if (!q.pending) {
		return false;
	}

	const uint64_t now = GetTickCount64();
	const uint32_t localContext = g.getLocalContext();
	void* player = LocalPlayer(localContext);
	if (player == nullptr || player != q.player) {
		Drop("the character left the game");
		return false;
	}

	const int32_t mode = g.getUnitMode(player);
	if (mode == ModeDeath || mode == ModeDead) {
		Drop("the character died");
		return false;
	}

	uint8_t weaponSet = 0;
	if (!ReadWeaponSet(weaponSet)) {
		Drop("the weapon set could not be read");
		return false;
	}
	if (weaponSet != q.weaponSet) {
		if (q.sends == 0) {
			plog::Info("weapon swap queue: weapon set changed by another swap before the queued one fired; dropped");
		} else {
			g_confirmed.fetch_add(1, std::memory_order_relaxed);
			plog::Info("weapon swap queue: swap confirmed by the server, %llu ms after the press (%u request(s)), weapon set %u to %u",
			           static_cast<unsigned long long>(now - q.queuedAt), q.sends, static_cast<unsigned>(q.weaponSet),
			           static_cast<unsigned>(weaponSet));
		}
		Clear();
		return false;
	}

	switch (Judge(q, now, mode)) {
		case Advance::DropLifetime:
			Drop("still busy 3 seconds after the press");
			return false;
		case Advance::DropIdle:
			Drop("the character stood idle and the game still refused the swap");
			return false;
		case Advance::DropUnconfirmed:
			Drop("the server did not confirm within 1.5 seconds");
			return false;
		case Advance::Keep:
			break;
	}

	// Run the stock action only with no held controller binding: in that state a refusal by the gate changes nothing, and an
	// approval is exactly the stock swap.
	if (SendDue(q, now) && ReadHeldInput(g.getInputManager(), localContext) == NoHeldInput) {
		g.firing = true;
		g.swapAction();
		g.firing = false;
	}
	return g.queue.pending;
}

// Runs on the UI thread, once per root-widget update while a swap is pending.
void __cdecl PollQueuedSwap(const D2RL::PluginContext*, void*) noexcept {
	g.pollScheduled.store(false);
	if (ServiceQueue()) {
		SchedulePoll();
	}
}

// The gate just answered for the Swap Weapons action.
void OnSwapActionGate(bool allowed, uint32_t localContext) noexcept {
	QueuedSwap& q = g.queue;
	const uint64_t now = GetTickCount64();

	if (allowed) {
		if (q.pending) {
			if (q.sends == 0) {
				q.firstSendAt = now;
			}
			q.lastSendAt = now;
			++q.sends;
			g_sent.fetch_add(1, std::memory_order_relaxed);
			plog::Info("weapon swap queue: swap request sent by %s (request %u, %llu ms after the press)", g.firing ? "the queue" : "a key press",
			           q.sends, static_cast<unsigned long long>(now - q.queuedAt));
			return;
		}

		// A stock swap starts right now. Follow it until the server confirms it, so a held attack button cannot start the next
		// attack in between and a refusal by the server is sent again.
		void* player = LocalPlayer(localContext);
		uint8_t weaponSet = 0;
		if (player == nullptr || !ReadWeaponSet(weaponSet)) {
			return;
		}
		q = QueuedSwap {};
		q.pending = true;
		q.player = player;
		q.weaponSet = weaponSet;
		q.queuedAt = now;
		q.firstSendAt = now;
		q.lastSendAt = now;
		q.sends = 1;
		g_sent.fetch_add(1, std::memory_order_relaxed);
		plog::Info("weapon swap queue: swap request sent by a key press while idle; waiting for the server (weapon set %u)",
		           static_cast<unsigned>(weaponSet));
		SchedulePoll();
		return;
	}

	if (g.firing) {
		return;  // still busy, the queue keeps waiting
	}
	if (q.pending) {
		plog::Info("weapon swap queue: press ignored: a swap is already pending");
		return;
	}

	void* player = LocalPlayer(localContext);
	if (player == nullptr) {
		return;
	}
	const int32_t mode = g.getUnitMode(player);
	if (!IsBusyMode(mode)) {
		plog::Info("weapon swap queue: press refused by the stock gate in mode %s; not queued", ModeName(mode));
		return;
	}

	uint8_t weaponSet = 0;
	if (!ReadWeaponSet(weaponSet)) {
		plog::Info("weapon swap queue: press not queued: the weapon set could not be read");
		return;
	}

	q = QueuedSwap {};
	q.pending = true;
	q.player = player;
	q.weaponSet = weaponSet;
	q.queuedAt = now;
	g_queued.fetch_add(1, std::memory_order_relaxed);
	plog::Info("weapon swap queue: swap queued: mode %s, weapon set %u", ModeName(mode), static_cast<unsigned>(weaponSet));
	SchedulePoll();
}

uint8_t HookSwapGate(void* inputManager, uint32_t localContext) noexcept {
	const uintptr_t caller = reinterpret_cast<uintptr_t>(_ReturnAddress());
	if (caller != g.exeBase + SwapGateReturnRva) {
		for (uintptr_t& slot : g.loggedCallers) {
			if (slot == caller) {
				break;
			}
			if (slot == 0) {
				slot = caller;
				plog::Info("weapon swap queue: swap gate also called from %s 0x%llX (left stock)", caller >= g.exeBase ? "RVA" : "address",
				           static_cast<unsigned long long>(caller >= g.exeBase ? caller - g.exeBase : caller));
				break;
			}
		}
		return g.originalGate(inputManager, localContext);
	}

	const uint8_t allowed = g.originalGate(inputManager, localContext);
	OnSwapActionGate(allowed != 0, localContext);
	return allowed;
}

// Every client frame a held left or right mouse button re-issues its skill through this dispatcher, even while the current
// attack is still playing. While a swap is pending that repeat is held back, so the current animation ends with the character
// idle and the swap goes out (from here or from the poll). Once the swap is confirmed or dropped, the repeat continues.
int64_t HookMouseAction(void* player, int32_t kind, uint32_t x, uint32_t y, uint16_t flags) noexcept {
	const uintptr_t caller = reinterpret_cast<uintptr_t>(_ReturnAddress());
	const bool held = caller == g.exeBase + HeldLeftReturnRva || caller == g.exeBase + HeldRightReturnRva;
	if (held && g.queue.pending && ServiceQueue()) {
		if (!g.queue.heldLogged) {
			g.queue.heldLogged = true;
			g_heldPauses.fetch_add(1, std::memory_order_relaxed);
			plog::Info("weapon swap queue: held %s button paused until the swap is done", kind == 4 ? "right" : "left");
		}
		return 0;
	}
	return g.originalMouseAction(player, kind, x, y, flags);
}

template <typename Fn>
auto At(uint64_t rva) noexcept -> Fn {
	return reinterpret_cast<Fn>(g.exeBase + static_cast<uintptr_t>(rva));
}

auto VerifyBytes(const D2RL::PluginContext* context) noexcept -> const char* {
	for (const Range& range : Ranges) {
		if (!context->CheckExpectedBytes(range.rva, range.bytes, range.size)) {
			plog::Error("weapon swap queue: %s at RVA 0x%llX does not match the game image this was built for (other game build, or another plugin "
			            "changed it): nothing installed",
			            range.name, static_cast<unsigned long long>(range.rva));
			return range.name;
		}
	}
	return nullptr;
}

}  // namespace

void Install(const D2RL::PluginContext* context, char* report, size_t size) noexcept {
	g.ctx = context;
	g.exeBase = static_cast<uintptr_t>(context->exeBase);

	if (const char* range = VerifyBytes(context)) {
		std::snprintf(report, size, "FAILED (the %s bytes differ: the game build is not the one this feature was built for; feature off)", range);
		return;
	}
	if (context->QueryService(&g.threads) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasThreadServiceField(g.threads, D2RL::ThreadServiceRequiredSize) || g.threads->runOnUiThread == nullptr) {
		std::snprintf(report, size, "FAILED (the thread service is unavailable; feature off)");
		return;
	}

	g.swapAction = At<SwapActionFn>(SwapActionRva);
	g.getInputManager = At<GetPointerFn>(GetInputManagerRva);
	g.getLocalContext = At<GetContextFn>(GetLocalContextRva);
	g.getLocalPlayer = At<GetLocalPlayerFn>(GetLocalPlayerRva);
	g.getUnitMode = At<GetUnitModeFn>(GetUnitModeRva);
	g.getUiModel = At<GetPointerFn>(GetUiModelRva);
	g.readUiModelBool = At<ReadUiModelBoolFn>(ReadUiModelBoolRva);

	// The mouse hook first: it acts only while a swap is queued, so it stays inert if the gate hook below is refused.
	if (!context->InstallInlineHook(MouseActionRva, MouseActionBytes, MouseActionHookBytes, HookMouseAction, &g.originalMouseAction) ||
	    g.originalMouseAction == nullptr) {
		std::snprintf(report, size, "FAILED (the mouse action dispatcher at RVA 0x%llX is already hooked or unavailable; feature off)",
		              static_cast<unsigned long long>(MouseActionRva));
		return;
	}
	if (!context->InstallInlineHook(SwapGateRva, SwapGateBytes, SwapGateHookBytes, HookSwapGate, &g.originalGate) || g.originalGate == nullptr) {
		std::snprintf(report, size, "FAILED (the swap gate at RVA 0x%llX is already hooked or unavailable; feature off)",
		              static_cast<unsigned long long>(SwapGateRva));
		return;
	}
	std::snprintf(report, size, "a Swap Weapons press made while busy is queued once and swaps when the animation ends (byte checks passed)");
}

void Counters(char* out, size_t size) noexcept {
	std::snprintf(out, size, "weapon swap queue: %u queued, %u requests sent, %u confirmed, %u dropped, %u held-button pauses", g_queued.load(),
	              g_sent.load(), g_confirmed.load(), g_dropped.load(), g_heldPauses.load());
}

}  // namespace weapon_swap_queue

namespace {

parts::PartReg g_part(175, "weaponswap", weapon_swap_queue::Install);  // BRODIABLO/Diablo#860
parts::CountersReg g_counters(115, weapon_swap_queue::Counters);

}  // namespace
