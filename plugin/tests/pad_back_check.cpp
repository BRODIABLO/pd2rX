// Host self-check of common/pad_back.h: only B's press on a pad reaches the panel, and only a press the panel took is
// kept from D2R (BRODIABLO/Diablo#1596).
#include "pad_back.h"

#include <cstdio>

namespace in = D2RL::Input;

static int g_asked = 0;
static bool g_open = false;
static auto Back() noexcept -> bool { ++g_asked; return g_open; }

static auto Press(in::InputDevice device, in::InputEventKind kind, in::ControllerButton button) -> bool {
	in::InputEvent event {.structSize = in::InputEventSize, .device = device, .kind = kind, .code = static_cast<uint32_t>(button)};
	return pad_back::OnInput(nullptr, &event, reinterpret_cast<void*>(&Back)) == in::InputEventResult::Consume;
}

int main() {
	using in::ControllerButton, in::InputDevice, in::InputEventKind;
	int fail = 0;
	const auto check = [&](const char* name, bool ok) { fail += !ok; std::printf("%s  %s\n", ok ? "PASS" : "FAIL", name); };
	check("closed panel: B stays D2R's", !Press(InputDevice::Controller, InputEventKind::Down, ControllerButton::B) && g_asked == 1);
	g_open = true;
	g_asked = 0;
	check("open panel: B is the panel's", Press(InputDevice::Controller, InputEventKind::Down, ControllerButton::B) && g_asked == 1);
	g_asked = 0;
	check("open panel: other buttons, B's release and other devices stay D2R's",
	      !Press(InputDevice::Controller, InputEventKind::Down, ControllerButton::A) &&
	          !Press(InputDevice::Controller, InputEventKind::Down, ControllerButton::LeftTrigger) &&
	          !Press(InputDevice::Controller, InputEventKind::Up, ControllerButton::B) &&
	          !Press(InputDevice::Keyboard, InputEventKind::Down, ControllerButton::B) && g_asked == 0);
	return fail != 0;
}
