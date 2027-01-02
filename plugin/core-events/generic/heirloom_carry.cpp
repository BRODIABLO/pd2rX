// pd2rX: a player who owns a Kadala's Heirloom cannot pick a second one up from the ground (BRODIABLO/Diablo#2188).
//
// PD2 sets the carry1 flag on uniqueitems row Nethercrow, by a space in the text cell. D2R's column is a group number and
// its space means none. Setting a group there is no use: D2R applies the group to the items a character already has, so
// the second Heirloom of an owner of two, and a mercenary's, are destroyed on load (seen in game). So the cell stays
// empty and only the pickup is refused. Nothing already owned is touched.
//
// "Owns" is what PD2's test covers: the player's own items (equipped, inventory, Cube, personal stash; the cursor with
// them) and the shared stash tabs, which PD2 keeps in the player's own item list; not the mercenary. InventoryService
// lists them on the host: a shared tab it does not list is not counted, and a list that fails blocks no pickup. Not
// covered: buying from Gheed, a trade (PD2 refuses that one too), taking one out of the shared stash, and taking one off
// the cursor or a mercenary. D2R's own "cannot carry" message is not shown. No event logs: the core-events status command
// prints the counters, which a game check reads.
#include "heirloom_carry.h"

#include "pickup_block.h"

#include <D2RLPlugin/inventory.h>
#include <D2RLPlugin/item.h>

#include <atomic>
#include <cstdio>

namespace {

namespace inv = D2RL::Inventory;
namespace items = D2RL::Items;

const D2RL::InventoryService* g_inventory = nullptr;
std::atomic<uint32_t> g_refused {0};
std::atomic<uint32_t> g_allowed {0};
std::atomic<int32_t> g_lastOwn {0};
std::atomic<int32_t> g_lastShared {0};
std::atomic<int32_t> g_lastUnread {0};

struct Holdings {
	int own = 0;     // Heirlooms outside the shared stash
	int shared = 0;  // Heirlooms in the shared tabs, reported apart
};

auto IsHeirloom(const items::ItemInfo& item) noexcept -> bool {
	return item.quality == items::Quality::Unique && item.qualityRecordId == HeirloomUniqueId;
}

auto CountHeirloom(const D2RL::PluginContext*, const items::ItemInfo* item, void* user) noexcept -> inv::IterationAction {
	if (IsHeirloom(*item)) {
		auto& h = *static_cast<Holdings*>(user);
		const bool shared = item->container == items::ItemContainer::SharedStash ||
		                    item->container == items::ItemContainer::AdvancedStash;
		++(shared ? h.shared : h.own);
	}
	return inv::IterationAction::Continue;
}

auto HolderPickup(const D2RL::PluginContext* context, D2RL::PlayerHandle picker, const items::ItemInfo& item) noexcept -> bool {
	if (!IsHeirloom(item)) {
		return false;
	}
	Holdings h;
	const bool unread = picker == D2RL::InvalidPlayerHandle ||
	                    g_inventory->forEachInventoryItem(context, picker, nullptr, CountHeirloom, &h) != inv::Result::Success;
	g_lastOwn.store(h.own, std::memory_order_relaxed);
	g_lastShared.store(h.shared, std::memory_order_relaxed);
	g_lastUnread.store(unread ? 1 : 0, std::memory_order_relaxed);
	const bool refuse = h.own + h.shared > 0;
	(refuse ? g_refused : g_allowed).fetch_add(1, std::memory_order_relaxed);  // a client's retries count too
	return refuse;
}

}  // namespace

auto InstallHeirloomCarry(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> int {
	if (context->QueryService(&g_inventory) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasInventoryServiceField(g_inventory, D2RL::InventoryServiceRequiredSize)) {
		std::snprintf(report, reportSize, "off: no inventory service");
		return 0;
	}
	const char* off = AddPickupRefusal(context, HolderPickup);
	std::snprintf(report, reportSize, "Kadala's Heirloom carry one %s%s", off == nullptr ? "on" : "off: ", off == nullptr ? "" : off);
	return off == nullptr ? 1 : 0;
}

auto HeirloomCarryCounters(char* out, size_t size) noexcept -> void {
	std::snprintf(out, size, "heirloom carry: pickups %u refused, %u allowed; last: own %d, shared tabs %d, unread %d",
	              g_refused.load(), g_allowed.load(), g_lastOwn.load(), g_lastShared.load(), g_lastUnread.load());
}
