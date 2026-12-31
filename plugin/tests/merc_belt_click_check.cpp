// BRODIABLO/Diablo#2024: where Merc Belt's Ctrl + Shift + left click stands among the input listeners. The stash page grid
// draws its search list over the stash and its pointer listener (INT_MIN + 1) consumes a press there, so a potion behind the
// list stays. A potion nothing covers still goes to the belt. The input service is a fake that runs listeners as D2RLoader
// does: higher priority first, and a consumed event goes no further.
#include "../merc-belt/plugin.cpp"

#include <algorithm>
#include <vector>

namespace {
using D2RL::PluginContext;
constexpr int32_t GridPriority = INT32_MIN + 1;  // the grid's source is in BRODIABLO/Diablo plugin-dev/stash-page-grid

std::vector<input::InputListenerRegistration> g_listeners;
bool g_covered = false;  // the pointer is on the grid's search list
unsigned g_sent = 0;     // potions Merc Belt asked the game thread to move

auto __cdecl GridClick(const PluginContext*, input::InputEvent*, void*) noexcept -> input::InputEventResult {
	return g_covered ? input::InputEventResult::Consume : input::InputEventResult::Native;
}

auto Register(const PluginContext*, const input::InputListenerRegistration* listener, input::ListenerHandle*) noexcept -> input::Result {
	g_listeners.push_back(*listener);
	return input::Result::Success;
}

// Ctrl + Shift + left click: true when a listener consumed it
bool Click() {
	input::InputEvent event {};
	event.structSize = input::InputEventSize;
	event.kind = input::InputEventKind::Down;
	event.device = input::InputDevice::Mouse;
	event.code = static_cast<uint32_t>(input::MouseButton::Left);
	event.modifiers = 0x05;  // left Shift and left Ctrl
	auto order = g_listeners;
	std::stable_sort(order.begin(), order.end(), [](const auto& a, const auto& b) { return a.priority > b.priority; });
	for (const auto& listener : order) {
		if (listener.callback(g_context, &event, listener.userData) == input::InputEventResult::Consume) return true;
	}
	return false;
}
}  // namespace

int main() {
	static D2RL::InputService inputs {};
	inputs.serviceSize = sizeof(inputs);
	inputs.serviceVersion = D2RL::InputService::AbiVersion;
	inputs.registerInputListener = Register;
	static D2RL::PluginApi api {.apiSize = sizeof(D2RL::PluginApi)};
	api.queryService = [](const PluginContext*, D2RL::ServiceId id, uint32_t, const void** service) noexcept {
		if (id != D2RL::ServiceId::Input) return D2RL::ServiceQueryResult::Unavailable;
		*service = &inputs;
		return D2RL::ServiceQueryResult::Success;
	};
	static PluginContext context {.contextSize = sizeof(PluginContext), .api = &api};
	g_context = &context;

	static D2RL::WidgetService widgetService {};
	widgetService.getUiFocus = [](const PluginContext*, widgets::UiFocus* focus) noexcept {
		focus->hovered.flags = widgets::FocusItemSlot;
		focus->hovered.item = static_cast<D2RL::UnitHandle>(5);
		focus->hovered.place.container = items::ItemContainer::SharedStash;
		return widgets::Result::Success;
	};
	static D2RL::ItemService itemService {};
	itemService.getItemInfoForUnit = [](const PluginContext*, D2RL::UnitHandle, items::ItemInfo* info) noexcept {
		info->code = items::MakeItemCode('h', 'p', '5', ' ');
		info->runtimeId = 9;
		return items::Result::Success;
	};
	static D2RL::UnitService unitService {};
	unitService.getSessionInfo = [](const PluginContext*, units::SessionInfo* session) noexcept {
		session->role = units::SessionRole::SinglePlayer;
		return units::Result::Success;
	};
	static D2RL::InventoryService inventory {};
	inventory.getLocalPlayer = [](const PluginContext*, D2RL::PlayerHandle*) noexcept { return inv::Result::Success; };
	inventory.getCursorItem = [](const PluginContext*, D2RL::PlayerHandle, D2RL::UnitHandle*) noexcept { return inv::Result::NotFound; };
	static D2RL::ThreadService threads {};
	threads.runOnGameThread = [](const PluginContext*, D2RL::Threads::Callback, void*) noexcept {
		++g_sent;
		return D2RL::Threads::Result::Success;
	};
	g_widgets = &widgetService;
	g_items = &itemService;
	g_units = &unitService;
	g_inventory = &inventory;
	g_threads = &threads;
	g_clientPlace = [](uint16_t, uint16_t, uint8_t, void*, void*) noexcept {};
	g_life = 100;  // a living mercenary

	ListenForClick();
	const input::InputListenerRegistration grid {.structSize = input::InputListenerRegistrationSize, .priority = GridPriority,
	                                             .stage = input::InputStage::First, .callback = GridClick};
	g_listeners.push_back(grid);
	if (g_listeners.size() != 2) {
		std::printf("FAILED: Merc Belt registered no click listener\n");
		return 1;
	}

	g_covered = true;
	if (!Click() || g_sent != 0) {
		std::printf("FAILED: a click on the search list moved the potion behind it (%u)\n", g_sent);
		return 2;
	}
	g_covered = false;
	if (!Click() || g_sent != 1) {
		std::printf("FAILED: an uncovered potion did not go to the belt (%u)\n", g_sent);
		return 3;
	}
	return 0;
}
