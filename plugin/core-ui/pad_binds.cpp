// LB + RB + A on a stack in a stash tab sends the stack to the Cube (#1472), at most its max stack (#2899). The pad's A activates the
// focused item (ItemInteractionService, UI thread, before D2R acts); the move is a game-thread transaction on the server unit, found by
// code and id as in stack_split. A joined TCP/IP client has no game thread and asks for the move instead (#2131, #1423).
// The chords on a Gems, Materials or Runes cell are in binds/item_moves.cpp: D2R sends no item event there.
// shortcut: the SDK emits no shop, merc or "Move 5" event, so those three PD2 binds are not here (docs/controller.md).
#include "pad_binds.h"
#include "binds/item_moves.h"
#include "binds/transfer.h"
#include "part_registry.h"

#include "controller_split.h"
#include "hotkeys.h"
#include "log.h"
#include "stash_home.h"
#include "stash_tabs.h"

#include <D2RLPlugin/inventory.h>
#include <D2RLPlugin/item.h>
#include <D2RLPlugin/item_interactions.h>
#include <D2RLPlugin/lifecycle_events.h>
#include <D2RLPlugin/threads.h>

#include <cstdio>
#include <mutex>

namespace pad_binds {

namespace {

namespace items = D2RL::Items;

const D2RL::PluginContext* g_context = nullptr;
const D2RL::ItemService* g_items = nullptr;
const D2RL::ThreadService* g_threads = nullptr;
const D2RL::InventoryService* g_inventory = nullptr;

struct Job {
	D2RL::PlayerHandle player;
	uint32_t code;
	uint32_t runtimeId;
	items::ItemContainer container;
	int32_t quantity;
	D2RL::ItemHandle found = D2RL::InvalidItemHandle;
};
Job g_job {};
std::mutex g_guard;
uintptr_t g_nextTicket {}, g_pending {};

// The SDK discards queued game work on a session change. Never reuse a callback's ticket.
void GameLeft(const D2RL::PluginContext*, const D2RL::Lifecycle::GameplayEvent*, void*) noexcept {
	std::lock_guard lock(g_guard);
	g_pending = 0;
}

// The UI thread's handle is the client's unit, stale on the game thread (as in stack_split.cpp): find the server's unit
// by its code and unit id, which the two share
auto FindItem(const D2RL::PluginContext*, const items::ItemInfo* item, void* user) noexcept -> D2RL::Inventory::IterationAction {
	auto& job = *static_cast<Job*>(user);
	if (item->code == job.code && item->runtimeId == job.runtimeId) {
		job.found = item->handle;
		return D2RL::Inventory::IterationAction::Stop;
	}
	return D2RL::Inventory::IterationAction::Continue;
}

void MoveNow(const D2RL::PluginContext*, void* token) noexcept {
	const auto ticket = reinterpret_cast<uintptr_t>(token);
	Job job {};
	{
		std::lock_guard lock(g_guard);
		if (!ticket || g_pending != ticket) return;
		job = g_job;
	}
	const D2RL::Inventory::ItemFilter filter {.structSize = D2RL::Inventory::ItemFilterSize, .containerMask = items::ContainerBit(job.container)};
	g_inventory->forEachInventoryItem(g_context, job.player, &filter, FindItem, &job);
	{
		std::lock_guard lock(g_guard);
		if (g_pending != ticket) return;
		g_pending = 0;
	}
	const auto found = job.found;
	if (found == D2RL::InvalidItemHandle) {
		plog::Info("padbinds: stack of %d to the Cube failed: item not found", job.quantity);
		return;
	}
	// #2899: a stash tab's stack past its max stack sends only the max (hotkeys::CubeSplit, shared with Ctrl+Shift+right click)
	items::ItemInfo info {.structSize = items::ItemInfoSize};
	items::Result split = items::Result::Success;
	if (g_items->getItemInfo(g_context, found, &info) != items::Result::Success) return;
	if (hotkeys::CubeSplit(job.player, info, &split, true)) {
		if (split != items::Result::Success) plog::Warn("padbinds: stack of %d to the Cube failed (%u)", job.quantity, static_cast<uint32_t>(split));
		return;
	}
	items::ExistingItemOperation op {};
	op.structSize = items::ExistingItemOperationSize;
	op.kind = items::ExistingItemOperationKind::Move;
	op.item = found;
	op.move.destination = {.structSize = items::ItemDestinationSize, .container = items::ItemContainer::Cube, .placement = items::Placement::Automatic};
	const items::ExistingItemTransaction transaction {
		.structSize = items::ExistingItemTransactionSize, .player = job.player, .operationCount = 1, .operations = &op};
	items::ExistingItemTransactionResult result {.structSize = items::ExistingItemTransactionResultSize};
	const items::Result status = g_items->executeExistingItemTransaction(g_context, &transaction, &result);
	if (status != items::Result::Success) {
		plog::Warn("padbinds: stack of %d to the Cube failed (%u)", job.quantity, static_cast<uint32_t>(status));
	}
}

// #2131, UI thread. A guest's chord. A request moves a stack whole, so one past its max stack goes to the backpack first, and the
// host then sends 50 of it to the Cube as for Ctrl+Shift+right click; the rest stays in the backpack.
hotkeys::binds::ConnectionId g_connection {};
void SendArrived(const items::ItemInfo& now) noexcept { hotkeys::binds::Send(now, g_connection); }

void GuestToCube(const items::ItemInfo& item) noexcept {
	if (item_moves::Busy() || !hotkeys::StashPanelsOpen()) return;
	// 0 or 1 is a stack the client cannot count (#1628, #1820): it may be past 50, so it takes the way that caps it
	if (item.quantity >= 2 && item.quantity <= pd2::affinity::WithdrawMax) {
		item_moves::Start(item, items::ItemContainer::Cube);
	} else if (item_moves::Fits(item, items::ItemContainer::Cube)) {  // a full Cube: nothing moves
		g_connection = hotkeys::binds::CurrentGuest();
		item_moves::Start(item, items::ItemContainer::Inventory, 0, SendArrived);
	}
}

auto __cdecl OnActivate(const D2RL::PluginContext*, const D2RL::ItemInteractions::ItemInteractionEvent* event, void*) noexcept
	-> D2RL::ItemInteractions::Decision {
	using D2RL::ItemInteractions::Decision;
	items::ItemInfo info {.structSize = items::ItemInfoSize};
	if (event->inputSource != D2RL::ItemInteractions::InputSource::Controller || !controller_split::ModifierAndRbHeld()) {
		return Decision::Continue;
	}
	stash_tabs::CancelBaseStep();
	if (g_items->getItemInfo(g_context, event->item, &info) != items::Result::Success ||
	    !pd2::affinity::PadCubeCandidate(info.code, info.quantity, event->container == items::ItemContainer::SharedStash,
	                                     info.quality == items::Quality::Normal)) {
		return Decision::Continue;
	}
	if (hotkeys::binds::CurrentGuest().epoch) {
		GuestToCube(info);
		return Decision::Consume;  // never also the native pickup (#1772)
	}
	// Once claimed, never let a repeat or a failed queue also take the stack to hand (#1772).
	uintptr_t ticket;
	{
		std::lock_guard lock(g_guard);
		if (g_pending) return Decision::Consume;
		g_job = {event->player, info.code, info.runtimeId, event->container, info.quantity};
		g_pending = ticket = ++g_nextTicket;
	}
	if (g_threads->runOnGameThread(g_context, MoveNow, reinterpret_cast<void*>(ticket)) != D2RL::Threads::Result::Success) {
		std::lock_guard lock(g_guard);
		if (g_pending == ticket) g_pending = 0;
	}
	return Decision::Consume;
}

}  // namespace

void Install(const D2RL::PluginContext* context, char* report, size_t size) noexcept {
	g_context = context;
	const D2RL::ItemInteractionService* interactions = nullptr;
	if (context->QueryService(&interactions) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasItemInteractionServiceField(interactions, D2RL::ItemInteractionServiceRequiredSize) ||
	    context->QueryService(&g_items) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasItemServiceField(g_items, D2RL::ItemServiceSplitStackFieldEnd) ||
	    context->QueryService(&g_threads) != D2RL::ServiceQueryResult::Success ||
	    context->QueryService(&g_inventory) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasInventoryServiceField(g_inventory, D2RL::InventoryServiceRequiredSize)) {
		std::snprintf(report, size, "FAILED (an item, item interaction, inventory or thread service is missing)");
		return;
	}
	namespace life = D2RL::Lifecycle;
	const D2RL::LifecycleService* lifecycle = nullptr;
	const life::GameplayEventListener left {.structSize = life::GameplayEventListenerSize,
	    .kind = life::GameplayEventKind::GameLeft, .callback = GameLeft};
	life::ListenerHandle leftHandle {};
	if (context->QueryService(&lifecycle) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasLifecycleServiceField(lifecycle, D2RL::LifecycleServiceRequiredSize) ||
	    lifecycle->registerGameplayEventListener(context, &left, &leftHandle) != life::Result::Success) {
		std::snprintf(report, size, "FAILED (no game leave listener)");
		return;
	}
	// The stash and stack tab only; the shared stash bit needs the loader's supportedContainerMask field
	uint32_t mask = items::ContainerBit(items::ItemContainer::PersonalStash) | items::ContainerBit(items::ItemContainer::CustomPage);
	if (D2RL::HasItemInteractionServiceField(interactions, D2RL::ItemInteractionServiceSupportedContainerMaskFieldEnd)) {
		mask |= interactions->supportedContainerMask & items::ContainerBit(items::ItemContainer::SharedStash);
	}
	const D2RL::ItemInteractions::ItemInteractionListener listener {
		.structSize = D2RL::ItemInteractions::ItemInteractionListenerSize,
		.priority = 100,
		.callback = OnActivate,
		.containerMask = mask};
	D2RL::ItemInteractions::ListenerHandle handle = D2RL::ItemInteractions::InvalidHandle;
	if (interactions->registerListener(context, &listener, &handle) != D2RL::ItemInteractions::Result::Success) {
		std::snprintf(report, size, "FAILED (no item interaction listener)");
		return;
	}
	std::snprintf(report, size, "LB + RB + A sends the stack under the pad focus to the Cube (up to its max stack)");
}

}  // namespace pad_binds

namespace {

parts::PartReg g_part(20, "padbinds", false, pad_binds::Install);  // pad chords on an item: LB + RB + A sends a whole stack to the Cube (#1472)

}  // namespace
