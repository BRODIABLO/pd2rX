// The loss listener of item/ammo_wear.cpp (BRODIABLO/Diablo#1406): ammo and throws always kept, one weapon loss in two
// stopped, armor left alone, a throwing stack kept and refilled when its durability runs out, and the reason logged when
// the loader has no such listener.
#include "../core-rules/item/ammo_wear.cpp"

#include <cstring>
#include <string>

namespace {

int g_failures = 0;

void Check(bool ok, const char* what) {
	std::printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
	g_failures += ok ? 0 : 1;
}

namespace items = D2RL::Items;
namespace units = D2RL::Units;
using Event = D2RL::ItemInteractions::DurabilityLossEvent;
using Kind = D2RL::ItemInteractions::DurabilityLossKind;

constexpr D2RL::UnitHandle ItemHandle = 11, OwnerHandle = 22;

// The world the fake services and game calls read and write
bool g_weapon = true, g_stackable = false, g_rollFails = false;
int32_t g_quantity = 0, g_maximum = 250;
uint32_t g_ownerType = 0, g_rolls = 0;
uint32_t g_itemUnit[4] = {4}, g_ownerUnit[4] = {0};
int32_t g_setValue = -1, g_sentValue = -1;
int g_client = 0;
D2RL::ItemInteractions::DurabilityLossCallback g_callback = nullptr;
std::string g_log;

D2RL::ItemService g_itemService {};
D2RL::UnitService g_unitService {};
D2RL::ItemInteractionService g_lossService {};

auto Find(const D2RL::PluginContext*, D2RL::ServiceId id, uint32_t, const void** service) noexcept -> D2RL::ServiceQueryResult {
	*service = id == D2RL::ItemService::Id   ? static_cast<const void*>(&g_itemService)
	           : id == D2RL::UnitService::Id ? static_cast<const void*>(&g_unitService)
	                                         : static_cast<const void*>(&g_lossService);
	return D2RL::ServiceQueryResult::Success;
}

void Log(const D2RL::PluginContext*, const char* line) noexcept {
	g_log += line;
	g_log += '\n';
}

const D2RL::PluginApi g_api {.apiSize = D2RL::PluginApiSize, .logInfo = Log, .logWarn = Log, .logError = Log, .queryService = Find};
const D2RL::PluginContext g_plugin {.contextSize = D2RL::PluginContextSize, .api = &g_api};

void FakeServices() {
	g_itemService.serviceSize = D2RL::ItemServiceUnitReadsFieldEnd;
	g_itemService.serviceVersion = D2RL::ItemService::AbiVersion;
	g_itemService.isItemOfType = [](const D2RL::PluginContext*, D2RL::UnitHandle item, D2RL::Inventory::ItemTypeFourCC, bool* is) noexcept {
		*is = g_weapon;
		return item == ItemHandle ? items::Result::Success : items::Result::NotFound;
	};
	g_itemService.getItemInfoForUnit = [](const D2RL::PluginContext*, D2RL::UnitHandle, items::ItemInfo* info) noexcept {
		info->traits = items::ItemTraitUsesDurability | (g_stackable ? items::ItemTraitStackable : 0);
		info->maximumDurability = g_maximum;
		return items::Result::Success;
	};
	g_unitService.serviceSize = D2RL::UnitServiceWithNativeUnitFieldEnd;
	g_unitService.serviceVersion = D2RL::UnitService::AbiVersion;
	g_unitService.rollUnitRandom = [](const D2RL::PluginContext*, D2RL::UnitHandle unit, uint32_t range, uint32_t* value) noexcept {
		if (g_rollFails || unit != OwnerHandle) {
			return units::Result::Unavailable;
		}
		*value = g_rolls++ % range;
		return units::Result::Success;
	};
	g_unitService.withNativeUnit = [](const D2RL::PluginContext* context, D2RL::UnitHandle unit, units::NativeUnitCallback callback, void* data) noexcept {
		g_ownerUnit[0] = g_ownerType;
		callback(context, nullptr, reinterpret_cast<D2RL::Native::Unit*>(unit == ItemHandle ? g_itemUnit : g_ownerUnit), data);
		return units::Result::Success;
	};
	g_lossService.serviceVersion = D2RL::ItemInteractionService::AbiVersion;
	g_lossService.registerDurabilityLossListener = [](const D2RL::PluginContext*, const D2RL::ItemInteractions::DurabilityLossListener* listener,
	                                                  D2RL::ItemInteractions::ListenerHandle* handle) noexcept {
		g_callback = listener->callback;
		*handle = 1;
		return D2RL::ItemInteractions::Result::Success;
	};
}

void FakeGameCalls() {
	ammowear::g_native = {
		.fullStat = [](d2r::Unit*, uint32_t, uint32_t) noexcept { return g_quantity; },
		.setStat = [](d2r::Unit*, uint32_t stat, int32_t value, uint32_t) noexcept { g_setValue = stat == 72 ? value : -2; },
		.client = [](d2r::Unit*) noexcept -> void* { return &g_client; },
		.sendStat = [](void* client, d2r::Unit*, int32_t, uint32_t stat, int32_t value, uint32_t) noexcept {
			g_sentValue = client == &g_client && stat == 72 ? value : -2;
		}};
	ammowear::g_keepStacks = true;
}

auto Raise(Kind kind, uint32_t current, uint32_t amount = 1) -> uint32_t {
	Event event {.structSize = D2RL::ItemInteractions::DurabilityLossEventSize, .item = ItemHandle, .owner = OwnerHandle,
	             .kind = kind, .amount = amount, .current = current};
	g_callback(&g_plugin, &event, nullptr);
	return event.amount;
}

auto Install(uint32_t lossServiceSize) -> pd2r::ItemReport {
	static char text[400];
	text[0] = 0;
	g_log.clear();
	g_callback = nullptr;
	g_lossService.serviceSize = lossServiceSize;
	pd2r::ItemReport report {text, sizeof(text)};
	ammowear::Install(&g_plugin, report);
	return report;
}

}  // namespace

int main() {
	FakeServices();
	plog::Init(&g_plugin, "core-rules");

	const pd2r::ItemReport old = Install(D2RL::ItemInteractionServiceDurabilityLossFieldEnd - 8);
	Check(old.installed == 0 && old.total == 3 && g_callback == nullptr, "a loader without the listener installs nothing");
	Check(g_log.find("ammo wear: off, this loader has no durability loss listener") != std::string::npos, "and the log says why");

	const pd2r::ItemReport partial = Install(D2RL::ItemInteractionServiceDurabilityLossFieldEnd);
	Check(partial.installed == 2 && g_callback != nullptr, "without the game's stat calls only the throwing stack rule is off");
	Check(std::strstr(partial.text, "throwing quantity FAILED") != nullptr, "and the report names it");
	FakeGameCalls();

	Check(Raise(Kind::Quantity, 1) == 0 && Raise(Kind::Quantity, 350) == 0, "arrows, bolts and throws are never used up");

	int lost = 0;
	for (int i = 0; i < 1000; ++i) {
		lost += static_cast<int>(Raise(Kind::Durability, 100));
	}
	Check(lost == 500, "one weapon loss in two is stopped");
	g_rollFails = true;
	Check(Raise(Kind::Durability, 100) == 1, "a refused roll keeps the game's own loss");

	g_weapon = false;
	lost = 0;
	const uint32_t rollsBefore = g_rolls;
	g_rollFails = false;
	for (int i = 0; i < 100; ++i) {
		lost += static_cast<int>(Raise(Kind::Durability, 1));
	}
	Check(lost == 100 && g_rolls == rollsBefore, "armor keeps every loss and spends no roll");
	Check(g_setValue == -1, "nothing was refilled so far");

	g_weapon = true;
	g_rollFails = true;  // every loss reaches the stack rule
	g_quantity = 2;
	Check(Raise(Kind::Durability, 1) == 1, "a weapon that does not stack still breaks (a gem in it has a quantity)");
	g_stackable = true;
	Check(Raise(Kind::Durability, 2) == 1 && g_setValue == -1, "a throwing stack wears normally before its last point");
	Check(Raise(Kind::Durability, 1) == 0 && g_setValue == 250 && g_sentValue == 250, "on its last point the stack is kept and refilled");
	g_sentValue = -1;
	g_ownerType = 1;
	Check(Raise(Kind::Durability, 1) == 0 && g_sentValue == -1, "a mercenary's stack is refilled with nothing sent");
	g_quantity = 1;
	Check(Raise(Kind::Durability, 1) == 1, "the last item of a stack is used up");

	char line[400];
	ammowear::Counters(line, sizeof(line));
	Check(std::strstr(line, "ammo and throws kept 2,") != nullptr && std::strstr(line, "(stopped 500)") != nullptr &&
	          std::strstr(line, "throwing stacks refilled 2,") != nullptr && std::strstr(line, "armor losses left alone 100,") != nullptr,
	      "the status line counts each case");
	std::printf("%s\n", line);
	return g_failures == 0 ? 0 : 1;
}
