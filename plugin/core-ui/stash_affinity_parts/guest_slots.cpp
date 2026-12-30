// A TCP/IP guest's clicks on the Maps and Bossing slots (BRODIABLO/pd2rX#114). A guest has no game thread, so it asks the host
// over channel 1 (watch.cpp, SlotNow), which applies the same rules as for its own slots (common/map_watch.inc) and replies.
//
// One question at a time, with a sequence number that never repeats. A question is dropped after WaitMs: its reply, if it still
// comes, does nothing. What the host did itself (Done) needs nothing here but the count. For a move to or from the cursor (Take,
// Put) the reply names the item and cell, and this client asks D2R for that one move; the server checks it as any other hand move,
// so a stale reply can only be refused. Bag is the same for the one map of a quick take, which the host split onto this cursor:
// the split item can come after the reply, so the move to the backpack waits for it. Nothing is ever sent twice.
#include "shared.h"
#include "road_feedback.h"
#include "../binds/item_moves.h"

#include <cstring>
#include <utility>

namespace stash_affinity {

namespace detail {

namespace {

constexpr int64_t WaitMs = 3000;

struct Asked {
	uint32_t sequence = 0;
	uint32_t cursor = 0;
	uint32_t page = 0;
	int action = 0;
	int64_t deadline = 0;
};
Asked g_asked {};         // UI thread only
uint32_t g_sequence = 0;  // UI thread only; never starts over, so a reply from another game matches nothing
int g_moving = 0;         // the action of the native move under way (UI thread only)
struct Bagging {
	uint32_t item = 0;  // the split map on its way to this cursor, 0 for none
	int action = 0;
	int64_t deadline = 0;
};
Bagging g_bag {};  // UI thread only
std::mutex g_replyLock;
SlotReply g_reply {};

int64_t NowMs() noexcept { return map_slots::micros() / 1000; }

// PD2's own sounds, as ConfirmSlot plays them: a plain take is silent there (0), a quick take and a put sound like the slot's item.
void Sound(int action, int slot) noexcept { hotkeys::MapSound(action > 0 && action <= map_slots::last ? 0 : slot); }

void Moved(const items::ItemInfo& item) noexcept { Sound(g_moving, map_slots::index(item.code)); }

void Take(const Asked& asked, const SlotReply& reply) noexcept {
	D2RL::PlayerHandle player {};
	D2RL::ItemHandle held {};
	Find found {.id = reply.item};
	if (asked.action > map_slots::last || g_inventory->getLocalPlayer(g_context, &player) != D2RL::Inventory::Result::Success ||
	    g_inventory->getCursorItem(g_context, player, &held) != D2RL::Inventory::Result::NotFound ||
	    g_inventory->forEachInventoryItem(g_context, player, &StashOnly, FindStored, &found) != D2RL::Inventory::Result::Success) return;
	const auto& item = found.info;
	if (item.runtimeId != reply.item || !reply.item || map_slots::index(item.code) != asked.action || item.container != C::SharedStash ||
	    item.sharedStashPage != reply.page || item.x != reply.x || item.y != reply.y) return;
	g_moving = asked.action;
	item_moves::Place(item, {.structSize = items::ItemPlaceSize, .container = C::Cursor, .placement = items::Placement::Automatic}, Moved);
}

void Put(const Asked& asked, const SlotReply& reply) noexcept {
	D2RL::PlayerHandle player {};
	D2RL::ItemHandle held {};
	items::ItemInfo item {.structSize = items::ItemInfoSize};
	const int slot = asked.action - map_slots::putOffset;
	if (slot < 1 || !InCell(reply.x, reply.y) || g_inventory->getLocalPlayer(g_context, &player) != D2RL::Inventory::Result::Success ||
	    g_inventory->getCursorItem(g_context, player, &held) != D2RL::Inventory::Result::Success ||
	    g_items->getItemInfo(g_context, held, &item) != items::Result::Success || !item.runtimeId || item.runtimeId != asked.cursor ||
	    item.runtimeId != reply.item || map_slots::index(item.code) != slot || !map_slots::belongs(slot, reply.page, reply.x, reply.y)) return;
	g_moving = asked.action;
	item_moves::Place(item, {.structSize = items::ItemPlaceSize, .container = C::SharedStash, .placement = items::Placement::Exact,
	                         .x = static_cast<uint32_t>(reply.x), .y = static_cast<uint32_t>(reply.y), .page = reply.page}, Moved);
}

// UI thread, until the split map is on the cursor
void ToBag() noexcept {
	D2RL::PlayerHandle player {};
	D2RL::ItemHandle held {};
	items::ItemInfo item {.structSize = items::ItemInfoSize};
	if (!g_bag.item) return;
	if (NowMs() > g_bag.deadline) {
		g_bag = {};  // the map stays where the host put it
		return;
	}
	if (item_moves::Busy() || g_inventory->getLocalPlayer(g_context, &player) != D2RL::Inventory::Result::Success ||
	    g_inventory->getCursorItem(g_context, player, &held) != D2RL::Inventory::Result::Success ||
	    g_items->getItemInfo(g_context, held, &item) != items::Result::Success || item.runtimeId != g_bag.item) return;
	g_moving = std::exchange(g_bag, Bagging {}).action;
	item_moves::Place(item, {.structSize = items::ItemPlaceSize, .container = C::Inventory, .placement = items::Placement::Automatic}, Moved);
}

// UI thread
void Answered(const D2RL::PluginContext*, void* token) noexcept {
	SlotReply reply;
	{
		std::lock_guard lock(g_replyLock);
		reply = g_reply;
	}
	if (!g_asked.sequence || reply.sequence != g_asked.sequence || reply.sequence != reinterpret_cast<uintptr_t>(token)) return;
	const Asked asked = std::exchange(g_asked, Asked {});
	map_slots::busy.store(false);
	if (NowMs() > asked.deadline || g_viewPage.load() != asked.page) return;
	const int slot = asked.action > map_slots::putOffset ? asked.action - map_slots::putOffset : asked.action < 0 ? -asked.action : asked.action;
	if (reply.slot != slot) return;
	if (reply.result == SlotResult::Done) {
		map_slots::total[slot].store(reply.count);
		Sound(asked.action, slot);
	} else if (reply.result == SlotResult::Take) {
		Take(asked, reply);
	} else if (reply.result == SlotResult::Put) {
		Put(asked, reply);
	} else if (reply.result == SlotResult::Bag) {
		map_slots::total[slot].store(reply.count);
		g_bag = {reply.item, asked.action, NowMs() + WaitMs};
		ToBag();
	}
}

}  // namespace

bool AskSlot(int action, uint32_t runtime, bool press, bool modified, uint32_t item) noexcept {
	const int tier = map_slots::activeTier.load();
	const uint32_t page = g_viewPage.load();
	if (!g_network || !g_threads || !g_inventory || !g_items || !g_connected || tier < 0 || page != map_slots::viewPage(tier) ||
	    item_moves::Busy() || (g_asked.sequence && NowMs() <= g_asked.deadline)) return false;
	const SlotRequest request {.sequence = ++g_sequence, .cursor = runtime, .page = page, .action = action, .item = item,
	                           .tier = static_cast<uint8_t>(tier), .modified = static_cast<uint8_t>(modified)};
	g_asked = {request.sequence, runtime, page, action, NowMs() + WaitMs};
	road_feedback::action = action;
	map_slots::pressPath.store(press);
	map_slots::clickedAt.store(map_slots::micros());
	map_slots::busy.store(true);
	if (g_network->sendToHost(g_context, g_channel, MessageSlot, &request, sizeof(request)) == net::Result::Success) return true;
	g_asked = {};
	map_slots::busy.store(false);
	return false;
}

// The local player's click on a tall slot: the same question, answered by this game's own thread (RunLocalSlot).
bool AskLocalSlot(int action, uint32_t runtime) noexcept {
	if (!g_inventory || !g_items || item_moves::Busy()) return false;
	g_asked = {++g_sequence, runtime, g_viewPage.load(), action, NowMs() + WaitMs};
	map_slots::nativeAsk.store(g_sequence);
	return true;
}

void AnswerLocalSlot(const SlotReply& reply) noexcept {
	{
		std::lock_guard lock(g_replyLock);
		g_reply = reply;
	}
	if (g_threads->runOnUiThread(g_context, Answered, reinterpret_cast<void*>(static_cast<uintptr_t>(reply.sequence))) !=
	    D2RL::Threads::Result::Success)
		map_slots::busy.store(false);
}

void OnGuestSlot(uint16_t id, const void* data, uint32_t size) noexcept {
	if (!data || !g_remoteGuest || !g_connected.load()) return;
	if (id == MessageCounts && size == sizeof(SlotCounts)) {
		SlotCounts counts;
		std::memcpy(&counts, data, size);
		if (counts.page != aff::MapsPage && counts.page != aff::BossingPage) return;
		for (int i = 1; i <= map_slots::last; ++i) map_slots::total[i].store(counts.total[i] < 0 ? -1 : counts.total[i]);
		map_slots::acceptedCursor.store(counts.accepted);
	} else if (id == MessageSlotReply && size == sizeof(SlotReply)) {
		uint32_t sequence;
		{
			std::lock_guard lock(g_replyLock);
			std::memcpy(&g_reply, data, size);
			sequence = g_reply.sequence;
		}
		g_threads->runOnUiThread(g_context, Answered, reinterpret_cast<void*>(static_cast<uintptr_t>(sequence)));
	}
}

void ResetGuestSlots() noexcept {
	g_asked = {};
	g_bag = {};
	map_slots::clear();
}

}  // namespace detail

void TickGuestSlot() noexcept { ToBag(); }

}  // namespace stash_affinity
