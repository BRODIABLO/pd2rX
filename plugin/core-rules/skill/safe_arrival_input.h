// The real input of the player at this PC (BRODIABLO/Diablo#2057): the game sends some walk commands by itself, for
// example after a door, so a walk counts only while the player presses something, and D2RLoader picks up gold by itself, so a
// pickup or an object counts only right after a press. And a command of the first frames may be from before the arrival,
// so it counts only after a press since. Reads only, through InputService; takes nothing away
// from the game. From Skorbis' QoL Bundle (MIT; notice: pd2rx/docs/safe-arrival.md), player_input.cpp.
#pragma once

#include <D2RLPlugin/api.h>
#include <D2RLPlugin/input.h>

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <limits>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace pd2rx::arrival {

class PlayerInput {
public:
	[[nodiscard]] auto Install(const D2RL::PluginContext* context) noexcept -> bool {
		namespace in = D2RL::Input;
		if (context->QueryService(&service_) != D2RL::ServiceQueryResult::Success ||
		    !D2RL::HasInputServiceField(service_, D2RL::InputServiceUnregisterListenerFieldEnd)) {
			return false;
		}
		in::InputListenerRegistration listener {};
		listener.structSize = in::InputListenerRegistrationSize;
		listener.priority = std::numeric_limits<int32_t>::min();  // a press another plugin takes is no command to the character
		listener.stage = in::InputStage::Unhandled;               // after the game's windows: a click in the inventory is none
		listener.devices = static_cast<uint32_t>(in::InputDeviceMask::Keyboard) | static_cast<uint32_t>(in::InputDeviceMask::Mouse);
		listener.events = static_cast<uint32_t>(in::InputEventMask::Key) | static_cast<uint32_t>(in::InputEventMask::MouseButton);
		listener.callback = OnInput;
		listener.userData = this;
		in::ListenerHandle handle = in::InvalidListenerHandle;
		on_ = service_->registerInputListener(context, &listener, &handle) == in::Result::Success;
		// Every press, also on the game's windows (an item in the inventory) and on the pad, and one another plugin takes:
		// it may send the command itself
		listener.priority = std::numeric_limits<int32_t>::max();
		listener.stage = in::InputStage::First;
		listener.devices |= static_cast<uint32_t>(in::InputDeviceMask::Controller);
		listener.events |= static_cast<uint32_t>(in::InputEventMask::ControllerButton);
		listener.callback = OnAnyInput;
		any_ = service_->registerInputListener(context, &listener, &handle) == in::Result::Success;
		return on_ && any_;
	}
	[[nodiscard]] auto On() const noexcept -> bool { return on_; }
	[[nodiscard]] auto SeesAll() const noexcept -> bool { return any_; }
	// Any key or button since `arrival`
	[[nodiscard]] auto Touched(uint64_t arrival) const noexcept -> bool { return touched_ > arrival; }
	// A key or button just now and since `arrival`, or one still held: for a pickup or an object within reach
	[[nodiscard]] auto JustPressed(uint64_t arrival, uint64_t now) const noexcept -> bool {
		const uint64_t last = button_;
		return (last > arrival && now - last <= Moment) || Pressed(arrival, now);
	}

	// Once a frame while somebody is protected: a release over one of the game's windows does not reach the listener
	void Look(const D2RL::PluginContext* context, uint64_t now) noexcept {
		namespace in = D2RL::Input;
		in::ControllerState pad {};
		pad.structSize = in::ControllerStateSize;
		const bool tilted = service_->getControllerState(context, in::ControllerView::Effective, &pad) == in::Result::Success &&
		                    (pad.valid & static_cast<uint32_t>(in::ControllerValue::LeftStick)) != 0 &&
		                    pad.leftX * pad.leftX + pad.leftY * pad.leftY > StickMin * StickMin;
		if (!tilted) {
			since_[Stick] = 0;
		} else if (since_[Stick] == 0) {
			Down(Stick, now);
		}
		in::InputState state {};
		state.structSize = in::InputStateSize;
		if (service_->getInputState(context, &state) != in::Result::Success) {
			return;
		}
		for (size_t i = 0; i < Stick; ++i) {
			uint64_t at = since_[i];
			if (at == 0 || now - at < Fresh) {
				continue;
			}
			const bool held = i < Mouse ? in::IsKeyHeld(state, static_cast<uint32_t>(i))
			                            : i > Mouse && (state.mouseButtons & (1u << (i - Mouse - 1))) != 0;
			if (!held) {
				since_[i].compare_exchange_strong(at, 0);
			}
		}
	}

	// Pressed since `arrival`, or still holding it a second after
	[[nodiscard]] auto Pressed(uint64_t arrival, uint64_t now) const noexcept -> bool {
		const uint64_t last = last_;
		if (last > arrival && now - last <= Moment) {
			return true;
		}
		for (const auto& since : since_) {
			const uint64_t at = since;
			if (at != 0 && (at > arrival || now - arrival >= Later)) {
				return true;
			}
		}
		return false;
	}

private:
	static constexpr uint64_t Moment = 400;  // ms from a press to its command on the host
	static constexpr uint64_t Later = 1000;
	static constexpr uint64_t Fresh = 100;   // ms until the loader's input state knows a press
	static constexpr float StickMin = 0.25f;
	// One place per Windows key code, then per mouse button, then the left stick
	static constexpr size_t Mouse = 256, Stick = Mouse + 8;

	// Keys nobody walks or picks up with: Tab, Enter, Shift, Ctrl, Alt, Caps, Esc, Print, Windows
	static constexpr auto Quiet(uint32_t key) noexcept -> bool {
		return key == 0x09 || key == 0x0d || (key >= 0x10 && key <= 0x12) || key == 0x14 || key == 0x1b || key == 0x2c ||
		       key == 0x5b || key == 0x5c || (key >= 0xa0 && key <= 0xa5);
	}
	void Down(size_t place, uint64_t now) noexcept {
		since_[place] = now;
		last_ = now;
	}
	// UI thread, both
	static auto __cdecl OnAnyInput(const D2RL::PluginContext*, D2RL::Input::InputEvent* event, void* self) noexcept
		-> D2RL::Input::InputEventResult {
		if (event != nullptr && event->kind == D2RL::Input::InputEventKind::Down) {
			auto& input = *static_cast<PlayerInput*>(self);
			const uint64_t now = GetTickCount64();
			input.touched_ = now;
			if (event->device != D2RL::Input::InputDevice::Keyboard || !Quiet(event->code)) {
				input.button_ = now;
			}
		}
		return D2RL::Input::InputEventResult::Native;
	}
	static auto __cdecl OnInput(const D2RL::PluginContext* context, D2RL::Input::InputEvent* event, void* self) noexcept
		-> D2RL::Input::InputEventResult {
		namespace in = D2RL::Input;
		auto& input = *static_cast<PlayerInput*>(self);
		const bool mouse = event != nullptr && event->device == in::InputDevice::Mouse;
		if (event == nullptr || (mouse ? event->code >= Stick - Mouse : event->code >= Mouse || Quiet(event->code))) {
			return in::InputEventResult::Native;
		}
		const size_t place = (mouse ? Mouse : 0) + event->code;
		if (event->kind == in::InputEventKind::Up || event->kind == in::InputEventKind::Cancel) {
			input.since_[place] = 0;
		} else if (event->kind == in::InputEventKind::Down) {
			in::InputState state {};
			state.structSize = in::InputStateSize;
			const bool types = !mouse && input.service_->getInputState(context, &state) == in::Result::Success &&
			                   (state.flags & static_cast<uint32_t>(in::InputStateFlags::TextHasKeys)) != 0;
			if (!types) {
				input.Down(place, GetTickCount64());
			}
		}
		return in::InputEventResult::Native;
	}

	const D2RL::InputService* service_ = nullptr;
	bool on_ = false, any_ = false;
	std::array<std::atomic<uint64_t>, Stick + 1> since_ {};  // down since, 0 = up
	std::atomic<uint64_t> last_ {0}, touched_ {0}, button_ {0};  // button_: touched_ without the quiet keys
};

}  // namespace pd2rx::arrival
