// The one-press deposit's gold (BRODIABLO/Diablo#1705): how much the personal stash and each shared tab get, as D2R's stash gold command (0x27).
#include "../core-ui/stash_affinity_parts/gold_deposit.cpp"

#include <array>
#include <cstdio>
#include <cstring>
#include <vector>

namespace {

using namespace stash_affinity::detail;
using namespace D2RL;
namespace cc = D2RL::ClientCommands;

int g_failures = 0;
void Check(bool ok, const char* what) {
	std::printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
	g_failures += ok ? 0 : 1;
}

// D2R's list node of one stash page: owner id +0, remove-only +8, active +9, advanced stash +0xa, next +0x10
struct Node {
	alignas(8) std::array<uint8_t, 0x18> bytes {};
};
constexpr uint32_t Me = 7, FirstTab = 100;
std::vector<Node> g_nodes;
std::vector<int32_t> g_bank;  // by tab owner id - FirstTab
alignas(8) std::array<uint8_t, 0x70> g_inventoryBytes {};
int32_t g_carried = 0, g_personal = 2500000;  // the personal stash starts full
uint32_t g_unreadable = 0;
bool g_sendFails = false;

struct Sent {
	uint32_t tab;
	int32_t amount;
	uint32_t bank, carried;
	bool operator==(const Sent&) const = default;
};
std::vector<Sent> g_sentGold;

auto InventoryOf(void*, const char*, int) noexcept -> const uint8_t* { return g_inventoryBytes.data(); }

// `advanced` pages come first, as a page list may hold them anywhere
void Pages(std::vector<int32_t> banks, uint32_t advanced = 1) {
	g_bank = std::move(banks);
	g_nodes.assign(g_bank.size() + advanced, {});
	for (size_t i = 0; i < g_nodes.size(); ++i) {
		const bool special = i < advanced;
		const uint32_t id = special ? 50 + static_cast<uint32_t>(i) : FirstTab + static_cast<uint32_t>(i - advanced);
		std::memcpy(g_nodes[i].bytes.data(), &id, sizeof(id));
		g_nodes[i].bytes[9] = 1;
		g_nodes[i].bytes[0x0a] = special ? 1 : 0;
		const uint8_t* next = i + 1 < g_nodes.size() ? g_nodes[i + 1].bytes.data() : nullptr;
		std::memcpy(g_nodes[i].bytes.data() + 0x10, &next, sizeof(next));
	}
	const uint32_t magic = 0x1020304;
	const uint8_t* first = g_nodes.data()->bytes.data();
	std::memcpy(g_inventoryBytes.data(), &magic, sizeof(magic));
	std::memcpy(g_inventoryBytes.data() + 0x68, &first, sizeof(first));
}

auto Press(int32_t carried) -> std::vector<Sent> {
	g_carried = carried;
	g_sentGold.clear();
	const bool sent = DepositGold();
	Check(sent == !g_sentGold.empty(), "the answer says whether gold was sent");
	return g_sentGold;
}

}  // namespace

int main() {
	d2r::sig::UnitInventory.address = reinterpret_cast<decltype(d2r::sig::UnitInventory.address)>(&InventoryOf);
	d2r::sig::UnitInventory.state = sigscan::State::Ok;

	static UnitService units {.serviceSize = sizeof(UnitService), .serviceVersion = UnitService::AbiVersion};
	units.getLocalPlayer = [](const PluginContext*, UnitHandle* unit) noexcept {
		*unit = Me;
		return Units::Result::Success;
	};
	units.handleFromIdentity = [](const PluginContext*, const Lifecycle::UnitIdentity* who, UnitHandle* unit) noexcept {
		if (who->type != Lifecycle::UnitType::Player || who->id == g_unreadable) return Units::Result::NotFound;
		*unit = who->id;
		return Units::Result::Success;
	};
	units.getUnitInfo = [](const PluginContext*, UnitHandle unit, Units::UnitInfo* info) noexcept {
		info->identity.id = unit;
		return Units::Result::Success;
	};
	units.withNativeUnit = [](const PluginContext* ctx, UnitHandle, Units::NativeUnitCallback callback, void* user) noexcept {
		callback(ctx, nullptr, nullptr, user);
		return Units::Result::Success;
	};
	static StatService stats {.serviceSize = sizeof(StatService), .serviceVersion = StatService::AbiVersion};
	stats.readStat = [](const PluginContext*, UnitHandle unit, uint32_t stat, uint32_t, Stats::ValueKind, int32_t* value) noexcept {
		if (unit == Me && stat == 14) *value = g_carried;
		else if (unit == Me && stat == 15) *value = g_personal;
		else if (unit >= FirstTab && unit - FirstTab < g_bank.size() && stat == 15) *value = g_bank[unit - FirstTab];
		else return Stats::Result::NotFound;
		return Stats::Result::Success;
	};
	static PluginApi api {.apiSize = PluginApiSize};
	api.queryService = [](const PluginContext*, ServiceId id, uint32_t, const void** found) noexcept {
		*found = id == UnitService::Id ? static_cast<const void*>(&units) : id == StatService::Id ? &stats : nullptr;
		return *found != nullptr ? ServiceQueryResult::Success : ServiceQueryResult::Unavailable;
	};
	static const PluginContext context {.contextSize = PluginContextSize, .api = &api};
	g_context = &context;
	static InventoryService inventory {.serviceSize = sizeof(InventoryService), .serviceVersion = InventoryService::AbiVersion};
	inventory.getGoldLimits = [](const PluginContext*, UnitHandle, Inventory::GoldLimits* limits) noexcept {
		limits->carried = 5000000;
		limits->personalStash = 2500000;
		limits->sharedStashTab = 25000000;
		return Inventory::Result::Success;
	};
	g_inventory = &inventory;
	static NetworkService network {.serviceSize = sizeof(NetworkService), .serviceVersion = NetworkService::AbiVersion};
	network.sendClientCommand = [](const PluginContext*, const uint8_t* bytes, uint32_t size) noexcept {
		cc::BankGoldCommand c {};
		if (g_sendFails || size != sizeof(c) || bytes[0] != 0x27) return Network::Result::Dropped;
		std::memcpy(&c, bytes, sizeof(c));
		// a deposit is the complement of amount - 1
		g_sentGold.push_back({c.stashId, static_cast<int32_t>(~c.amount) + 1, c.bankGold, c.carriedGold});
		return Network::Result::Success;
	};
	g_network = &network;

	using All = std::vector<Sent>;
	g_personal = 0;
	Pages({0, 0});
	Check(Press(2500000) == All {{Me, 2500000, 0, 2500000}}, "the personal stash comes first and takes all it can");
	g_personal = 2000000;
	Check(Press(3000000) == All {{Me, 500000, 2000000, 3000000}, {100, 2500000, 0, 2500000}},
	      "a full personal stash passes the rest on to the first shared tab");
	g_personal = -1;
	Check(Press(500).empty(), "a personal stash that cannot be read stops the deposit");
	g_personal = 2500000;
	Pages({0, 0, 0});
	Check(Press(0).empty(), "no gold: nothing is sent");
	Check(Press(1) == All {{100, 1, 0, 1}}, "one gold");
	Check(Press(5000000) == All {{100, 5000000, 0, 5000000}}, "all the carried gold goes to the first shared tab when the personal stash is full");
	Pages({24000000, 10, 0});
	Check(Press(3000000) == All {{100, 1000000, 24000000, 3000000}, {101, 2000000, 10, 2000000}}, "a full first tab passes the rest on");
	Pages({25000000, 0});
	Check(Press(500) == All {{101, 500, 0, 500}}, "a full tab is skipped");
	Pages({26000000, 25000000});
	Check(Press(500).empty(), "no room anywhere: the gold stays");
	Pages({24999900});
	Check(Press(500) == All {{100, 100, 24999900, 500}}, "the last tab takes what fits");

	Pages(std::vector<int32_t>(22, 25000000));
	g_bank[15] = g_bank[19] = g_bank[21] = 0;
	Check(Press(500).empty(), "the Maps, Bossing and map storage pages get no gold");
	g_bank[14] = 0;
	Check(Press(500) == All {{114, 500, 0, 500}}, "the last plain tab does");

	Pages({0, 0});
	g_nodes[1].bytes[8] = 1;
	Check(Press(500) == All {{101, 500, 0, 500}}, "a tab that only gives items back is skipped");
	Pages({0, 0});
	g_nodes[1].bytes[9] = 0;
	Check(Press(500) == All {{101, 500, 0, 500}}, "an inactive tab is skipped");
	Pages({0, 0});
	g_unreadable = 100;
	Check(Press(500).empty(), "a tab that cannot be read stops the deposit");
	g_unreadable = 0;
	g_sendFails = true;
	Check(Press(500).empty(), "a refused send reports nothing");
	g_sendFails = false;
	g_inventoryBytes[0] = 0;
	Check(Press(500).empty(), "no player inventory: nothing is sent");

	std::printf("%d failures\n", g_failures);
	return g_failures == 0 ? 0 : 1;
}
