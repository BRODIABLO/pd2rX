// Host check of Kadala's Heirloom carry one (BRODIABLO/Diablo#2188) and of the 0x16 wrapper it shares with the Beacon of
// Hope: the real rules over fake SDK services.
//   cmake -S plugin -B plugin/build -A x64 && cmake --build plugin/build --config Release --target heirloom_carry_check
#include "generic/heirloom_carry.h"
#include "ubers/beacon_drop.h"

#include "beacon.h"
#include "log.h"

#include <D2RLPlugin/data_tables.h>
#include <D2RLPlugin/inventory.h>
#include <D2RLPlugin/item.h>
#include <D2RLPlugin/lifecycle_events.h>
#include <D2RLPlugin/network.h>
#include <D2RLPlugin/units.h>
#include <D2RLPlugin/world.h>

#include <cstdio>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

namespace {

namespace items = D2RL::Items;
namespace inv = D2RL::Inventory;
namespace net = D2RL::Network;
namespace units = D2RL::Units;
using C = items::ItemContainer;

constexpr D2RL::PlayerHandle Picker = 5;

D2RL::InventoryService g_inventory {};
D2RL::ItemService g_itemService {};
D2RL::UnitService g_units {};
D2RL::DataTableService g_tables {};
D2RL::WorldService g_world {};
D2RL::LifecycleService g_lifecycle {};
D2RL::NetworkService g_network {};

int g_wraps = 0;
net::ClientCommandWrapper g_onPickup = nullptr;
items::ItemInfo g_ground {};           // the clicked item
std::vector<items::ItemInfo> g_owned;  // what InventoryService lists for the picker
bool g_listFails = false;
int g_passed = 0;  // commands handed to the layer below
int g_badOutcomes = 0;

auto Heirloom(C container = C::Ground) -> items::ItemInfo {
	items::ItemInfo item {};
	item.code = 0x206e6972;  // 'rin '
	item.quality = items::Quality::Unique;
	item.qualityRecordId = HeirloomUniqueId;
	item.container = container;
	return item;
}
auto OtherRing(C container = C::Ground) -> items::ItemInfo {
	items::ItemInfo item = Heirloom(container);
	item.qualityRecordId = 120;  // another unique ring
	return item;
}
auto Beacon(C container = C::Ground) -> items::ItemInfo {
	items::ItemInfo item = OtherRing(container);
	item.code = pd2rx::beacon::Code;
	item.qualityRecordId = pd2rx::beacon::UniqueId;
	return item;
}

// True when the click reached the game; false when a rule dropped the command
auto Click(const items::ItemInfo& ground, D2RL::PlayerHandle picker = Picker) -> bool {
	g_ground = ground;
	const uint8_t bytes[17] = {0x16, 42};
	net::ClientCommandRequest request {};
	request.structSize = net::ClientCommandRequestSize;
	request.opcode = 0x16;
	request.size = sizeof(bytes);
	request.bytes = bytes;
	request.player = picker;
	request.callNext = [](const net::ClientCommandRequest*) noexcept -> int64_t {
		++g_passed;
		return 0;
	};
	const int before = g_passed;
	const auto outcome = g_onPickup(nullptr, &request, nullptr);
	const bool passed = g_passed == before + 1;
	g_badOutcomes += outcome == (passed ? net::ClientCommandOutcome::PassThrough : net::ClientCommandOutcome::Done) ? 0 : 1;
	return passed;
}

auto Find(const D2RL::PluginContext*, D2RL::ServiceId id, uint32_t, const void** service) noexcept -> D2RL::ServiceQueryResult {
	*service = id == D2RL::InventoryService::Id   ? static_cast<const void*>(&g_inventory)
	           : id == D2RL::ItemService::Id      ? static_cast<const void*>(&g_itemService)
	           : id == D2RL::UnitService::Id      ? static_cast<const void*>(&g_units)
	           : id == D2RL::DataTableService::Id ? static_cast<const void*>(&g_tables)
	           : id == D2RL::WorldService::Id     ? static_cast<const void*>(&g_world)
	           : id == D2RL::LifecycleService::Id ? static_cast<const void*>(&g_lifecycle)
	                                              : static_cast<const void*>(&g_network);
	return D2RL::ServiceQueryResult::Success;
}
void Log(const D2RL::PluginContext*, const char*) noexcept {}

const D2RL::PluginApi g_api {.apiSize = D2RL::PluginApiSize, .logInfo = Log, .logWarn = Log, .logError = Log, .queryService = Find};
const D2RL::PluginContext g_plugin {.contextSize = D2RL::PluginContextSize, .api = &g_api};

template <typename Service>
void Serve(Service& service) {
	service.serviceSize = sizeof(Service);
	service.serviceVersion = Service::AbiVersion;
}

void FakeServices() {
	Serve(g_inventory);
	Serve(g_itemService);
	Serve(g_units);
	Serve(g_tables);
	Serve(g_world);
	Serve(g_lifecycle);
	Serve(g_network);
	g_inventory.forEachInventoryItem = [](const D2RL::PluginContext* context, D2RL::PlayerHandle player, const inv::ItemFilter*,
	                                      inv::ItemCallback callback, void* user) noexcept {
		if (g_listFails || player != Picker) {
			return inv::Result::Unavailable;
		}
		for (const items::ItemInfo& item : g_owned) {
			callback(context, &item, user);
		}
		return inv::Result::Success;
	};
	g_units.handleFromIdentity = [](const D2RL::PluginContext*, const D2RL::Lifecycle::UnitIdentity* who, D2RL::UnitHandle* unit) noexcept {
		*unit = who->id;
		return who->type == D2RL::Lifecycle::UnitType::Item ? units::Result::Success : units::Result::NotFound;
	};
	g_itemService.getItemInfoForUnit = [](const D2RL::PluginContext*, D2RL::UnitHandle unit, items::ItemInfo* info) noexcept {
		*info = g_ground;
		return unit == 42 ? items::Result::Success : items::Result::NotFound;
	};
	g_lifecycle.registerMonsterDeathListener = [](const D2RL::PluginContext*, const D2RL::Lifecycle::MonsterDeathListener*,
	                                              D2RL::Lifecycle::ListenerHandle* handle) noexcept {
		*handle = 1;
		return D2RL::Lifecycle::Result::Success;
	};
	// D2RLoader allows one wrapper per plugin and command
	g_network.wrapClientCommand = [](const D2RL::PluginContext*, const net::ClientCommandWrapperRegistration* wrap,
	                                 net::ClientCommandWrapperHandle* handle) noexcept {
		if (wrap->opcode != 0x16 || g_wraps > 0) {
			return net::Result::AlreadyRegistered;
		}
		++g_wraps;
		g_onPickup = wrap->callback;
		*handle = 1;
		return net::Result::Success;
	};
}

// The row a Heirloom records, from the shipped table: the compiled row index, which skips the "Expansion" line
auto TableRow(const char* name) -> int {
	std::ifstream in(PD2RX_EXCEL_DIR "/uniqueitems.txt", std::ios::binary);
	std::string line;
	std::getline(in, line);
	for (int row = 0; std::getline(in, line);) {
		const std::string first = line.substr(0, line.find('\t'));
		if (first == name) {
			return row;
		}
		row += first == "Expansion" ? 0 : 1;
	}
	return -1;
}

}  // namespace

int main() {
	int fail = 0;
	const auto check = [&](const char* name, bool ok) { std::printf("%s  %s\n", ok ? "PASS" : "FAIL", name); fail += ok ? 0 : 1; };
	FakeServices();
	plog::Init(&g_plugin, "core-events");
	char report[200] = "";
	check("the Beacon rule installs", InstallBeaconDrop(&g_plugin, report, sizeof(report)) == 1 && std::strstr(report, "pickup block on"));
	check("the Heirloom rule installs beside it", InstallHeirloomCarry(&g_plugin, report, sizeof(report)) == 1);
	check("with one wrapper of command 0x16 for both", g_wraps == 1 && g_onPickup != nullptr);
	if (g_onPickup == nullptr) {
		return 1;
	}
	check("the table's Nethercrow is the row the rule names", TableRow("Nethercrow") == HeirloomUniqueId);

	check("a first Heirloom is picked up", Click(Heirloom()));
	for (const auto& [where, container] : {std::pair {"equipped", C::Equipment}, {"in the inventory", C::Inventory},
	                                       {"in the Cube", C::Cube}, {"in the personal stash", C::PersonalStash},
	                                       {"on the cursor", C::Cursor}}) {
		g_owned = {OtherRing(C::Equipment), Heirloom(container)};
		const std::string name = std::string("with one ") + where + ", a second stays on the ground";
		check(name.c_str(), !Click(Heirloom()));
	}
	g_owned = {Heirloom(C::Equipment), Heirloom(C::Inventory)};
	check("an owner of two is refused a third", !Click(Heirloom()));
	g_owned = {OtherRing(C::Equipment), Heirloom(C::SharedStash)};
	check("with one in the shared stash, a second stays on the ground", !Click(Heirloom()));
	check("and another unique ring is picked up", Click(OtherRing()));
	g_owned = {Heirloom(C::Equipment)};
	check("another unique ring is picked up", Click(OtherRing()));
	auto set = Heirloom();
	set.quality = items::Quality::Set;
	check("a set item of the same row number is picked up", Click(set));
	check("the Beacon is picked up by a Heirloom owner", Click(Beacon()));
	g_listFails = true;
	check("an unread inventory blocks no pickup", Click(Heirloom()));
	g_listFails = false;
	check("an unknown sender blocks no pickup", Click(Heirloom(), D2RL::InvalidPlayerHandle));
	g_owned = {Beacon(C::Inventory)};
	check("a Beacon holder is still refused a second Beacon", !Click(Beacon()));
	check("and picks up a first Heirloom", Click(Heirloom()));

	char counters[300] = "";
	HeirloomCarryCounters(counters, sizeof(counters));
	check("the status line counts refusals and allowed pickups", std::strstr(counters, "pickups 7 refused, 4 allowed") != nullptr);
	std::printf("%s\n", counters);
	check("every command answered with the outcome of what was done", g_badOutcomes == 0);
	return fail == 0 ? 0 : 1;
}
