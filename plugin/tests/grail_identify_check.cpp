// The Grail's read of D2RLoader's "item identified" notice (common/grail_identify.h, BRODIABLO/Diablo#1419) and its ledger:
// host notices of an identified unique or set item only, one listener for one kind and side, and one credit per drop.
#include "grail_identify.h"
#include "maps/discovery_rules.h"

#include <cstdio>

namespace {

namespace changes = D2RL::ItemInteractions;
namespace items = D2RL::Items;
namespace units = D2RL::Units;

int g_failures = 0;

void Check(bool ok, const char* what) {
	std::printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
	g_failures += ok ? 0 : 1;
}

constexpr D2RL::UnitHandle ItemHandle = 11, PlayerHandle = 22;
items::ItemInfo g_item {};
auto g_playerType = D2RL::Lifecycle::UnitType::Player;
D2RL::ItemService g_items {};
D2RL::UnitService g_units {};
D2RL::ItemInteractionService g_interactions {};
changes::ItemChangeListener g_listener {};
int g_listeners = 0;

auto Find(const D2RL::PluginContext*, D2RL::ServiceId id, uint32_t, const void** service) noexcept -> D2RL::ServiceQueryResult {
	*service = id == D2RL::ItemService::Id   ? static_cast<const void*>(&g_items)
	           : id == D2RL::UnitService::Id ? static_cast<const void*>(&g_units)
	                                         : static_cast<const void*>(&g_interactions);
	return D2RL::ServiceQueryResult::Success;
}

const D2RL::PluginApi g_api {.apiSize = D2RL::PluginApiSize, .queryService = Find};
const D2RL::PluginContext g_plugin {.contextSize = D2RL::PluginContextSize, .api = &g_api};

void FakeServices() {
	g_items.serviceVersion = D2RL::ItemService::AbiVersion;
	g_items.serviceSize = D2RL::ItemServiceUnitReadsFieldEnd;
	g_items.getItemInfoForUnit = [](const D2RL::PluginContext*, D2RL::UnitHandle item, items::ItemInfo* info) noexcept {
		*info = g_item;
		return item == ItemHandle ? items::Result::Success : items::Result::NotFound;
	};
	g_units.serviceVersion = D2RL::UnitService::AbiVersion;
	g_units.serviceSize = D2RL::UnitServiceWithNativeUnitFieldEnd;
	g_units.getUnitInfo = [](const D2RL::PluginContext*, D2RL::UnitHandle unit, units::UnitInfo* info) noexcept {
		info->identity = {g_playerType, 7, 3, 0};
		return unit == PlayerHandle ? units::Result::Success : units::Result::NotFound;
	};
	g_interactions.serviceVersion = D2RL::ItemInteractionService::AbiVersion;
	g_interactions.serviceSize = D2RL::ItemInteractionServiceItemChangeFieldEnd;
	g_interactions.registerItemChangeListener = [](const D2RL::PluginContext*, const changes::ItemChangeListener* listener,
	                                               changes::ListenerHandle* handle) noexcept {
		g_listener = *listener;
		*handle = 1;
		++g_listeners;
		return changes::Result::Success;
	};
}

}  // namespace

int main() {
	FakeServices();
	grail::IdentifyServices services;
	const changes::ItemChangeCallback callback = [](const D2RL::PluginContext*, const changes::ItemChangeEvent*, void*) noexcept {};
	Check(grail::ListenForIdentify(&g_plugin, &services, callback) == nullptr && g_listeners == 1 && g_listener.callback == callback,
	      "one listener is registered");
	Check(g_listener.kindMask == 1U << 11U && g_listener.sideMask == 1U, "it asks for host identify notices only");

	g_item = {.structSize = items::ItemInfoSize, .runtimeId = 40, .quality = items::Quality::Unique, .qualityRecordId = 120,
	          .stateFlags = items::ItemStateIdentified};
	changes::ItemChangeEvent event {.structSize = changes::ItemChangeEventSize, .side = changes::ItemSide::Host,
	                                .kind = changes::ItemChangeKind::Identified, .item = ItemHandle, .player = PlayerHandle};
	grail::IdentifiedItem seen {};
	const auto read = [&] { return grail::ReadNotice(&g_plugin, services, event, &seen); };
	Check(read() == grail::NoticeRead::Ok && seen.player == 7 && seen.item == 40 && seen.quality == 7 && seen.record == 120,
	      "an identified unique gives its player, unit and row");
	g_item.quality = items::Quality::Set;
	Check(read() == grail::NoticeRead::Ok && seen.quality == 5, "an identified set item counts");
	g_item.quality = items::Quality::Rare;
	Check(read() == grail::NoticeRead::NotTracked, "a rare item does not");
	g_item.quality = items::Quality::Unique;
	g_item.stateFlags = 0;
	Check(read() == grail::NoticeRead::NotTracked, "an item that stays unidentified does not");
	g_item.stateFlags = items::ItemStateIdentified;
	event.side = changes::ItemSide::Client;
	Check(read() == grail::NoticeRead::NotTracked, "a client's notice does not");
	event.side = changes::ItemSide::Host;
	event.player = D2RL::InvalidUnitHandle;
	Check(read() == grail::NoticeRead::NoPlayer, "a notice without a player credits nobody");
	event.player = PlayerHandle;
	g_playerType = D2RL::Lifecycle::UnitType::Monster;
	Check(read() == grail::NoticeRead::NoPlayer, "nor does one from a monster");
	event.item = 99;
	Check(read() == grail::NoticeRead::NoItem, "an unreadable item is reported");

	// One credit per drop, however many notices come
	grail::Ledger ledger;
	grail::Roster roster;
	roster.add({7, 1, grail::solo, 100});
	roster.add({8, 2, grail::solo, 100});
	const grail::Item item {40, 7, 120, 0x1000};
	Check(ledger.dropped(1, item, 100, roster) == grail::DropResult::Registered, "a drop is registered");
	const auto first = ledger.identified(1, item, 7, roster);
	Check(first.result == grail::IdentifyResult::Eligible && first.recipients.count == 1 && first.recipients.players[0].id == 7,
	      "the player who identified it is credited, a player outside the party is not");
	Check(ledger.identified(1, item, 7, roster).recipients.count == 0, "a second notice before the save credits nobody");
	Check(ledger.confirmed(1, item, roster.players[0]) && ledger.identified(1, item, 7, roster).recipients.count == 0,
	      "nor does one after it");
	Check(ledger.identified(1, {41, 7, 120, 0x1000}, 7, roster).result == grail::IdentifyResult::MissingDrop,
	      "an item that did not drop in this game credits nobody");

	g_interactions.serviceSize = D2RL::ItemInteractionServiceItemChangeFieldEnd - 1;
	Check(grail::ListenForIdentify(&g_plugin, &services, callback) != nullptr, "an older loader service is refused with a reason");
	std::printf("%d failure(s)\n", g_failures);
	return g_failures == 0 ? 0 : 1;
}
