// The Grail's read of D2RLoader's "item identified" notice (common/grail_identify.h, BRODIABLO/Diablo#1419) and its ledger:
// host notices of an identified unique or set item only, one listener for one kind and side, and one credit per drop.
#include "grail_identify.h"
#include "maps/discovery_rules.h"
#include "runeword_row.h"

#include <cstdio>

namespace {

namespace changes = D2RL::ItemInteractions;
namespace items = D2RL::Items;
namespace units = D2RL::Units;
namespace runeword = pd2::runeword;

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
	Check(g_listener.kindMask == (1U << 11U | 1U << 9U | 1U) && g_listener.sideMask == 1U,
	      "it asks for the host's created, socketed and identified notices only");

	g_item = {.structSize = items::ItemInfoSize, .runtimeId = 40, .quality = items::Quality::Unique, .qualityRecordId = 120, .generationSeed = 2796687909,
	          .itemSeed = 5, .stateFlags = items::ItemStateIdentified};
	changes::ItemChangeEvent event {.structSize = changes::ItemChangeEventSize, .side = changes::ItemSide::Host,
	                                .kind = changes::ItemChangeKind::Identified, .item = ItemHandle, .player = PlayerHandle};
	grail::IdentifiedItem seen {};
	const auto read = [&] { return grail::ReadNotice(&g_plugin, services, event, &seen); };
	Check(read() == grail::NoticeRead::Ok && seen.player == 7 && seen.item.item == 40 && seen.item.quality == 7 && seen.item.record == 120 &&
	          seen.item.generationSeed == 2796687909,
	      "an identified unique gives its player, unit, row and generation seed");
	g_item.quality = items::Quality::Set;
	Check(read() == grail::NoticeRead::Ok && seen.item.quality == 5, "an identified set item counts");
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

	// Gamble offers: only what a vendor made for a gamble, of unique or set quality
	event = {.structSize = changes::ItemChangeEventSize, .side = changes::ItemSide::Host, .kind = changes::ItemChangeKind::Created, .item = ItemHandle};
	g_item.quality = items::Quality::Unique;
	const auto stock = [&](changes::ItemSource source) {
		event.source = source;
		grail::ReadItem offer {};
		return grail::IsGambleOffer(&g_plugin, services, event, &offer);
	};
	Check(stock(changes::ItemSource::Gamble), "a unique made for a gamble is an offer");
	Check(!stock(changes::ItemSource::Monster) && !stock(changes::ItemSource::Object) && !stock(changes::ItemSource::Cube) &&
	          !stock(changes::ItemSource::Quest) && !stock(changes::ItemSource::Plugin) && !stock(changes::ItemSource::Other) &&
	          !stock(changes::ItemSource::None) && !stock(changes::ItemSource::Vendor),
	      "a drop, a Cube result, a quest reward, a console item and plain stock are not");
	g_item.quality = items::Quality::Rare;
	Check(!stock(changes::ItemSource::Gamble), "a gambled rare item is not");
	g_item.quality = items::Quality::Set;
	event.kind = changes::ItemChangeKind::Sold;
	Check(!stock(changes::ItemSource::Gamble), "a sale is not");

	// A Runeword: one Socketed notice per rune, and only the last shows it finished
	grail::RunewordNotice made {};
	const auto runeword = [&] { return grail::ReadRuneword(&g_plugin, services, event, &made); };
	g_playerType = D2RL::Lifecycle::UnitType::Player;
	g_item = {.runtimeId = 67, .quality = items::Quality::Normal, .qualityRecordId = -1, .nativeFlags = 0x00082810};
	event = {.side = changes::ItemSide::Host, .kind = changes::ItemChangeKind::Socketed, .item = 99, .player = PlayerHandle, .otherItem = ItemHandle};
	Check(runeword() == grail::NoticeRead::NotTracked, "a rune before the last makes no Runeword");
	g_item.nativeFlags |= items::ItemFlagRuneword;
	Check(runeword() == grail::NoticeRead::Ok && made.maker == 7 && made.item == 67, "the last rune names its maker and the item");
	event.player = D2RL::InvalidUnitHandle;
	Check(runeword() == grail::NoticeRead::NotTracked, "a Runeword that no player made credits nobody");
	event.player = 23;
	Check(runeword() == grail::NoticeRead::NoPlayer, "nor does one whose maker cannot be read");
	event.player = PlayerHandle;
	g_playerType = D2RL::Lifecycle::UnitType::Monster;
	Check(runeword() == grail::NoticeRead::NoPlayer, "nor one that a monster made");
	g_playerType = D2RL::Lifecycle::UnitType::Player;
	event.side = changes::ItemSide::Client;
	Check(runeword() == grail::NoticeRead::NotTracked, "a client's notice is not used");
	event.side = changes::ItemSide::Host;
	event.kind = changes::ItemChangeKind::Moved;
	Check(runeword() == grail::NoticeRead::NotTracked, "a finished Runeword that moves is not made again");
	event.kind = changes::ItemChangeKind::Socketed;
	event.otherItem = 98;
	Check(runeword() == grail::NoticeRead::NoItem, "an unreadable base is reported");
	Check(runeword::RowAt(0x1000, 200, 0x1000 + 131 * runeword::Stride) == 131 && runeword::RowAt(0x1000, 131, 0x1000 + 131 * runeword::Stride) == -1 &&
	          runeword::RowAt(0x1000, 200, 0x1001) == -1 && runeword::RowAt(0x1000, 200, 0) == -1,
	      "a record outside the Runes table is no row");

	// One credit per drop, however many reports come: a notice and a plugin's own report may both name it
	grail::Ledger ledger;
	grail::Roster roster;
	roster.add({7, 1, grail::solo, 100});
	roster.add({8, 2, grail::solo, 100});
	const grail::Item item {40, 7, 120, 0x1000};
	Check(ledger.dropped(1, item, 100, roster) == grail::DropResult::Registered, "a drop is registered");
	const auto first = ledger.identified(1, item, 7, roster);
	Check(first.result == grail::IdentifyResult::Eligible && first.recipients.count == 1 && first.recipients.players[0].id == 7,
	      "the player who identified it is credited, a player outside the party is not");
	Check(ledger.identified(1, item, 7, roster).recipients.count == 0, "a second report before the save credits nobody");
	Check(ledger.confirmed(1, item, roster.players[0]) && ledger.identified(1, item, 7, roster).recipients.count == 0,
	      "nor does one after it");
	Check(ledger.identified(1, {41, 7, 120, 0x1000}, 7, roster).result == grail::IdentifyResult::MissingDrop,
	      "an item that did not drop in this game credits nobody");

	// A purchase credits its buyer alone, once
	grail::Roster party;
	party.add({7, 1, 5, 100});
	party.add({8, 2, 5, 100});
	const grail::Item bought {50, 7, 121, 0x2000};
	Check(ledger.stocked(1, bought), "a vendor's unique is registered");
	Check(ledger.identified(1, bought, 9, party).result == grail::IdentifyResult::RosterRejected, "a buyer who left the game gets nothing");
	const auto purchase = ledger.identified(1, bought, 7, party);
	Check(purchase.recipients.count == 1 && purchase.recipients.players[0].id == 7, "the buyer is credited, the party member is not");
	Check(ledger.identified(1, bought, 7, party).recipients.count == 0, "a second report of the purchase credits nobody");
	Check(ledger.confirmed(1, bought, party.players[0]) && ledger.identified(1, bought, 7, party).recipients.count == 0,
	      "nor does one after the save");
	const grail::Item shared {51, 5, 52, 0x3000};
	Check(ledger.dropped(1, shared, 100, party) == grail::DropResult::Registered && ledger.identified(1, shared, 7, party).recipients.count == 2,
	      "a drop still credits the party");
	const grail::Item reused {53, 7, 121, 0x5000};
	Check(ledger.stocked(1, reused) && ledger.dropped(1, reused, 100, party) == grail::DropResult::Registered &&
	          ledger.identified(1, reused, 7, party).recipients.count == 2,
	      "a drop that reuses an unsold item's identity is a drop");

	// The area unloads: D2R makes a new unit with another ID for the same item (BRODIABLO/Diablo#1938)
	constexpr uint32_t Gull = 0x20726764, seed = 2796687909, otherSeed = 758731250;
	const grail::Item gull {16, 7, 39, seed, Gull}, reloaded {41, 7, 39, seed, Gull}, twin {18, 7, 39, otherSeed, Gull};
	grail::Roster owner;
	owner.add({8, 2, grail::solo, 100});
	owner.add({7, 1, grail::solo, 200});
	Check(ledger.dropped(2, gull, 100, owner) == grail::DropResult::Registered, "the first copy drops");
	Check(ledger.dropped(2, twin, 200, owner) == grail::DropResult::Registered, "a second copy of the unique is another drop");
	Check(ledger.identified(2, reloaded, 7, owner).result == grail::IdentifyResult::RosterRejected,
	      "after the unload the first copy still belongs to those present at its drop, not at the second's");
	const auto after = ledger.identified(2, reloaded, 8, owner);
	Check(after.result == grail::IdentifyResult::Eligible && after.recipients.count == 1 && after.recipients.players[0].id == 8,
	      "an item with a new unit ID after an unload counts");
	Check(ledger.confirmed(2, gull, owner.players[0]) && ledger.identified(2, reloaded, 8, owner).recipients.count == 0,
	      "and counts once, under either unit ID");
	Check(ledger.identified(2, twin, 7, owner).recipients.count == 1, "the second copy keeps its own credit");

	// Another item can get the unit ID of one that is gone
	const grail::Item old {60, 7, 39, 1, Gull}, fresh {60, 7, 39, 2, Gull}, spawned {60, 7, 39, 3, Gull};
	Check(ledger.dropped(2, old, 100, owner) == grail::DropResult::Registered &&
	          ledger.dropped(2, fresh, 100, owner) == grail::DropResult::Registered &&
	          ledger.identified(2, fresh, 8, owner).recipients.count == 1,
	      "a drop with a reused unit ID counts");
	Check(ledger.identified(2, spawned, 8, owner).result == grail::IdentifyResult::MissingDrop,
	      "a spawned item with a reused unit ID does not");
	Check(ledger.identified(2, {60, 7, 40, 1, Gull}, 8, owner).result == grail::IdentifyResult::MissingDrop &&
	          ledger.identified(2, {60, 5, 39, 1, Gull}, 8, owner).result == grail::IdentifyResult::MissingDrop &&
	          ledger.identified(2, {60, 7, 39, 1, Gull + 1}, 8, owner).result == grail::IdentifyResult::MissingDrop,
	      "nor does one that differs in row, quality or base");
	Check(ledger.dropped(2, {61, 7, 39, 1, Gull}, 100, owner) == grail::DropResult::Duplicate, "one item is not registered twice");

	// Carried into another game: the seed is saved with the item, the drop is not
	Check(ledger.identified(3, old, 8, owner).result == grail::IdentifyResult::GameMismatch, "a carried item credits nobody");
	Check(ledger.dropped(3, {70, 7, 41, 9, Gull}, 100, owner) == grail::DropResult::Registered &&
	          ledger.identified(3, old, 8, owner).result == grail::IdentifyResult::MissingDrop,
	      "nor after a drop in the new game");
	const grail::Item sold {71, 5, 53, 12, Gull}, soldLater {72, 5, 53, 12, Gull};
	Check(ledger.stocked(3, sold) && ledger.identified(3, soldLater, 7, owner).recipients.count == 1, "a vendor's item uses the same identity");
	Check(!ledger.stocked(1, {52, 4, 0, 0x4000}), "a magic item is not registered");

	// Reports from pd2rX's own hooks: the client's copy, which the SDK reads there, has quality 1 (BRODIABLO/Diablo#1934)
	static int reads = 0, scheduled = 0;
	static auto scheduling = D2RL::Threads::Result::Success;
	const auto readItem = g_items.getItemInfoForUnit;
	g_items.getItemInfoForUnit = [](const D2RL::PluginContext*, D2RL::UnitHandle, items::ItemInfo*) noexcept {
		++reads;
		return items::Result::NotFound;
	};
	g_units.handleFromNative = [](const D2RL::PluginContext*, const D2RL::Native::Unit* unit, D2RL::UnitHandle* handle) noexcept {
		*handle = reinterpret_cast<uintptr_t>(unit);
		return *handle == 99 ? units::Result::NotFound : units::Result::Success;
	};
	D2RL::ThreadService threads {};
	threads.runOnGameThread = [](const D2RL::PluginContext*, D2RL::Threads::Callback, void*) noexcept {
		++scheduled;
		return scheduling;
	};
	const auto native = [](uintptr_t value) { return reinterpret_cast<const D2RL::Native::Unit*>(value); };
	const D2RL::Threads::Callback later = [](const D2RL::PluginContext*, void*) noexcept {};
	grail::HostReports reports;
	Check(reports.Add(&g_plugin, services, threads, native(ItemHandle), nullptr, later) &&
	          reports.Add(&g_plugin, services, threads, native(ItemHandle), native(PlayerHandle), later) && reads == 0 && scheduled == 1,
	      "a hook's reports wait for the host's update and read nothing before it");
	const auto waiting = reports.Take();
	Check(waiting.size() == 2 && waiting[0].player == D2RL::InvalidUnitHandle && waiting[1].player == PlayerHandle && reports.Take().empty(),
	      "the update gets them once, the sale before the purchase");
	Check(!reports.Add(&g_plugin, services, threads, native(99), nullptr, later) && !reports.Add(&g_plugin, services, threads, nullptr, nullptr, later) &&
	          scheduled == 1,
	      "a unit without a handle is not reported");
	scheduling = D2RL::Threads::Result::Busy;
	Check(!reports.Add(&g_plugin, services, threads, native(ItemHandle), nullptr, later) && reports.Take().empty(), "a refused update keeps no report");
	scheduling = D2RL::Threads::Result::Success;
	Check(reports.Add(&g_plugin, services, threads, native(ItemHandle), nullptr, later) && scheduled == 3, "and the next report asks again");
	g_items.getItemInfoForUnit = readItem;
	grail::IdentifiedItem byPlugin {};
	g_playerType = D2RL::Lifecycle::UnitType::Player;
	g_item = {.runtimeId = 11, .quality = items::Quality::Unique, .qualityRecordId = 92, .stateFlags = items::ItemStateIdentified};
	Check(grail::ReadIdentified(&g_plugin, services, ItemHandle, PlayerHandle, &byPlugin) == grail::NoticeRead::Ok && byPlugin.player == 7 &&
	          byPlugin.item.record == 92,
	      "the host's copy gives the bought item and its buyer");

	g_interactions.serviceSize = D2RL::ItemInteractionServiceItemChangeFieldEnd - 1;
	Check(grail::ListenForIdentify(&g_plugin, &services, callback) != nullptr, "an older loader service is refused with a reason");
	std::printf("%d failure(s)\n", g_failures);
	return g_failures == 0 ? 0 : 1;
}
