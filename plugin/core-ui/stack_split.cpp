// Core Rules handles ordinary Ctrl-clicks before placement (item/stack_split.cpp).
// This SDK fallback covers controllers, special items and unsupported grids.
// The SDK has no mouse event and no event for an item put down
// from the cursor (ItemInteractionService skips cursor paths), so a UI-thread watch sees the cursor each update. When a
// stack of N > 1 leaves it with Ctrl down, a game-thread job finds that same stack, whole, in a stored grid and
// splitStack takes N-1 of it back to the cursor. D2R itself chose the cell and the panel (inventory, cube, stash), and
// splitStack moves quantity between the stack and a new cursor stack in one step, so nothing is lost or made twice.
// PD2 instead sends its own packet 0x22 and makes a new 1-quantity item at the cell (docs/research/items/stack-split.md);
// the result is the same, but the one item left down here is the original and the cursor stack is the new one.
// In core-ui (client-only, ADR 0004) though it changes items: the result is what a put-down and a pick-up would give.
//
// A TCP/IP guest has no game thread (runOnGameThread is Unavailable): the note and the split go to the host over
// core-rules' stack-split channel, and the host runs the same split (core-rules/item/stack_split_back.h) (#1335).
// A Ctrl+click on a stored stack of the same item (#362): D2R merges the whole held stack into it, so while a stack is
// held the watch notes the stored stacks with its code, and the job splits N-1 back off the one that rose by N.
// shortcut: a merge that stops at the stack cap leaves the rest on the cursor, and that is kept as D2R does it (PD2
// would add one); upgrade if players miss it.
// Pad: Controller QoL's item modifier (LB by default) held with A is the Ctrl of a pad (controller_split.cpp). LB is also D2R's
// previous-tab button, so an SDK input listener keeps it from the game while a splittable stack is held (BRODIABLO/Diablo#1598).
// shortcut: the job runs on the next game update and looks once; a server that has not placed the item by then skips
// the split (logged), fine on a local game, upgrade with a retry if hosted games miss splits.
// Shared stash (#1820): Loader 1.3.1 reads its stacks' quantity as 0 and refuses splitStack there (Unsupported), so the
// job reads the count off the native item (stat 70, UnitStat by signature) and splits through the inventory: the stack
// moves there (executeExistingItemTransaction, SharedStashWrite), splitStack takes N-1 to the cursor, and the rest moves
// back to its page and cell. No room in the inventory: no split, the stack stays down whole.
#include "stack_split.h"
#include "binds/item_moves.h"
#include "part_registry.h"
#include "../core-rules/item/stack_split_back.h"

#include "controller_split.h"
#include "log.h"
#include "map_stack.h"
#include "pd2_engine.h"
#include "sig_hook.h"
#include "stash_tabs.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <D2RLPlugin/inventory.h>
#include <D2RLPlugin/lifecycle_events.h>
#include <D2RLPlugin/threads.h>
#include <D2RLPlugin/widgets.h>

#include <atomic>
#include <cstdio>

namespace stack_split {

namespace {

namespace items = D2RL::Items;
using C = items::ItemContainer;

constexpr uint32_t El = items::MakeItemCode("r01");
static_assert(SplitOff(El, 5, true, 0, 5, C::Inventory) == 4);
static_assert(SplitOff(El, 2, true, 0, 2, C::Cube) == 1);
static_assert(SplitOff(El, 40, true, 0, 40, C::SharedStash) == 39);
static_assert(SplitOff(El, 5, false, 0, 5, C::Inventory) == 0);   // plain click: the whole stack stays down
static_assert(SplitOff(El, 1, true, 0, 1, C::Inventory) == 0);    // one item: a normal put-down
static_assert(SplitOff(El, 5, true, 0, 8, C::Inventory) == 0);    // not the stack that left the cursor
static_assert(SplitOff(El, 5, true, 0, 5, C::Ground) == 0);       // dropped
static_assert(SplitOff(El, 5, true, 0, 5, C::Belt) == 0);
static_assert(SplitOff(items::MakeItemCode("tbk"), 20, true, 0, 20, C::Inventory) == 0);  // tome of town portal
static_assert(SplitOff(El, 5, true, 2, 7, C::Inventory) == 4);    // merged into a stack of 2: it keeps 3
static_assert(SplitOff(El, 5, false, 2, 7, C::Inventory) == 0);   // plain click merges the whole stack
static_assert(SplitOff(El, 5, true, 2, 6, C::Inventory) == 0);    // rose by less than the held stack
static_assert(RefusedByType([](int32_t t) { return t == TypeThrown; }));   // javelins, throwing knives and potions
static_assert(RefusedByType([](int32_t t) { return t == TypeMissile; }));  // arrows, bolts
static_assert(!RefusedByType([](int32_t t) { return t == 75; }));          // a rune still splits
using Kind = D2RL::Input::InputEventKind;
static_assert([] { LbClaim lb; return lb.On(Kind::Down, true) && lb.held && lb.On(Kind::Up, false) && !lb.held; }());  // press and release kept
static_assert([] { LbClaim lb; return !lb.On(Kind::Down, false) && !lb.On(Kind::Up, true) && !lb.held; }());  // D2R's press keeps its release
static_assert([] { LbClaim lb; lb.On(Kind::Down, true); return lb.On(Kind::Cancel, true) && !lb.held; }());

const D2RL::PluginContext* g_context = nullptr;
const D2RL::ItemService* g_items = nullptr;
const D2RL::InventoryService* g_inventory = nullptr;
const D2RL::ThreadService* g_threads = nullptr;
const D2RL::InputService* g_input = nullptr;  // null: no LB claim
const D2RL::WidgetService* g_widgets = nullptr;  // optional: without it the pad legend stays hidden

// The cursor stack as last seen (UI thread only); quantity 0 when there is none
items::ItemInfo g_held {};
bool g_heldRefused = false;  // UI thread: RefusedByType of g_held, read when the held stack changes
bool g_splitOffered = false;  // UI thread: a splittable stack is held and the inventory panel is open
LbClaim g_lb {};  // UI thread
bool g_heldMoved = false;  // UI thread: our own move had this stack on the cursor, so putting it down never splits it (#1792)

// RefusedByType for the client's item (the SDK's type test runs on the UI thread too)
auto HeldRefused(const items::ItemInfo& held) noexcept -> bool {
	return RefusedByType([&](int32_t type) noexcept {
		bool is = false;
		const auto code = D2RL::Inventory::MakeItemTypeFourCC(type == TypeThrown ? "thro" : "misl");
		return g_items->isItemOfType(g_context, held.unit, code, &is) == items::Result::Success && is;
	});
}

// The pad drives the menus. In mouse mode a stack can be held with the inventory closed (its panel is still found, hidden),
// and D2R opens the inventory on the first pad button: that LB stays D2R's. A failed read counts as the pad.
auto PadMode() noexcept -> bool {
	D2RL::Input::InputModeInfo mode {.structSize = D2RL::Input::InputModeInfoSize};
	return g_input->getInputMode(g_context, &mode) != D2RL::Input::Result::Success || mode.mode == D2RL::Input::InputMode::Controller;
}

auto __cdecl OnPadButton(const D2RL::PluginContext*, D2RL::Input::InputEvent* event, void*) noexcept -> D2RL::Input::InputEventResult {
	using D2RL::Input::InputEventResult;
	if (event->code != static_cast<uint32_t>(D2RL::Input::ControllerButton::LeftBumper)) {
		return InputEventResult::Native;
	}
	// Our Maps view steps its base on LB, and no menu tab is under it: that press stays the stash's (BRODIABLO/Diablo#1659)
	const bool splittable = event->kind == Kind::Down && g_splitOffered && !stash_tabs::OwnView() &&
	                        controller_split::ModifierIsLb() && PadMode();
	return g_lb.On(event->kind, splittable) ? InputEventResult::Consume : InputEventResult::Native;
}

using pd2::splitback::Job;
using pd2::splitback::Listed;
using pd2::splitback::ListCode;
using pd2::splitback::MaxStacks;
using pd2::splitback::Quantity;
using pd2::splitback::Stacks;
using pd2::splitback::StoredFilter;

// One split in flight: the UI thread fills it, the game job reads it and clears `g_busy`
Job g_job {};
// The stored stacks noted for a held stack: the UI thread notes them first, a game job then fills the counts the UI
// could not read (the shared stash's, a native game-thread call), and the split job, queued after it, reads them
std::atomic<D2RL::PlayerHandle> g_notePlayer {D2RL::InvalidPlayerHandle};
std::atomic<uint32_t> g_noteCode {0};
Stacks g_stored {};  // both threads, under g_storedLock (no SDK call while it is held)
SRWLOCK g_storedLock = SRWLOCK_INIT;
std::atomic<bool> g_busy {false};
bool g_watching = false;  // the UI-thread watch is queued (UI thread only)
std::atomic<uint32_t> g_splits {0}, g_failed {0};
uint32_t g_ticks = 0, g_putDowns = 0, g_ctrlPutDowns = 0;  // UI thread only; the status line reads them racily

auto Sdk() noexcept -> pd2::splitback::Services {
	return {g_context, g_items, g_inventory};
}

// The stored stacks of the held code, before any put-down can merge it. The UI thread notes them first, with the SDK's
// counts (0 for a shared stash stack), so a fast put-down cannot beat the note; the game job then fills only the counts
// the UI read as 0, and keeps the UI's pre-merge counts.
void NoteStored(uint32_t code, D2RL::PlayerHandle player, bool game) noexcept {
	static Listed uiListed, gameListed;  // one per thread
	Listed& listed = game ? gameListed : uiListed;
	listed = {.code = code};
	g_inventory->forEachInventoryItem(g_context, player, &StoredFilter, ListCode, &listed);
	Stacks old {};
	if (game) {
		AcquireSRWLockShared(&g_storedLock);
		old = g_stored;
		ReleaseSRWLockShared(&g_storedLock);
	}
	Stacks noted {.code = code};
	for (uint32_t i = 0; i < listed.count && noted.count < MaxStacks; ++i) {
		const items::ItemInfo& item = listed.item[i];
		int32_t count = item.quantity;
		if (game) {
			count = Quantity(Sdk(), item);
			for (uint32_t j = 0; j < old.count; ++j) {
				if (old.code == code && old.stack[j].runtimeId == item.runtimeId && old.stack[j].quantity != 0) {
					count = old.stack[j].quantity;
				}
			}
		}
		noted.stack[noted.count++] = {item.runtimeId, count};
	}
	AcquireSRWLockExclusive(&g_storedLock);
	g_stored = noted;
	ReleaseSRWLockExclusive(&g_storedLock);
}

void NoteNow(const D2RL::PluginContext*, void*) noexcept {
	NoteStored(g_noteCode.load(), g_notePlayer.load(), true);
}

void SplitNow(const D2RL::PluginContext*, void*) noexcept {
	const Job job = g_job;
	AcquireSRWLockShared(&g_storedLock);
	const Stacks stored = g_stored;
	ReleaseSRWLockShared(&g_storedLock);
	g_busy = false;
	const auto done = pd2::splitback::Split(Sdk(), job, stored);
	using Result = pd2::directsplit::BackResult;
	g_splits += done.result == Result::Split ? 1 : 0;
	g_failed += (done.result == Result::SplitFailed || done.result == Result::NoRoom ? 1 : 0) + (done.homeFailed ? 1 : 0);
}

// A TCP/IP guest has no game thread: core-rules sends the note or the split to the host over its stack-split channel
// (stack_split_network.cpp), which runs the same splitback on the sender's own player
void SendToHost(pd2::directsplit::BackOp op, uint32_t code, uint32_t runtimeId, int32_t held) noexcept {
	const HMODULE rules = GetModuleHandleA("core-rules.dll");
	const auto send = rules == nullptr ? nullptr
	                                   : reinterpret_cast<pd2::directsplit::SendBackFn>(
	                                         GetProcAddress(rules, pd2::directsplit::SendBackExport));
	if ((send == nullptr || !send(static_cast<uint32_t>(op), code, runtimeId, held)) && op == pd2::directsplit::BackOp::Split) {
		static bool told = false;  // once: a plugin line is flushed to disk on the game's thread
		if (!told) {
			told = true;
			plog::Warn("split: not sent, no stack-split channel to the host; %d stays whole", held);
		}
	}
}

// Whether the pad's chord splits the held stack, for its legend (#3823): as SplitNow decides, off the client's own unit
// (a guest's split runs on the host, so the legend shows for a guest too)
auto ChordSplits(const items::ItemInfo& held) noexcept -> bool {
	return Splittable(held.code, held.quantity) && !g_heldRefused;
}

// The pad legend ("LB + A Split Stack", #387, controller/playerinventoryexpansionlayouthd.json) shows while a splittable stack is held.
// The layout's "visible": false is not honored, and a layout switch or panel rebuild makes new widgets (maybe under the same panel
// handle), so both widgets are looked up each update and set when the state or either handle differs from what was last applied.
// A failed lookup counts as not applied and is retried next update (#1704). Sets only on a change: no per-frame set, no log.
void UpdateLegend(bool want) noexcept {
	static bool applied = false;
	static D2RL::Widgets::WidgetHandle appliedWidgets[2] = {D2RL::Widgets::InvalidHandle, D2RL::Widgets::InvalidHandle};
	g_splitOffered = false;
	if (g_widgets == nullptr) {
		return;
	}
	D2RL::Widgets::WidgetHandle panel = D2RL::Widgets::InvalidHandle;
	for (const char* name : {"PlayerInventoryExpansionLayout", "PlayerInventoryOriginalLayout"}) {
		if (g_widgets->findPanel(g_context, name, &panel) == D2RL::Widgets::Result::Success) {
			break;
		}
		panel = D2RL::Widgets::InvalidHandle;
	}
	if (panel == D2RL::Widgets::InvalidHandle) {
		appliedWidgets[0] = appliedWidgets[1] = D2RL::Widgets::InvalidHandle;  // closed: the next open has new widgets
		return;
	}
	g_splitOffered = want;
	const char* const names[2] = {"pd2rSplitLegendLB", "pd2rSplitLegend"};
	for (int i = 0; i < 2; ++i) {
		D2RL::Widgets::WidgetHandle widget = D2RL::Widgets::InvalidHandle;
		if (g_widgets->findWidget(g_context, panel, names[i], &widget) != D2RL::Widgets::Result::Success) {
			widget = D2RL::Widgets::InvalidHandle;  // not applied: retried next update
		} else if (widget != appliedWidgets[i] || want != applied) {
			g_widgets->setWidgetVisible(g_context, widget, want);
		}
		appliedWidgets[i] = widget;
	}
	applied = want;
}

void Watch(const D2RL::PluginContext*, void*) noexcept {
	g_watching = g_threads->runOnUiThread(g_context, Watch, nullptr) == D2RL::Threads::Result::Success;  // again next update
	++g_ticks;
	D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
	D2RL::ItemHandle cursor = D2RL::InvalidItemHandle;
	if (g_inventory->getLocalPlayer(g_context, &player) != D2RL::Inventory::Result::Success) {
		g_held.quantity = 0;
		UpdateLegend(false);
		return;
	}
	if (g_inventory->getCursorItem(g_context, player, &cursor) == D2RL::Inventory::Result::Success &&
	    cursor != D2RL::InvalidItemHandle) {
		const items::ItemInfo was = g_held;
		g_held = {.structSize = items::ItemInfoSize};
		if (g_items->getItemInfo(g_context, cursor, &g_held) != items::Result::Success) {
			g_held.quantity = 0;
		}
		// a returned stack lands while LB may still be held (BRODIABLO/Diablo#1792)
		g_heldMoved = (g_heldMoved && g_held.runtimeId == was.runtimeId) || item_moves::Moving(g_held.runtimeId);
		// Noted once per held stack, before any put-down can merge it
		if (g_held.quantity > 1 && (g_held.runtimeId != was.runtimeId || g_held.quantity != was.quantity)) {
			g_notePlayer = player;
			g_noteCode = g_held.code;
			NoteStored(g_noteCode, player, false);
			// queued before any split job of this stack
			const auto queued = g_threads->runOnGameThread(g_context, NoteNow, nullptr);
			if (queued == D2RL::Threads::Result::Unavailable) {
				SendToHost(pd2::directsplit::BackOp::Note, g_held.code, g_held.runtimeId, g_held.quantity);
			} else if (queued != D2RL::Threads::Result::Success) {
				plog::Info("split: could not queue the note (%u)", static_cast<uint32_t>(queued));
			}
			g_heldRefused = HeldRefused(g_held);
		}
		UpdateLegend(ChordSplits(g_held));
		return;
	}
	UpdateLegend(false);
	const bool ctrl = g_held.quantity > 1 && ((GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0 || g_lb.held || controller_split::ModifierHeld());
	if (g_held.quantity > 1) {
		++g_putDowns;
		g_ctrlPutDowns += ctrl ? 1 : 0;
	}
	if (ctrl) {
		stash_tabs::CancelBaseStep();  // LB was the split's
	}
	const bool moved = g_heldMoved;
	g_heldMoved = false;
	if (ctrl && !moved && !g_busy.exchange(true)) {
		g_job = {player, g_held.code, g_held.runtimeId, g_held.quantity};
		if (const auto queued = g_threads->runOnGameThread(g_context, SplitNow, nullptr); queued != D2RL::Threads::Result::Success) {
			g_busy = false;
			if (queued == D2RL::Threads::Result::Unavailable) {
				SendToHost(pd2::directsplit::BackOp::Split, g_job.code, g_job.runtimeId, g_job.held);
			} else {
				plog::Info("split: could not queue it (%u)", static_cast<uint32_t>(queued));
			}
		}
	}
	g_held.quantity = 0;
}

// UI thread. The SDK refuses UI work queued during plugin load, so the watch starts with the first game.
void __cdecl StartWatch(const D2RL::PluginContext* context, const D2RL::Lifecycle::GameplayEvent*, void*) noexcept {
	g_busy = false;  // a new game: a split still queued in the old one was discarded (#3824)
	if (!g_watching) {
		Watch(context, nullptr);
	}
}

template <class Service>
auto Query(const Service*& service, bool (*has)(const Service*, uint32_t), uint32_t required) noexcept -> bool {
	if (g_context->QueryService(&service) != D2RL::ServiceQueryResult::Success || !has(service, required)) {
		service = nullptr;
	}
	return service != nullptr;
}

}  // namespace

void Install(const D2RL::PluginContext* context, char* report, size_t size) noexcept {
	g_context = context;
	const D2RL::LifecycleService* lifecycle = nullptr;
	// d2r::Bind resolved it (with the build cache: core-rules hooks its entry, so a fresh scan would miss it)
	if (d2r::sig::ItemIsType.state != sigscan::State::Ok) {
		std::snprintf(report, size, "FAILED (signature ItemIsType %s)", sigscan::StateText(d2r::sig::ItemIsType.state));
		return;
	}
	Query(g_widgets, D2RL::HasWidgetServiceField, D2RL::WidgetServiceRequiredSize);  // optional, see g_widgets
	// `&`, not `&&`: every service is queried, so the report never blames a missing one by mistake
	if (!(Query(g_items, D2RL::HasItemServiceField, D2RL::ItemServiceSize) &
	      Query(g_inventory, D2RL::HasInventoryServiceField, D2RL::InventoryServiceRequiredSize) &
	      Query(g_threads, D2RL::HasThreadServiceField, D2RL::ThreadServiceRequiredSize) &
	      Query(lifecycle, D2RL::HasLifecycleServiceField, D2RL::LifecycleServiceRequiredSize))) {
		std::snprintf(report, size, "FAILED (an item, inventory, thread or lifecycle service is missing)");
		return;
	}
	const D2RL::Lifecycle::GameplayEventListener listener {.structSize = D2RL::Lifecycle::GameplayEventListenerSize,
	                                                       .kind = D2RL::Lifecycle::GameplayEventKind::LocalPlayerReady,
	                                                       .callback = StartWatch};
	D2RL::Lifecycle::ListenerHandle handle = D2RL::Lifecycle::InvalidHandle;
	if (lifecycle->registerGameplayEventListener(context, &listener, &handle) != D2RL::Lifecycle::Result::Success) {
		std::snprintf(report, size, "FAILED (no player-ready listener)");
		return;
	}
	namespace in = D2RL::Input;
	const in::InputListenerRegistration pad {.structSize = in::InputListenerRegistrationSize, .priority = 60, .stage = in::InputStage::First,
	                                         .devices = static_cast<uint32_t>(in::InputDeviceMask::Controller),
	                                         .events = static_cast<uint32_t>(in::InputEventMask::ControllerButton), .callback = OnPadButton};
	in::ListenerHandle padHandle {};
	const bool lbKept = Query(g_input, D2RL::HasInputServiceField, D2RL::InputServiceRegisterInputListenerFieldEnd) &&
	                    g_input->registerInputListener(context, &pad, &padHandle) == in::Result::Success;
	std::snprintf(report, size, "Ctrl+left-click (or Controller QoL's modifier, LB by default, and A on a pad) puts one item of a held stack down%s",
	              lbKept ? "" : "; LB still switches the menu tab (no input listener)");
}

auto LbClaimed() noexcept -> bool {
	return g_lb.held;
}

void Counters(char* out, size_t size) noexcept {
	std::snprintf(out, size, "stack splits %u (failed %u); watch updates %u, stacks put down %u (%u with Ctrl)", g_splits.load(),
	              g_failed.load(), g_ticks, g_putDowns, g_ctrlPutDowns);
}

}  // namespace stack_split

namespace {

parts::PartReg g_part(10, "split", false, stack_split::Install);  // PD2's stack split: Ctrl+left-click with a stack held puts one item down (#316); SDK only
parts::CountersReg g_counters(10, stack_split::Counters);

}  // namespace
