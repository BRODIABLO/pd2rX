// One press puts away every map, map material and boss item in the inventory, and the materials and boss items of the
// Horadric Cube (BRODIABLO/Diablo#1705, #1711). Maps in the Cube stay, the four boss entry items included. Stash Page
// Grid's Deposit Materials button and key call it through Pd2rXDepositMapItems.
#include "shared.h"

namespace stash_affinity {

namespace detail {

namespace {

constexpr D2RL::Inventory::ItemFilter BagAndCube {.structSize = D2RL::Inventory::ItemFilterSize,
                                                  .containerMask = items::ContainerBit(C::Inventory) | items::ContainerBit(C::Cube)};

struct Carry {
	bool cube = false;  // the Horadric Cube itself is in the inventory: only then are its items taken
	uint32_t count = 0;
	items::ItemInfo item[MaxNoted];
};
Carry g_carry;  // game thread only; too big for the stack

auto NoteCarried(const D2RL::PluginContext*, const items::ItemInfo* item, void* user) noexcept -> D2RL::Inventory::IterationAction {
	auto* carry = static_cast<Carry*>(user);
	if (item->container == C::Inventory && aff::Normal(item->code) == aff::Code("box")) {
		carry->cube = true;
	} else if (aff::DepositsWithAll(item->code) && !(item->container == C::Cube && aff::IsMap(item->code)) &&
	           carry->count < MaxNoted) {
		carry->item[carry->count++] = *item;
	}
	return D2RL::Inventory::IterationAction::Continue;
}

auto ReadPages(D2RL::PlayerHandle player) noexcept -> bool {
	g_pass.gone.count = 0;
	ResetPass();
	return g_inventory->forEachInventoryItem(g_context, player, &StashOnly, ReadStash, &g_pass) == D2RL::Inventory::Result::Success;
}

// An empty cell takes the item whole
auto ToFreeCell(D2RL::PlayerHandle player, items::ItemInfo& item) noexcept -> bool {
	const aff::Home home = aff::HomeOf(item.code);
	int32_t& on = At(home.page, home.row, home.column);
	if (on != -1 || (map_slots::tall(map_slots::index(item.code)) && At(home.page, home.row + 1, home.column) != -1) ||
	    MoveTo(player, item, home.page, home.column, home.row) != items::Result::Success) {
		return false;
	}
	on = -2;  // used by an item this pass did not read
	return true;
}

// A cell's stack tops up to its cap; the rest stays on the item, where it is. A full cell is left alone.
auto ToStack(D2RL::PlayerHandle player, items::ItemInfo& item) noexcept -> bool {
	const aff::Home home = aff::HomeOf(item.code);
	const int32_t on = At(home.page, home.row, home.column);
	if (on < 0 || !aff::Stacks(item.code)) {
		return false;
	}
	auto& stack = g_pass.reserved[on];
	bool noRoom = false;  // the item then stays where it is
	return stack.container == C::SharedStash && aff::Normal(stack.code) == aff::Normal(item.code) &&
	       Quantity(stack.handle) < aff::StackCap(stack.code) &&
	       Merge(player, item, stack, true, &noRoom) == items::Result::Success && stack.container == C::SharedStash;
}

}  // namespace

// Game thread. Free cells first: that makes room in a full inventory for the merges, and a second stack of the same item
// then finds the first one. A tiered map goes by the quick-move's own Route (a white map joins its stack, any other takes
// its own cell, a full tier leaves it where it is); a boss map takes its free Bossing cell. The padlock is not asked: it
// locks charms only (#2181). `base` is the depositor's shown Maps base, as in Route.
auto DepositAll(D2RL::PlayerHandle player, NotedList& noted, uint32_t base, uint32_t* codes, uint32_t max) noexcept -> uint32_t {
	D2RL::ItemHandle held {};
	if (g_inventory->getCursorItem(g_context, player, &held) != D2RL::Inventory::Result::NotFound) {
		return 0;
	}
	g_carry.cube = false;
	g_carry.count = 0;
	if (g_inventory->forEachInventoryItem(g_context, player, &BagAndCube, NoteCarried, &g_carry) != D2RL::Inventory::Result::Success) {
		return 0;
	}
	uint32_t done = 0, found = 0;
	const auto put = [&](uint32_t id, uint32_t code) noexcept {
		if (done < max) {
			codes[done] = code;
		}
		++done;
		// the watch sampled this inventory: it must not route the same item again next update
		for (uint32_t j = 0; j < noted.count; ++j) {
			if (noted.item[j].runtimeId == id) {
				noted.item[j] = noted.item[--noted.count];
				break;
			}
		}
	};
	// Maps first, so the cells they free help the stack merges. The pages are read before each one: Route does not note a
	// map it put anywhere on a full row's page, and the next white map must find the stack just stored.
	for (uint32_t i = 0; i < g_carry.count; ++i) {
		const items::ItemInfo& item = g_carry.item[i];
		if (aff::HomeOf(item.code).category != aff::Category::Maps || item.container != C::Inventory) {
			continue;
		}
		++found;
		if (!ReadPages(player)) {
			break;
		}
		if (Route(player, item, base, true)) {
			put(item.runtimeId, item.code);
		}
	}
	for (const bool merge : {false, true}) {
		if (g_carry.count == 0 || !ReadPages(player)) {
			break;
		}
		for (uint32_t i = 0; i < g_carry.count; ++i) {
			items::ItemInfo& item = g_carry.item[i];
			if (item.code == 0 || aff::HomeOf(item.code).category == aff::Category::Maps || item.container == C::SharedStash ||
			    (item.container == C::Cube && !g_carry.cube)) {
				continue;  // gone, a tiered map (above), home already, or in a Cube that is not in the inventory
			}
			found += merge ? 0 : 1;
			const uint32_t id = item.runtimeId, code = item.code;
			if (merge ? ToStack(player, item) : ToFreeCell(player, item)) {
				++g_routed;
				put(id, code);
			}
		}
	}
	if (static uint32_t lines = 0; found != 0 && lines < 40) {  // at most 40 a process
		++lines;
		plog::Info("affinity: deposit all: %u map, map material and boss item stacks found, %u put away", found, done);
	}
	return done < max ? done : max;
}

void DepositLocal(const D2RL::PluginContext*, void*) noexcept {
	D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
	if (g_inventory->getLocalPlayer(g_context, &player) != D2RL::Inventory::Result::Success) {
		return;
	}
	uint32_t codes[MaxNoted];
	const uint32_t done = DepositAll(player, g_noted, g_shown, codes, MaxNoted);
	for (uint32_t i = 0; i < done; ++i) {
		Glow(codes[i]);
	}
#ifdef PD2RX_COMPENDIUM_MAP_UI
	if (done != 0) {
		hotkeys::MapSound(map_slots::index(codes[0]));  // one sound a press
	}
#endif
}

void DepositPeer(Peer& peer, net::PeerHandle handle, D2RL::PlayerHandle player) noexcept {
	uint32_t codes[MaxNoted];
	const uint32_t done = DepositAll(player, peer.noted, peer.shown, codes, MaxNoted);
	for (uint32_t i = 0; i < done && !peer.reset && peer.handle == handle; ++i) {
		g_network->sendToClient(g_context, g_channel, handle, MessageGlow, &codes[i], sizeof(codes[i]));
	}
}

}  // namespace detail

}  // namespace stash_affinity
