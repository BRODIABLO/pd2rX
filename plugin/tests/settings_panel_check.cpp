// Exercise a the filter reopen through the same message and frame callbacks as the game (#3115).
#define MODKIT_PLUGIN_NAME "aa-settings-host"
#define MODKIT_PLUGIN_VERSION "0.0.0"
#include "../settings-host/plugin.cpp"

#include <array>

namespace {

struct Sent {
	std::string target, command;
};
Sent g_sent[std::size(settings_rows::Dropdowns)];  // what D2R sends on a pick of each dropdown: the message set on it
constexpr D2RL::Widgets::WidgetHandle FirstDropdown = 10;  // the handle of Dropdowns[0]
std::vector<int32_t> g_applied;           // the owner's calls

// Every dropdown row of the host (BRODIABLO/Diablo#1801): D2R sends the message on each pick, with an index payload the SDK
// shows as no text. The host must take all of them, a repeated one too: D2R's own handling of a command that reads a text
// stops the game.
auto CheckPicks(size_t which, uint8_t* widget) -> bool {
	using Action = D2RL::SharedEvents::UiMessageAction;
	const settings_rows::Dropdown& d = settings_rows::Dropdowns[which];
	const Sent& message = g_sent[which];
	g_rows.clear();
	g_applied.clear();
	Row& row = g_rows.emplace_back();
	row.name = d.row;
	row.dropdown = true;
	row.options.assign(d.labels, d.labels + d.count);
	row.onIndex = [](int32_t value, void*) noexcept { g_applied.push_back(value); };
	const auto count = static_cast<int32_t>(d.count);
	std::memcpy(widget + DropdownCount, &count, sizeof(count));
	Dirty();
	g_sent[which] = {};
	g_frames = WatchFrames - 1;
	OnFrame(nullptr, nullptr, nullptr);
	if (message.target != "aa-settings-host" || message.command != d.row) {
		std::printf("FAIL: %s: an open panel's dropdown sends \"%s:%s\"\n", d.row, message.target.c_str(), message.command.c_str());
		return false;
	}
	std::vector<int32_t> expected;
	int32_t shown = 0;
	for (const int32_t pick : {0, count - 1, count - 1, 0, 1, 1, 1, 0}) {
		std::memcpy(widget + DropdownSelected, &pick, sizeof(pick));  // D2R writes the state, then sends the message
		D2RL::SharedEvents::UiMessageEvent sent {};
		sent.target = message.target.c_str();
		sent.command = message.command.c_str();
		if (OnUiMessage(nullptr, &sent, nullptr) != Action::Consume) {
			std::printf("FAIL: %s: picking state %d reached D2R\n", d.row, pick);
			return false;
		}
		if (pick != shown) {
			expected.push_back(pick);
		}
		shown = pick;
		if (g_applied != expected || row.index != pick) {
			std::printf("FAIL: %s: picking state %d gave its owner %zu calls, expected %zu\n", d.row, pick, g_applied.size(),
			            expected.size());
			return false;
		}
	}
	return true;
}

}  // namespace

int main() {
	using Action = D2RL::SharedEvents::UiMessageAction;
	using WidgetResult = D2RL::Widgets::Result;
	const D2RL::WidgetService widgets {.findPanel = [](const D2RL::PluginContext*, const char* name,
	                                                  D2RL::Widgets::WidgetHandle* handle) noexcept {
		if (std::strcmp(name, settings_rows::PausePanel) == 0) {
			return WidgetResult::NotFound;
		}
		*handle = 1;  // the SDK keeps the same path handle across a native layout reload
		return WidgetResult::Success;
	}, .findWidget = [](const D2RL::PluginContext*, D2RL::Widgets::WidgetHandle, const char* name,
	                    D2RL::Widgets::WidgetHandle* handle) noexcept {
		for (size_t i = 0; i < std::size(settings_rows::Dropdowns); ++i) {
			if (std::strcmp(name, settings_rows::Dropdowns[i].widget) == 0) {
				*handle = FirstDropdown + i;
				return WidgetResult::Success;
			}
		}
		return WidgetResult::NotFound;
	}, .setDropdownUpdateMessage = [](const D2RL::PluginContext*, D2RL::Widgets::WidgetHandle handle,
	                                  const char* target, const char* command) noexcept {
		g_sent[handle - FirstDropdown] = {target, command};
		return WidgetResult::Success;
	}};
	const D2RL::PanelService panels {.openPanel = [](const D2RL::PluginContext*, D2RL::Panels::RegistrationHandle) noexcept {
		return D2RL::Panels::Result::Success;
	}};
	g_widgets = &widgets;
	g_panels = &panels;
	g_native = g_yield = true;
	g_filterRows = 1;
	LootConfig.address = reinterpret_cast<uint64_t>(+[]() noexcept -> uint8_t* { return nullptr; });
	alignas(int32_t) static std::array<uint8_t, DropdownSelected + sizeof(int32_t)> widget {};
	FetchPanel.address = reinterpret_cast<uint64_t>(+[](const char*) noexcept -> void* { return widget.data(); });
	FindChild.address = reinterpret_cast<uint64_t>(+[](void* panel, const char*) noexcept -> void* { return panel; });
	DropdownSelect.address = reinterpret_cast<uint64_t>(+[](void* native, int32_t state) noexcept {
		std::memcpy(static_cast<uint8_t*>(native) + DropdownSelected, &state, sizeof(state));
	});
	int32_t count = static_cast<int32_t>(std::size(settings_rows::LootFilterLabels));
	std::memcpy(widget.data() + DropdownCount, &count, sizeof(count));
	Row& row = g_rows.emplace_back();
	row.name = settings_rows::Dropdowns[0].row;
	row.dropdown = true;
	row.options.assign(std::begin(settings_rows::LootFilterLabels), std::end(settings_rows::LootFilterLabels));
	row.refreshIndex = [](void* ownerIndex) noexcept { return *static_cast<int32_t*>(ownerIndex); };
	int32_t active = 2;
	row.userData = &active;

	D2RL::SharedEvents::UiMessageEvent open {};
	open.target = "PausePanelMessage";
	open.command = "OpenLootFilter";
	if (OnUiMessage(nullptr, &open, nullptr) != Action::Consume) {
		return 1;
	}
	OnFrame(nullptr, nullptr, nullptr);
	if (row.shown != active) {
		std::puts("FAIL: first open did not show the active profile");
		return 1;
	}

	active = 3;
	const int32_t off = 0;
	std::memcpy(widget.data() + DropdownSelected, &off, sizeof(off));
	g_frames = WatchFrames - 1;  // an open request can land on a regular sync frame
	if (OnUiMessage(nullptr, &open, nullptr) != Action::Consume) {
		return 1;
	}
	OnFrame(nullptr, nullptr, nullptr);
	int32_t shown {};
	std::memcpy(&shown, widget.data() + DropdownSelected, sizeof(shown));
	if (shown != active || row.shown != active) {
		std::printf("FAIL: reopening showed %d, expected %d\n", shown, active);
		return 1;
	}
	++active;
	OnFrame(nullptr, nullptr, nullptr);
	if (row.shown != shown) {
		std::puts("FAIL: the open request was processed again on the next frame");
		return 1;
	}
	for (size_t i = 0; i < std::size(settings_rows::Dropdowns); ++i) {
		if (!CheckPicks(i, widget.data())) {
			return 1;
		}
	}
	std::puts("PASS: every dropdown pick, repeated or not, stays with the host");
	std::puts("PASS: reopening restores the active profile on a reset widget");
}
