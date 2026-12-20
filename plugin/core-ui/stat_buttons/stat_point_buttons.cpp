// Character screen stat buttons hide at 0 stat points, as in D2R's own HD panel (BRODIABLO/Diablo#1356).
//
// CharacterStatsPanel's refresh (0x14e59b0) hides and disables its LevelUpInfo group, the four stat + buttons, when
// the local player has no stat points. It skips that when bit 0x17 of the game-join flags word (getter 0x13b310) is
// set, and that bit is set in every pd2rX game, so the buttons stayed on screen at 0. This part repeats the native hide
// through the SDK on the four buttons after the game UI each frame; the flag is left alone, it also gates a native
// stat refund path.
#include "stat_point_buttons.h"

#include "part_registry.h"
#include "pd2_engine.h"
#include "sig.h"

#include <D2RLPlugin/overlay.h>
#include <D2RLPlugin/widgets.h>

#include <cstdint>
#include <cstdio>

namespace stat_point_buttons {
namespace {

using Result = D2RL::Widgets::Result;
using WidgetHandle = D2RL::Widgets::WidgetHandle;
using UnitStatFn = int32_t (*)(void*, int32_t, int32_t) noexcept;

constexpr int32_t StatPoints = 4;  // statpts
constexpr const char* Panel = "CharacterStatsPanel";  // the HD and controller layouts share the name
constexpr const char* Group = "LevelUpInfo";
constexpr const char* Buttons[] = {"StrengthPointButton", "DexPointButton", "VitalityPointButton", "EnergyPointButton"};

const D2RL::PluginContext* g_context = nullptr;
const D2RL::WidgetService* g_widgets = nullptr;

// UI thread: the buttons themselves, not their group: with the flag set the panel's refresh shows the group again every
// frame, but it never touches the buttons, and their own update (ButtonWidget's) leaves their visibility alone
void OnFrame(const D2RL::PluginContext*, const D2RL::Overlay::Frame*, void*) noexcept {
	void* player = d2r::Engine<d2r::Unit* (*)(uint32_t) noexcept>(d2r::sig::ClientPlayer)(
		d2r::Engine<uint32_t (*)() noexcept>(d2r::sig::LocalPlayerSlot)());
	WidgetHandle panel {}, group {};
	if (player == nullptr || g_widgets->findPanel(g_context, Panel, &panel) != Result::Success ||
	    g_widgets->findWidget(g_context, panel, Group, &group) != Result::Success) {
		return;
	}
	const bool points = d2r::Engine<UnitStatFn>(d2r::sig::UnitStat)(player, StatPoints, 0) > 0;
	for (const char* name : Buttons) {
		WidgetHandle button {};
		if (g_widgets->findWidget(g_context, group, name, &button) == Result::Success) {
			g_widgets->setWidgetVisible(g_context, button, points);
			g_widgets->setWidgetEnabled(g_context, button, points);
		}
	}
}

}  // namespace

sigscan::Entry* const Uses[3] = {&d2r::sig::ClientPlayer, &d2r::sig::LocalPlayerSlot, &d2r::sig::UnitStat};

void Install(const D2RL::PluginContext* context, char* report, size_t size) noexcept {
	g_context = context;
	const D2RL::OverlayService* overlay = nullptr;
	if (context->QueryService(&g_widgets) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasWidgetServiceField(g_widgets, D2RL::WidgetServiceRequiredSize) ||
	    context->QueryService(&overlay) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasOverlayServiceField(overlay, D2RL::OverlayServiceRequiredSize)) {
		std::snprintf(report, size, "off: widget or overlay service missing");
		return;
	}
	const D2RL::Overlay::CallbackRegistration frame {.structSize = D2RL::Overlay::CallbackRegistrationSize,
	                                                 .phase = D2RL::Overlay::Phase::AfterGameUi,
	                                                 .callback = OnFrame};
	D2RL::Overlay::CallbackHandle handle = D2RL::Overlay::InvalidCallbackHandle;
	if (overlay->registerFrameCallback(context, &frame, &handle) != D2RL::Overlay::Result::Success) {
		std::snprintf(report, size, "off: frame callback refused");
		return;
	}
	std::snprintf(report, size, "on: stat buttons hide at 0 points");
}

}  // namespace stat_point_buttons

namespace {

parts::PartReg g_part(155, "statbuttons", stat_point_buttons::Install, stat_point_buttons::Uses);

}  // namespace
