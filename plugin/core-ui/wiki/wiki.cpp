// core-ui: the in-game wiki (BRODIABLO/Diablo#2066). Choosing a page closes the open one, choosing the open page changes
// nothing, and Esc or the red X closes every wiki page. The pages are layouts from pd2rx/tools/wiki/game/pages.py.
//
// "pd2rx-wiki/<Page>/<n>" (BRODIABLO/Diablo#2067, a Contents entry) shows section n of that page. PluginSDK cannot scroll a
// view, but D2R scrolls a widget that gets the focus into view: section n has an invisible widget "S<n>" as tall as the
// view. A page's first opening is laid out one UI update later, so what follows an opening waits for that update.
//
// D2R keeps a closed page's scroll position, so an opening without a section scrolls to the top (BRODIABLO/Diablo#2224):
// "S0" lies at the view's top edge for as long as it takes to focus it. Every page has a section.
//
// PluginSDK services only: SharedEventService gives every PanelManager message before D2R acts on it. Esc needs no key
// listener: D2R clicks the page's own close button, which sends ClosePanel. A message for any other panel passes.
#include "log.h"
#include "part_registry.h"

#include <D2RLPlugin/api.h>
#include <D2RLPlugin/shared_events.h>
#include <D2RLPlugin/threads.h>
#include <D2RLPlugin/widgets.h>

#include <algorithm>
#include <atomic>
#include <charconv>
#include <cstdint>
#include <cstdio>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace wiki {
namespace {

using D2RL::SharedEvents::UiMessageAction;

constexpr std::string_view Prefix = "pd2rx-wiki/";

const D2RL::PluginContext* g_context = nullptr;
const D2RL::WidgetService* g_widgets = nullptr;
const D2RL::ThreadService* g_threads = nullptr;
std::vector<std::string> g_pages;  // UI thread: the pages chosen so far. Which of them is open is read live.
bool g_sending = false;            // UI thread: our own messages come back to the listener and pass
std::atomic<uint32_t> g_opened {}, g_replaced {}, g_kept {}, g_closed {}, g_jumps {}, g_failedJumps {};

constexpr int NoSection = -1;
constexpr int BadSection = -2;

// UI thread: the opened page that is not laid out yet, and the section to show then. `turn` tells a late callback that
// the player has gone on since: 0 while nothing waits.
struct Waiting {
	std::string page;
	int section = NoSection;
	uintptr_t turn = 0;
};
Waiting g_waiting;
uintptr_t g_turn = 0;

struct Handle {
	D2RL::Widgets::WidgetHandle value {};
	bool found = false;

	explicit Handle(const std::string& panel) noexcept
	    : found(g_widgets->findPanel(g_context, panel.c_str(), &value) == D2RL::Widgets::Result::Success) {}
	Handle(const Handle& panel, const char* name) noexcept
	    : found(panel.found && g_widgets->findWidget(g_context, panel.value, name, &value) == D2RL::Widgets::Result::Success) {}
	~Handle() {
		if (found) g_widgets->releaseHandle(g_context, value);
	}
	Handle(const Handle&) = delete;
	auto operator=(const Handle&) -> Handle& = delete;
};

auto IsOpen(const std::string& page) noexcept -> bool {
	const Handle panel(page);
	D2RL::Widgets::State state {};
	return panel.found && g_widgets->getWidgetState(g_context, panel.value, &state) == D2RL::Widgets::Result::Success &&
	       state.visible;
}

auto Focus(const Handle& panel, const char* name) noexcept -> bool {
	const Handle widget(panel, name);
	return widget.found && g_widgets->focusWidget(g_context, widget.value) == D2RL::Widgets::Result::Success;
}

// A failed lookup or move leaves the page where it was.
auto ShowTop(const Handle& panel) noexcept -> bool {
	const Handle marker(panel, "S0");
	D2RL::Widgets::Rect rect {};
	if (!marker.found || g_widgets->getWidgetRect(g_context, marker.value, &rect) != D2RL::Widgets::Result::Success) return false;
	D2RL::Widgets::Rect top = rect;
	top.y = 0;
	if (g_widgets->setWidgetRect(g_context, marker.value, &top) != D2RL::Widgets::Result::Success) return false;
	const bool shown = g_widgets->focusWidget(g_context, marker.value) == D2RL::Widgets::Result::Success;
	g_widgets->setWidgetRect(g_context, marker.value, &rect);
	return shown;
}

// Scrolls the page to its section or, after an opening without one, to its top, and then the menu to its current entry. The focus is taken off before,
// because a widget that has it already scrolls nothing, and after, so that no focus frame stays.
void Show(const std::string& page, int section, bool opening) noexcept {
	const Handle panel(page);
	g_widgets->clearFocus(g_context);
	if (opening) {
		Focus(panel, "Current");
		if (section == NoSection && !ShowTop(panel)) ++g_failedJumps;
	}
	if (section != NoSection) {
		char name[16] {};
		std::snprintf(name, sizeof(name), "S%d", section);
		++(Focus(panel, name) ? g_jumps : g_failedJumps);
	}
	g_widgets->clearFocus(g_context);
}

void __cdecl OnLaidOut(const D2RL::PluginContext*, void* turn) noexcept {
	if (g_waiting.turn == 0 || reinterpret_cast<uintptr_t>(turn) != g_waiting.turn) return;
	g_waiting.turn = 0;
	if (IsOpen(g_waiting.page)) Show(g_waiting.page, g_waiting.section, true);
}

void ShowWhenLaidOut(const std::string& page, int section) noexcept {
	g_waiting = {.page = page, .section = section, .turn = ++g_turn};
	if (g_threads->runOnUiThreadAfter(g_context, 1, OnLaidOut, reinterpret_cast<void*>(g_turn)) != D2RL::Threads::Result::Success) {
		g_waiting.turn = 0;
		if (section != NoSection) ++g_failedJumps;
	}
}

// Takes "/<n>" off a page's name.
auto TakeSection(std::string& page) noexcept -> int {
	const size_t slash = page.find('/', Prefix.size());
	if (slash == std::string::npos) return NoSection;
	unsigned short section = 0;
	const char* const end = page.data() + page.size();
	const auto [rest, error] = std::from_chars(page.data() + slash + 1, end, section);
	const bool good = error == std::errc {} && rest == end;
	page.resize(slash);
	return good ? section : BadSection;
}

auto Send(const char* command, const std::string& page) noexcept -> bool {
	const D2RL::Widgets::UiAction action {
	    .structSize = D2RL::Widgets::UiActionSize, .target = "PanelManager", .command = command, .text = page.c_str()};
	g_sending = true;
	const bool sent = g_widgets->dispatchUiAction(g_context, &action) == D2RL::Widgets::Result::Success;
	g_sending = false;
	return sent;
}

auto CloseOthers(const std::string& page) noexcept -> uint32_t {
	uint32_t closed = 0;
	for (const auto& other : g_pages) {
		if (other != page && IsOpen(other) && Send("ClosePanel", other)) ++closed;
	}
	return closed;
}

// Opens the page itself and stops the message: the clicked menu button belongs to a page that is closed by then. A
// message with a section always stops here, because D2R would take it all as a panel's name.
auto Open(std::string page) noexcept -> UiMessageAction {
	const int section = TakeSection(page);
	if (section == BadSection) return UiMessageAction::Consume;
	if (std::find(g_pages.begin(), g_pages.end(), page) == g_pages.end()) g_pages.push_back(page);
	if (IsOpen(page)) {
		if (section == NoSection)
			++g_kept;
		else if (g_waiting.turn != 0 && g_waiting.page == page)
			g_waiting.section = section;
		else
			Show(page, section, false);
		return UiMessageAction::Consume;
	}
	g_waiting.turn = 0;
	g_replaced += CloseOthers(page);
	++g_opened;
	if (!Send("OpenPanel", page)) return section == NoSection ? UiMessageAction::Continue : UiMessageAction::Consume;
	ShowWhenLaidOut(page, section);
	return UiMessageAction::Consume;
}

auto __cdecl OnUiMessage(const D2RL::PluginContext*, const D2RL::SharedEvents::UiMessageEvent* event, void*) noexcept
    -> UiMessageAction {
	if (g_sending || event == nullptr || event->target == nullptr || event->command == nullptr || event->text == nullptr ||
	    std::string_view(event->target) != "PanelManager" || !std::string_view(event->text).starts_with(Prefix))
		return UiMessageAction::Continue;
	std::string page = event->text;
	const std::string_view command = event->command;
	if (command == "OpenPanel") return Open(std::move(page));
	if (command == "ClosePanel") {  // D2R closes the page that asked
		g_waiting.turn = 0;
		CloseOthers(page);
		++g_closed;
	}
	return UiMessageAction::Continue;
}

void Install(const D2RL::PluginContext* context, char* report, size_t size) noexcept {
	const D2RL::SharedEventService* events = nullptr;
	const D2RL::SharedEvents::UiMessageListener listener {.structSize = D2RL::SharedEvents::UiMessageListenerSize,
	                                                      .callback = OnUiMessage};
	D2RL::SharedEvents::ListenerHandle handle = D2RL::SharedEvents::InvalidHandle;
	g_context = context;
	if (context->QueryService(&g_widgets) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasWidgetServiceField(g_widgets, D2RL::WidgetServiceClearFocusFieldEnd) ||
	    context->QueryService(&g_threads) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasThreadServiceField(g_threads, D2RL::ThreadServiceRunOnUiThreadAfterFieldEnd) ||
	    context->QueryService(&events) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasSharedEventServiceField(events, D2RL::SharedEventServiceRequiredSize) ||
	    events->registerUiMessageListener(context, &listener, &handle) != D2RL::SharedEvents::Result::Success) {
		std::snprintf(report, size, "FAILED (no widget or thread service, or no UI message listener): wiki pages stack");
		return;
	}
	std::snprintf(report, size, "ok (one page at a time)");
}

void Counters(char* out, size_t size) noexcept {
	std::snprintf(out, size, "wiki: %u opened, %u replaced, %u chosen while open, %u closed, %u jumps, %u failed",
	              g_opened.load(), g_replaced.load(), g_kept.load(), g_closed.load(), g_jumps.load(), g_failedJumps.load());
}

parts::PartReg g_part(200, "wiki", false, Install);
parts::CountersReg g_counters(200, Counters);

}  // namespace
}  // namespace wiki
