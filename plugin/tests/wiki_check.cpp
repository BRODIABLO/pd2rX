// BRODIABLO/Diablo#2066: one wiki page at a time, and Esc or the red X closes them all. The game is a fake panel manager:
// a message goes to the listener first, and opens or closes a panel only when the listener lets it pass.
#include "../core-ui/wiki/wiki.cpp"

#include <set>

namespace {
using D2RL::PluginContext;
namespace w = D2RL::Widgets;
namespace ev = D2RL::SharedEvents;

ev::UiMessageCallback g_listener = nullptr;
std::set<std::string> g_open;       // the panels on screen
std::vector<std::string> g_names;   // a handle is an index + 1
size_t g_most = 0;                  // the most wiki pages open at one time
unsigned g_opens = 0;               // OpenPanel messages D2R acted on
bool g_refuse = false;              // dispatchUiAction fails

void Message(const char* target, const char* command, const char* text) {
	ev::UiMessageEvent event {};
	event.structSize = ev::UiMessageEventSize;
	event.target = target;
	event.command = command;
	event.text = text;
	if (g_listener(nullptr, &event, nullptr) == ev::UiMessageAction::Consume || std::string_view(target) != "PanelManager") return;
	if (std::string_view(command) == "OpenPanel") g_open.insert(text), ++g_opens;
	if (std::string_view(command) == "ClosePanel") g_open.erase(text);
	size_t pages = 0;
	for (const auto& name : g_open) pages += name.starts_with("pd2rx-wiki/");
	g_most = std::max(g_most, pages);
}

void Choose(const char* page) { Message("PanelManager", "OpenPanel", page); }

int g_failed = 0;
void Expect(bool ok, const char* what) {
	if (!ok) std::printf("FAILED: %s\n", what), ++g_failed;
}
using Panels = std::set<std::string>;
}  // namespace

int main() {
	static D2RL::WidgetService widgets {};
	widgets.serviceSize = sizeof(widgets);
	widgets.serviceVersion = D2RL::WidgetService::AbiVersion;
	widgets.findPanel = [](const PluginContext*, const char* name, w::WidgetHandle* handle) noexcept {
		g_names.emplace_back(name);  // D2R keeps closed panels: found, not visible
		*handle = static_cast<w::WidgetHandle>(g_names.size());
		return w::Result::Success;
	};
	widgets.getWidgetState = [](const PluginContext*, w::WidgetHandle handle, w::State* state) noexcept {
		state->visible = g_open.contains(g_names[static_cast<size_t>(handle) - 1]);
		return w::Result::Success;
	};
	widgets.dispatchUiAction = [](const PluginContext*, const w::UiAction* action) noexcept {
		if (g_refuse) return w::Result::Unavailable;
		Message(action->target, action->command, action->text);
		return w::Result::Success;
	};
	static D2RL::SharedEventService events {};
	events.serviceSize = sizeof(events);
	events.serviceVersion = D2RL::SharedEventService::AbiVersion;
	events.registerUiMessageListener = [](const PluginContext*, const ev::UiMessageListener* listener, ev::ListenerHandle*) noexcept {
		g_listener = listener->callback;
		return ev::Result::Success;
	};
	static D2RL::PluginApi api {.apiSize = sizeof(D2RL::PluginApi)};
	api.queryService = [](const PluginContext*, D2RL::ServiceId id, uint32_t, const void** service) noexcept {
		*service = id == D2RL::WidgetService::Id ? static_cast<const void*>(&widgets)
		           : id == D2RL::SharedEventService::Id ? &events : nullptr;
		return *service != nullptr ? D2RL::ServiceQueryResult::Success : D2RL::ServiceQueryResult::Unavailable;
	};
	static PluginContext context {.contextSize = sizeof(PluginContext), .api = &api};
	char report[200] {};
	wiki::Install(&context, report, sizeof(report));
	if (g_listener == nullptr) {
		std::printf("FAILED: no listener (%s)\n", report);
		return 1;
	}

	const char* weapons = "pd2rx-wiki/RWWeapons";
	const char* druid = "pd2rx-wiki/ElementalSkills";
	g_open = {"PauseLayout"};
	Choose(weapons);
	Expect(g_open == Panels {"PauseLayout", weapons}, "the first page did not open over the pause menu");
	Choose(druid);
	Expect(g_open == Panels {"PauseLayout", druid}, "Druid did not replace Weapons");
	Choose(weapons);
	Expect(g_open == Panels {"PauseLayout", weapons}, "Weapons did not come back");
	Expect(g_most == 1, "two pages were open at one time");
	Expect(g_opens == 3, "a page was opened more than once per click");

	Choose(weapons);
	Expect(g_open == Panels {"PauseLayout", weapons} && g_opens == 3, "the open page's own entry did something");

	Message("PanelManager", "ClosePanel", weapons);  // Esc and the red X both send this
	Expect(g_open == Panels {"PauseLayout"}, "closing did not leave the pause menu alone on screen");
	Choose(weapons);
	Expect(g_open.contains(weapons), "a closed page did not open again");

	g_open.insert(druid);  // a second page that got past the listener
	Message("PanelManager", "ClosePanel", weapons);
	Expect(g_open == Panels {"PauseLayout"}, "closing one page left another wiki page open");

	Choose(weapons);
	Message("PanelManager", "OpenPanel", "SkillsTreePanel");
	Expect(g_open == Panels {"PauseLayout", weapons, "SkillsTreePanel"}, "another panel's opening touched the wiki");
	Message("PanelManager", "ClosePanel", "SkillsTreePanel");
	Message("PanelManager", "ClosePanel", "PauseLayout");
	Expect(g_open == Panels {weapons}, "another panel's closing touched the wiki");
	Message("PanelManager", "CloseAllPanels", nullptr);
	Message("OtherTarget", "ClosePanel", weapons);
	Expect(g_open == Panels {weapons}, "a message for another target touched the wiki");

	g_open.clear();  // the game ended with the page open: nothing is stale
	Choose(weapons);
	Expect(g_open == Panels {weapons}, "a page left open by an ended game did not open again");
	g_open.clear();
	g_refuse = true;
	Choose(druid);
	Expect(g_open == Panels {druid}, "a refused dispatch lost the click");

	if (g_failed == 0) std::printf("wiki_check: ok\n");
	return g_failed;
}
