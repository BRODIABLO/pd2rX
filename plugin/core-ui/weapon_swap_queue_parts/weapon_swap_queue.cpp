// Weapon Swap Queue (BRODIABLO/Diablo#860, decided in #834), ported from CelestialRayOne's weapon-swap-queue plugin (MIT, the
// notice is in weapon_swap_queue.h and NOTICE.md). Why native hooks: D2R's Swap Weapons action asks a gate that refuses while
// the character is busy and drops the press; no SDK service sees or changes that. The rule, the signatures, the byte tables and
// the timing are in weapon_swap_queue.h. Two hooks: the swap gate (a press the gate refuses in a busy mode is queued, and the
// queue runs the game's own action again when the mode allows it) and the mouse action dispatcher (a held attack button stops
// repeating while a swap waits). Both are found from two unique byte signatures (the Swap Weapons action and the held mouse
// button calls); every other address is read from the resolved code, and every range is then checked against its bytes: on
// another game image the part turns itself off and logs what was not found or differs. pd2rX has no move-only DLL (its Move
// Only is the data-only Force Move skill), so the upstream compat shim is not ported. Events write no log line (hot path,
// #2101): they count, and the core-ui status command prints the counters; a game check reads them from that reply.
#include "weapon_swap_queue.h"
#include "part_registry.h"

#include "log.h"
#include "sig.h"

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

	uint64_t gateReturn = 0;       // the gate call's return address in the Swap Weapons action
	uint64_t heldLeftReturn = 0;   // the held left button call's return address
	uint64_t heldRightReturn = 0;  // the held right button call's return address

	std::atomic<bool> pollScheduled {false};
	bool firing = false;  // the queue itself is running the action
	QueuedSwap queue;

	uintptr_t loggedCallers[8] = {};
};

Globals g;
std::atomic<uint32_t> g_queued {0}, g_sent {0}, g_confirmed {0}, g_dropped {0}, g_heldPauses {0}, g_lastConfirmMs {0}, g_lastQueuedMode {0};
std::atomic<const char*> g_lastDrop {"none"};
std::atomic<bool> g_scheduleFailLogged {false};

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
		if (!g_scheduleFailLogged.exchange(true)) {
			plog::Error("weapon swap queue: could not schedule the per-frame check; queued swap dropped");
		}
	}
}

void Drop(const char* reason) noexcept {
	g_dropped.fetch_add(1, std::memory_order_relaxed);
	g_lastDrop.store(reason, std::memory_order_relaxed);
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
			Drop("the weapon set changed by another swap before the queued one fired");
		} else {
			g_confirmed.fetch_add(1, std::memory_order_relaxed);
			g_lastConfirmMs.store(static_cast<uint32_t>(now - q.queuedAt), std::memory_order_relaxed);
			Clear();
		}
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
		SchedulePoll();
		return;
	}

	if (g.firing) {
		return;  // still busy, the queue keeps waiting
	}
	if (q.pending) {
		return;  // a swap is already pending
	}

	void* player = LocalPlayer(localContext);
	if (player == nullptr) {
		return;
	}
	const int32_t mode = g.getUnitMode(player);
	if (!IsBusyMode(mode)) {
		return;  // refused for another reason (controller hold, PlayerData+0x1C8): stock behavior
	}

	uint8_t weaponSet = 0;
	if (!ReadWeaponSet(weaponSet)) {
		return;
	}

	q = QueuedSwap {};
	q.pending = true;
	q.player = player;
	q.weaponSet = weaponSet;
	q.queuedAt = now;
	g_queued.fetch_add(1, std::memory_order_relaxed);
	g_lastQueuedMode.store(static_cast<uint32_t>(mode), std::memory_order_relaxed);
	SchedulePoll();
}

uint8_t HookSwapGate(void* inputManager, uint32_t localContext) noexcept {
	const uintptr_t caller = reinterpret_cast<uintptr_t>(_ReturnAddress());
	if (caller != g.gateReturn) {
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
	const bool held = caller == g.heldLeftReturn || caller == g.heldRightReturn;
	if (held && g.queue.pending && ServiceQueue()) {
		if (!g.queue.heldLogged) {
			g.queue.heldLogged = true;
			g_heldPauses.fetch_add(1, std::memory_order_relaxed);
		}
		return 0;
	}
	return g.originalMouseAction(player, kind, x, y, flags);
}

template <typename Fn>
auto At(uint64_t rva) noexcept -> Fn {
	return reinterpret_cast<Fn>(g.exeBase + static_cast<uintptr_t>(rva));
}

auto CheckRange(const D2RL::PluginContext* context, const Sites& sites, RangeId id) noexcept -> bool {
	const Range& range = Ranges[id];
	const uint64_t rva = RangeRva(sites, id);
	if (context->CheckExpectedBytes(rva, range.bytes, range.size)) {
		return true;
	}
	plog::Error("weapon swap queue: %s at RVA 0x%llX does not match the game image this was built for (other game build, or another plugin "
	            "changed it): nothing installed",
	            range.name, static_cast<unsigned long long>(rva));
	return false;
}

// Finds the two anchors by signature, reads every other address from the resolved code, and checks every range's bytes.
// Returns the reason the feature stays off, or nullptr.
auto Resolve(const D2RL::PluginContext* context, Sites& sites) noexcept -> const char* {
	uint64_t action = 0, held = 0;
	const int actionMatches = sigscan::ScanUnique(context->exeBase, SwapActionPattern, 0, &action);
	// Offset 0, then step back to the block: ScanUnique accepts a negative offset only onto a .pdata function start, and the
	// held block sits inside the client frame function. The held block's byte check below covers the stepped-back bytes.
	const int heldMatches = sigscan::ScanUnique(context->exeBase, HeldButtonsPattern, 0, &held);
	held -= heldMatches == 1 ? static_cast<uint64_t>(HeldButtonsPatternAt) : 0;
	if (actionMatches != 1 || heldMatches != 1) {
		plog::Error("weapon swap queue: signature not unique (Swap Weapons action %d matches, held mouse buttons %d): nothing installed",
		            actionMatches, heldMatches);
		return "a signature is not found exactly once";
	}
	plog::Info("weapon swap queue: found the Swap Weapons action at 0x%llX and the held mouse button block at 0x%llX",
	           static_cast<unsigned long long>(action), static_cast<unsigned long long>(held));
	// The anchors' own bytes first: Derive reads the calls in them.
	sites.swapAction = action;
	sites.heldButtons = held;
	if (!CheckRange(context, sites, RangeSwapAction) || !CheckRange(context, sites, RangeHeldButtons)) {
		return "the anchor bytes differ";
	}
	if (!Derive(reinterpret_cast<const uint8_t*>(static_cast<uintptr_t>(context->exeBase)), action, held, sites)) {
		plog::Error("weapon swap queue: a call the feature reads from the resolved code is missing: nothing installed");
		return "a derived call is missing";
	}
	for (int id = 0; id < RangeCount; ++id) {
		if (!CheckRange(context, sites, static_cast<RangeId>(id))) {
			return Ranges[id].name;
		}
	}
	return nullptr;
}

}  // namespace

void Install(const D2RL::PluginContext* context, char* report, size_t size) noexcept {
	g.ctx = context;
	g.exeBase = static_cast<uintptr_t>(context->exeBase);

	Sites sites;
	if (const char* why = Resolve(context, sites)) {
		std::snprintf(report, size, "FAILED (%s: the game build is not the one this feature was built for; feature off)", why);
		return;
	}
	if (context->QueryService(&g.threads) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasThreadServiceField(g.threads, D2RL::ThreadServiceRequiredSize) || g.threads->runOnUiThread == nullptr) {
		std::snprintf(report, size, "FAILED (the thread service is unavailable; feature off)");
		return;
	}

	g.swapAction = At<SwapActionFn>(sites.swapAction);
	g.getInputManager = At<GetPointerFn>(sites.inputManager);
	g.getLocalContext = At<GetContextFn>(sites.localContext);
	g.getLocalPlayer = At<GetLocalPlayerFn>(sites.localPlayer);
	g.getUnitMode = At<GetUnitModeFn>(sites.unitMode);
	g.getUiModel = At<GetPointerFn>(sites.uiModel);
	g.readUiModelBool = At<ReadUiModelBoolFn>(sites.readUiModelBool);
	g.gateReturn = g.exeBase + sites.gateCall + 5;
	g.heldLeftReturn = g.exeBase + sites.heldLeftCall + 5;
	g.heldRightReturn = g.exeBase + sites.heldRightCall + 5;

	// The mouse hook first: it acts only while a swap is queued, so it stays inert if the gate hook below is refused.
	if (!context->InstallInlineHook(sites.mouseAction, MouseActionBytes, MouseActionHookBytes, HookMouseAction, &g.originalMouseAction) ||
	    g.originalMouseAction == nullptr) {
		std::snprintf(report, size, "FAILED (the mouse action dispatcher at RVA 0x%llX is already hooked or unavailable; feature off)",
		              static_cast<unsigned long long>(sites.mouseAction));
		return;
	}
	if (!context->InstallInlineHook(sites.gate, SwapGateBytes, SwapGateHookBytes, HookSwapGate, &g.originalGate) || g.originalGate == nullptr) {
		std::snprintf(report, size, "FAILED (the swap gate at RVA 0x%llX is already hooked or unavailable; feature off)",
		              static_cast<unsigned long long>(sites.gate));
		return;
	}
	std::snprintf(report, size, "a Swap Weapons press made while busy is queued once and swaps when the animation ends (signatures and byte checks passed)");
}

// The game check's proof (no event logs on the hot path): the counters before and after an action, from the status command.
void Counters(char* out, size_t size) noexcept {
	std::snprintf(out, size,
	              "weapon swap queue: %u queued (last in mode %s), %u requests sent, %u confirmed (last %u ms after the press), %u dropped "
	              "(last: %s), %u held-button pauses",
	              g_queued.load(), ModeName(static_cast<int32_t>(g_lastQueuedMode.load())), g_sent.load(), g_confirmed.load(), g_lastConfirmMs.load(),
	              g_dropped.load(), g_lastDrop.load(), g_heldPauses.load());
}

}  // namespace weapon_swap_queue

namespace {

parts::PartReg g_part(175, "weaponswap", weapon_swap_queue::Install);  // BRODIABLO/Diablo#860
parts::CountersReg g_counters(115, weapon_swap_queue::Counters);

}  // namespace
