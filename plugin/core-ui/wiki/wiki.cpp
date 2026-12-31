// core-ui: the in-game wiki (BRODIABLO/Diablo#2066). Choosing a page closes the open one, choosing the open page changes
// nothing, and Esc or the red X closes every wiki page. The pages are layouts from pd2rx/tools/wiki/game/pages.py.
//
// PluginSDK services only: SharedEventService gives every PanelManager message before D2R acts on it. Esc needs no key
// listener: D2R clicks the page's own close button, which sends ClosePanel. A message for any other panel passes.
#include "log.h"
#include "part_registry.h"

#include <D2RLPlugin/api.h>
#include <D2RLPlugin/shared_events.h>
#include <D2RLPlugin/widgets.h>

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <string>
#include <string_view>
#include <vector>

namespace wiki {
namespace {

using D2RL::SharedEvents::UiMessageAction;

constexpr std::string_view Prefix = "pd2rx-wiki/";

const D2RL::PluginContext* g_context = nullptr;
const D2RL::WidgetService* g_widgets = nullptr;
std::vector<std::string> g_pages;  // UI thread: the pages chosen so far. Which of them is open is read live.
bool g_sending = false;            // UI thread: our own messages come back to the listener and pass
std::atomic<uint32_t> g_opened {}, g_replaced {}, g_kept {}, g_closed {};

auto IsOpen(const std::string& page) noexcept -> bool {
	D2RL::Widgets::WidgetHandle panel {};
	D2RL::Widgets::State state {};
	return g_widgets->findPanel(g_context, page.c_str(), &panel) == D2RL::Widgets::Result::Success &&
	       g_widgets->getWidgetState(g_context, panel, &state) == D2RL::Widgets::Result::Success && state.visible;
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

// Opens the page itself and stops the message: the clicked menu button belongs to a page that is closed by then.
auto Open(const std::string& page) noexcept -> UiMessageAction {
	if (std::find(g_pages.begin(), g_pages.end(), page) == g_pages.end()) g_pages.push_back(page);
	if (IsOpen(page)) {
		++g_kept;
		return UiMessageAction::Consume;
	}
	g_replaced += CloseOthers(page);
	++g_opened;
	return Send("OpenPanel", page) ? UiMessageAction::Consume : UiMessageAction::Continue;
}

auto __cdecl OnUiMessage(const D2RL::PluginContext*, const D2RL::SharedEvents::UiMessageEvent* event, void*) noexcept
    -> UiMessageAction {
	if (g_sending || event == nullptr || event->target == nullptr || event->command == nullptr || event->text == nullptr ||
	    std::string_view(event->target) != "PanelManager" || !std::string_view(event->text).starts_with(Prefix))
		return UiMessageAction::Continue;
	const std::string page = event->text;
	const std::string_view command = event->command;
	if (command == "OpenPanel") return Open(page);
	if (command == "ClosePanel") {  // D2R closes the page that asked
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
	    !D2RL::HasWidgetServiceField(g_widgets, D2RL::WidgetServiceGetWidgetStateFieldEnd) ||
	    context->QueryService(&events) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasSharedEventServiceField(events, D2RL::SharedEventServiceRequiredSize) ||
	    events->registerUiMessageListener(context, &listener, &handle) != D2RL::SharedEvents::Result::Success) {
		std::snprintf(report, size, "FAILED (no widget service or UI message listener): wiki pages stack");
		return;
	}
	std::snprintf(report, size, "ok (one page at a time)");
}

void Counters(char* out, size_t size) noexcept {
	std::snprintf(out, size, "wiki: %u opened, %u replaced, %u chosen while open, %u closed", g_opened.load(), g_replaced.load(),
	              g_kept.load(), g_closed.load());
}

parts::PartReg g_part(200, "wiki", false, Install);
parts::CountersReg g_counters(200, Counters);

}  // namespace
}  // namespace wiki
