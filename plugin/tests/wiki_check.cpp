// BRODIABLO/Diablo#2066: one wiki page at a time, and Esc or the red X closes them all. The game is a fake panel manager:
// a message goes to the listener first, and opens or closes a panel only when the listener lets it pass.
// BRODIABLO/Diablo#2067: "/<n>" after a page's name shows that section, through the focus.
// BRODIABLO/Diablo#2224: an opening without a section starts at the page's top, also when the page was scrolled before.
#include "../core-ui/wiki/wiki.cpp"

#include <map>
#include <set>
#include <utility>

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
unsigned g_held = 0;                // handles not released yet
std::string g_focus;                // what happened to the focus since the last look, in order
std::map<std::string, int> g_scroll;  // where each page is scrolled to; kept while it is closed
std::map<std::string, int> g_marks;   // "<Page>:S<n>" -> its y
bool g_refuseDelay = false;         // runOnUiThreadAfter fails

struct Later {
	D2RL::Threads::Callback callback;
	void* data;
};
std::vector<Later> g_later;

// The focus calls since the last look.
auto Focus() -> std::string { return std::exchange(g_focus, {}); }

// The next UI update.
void Tick() {
	for (const Later& later : std::exchange(g_later, {})) later.callback(nullptr, later.data);
}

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
		++g_held;
		*handle = static_cast<w::WidgetHandle>(g_names.size());
		return w::Result::Success;
	};
	widgets.getWidgetState = [](const PluginContext*, w::WidgetHandle handle, w::State* state) noexcept {
		state->visible = g_open.contains(g_names[static_cast<size_t>(handle) - 1]);
		return w::Result::Success;
	};
	widgets.findWidget = [](const PluginContext*, w::WidgetHandle panel, const char* name, w::WidgetHandle* handle) noexcept {
		// a page has a current menu entry and three sections
		if (std::set<std::string> {"Current", "S0", "S1", "S2"}.count(name) == 0) return w::Result::NotFound;
		g_names.push_back(g_names[static_cast<size_t>(panel) - 1].substr(11) + ":" + name);
		++g_held;
		*handle = static_cast<w::WidgetHandle>(g_names.size());
		return w::Result::Success;
	};
	widgets.getWidgetRect = [](const PluginContext*, w::WidgetHandle handle, w::Rect* rect) noexcept {
		const auto& name = g_names[static_cast<size_t>(handle) - 1];
		*rect = {0, g_marks.try_emplace(name, 93 + 500 * (name.back() - '0')).first->second, 1790, 1400};
		return w::Result::Success;
	};
	widgets.setWidgetRect = [](const PluginContext*, w::WidgetHandle handle, const w::Rect* rect) noexcept {
		g_marks[g_names[static_cast<size_t>(handle) - 1]] = rect->y;
		return w::Result::Success;
	};
	widgets.focusWidget = [](const PluginContext*, w::WidgetHandle handle) noexcept {
		const auto& name = g_names[static_cast<size_t>(handle) - 1];
		g_focus += name + " ";
		const size_t colon = name.find(':');
		if (name[colon + 1] == 'S') {  // the scroll view brings a section's marker to its top edge
			const int y = g_marks.try_emplace(name, 93 + 500 * (name.back() - '0')).first->second;
			g_scroll[name.substr(0, colon)] = y;
		}
		return w::Result::Success;
	};
	widgets.clearFocus = [](const PluginContext*) noexcept {
		g_focus += "clear ";
		return w::Result::Success;
	};
	widgets.releaseHandle = [](const PluginContext*, w::WidgetHandle) noexcept {
		--g_held;
		return w::Result::Success;
	};
	static D2RL::ThreadService threads {};
	threads.serviceSize = sizeof(threads);
	threads.serviceVersion = D2RL::ThreadService::AbiVersion;
	threads.runOnUiThreadAfter = [](const PluginContext*, uint32_t, D2RL::Threads::Callback callback, void* data) noexcept {
		if (g_refuseDelay) return D2RL::Threads::Result::Unavailable;
		g_later.push_back({callback, data});
		return D2RL::Threads::Result::Success;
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
		           : id == D2RL::SharedEventService::Id ? static_cast<const void*>(&events)
		           : id == D2RL::ThreadService::Id ? &threads : nullptr;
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
	Choose("pd2rx-wiki/RWWeapons/1");
	Expect(g_open == Panels {druid}, "D2R got a section's message as a page's name");
	g_refuse = false;

	// Sections. A page's first opening cannot scroll yet, so the jump waits for the next UI update.
	g_open.clear();
	Tick(), Focus();
	Choose(weapons);
	Expect(Focus().empty(), "an opening moved the focus before the page was laid out");
	Tick();
	Expect(Focus() == "clear RWWeapons:Current RWWeapons:S0 clear ", "an opening did not bring the menu's current entry into view");
	Choose("pd2rx-wiki/RWWeapons/2");
	Expect(Focus() == "clear RWWeapons:S2 clear ", "a section of the open page was not shown at once");
	Expect(g_open == Panels {weapons} && g_later.empty(), "a section of the open page opened something");
	Choose("pd2rx-wiki/ElementalSkills/1");
	Expect(g_open == Panels {druid}, "a section of another page did not open that page");
	Expect(Focus().empty(), "another page's section was asked before the page was laid out");
	Tick();
	Expect(Focus() == "clear ElementalSkills:Current ElementalSkills:S1 clear ", "another page's section was not shown");

	Choose("pd2rx-wiki/RWWeapons/1");
	Choose(druid);
	Tick();
	Expect(Focus() == "clear ElementalSkills:Current ElementalSkills:S0 clear ", "a jump ran although another page was chosen after it");
	Choose("pd2rx-wiki/RWWeapons/1");
	Choose("pd2rx-wiki/RWWeapons/2");  // the page is open but not laid out yet: the last click counts
	Focus(), Tick();
	Expect(Focus() == "clear RWWeapons:Current RWWeapons:S2 clear ", "the second of two quick jumps was lost");
	Choose("pd2rx-wiki/ElementalSkills/1");
	Message("PanelManager", "ClosePanel", druid);
	Tick();
	Expect(Focus().empty(), "a jump ran on a closed wiki");

	// A page keeps its scroll position while closed: an opening starts at the top, a Contents entry at its section.
	g_open.clear();
	g_scroll = {{"RWWeapons", 6000}, {"ElementalSkills", 6000}};
	Choose(weapons);
	Tick();
	Expect(g_scroll["RWWeapons"] == 0, "a page opened by a link did not start at its top");
	Expect(g_marks["RWWeapons:S0"] == 93, "the first section's marker did not go back to its place");
	Choose("pd2rx-wiki/RWWeapons/0");
	Expect(g_scroll["RWWeapons"] == 93, "the first section's Contents entry did not jump to it");
	Choose("pd2rx-wiki/RWWeapons/2");
	Expect(g_scroll["RWWeapons"] == 1093, "a Contents entry of the open page did not jump");
	Choose(weapons);
	Expect(g_scroll["RWWeapons"] == 1093, "the open page's own entry moved it");
	Choose("pd2rx-wiki/ElementalSkills/1");
	Tick();
	Expect(g_scroll["ElementalSkills"] == 593, "a Contents entry of a reopened page did not jump");
	Focus();

	Choose(weapons);
	Tick(), Focus();
	Expect(g_scroll["RWWeapons"] == 0, "a page opened again did not start at its top");
	for (const char* bad : {"pd2rx-wiki/RWWeapons/9", "pd2rx-wiki/RWWeapons/", "pd2rx-wiki/RWWeapons/x", "pd2rx-wiki/RWWeapons/1x",
	                        "pd2rx-wiki/RWWeapons/-1", "pd2rx-wiki/RWWeapons/99999999999", "pd2rx-wiki/RWWeapons/1/1"}) {
		Choose(bad);
		Tick();
		Expect(g_open == Panels {weapons} && Focus().find(":S") == std::string::npos, bad);
	}
	Choose("pd2rx-wiki/ElementalSkills/x");
	Tick(), Focus();
	Expect(g_open == Panels {weapons}, "a message without a section number opened a page");
	g_refuseDelay = true;
	Choose("pd2rx-wiki/ElementalSkills/1");
	Expect(g_open == Panels {druid}, "a refused delay lost the click");
	Expect(g_held == 0, "a widget handle was not released");
	char counters[200] {};
	wiki::Counters(counters, sizeof(counters));
	Expect(std::string_view(counters).find("jumps") != std::string_view::npos, "the counters do not tell the jumps");

	if (g_failed == 0) std::printf("wiki_check: ok\n");
	return g_failed;
}
