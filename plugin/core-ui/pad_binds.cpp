// LB + RB + A on a stack in a stash tab sends the stack to the Cube (#1472), at most its max stack (#2899). The pad's A activates the
// focused item (ItemInteractionService, UI thread, before D2R acts); the move is a game-thread transaction on the server unit, found by
// code and id as in stack_split. A joined TCP/IP client has no game thread and asks for the move instead (#2131, #1423).
// The chords on a Gems, Materials or Runes cell are in binds/item_moves.cpp: D2R sends no item event there.
// shortcut: the SDK emits no shop, merc or "Move 5" event, so those three PD2 binds are not here (docs/controller.md).
#include "pad_binds.h"
#include "binds/cube_owner.h"
#include "binds/item_moves.h"
#include "binds/pad_stage.h"
#include "binds/stock_exchange.h"
#include "binds/transfer.h"
#include "part_registry.h"

#include "controller_split.h"
#include "hotkeys.h"
#include "log.h"
#include "stash_affinity.h"
#include "stash_home.h"
#include "stash_tabs.h"

#include <D2RLPlugin/client_commands.h>
#include <D2RLPlugin/inventory.h>
#include <D2RLPlugin/item.h>
#include <D2RLPlugin/item_interactions.h>
#include <D2RLPlugin/lifecycle_events.h>
#include <D2RLPlugin/network.h>
#include <D2RLPlugin/threads.h>
#include <D2RLPlugin/units.h>

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <array>
#include <cstdio>
#include <mutex>

namespace pad_binds {

namespace {

namespace items = D2RL::Items;

const D2RL::PluginContext* g_context = nullptr;
const D2RL::ItemService* g_items = nullptr;
const D2RL::ThreadService* g_threads = nullptr;
const D2RL::InventoryService* g_inventory = nullptr;
const D2RL::NetworkService* g_network = nullptr;  // both only for a guest's StageToCube
const D2RL::UnitService* g_units = nullptr;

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
	// #1792: no Cube owned, then the stack stays where it is
	if (!pd2::cube_owner::Owned(g_context, g_inventory, job.player)) {
		if (item_moves::MayLog()) plog::Info("padbinds: stack of %d not sent: no Horadric Cube", job.quantity);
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

// A Maps or Bossing stack past 50. The host answers the withdrawal with a new item of 50 (QueueTake in inventory_lock.cpp), so a move
// request, which waits for the item it named, can never be Applied. One withdrawal command, then the one new backpack stack is sent on.
struct Stage {
	hotkeys::binds::ConnectionId connection {};
	D2RL::PlayerHandle player {};
	uint64_t deadline = 0;
	uint32_t cls = 0;
	inventory_lock::stock::Bag before {};
};
Stage g_stage {};
uintptr_t g_observation = 0;

void Observe(const D2RL::PluginContext*, void* token) noexcept {
	if (reinterpret_cast<uintptr_t>(token) != g_observation || !g_stage.deadline) return;
	std::array<items::ItemInfo, 80> info {};
	inventory_lock::stock::Inventory now {.info = info.data()};
	D2RL::PlayerHandle player {};
	const int at = hotkeys::binds::CurrentGuest() == g_stage.connection && GetTickCount64() < g_stage.deadline &&
	               hotkeys::StashPanelsOpen() &&
	               g_inventory->getLocalPlayer(g_context, &player) == D2RL::Inventory::Result::Success &&
	               player == g_stage.player && now.Read(g_context, g_inventory, player)
	    ? stage::Arrival(g_stage.before, now.bag, g_stage.cls) : stage::Reject;
	// A refused Cube request leaves the stack in the backpack: nothing is retried or rolled back.
	if (at >= 0) hotkeys::binds::Send(info[at], g_stage.connection);
	if (at != stage::Wait || g_threads->runOnUiThread(g_context, Observe, token) != D2RL::Threads::Result::Success) g_stage = {};
}

// One stage at a time. A discarded observer frees it at its deadline.
void StageToCube(const items::ItemInfo& item) noexcept {
	namespace cc = D2RL::ClientCommands;
	const auto connection = hotkeys::binds::CurrentGuest();
	inventory_lock::stock::Inventory before {};
	D2RL::PlayerHandle player {};
	items::ItemPlace cell {};
	D2RL::Units::UnitInfo stash {.structSize = D2RL::Units::UnitInfoSize};
	if ((g_stage.deadline && GetTickCount64() < g_stage.deadline) || !connection.epoch || g_network == nullptr || g_units == nullptr ||
	    g_inventory->getLocalPlayer(g_context, &player) != D2RL::Inventory::Result::Success ||
	    !before.Read(g_context, g_inventory, player) || !item_moves::Fits(item, items::ItemContainer::Inventory, &cell)) return;
	if (g_units->getUnitInfo(g_context, item.owner, &stash) != D2RL::Units::Result::Success) {
		if (item_moves::MayLog()) plog::Info("padbinds: guest stack not sent: the stash page's owner is unknown");
		return;
	}
	const cc::GridSharedStashTransactionCommand take {
	    .opcode = cc::GridSharedStashTransactionOpcode, .itemId = item.runtimeId, .stashId = stash.identity.id,
	    .fromPage = 4, .fromX = static_cast<uint16_t>(item.x), .fromY = static_cast<uint16_t>(item.y),  // 4: the stash grid
	    .toPage = 0, .toPosition = cell.y << 16 | cell.x, .direction = 1};
	g_stage = {connection, player, GetTickCount64() + 1500, item.classId, before.bag};
	const bool sent = g_threads->runOnUiThread(g_context, Observe, reinterpret_cast<void*>(++g_observation)) == D2RL::Threads::Result::Success &&
	    g_network->sendClientCommand(g_context, reinterpret_cast<const uint8_t*>(&take), cc::GridSharedStashTransactionCommandSize) ==
	        D2RL::Network::Result::Success;
	if (!sent) g_stage = {};
	if (item_moves::MayLog()) plog::Info("item move: guest %.4s id %u, 50 to the Cube by the backpack: %s",
	                                     reinterpret_cast<const char*>(&item.code), item.runtimeId, sent ? "sent" : "not sent");
}

void GuestToCube(const items::ItemInfo& item) noexcept {
	if (item_moves::Busy() || !hotkeys::StashPanelsOpen()) return;
	// 0 or 1 is a stack the client cannot count (#1628, #1820): it may be past 50, so it takes the way that caps it
	if (item.quantity >= 2 && item.quantity <= pd2::affinity::WithdrawMax) {
		item_moves::Start(item, items::ItemContainer::Cube);
	} else if (!item_moves::Fits(item, items::ItemContainer::Cube)) {
		return;  // a full Cube: nothing moves
	} else if (item.container == items::ItemContainer::SharedStash && item.sharedStashPage != UINT32_MAX &&
	           item.sharedStashPage >= pd2::affinity::FirstReservedPage) {
		StageToCube(item);
	} else {
		g_connection = hotkeys::binds::CurrentGuest();
		item_moves::Start(item, items::ItemContainer::Inventory, 0, SendArrived);
	}
}

// UI thread: the chord's move, whichever way the stack was found
void SendToCube(D2RL::PlayerHandle player, items::ItemContainer container, const items::ItemInfo& info) noexcept {
	if (hotkeys::binds::CurrentGuest().epoch) {
		// #1792: a guest sends a request and the host's game answers it; without a Cube none is sent
		if (pd2::cube_owner::Owned(g_context, g_inventory, player)) GuestToCube(info);
		return;
	}
	// Once claimed, never let a repeat or a failed queue also take the stack to hand (#1772).
	uintptr_t ticket;
	{
		std::lock_guard lock(g_guard);
		if (g_pending) return;
		g_job = {player, info.code, info.runtimeId, container, info.quantity};
		g_pending = ticket = ++g_nextTicket;
	}
	if (g_threads->runOnGameThread(g_context, MoveNow, reinterpret_cast<void*>(ticket)) != D2RL::Threads::Result::Success) {
		std::lock_guard lock(g_guard);
		if (g_pending == ticket) g_pending = 0;
	}
}

bool Candidate(const items::ItemInfo& info, bool sharedStash) noexcept {
	return pd2::affinity::PadCubeCandidate(info.code, info.quantity, sharedStash, info.quality == items::Quality::Normal);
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
	    !Candidate(info, event->container == items::ItemContainer::SharedStash)) {
		return Decision::Continue;
	}
	SendToCube(event->player, event->container, info);
	return Decision::Consume;  // never also the native pickup (#1772)
}

}  // namespace

bool SlotToCube(D2RL::PlayerHandle player, const items::ItemInfo& item) noexcept {
	stash_tabs::CancelBaseStep();  // the chord's LB and RB do not also step the map base
	items::ItemInfo stack = item;
	// The SDK reads quantity 0 or 1 for a whole stack of maps (#1628); stat 70 has the count the game draws
	const int32_t count = stash_affinity::StackCount(item.handle);
	if (pd2::affinity::HomeOf(item.code).category == pd2::affinity::Category::Maps && count > stack.quantity) stack.quantity = count;
	if (g_threads == nullptr || !Candidate(stack, true)) {
		if (static bool logged = false; !logged) {
			logged = true;
			plog::Info("item move: the chord on a slot is left to its button: %.4s is no plain stack (SDK quantity %d, stat %d, quality %u)",
			           reinterpret_cast<const char*>(&item.code), item.quantity, count, static_cast<uint32_t>(item.quality));
		}
		return false;
	}
	if (item_moves::MayLog()) {
		plog::Info("item move: slot chord, %.4s id %u to the Cube (SDK quantity %d, stat %d)", reinterpret_cast<const char*>(&item.code),
		           item.runtimeId, item.quantity, count);
	}
	SendToCube(player, items::ItemContainer::SharedStash, stack);
	return true;
}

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
	if (context->QueryService(&g_network) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasNetworkServiceField(g_network, D2RL::NetworkServiceSendClientCommandFieldEnd)) g_network = nullptr;
	if (context->QueryService(&g_units) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasUnitServiceField(g_units, D2RL::UnitServiceGetUnitInfoFieldEnd)) g_units = nullptr;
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
