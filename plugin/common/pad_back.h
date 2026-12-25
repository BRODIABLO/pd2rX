// core-events, core-rules: B on the pad for a plugin panel, through one First-stage SDK input listener (BRODIABLO/Diablo#1596).
// The SDK's panels are plain Panels, which do nothing with B. The listener takes B away from D2R only when `onBack` says
// the press was its panel's, and leaves it to a dialog above the panel (ui_dialog.h).
#pragma once

#include <D2RLPlugin/api.h>
#include <D2RLPlugin/input.h>
#include <D2RLPlugin/widgets.h>

#include "ui_dialog.h"

namespace pad_back {

using OnBackFn = bool (*)() noexcept;  // UI thread, on B's press; true: done here

inline const D2RL::WidgetService* g_widgets = nullptr;

inline auto __cdecl OnInput(const D2RL::PluginContext* context, D2RL::Input::InputEvent* event, void* user) noexcept -> D2RL::Input::InputEventResult {
	namespace in = D2RL::Input;
	return event->device == in::InputDevice::Controller && event->kind == in::InputEventKind::Down &&
	               event->code == static_cast<uint32_t>(in::ControllerButton::B) && !ui_dialog::Above(context, g_widgets) &&
	               reinterpret_cast<OnBackFn>(user)()
	           ? in::InputEventResult::Consume
	           : in::InputEventResult::Native;
}

// False when the SDK gives no input listener or no focus read
inline auto Listen(const D2RL::PluginContext* context, OnBackFn onBack) noexcept -> bool {
	namespace in = D2RL::Input;
	const D2RL::InputService* input = nullptr;
	const in::InputListenerRegistration listener {.structSize = in::InputListenerRegistrationSize,
	                                              .stage = in::InputStage::First,
	                                              .devices = static_cast<uint32_t>(in::InputDeviceMask::Controller),
	                                              .events = static_cast<uint32_t>(in::InputEventMask::ControllerButton),
	                                              .callback = OnInput,
	                                              .userData = reinterpret_cast<void*>(onBack)};
	in::ListenerHandle handle {};
	return context->QueryService(&g_widgets) == D2RL::ServiceQueryResult::Success &&
	       D2RL::HasWidgetServiceField(g_widgets, D2RL::WidgetServiceGetUiFocusFieldEnd) &&
	       context->QueryService(&input) == D2RL::ServiceQueryResult::Success &&
	       D2RL::HasInputServiceField(input, D2RL::InputServiceRegisterInputListenerFieldEnd) &&
	       input->registerInputListener(context, &listener, &handle) == in::Result::Success;
}

}  // namespace pad_back
