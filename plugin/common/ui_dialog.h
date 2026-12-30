// core-events, core-rules, core-ui: whether one of D2R's dialogs (Drop Gold, a confirmation, a text input) is above the
// panels (BRODIABLO/Diablo#1596). A First-stage input listener sees a press before the dialog does, so a pad button of a
// plugin panel must stay D2R's while a dialog has the focus: B cancels the dialog, not the panel under it.
#pragma once

#include <D2RLPlugin/api.h>
#include <D2RLPlugin/widgets.h>

#include <string_view>

namespace ui_dialog {

// D2R's dialogs are the panels named ...Modal: DropGoldModal, ConfirmationModal, TextInputModal, KeyBindingDefaultsModal
constexpr auto IsDialog(std::string_view panel) noexcept -> bool { return panel.ends_with("Modal"); }

// UI thread. No focused panel, or a failed read: no dialog.
inline auto Above(const D2RL::PluginContext* context, const D2RL::WidgetService* widgets) noexcept -> bool {
	D2RL::Widgets::UiFocus focus {.structSize = D2RL::Widgets::UiFocusSize};
	return D2RL::HasWidgetServiceField(widgets, D2RL::WidgetServiceGetUiFocusFieldEnd) &&
	       widgets->getUiFocus(context, &focus) == D2RL::Widgets::Result::Success && IsDialog(focus.focused.panelName);
}

}  // namespace ui_dialog
