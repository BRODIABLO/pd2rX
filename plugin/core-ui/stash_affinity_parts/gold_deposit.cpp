// The one-press deposit also puts the carried gold in the stash (BRODIABLO/Diablo#1705): the personal stash first, then the
// shared tabs in order once it is full. It sends D2R's own stash gold command (0x27), so the host checks each amount, a TCP/IP guest's
// too, and core-rules' gold cap (skill/gold_cap.cpp) sees it as it sees a deposit made by hand.
#include "shared.h"

#include "stash_owners.h"

#include <D2RLPlugin/client_commands.h>
#include <D2RLPlugin/stats.h>
#include <D2RLPlugin/units.h>

#include <algorithm>

namespace stash_affinity {

namespace detail {

namespace {

namespace units = D2RL::Units;
constexpr uint32_t StatGold = 14, StatGoldBank = 15;
constexpr uint32_t GoldTabs = aff::FirstReservedPage;  // the plain shared tabs; the Maps and Bossing pages show no gold

struct GoldServices {
	const D2RL::UnitService* units = nullptr;
	const D2RL::StatService* stats = nullptr;
};
auto GoldApi() noexcept -> const GoldServices& {
	static const GoldServices services = [] {
		GoldServices out;
		if (g_context->QueryService(&out.units) != D2RL::ServiceQueryResult::Success ||
		    !D2RL::HasUnitServiceField(out.units, D2RL::UnitServiceWithNativeUnitFieldEnd) ||
		    g_context->QueryService(&out.stats) != D2RL::ServiceQueryResult::Success ||
		    !D2RL::HasStatServiceField(out.stats, D2RL::StatServiceReadStatFieldEnd) ||
		    d2r::sig::UnitInventory.state != sigscan::State::Ok) {
			out = {};
			plog::Error("affinity: a unit or stat function is missing: the one-press deposit leaves the gold");
		}
		return out;
	}();
	return services;
}

// The plain shared tabs' owner units, in tab order (common/stash_owners.h). A tab that takes no deposits is left out.
struct Tabs {
	uint32_t count = 0;
	uint32_t id[GoldTabs];
};
void __cdecl ReadTabs(const D2RL::PluginContext*, D2RL::Native::Game*, D2RL::Native::Unit* player, void* user) noexcept {
	auto& tabs = *static_cast<Tabs*>(user);
	const auto* inventory =
		d2r::Engine<const uint8_t* (*)(void*, const char*, int) noexcept>(d2r::sig::UnitInventory)(player, __FILE__, __LINE__);
	if (inventory == nullptr || d2r::At<uint32_t>(inventory, 0) != 0x1020304) {
		return;
	}
	uint32_t page = 0;
	pd2rx_shared::findOwner(d2r::At<const uint8_t*>(inventory, 0x68), [&](const uint8_t* node) noexcept {
		if (node[0x0a] == 0) {
			if (page < GoldTabs && node[8] == 0 && node[9] != 0) {
				tabs.id[tabs.count++] = pd2rx_shared::ownerId(node);
			}
			++page;
		}
		return page >= GoldTabs;
	});
}

auto ReadGold(D2RL::UnitHandle unit, uint32_t stat, int32_t& value) noexcept -> bool {
	return GoldApi().stats->readStat(g_context, unit, stat, 0, D2RL::Stats::ValueKind::Effective, &value) ==
	       D2RL::Stats::Result::Success;
}

}  // namespace

// UI thread: only it may send a game command. The amounts are the client's, and the host refuses stale ones.
auto DepositGold() noexcept -> bool {
	namespace cc = D2RL::ClientCommands;
	const GoldServices& api = GoldApi();
	D2RL::UnitHandle player = D2RL::InvalidUnitHandle;
	D2RL::Inventory::GoldLimits limits {.structSize = D2RL::Inventory::GoldLimitsSize};
	units::UnitInfo self {.structSize = units::UnitInfoSize};
	int32_t carried = 0;
	if (api.units == nullptr || g_network == nullptr ||
	    !D2RL::HasNetworkServiceField(g_network, D2RL::NetworkServiceSendClientCommandFieldEnd) ||
	    !D2RL::HasInventoryServiceField(g_inventory, D2RL::InventoryServicePlacesFieldEnd) ||
	    api.units->getLocalPlayer(g_context, &player) != units::Result::Success ||
	    api.units->getUnitInfo(g_context, player, &self) != units::Result::Success || !ReadGold(player, StatGold, carried) ||
	    carried <= 0 || g_inventory->getGoldLimits(g_context, player, &limits) != D2RL::Inventory::Result::Success) {
		return false;
	}
	Tabs tabs;
	if (api.units->withNativeUnit(g_context, player, ReadTabs, &tabs) != units::Result::Success) {
		return false;
	}
	const int32_t before = carried;
	// As much as the stash named by `owner` still takes. False: stop, never past a stash that cannot be read.
	const auto put = [&](uint32_t owner, D2RL::UnitHandle stash, uint32_t limit) noexcept -> bool {
		int32_t bank = 0;
		if (!ReadGold(stash, StatGoldBank, bank) || bank < 0) {
			return false;
		}
		const int32_t amount = static_cast<int32_t>(std::min<int64_t>(carried, int64_t {limit} - bank));
		if (amount <= 0) {
			return true;
		}
		const cc::BankGoldCommand command {.opcode = cc::BankGoldOpcode, .stashId = owner, .bankGold = static_cast<uint32_t>(bank),
		                                   .carriedGold = static_cast<uint32_t>(carried),
		                                   .amount = ~static_cast<uint32_t>(amount - 1)};
		if (g_network->sendClientCommand(g_context, reinterpret_cast<const uint8_t*>(&command), cc::BankGoldCommandSize) !=
		    net::Result::Success) {
			return false;
		}
		carried -= amount;
		return true;
	};
	bool more = put(self.identity.id, player, limits.personalStash);  // the player's own id names the personal stash
	for (uint32_t i = 0; more && i < tabs.count && carried > 0; ++i) {
		const auto identity = units::Identity(D2RL::Lifecycle::UnitType::Player, tabs.id[i]);
		D2RL::UnitHandle tab = D2RL::InvalidUnitHandle;
		more = api.units->handleFromIdentity(g_context, &identity, &tab) == units::Result::Success &&
		       put(tabs.id[i], tab, limits.sharedStashTab);
	}
	if (static uint32_t lines = 0; lines < 40) {  // at most 40 a process
		++lines;
		plog::Info("affinity: deposit all: %d of %d gold sent to the stash", before - carried, before);
	}
	return carried != before;
}

}  // namespace detail

}  // namespace stash_affinity
