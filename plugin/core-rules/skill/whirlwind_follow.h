// Whirlwind follows the cursor while its button is held (BRODIABLO/Diablo#1430): the rules of whirlwind_follow.cpp, without the
// engine. Ported from the `cyclone` part of CelestialRayOne's whirlwind-follow-cursor (d2rloader_plugins,
// plugins/whirlwind-follow-cursor @ 92407254), under its MIT license:
//
// MIT License
//
// Copyright (c) 2026 Bogdan Bulai
//
// Permission is hereby granted, free of charge, to any person obtaining a copy
// of this software and associated documentation files (the "Software"), to deal
// in the Software without restriction, including without limitation the rights
// to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
// copies of the Software, and to permit persons to whom the Software is
// furnished to do so, subject to the following conditions:
//
// The above copyright notice and this permission notice shall be included in all
// copies or substantial portions of the Software.
//
// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
// IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
// FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
// AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
// LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
// OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
// SOFTWARE.
#pragma once

#include <cmath>
#include <cstdint>

namespace pd2r::whirlwind_follow {

inline constexpr int32_t WhirlwindSkill = 151;  // skills.txt *Id: Blade Dance and the monster Whirlwinds share its functions
inline constexpr uint32_t FlagActive = 1, FlagFinishing = 2;  // the unit's skill flags (+0x14)
inline constexpr uint64_t HoldGraceMs = 120;   // a held button reports once per frame; this long without one is a release
// And so many client updates without one, or a single long frame would be a release
inline constexpr uint32_t HoldGraceUpdates = 2;
inline constexpr uint64_t AimIntervalMs = 40;   // one game frame between two aims
inline constexpr uint32_t SpinGapFrames = 5;    // the do function runs each frame of a spin: a longer gap is a new spin
// The client tells a release. Silence ends a spin only for a client that is gone: over TCP/IP, held aims were seen to arrive
// 200 to 270 ms late, several at once, because each side waited for the other's acknowledgement.
inline constexpr uint32_t HostSilenceFrames = 25;
inline constexpr uint32_t ManaIntervalFrames = 25;
inline constexpr uint64_t KeyCastMs = 50;       // a quick-cast key selects and casts in its own key event
inline constexpr uint32_t MarkFrames = 12;      // how long a mark waits on the host for the cast sent just before it
inline constexpr int32_t NearRadius = 3;       // subtiles: a cursor this close keeps the last heading
inline constexpr int32_t NearRunway = 8;       // how far ahead that heading aims
inline constexpr int32_t StickRunway = 10;
inline constexpr int32_t MaxAimDistance = 40;  // the host accepts a point up to 50 subtiles away
inline constexpr int32_t HostAimDistance = 50;
inline constexpr float StickDeadZone = 0.25F;

struct Point {
	int32_t x = 0;
	int32_t y = 0;
	auto operator==(const Point&) const noexcept -> bool = default;
};

// The direction a spin moves in, in world subtiles. Unknown until a cast or an aim gave one.
struct Heading {
	float x = 0.0F;
	float y = 0.0F;
	bool known = false;

	void Set(float dx, float dy) noexcept {
		const float length = std::sqrt(dx * dx + dy * dy);
		if (length > 0.0001F) {
			x = dx / length;
			y = dy / length;
			known = true;
		}
	}
	[[nodiscard]] auto Ahead(Point from, int32_t distance) const noexcept -> Point {
		return known ? Point {from.x + static_cast<int32_t>(std::lround(x * static_cast<float>(distance))),
		                      from.y + static_cast<int32_t>(std::lround(y * static_cast<float>(distance)))}
		             : from;
	}
};

// Where a cursor at `cursor` sends a character at `from`; a cursor away from the character sets the heading
inline auto CursorAim(Point from, Point cursor, Heading& heading) noexcept -> Point {
	const int32_t dx = cursor.x - from.x, dy = cursor.y - from.y;
	const int64_t distance2 = static_cast<int64_t>(dx) * dx + static_cast<int64_t>(dy) * dy;
	if (distance2 <= NearRadius * NearRadius) {
		return heading.Ahead(from, NearRunway);
	}
	heading.Set(static_cast<float>(dx), static_cast<float>(dy));
	return distance2 > MaxAimDistance * MaxAimDistance ? heading.Ahead(from, MaxAimDistance) : cursor;
}

// The left stick (right and up positive) as a world direction, turned an eighth as the game turns it for walking (0x14c6ea):
// up is (-1, -1), right is (1, -1). A released stick keeps the heading.
inline auto StickAim(Point from, float stickX, float stickY, Heading& heading) noexcept -> Point {
	if (stickX * stickX + stickY * stickY > StickDeadZone * StickDeadZone) {
		heading.Set(stickX - stickY, -stickX - stickY);
	}
	return heading.Ahead(from, StickRunway);
}

// The game drops a command equal to the last one, and the host reads silence as a release: a repeated aim moves by one subtile.
inline auto Distinct(Point aim, Point last) noexcept -> Point {
	return aim == last ? Point {aim.x + 1, aim.y} : aim;
}

inline auto Sendable(Point aim) noexcept -> bool {
	return aim.x > 0 && aim.y > 0 && aim.x <= 0xFFFF && aim.y <= 0xFFFF;
}

inline auto HostAccepts(Point from, Point aim) noexcept -> bool {
	const int64_t dx = aim.x - from.x, dy = aim.y - from.y;
	return Sendable(aim) && dx * dx + dy * dy <= HostAimDistance * HostAimDistance;
}

// "This spin's hold is watched": an aim at a point no player can reach, sent when a watched spin starts
inline constexpr Point WatchedMark {1, 1};
// "The button was released", sent the same way when the client ends its spin
inline constexpr Point ReleasedMark {2, 1};

// What the client saw cast Whirlwind. Only a hold it can watch may steer a spin and end it; any other spin runs its line.
enum class Source : uint8_t { None, Button, Key };

// When the client last saw the button or key down
struct Hold {
	uint64_t at = 0;
	uint32_t updates = 0;  // client updates since then

	void Seen(uint64_t now) noexcept { *this = {.at = now}; }
	void Update() noexcept { ++updates; }
	[[nodiscard]] auto Lapsed(uint64_t now) const noexcept -> bool { return updates >= HoldGraceUpdates && now - at > HoldGraceMs; }
};

// Follows the client's input up to a cast. A mouse or controller button names its skill. No service names a quick-cast key's
// skill, but the game selects or casts it inside the key's own event, so a key that Whirlwind follows at once is its key.
struct CastSource {
	uint64_t buttonAt = 0;  // when a button that has Whirlwind was last down
	uint64_t keyAt = 0;     // the last key press
	uint32_t lastKey = 0;
	uint32_t key = 0;       // Whirlwind's key, 0 when unknown

	void ButtonDown(uint64_t now) noexcept { buttonAt = now; }
	void KeyDown(uint32_t code, uint64_t now) noexcept {
		lastKey = code;
		keyAt = now;
	}
	// The game selected a skill for a mouse button
	void Selected(bool whirlwind, uint64_t now) noexcept {
		if (lastKey == 0 || now - keyAt > KeyCastMs) {
			return;
		}
		if (whirlwind) {
			key = lastKey;
		} else if (key == lastKey) {
			key = 0;
		}
	}
	// The game casts Whirlwind. `keyHeld`: whether `key` is down
	auto Cast(bool keyHeld, uint64_t now) noexcept -> Source {
		if (now - buttonAt <= HoldGraceMs) {
			return Source::Button;
		}
		Selected(true, now);
		return key != 0 && (keyHeld || (key == lastKey && now - keyAt <= KeyCastMs)) ? Source::Key : Source::None;
	}
};

// What the client still has to do once the local player no longer spins
enum class Leftover : uint8_t { Nothing, Finish, Gone };

// `flags`: those of the unit's Whirlwind as just looked up, null when the unit no longer has it. A skill left active needs its
// client do, or the game refuses the next cast; one that is gone (its item was taken off) must not be touched.
inline auto AfterSpin(bool steered, const uint32_t* flags) noexcept -> Leftover {
	if (!steered) {
		return Leftover::Nothing;
	}
	if (flags == nullptr) {
		return Leftover::Gone;
	}
	return (*flags & FlagActive) != 0 ? Leftover::Finish : Leftover::Nothing;
}

// One player's spin on the host, in game frames. The first frame counts as an aim.
struct HostSpin {
	const void* unit = nullptr;
	uint32_t seen = 0;
	uint32_t aimed = 0;
	uint32_t charge = 0;
	uint32_t marked = 0;
	bool running = false;
	bool waiting = false;  // a mark came before its spin
	bool watched = false;  // the sender watches the hold: only then may a release or silence end the spin
	bool released = false;  // on a waiting mark: the release came before its spin too

	void Start(const void* who, uint32_t frame) noexcept {
		const bool mark = unit == who && waiting && frame - marked <= MarkFrames;
		*this = {.unit = who, .seen = frame, .aimed = frame, .charge = frame + ManaIntervalFrames, .running = true, .watched = mark,
		         .released = mark && released};
	}
	void Mark(const void* who, uint32_t frame, bool spinning) noexcept {
		if (spinning && Continues(who, frame)) {
			watched = true;
		} else {
			*this = {.unit = who, .marked = frame, .waiting = true};
		}
	}
	void Aim(uint32_t frame) noexcept {
		aimed = frame;
		watched = true;
		released = false;  // held again before the spin ended
	}
	void Release() noexcept { watched = released = true; }
	// The button was released before this host started the spin (BRODIABLO/Diablo#1887): the waiting mark keeps it for that spin
	void ReleaseEarly(const void* who) noexcept { released = unit == who && waiting; }
	[[nodiscard]] auto Continues(const void* who, uint32_t frame) const noexcept -> bool {
		return running && unit == who && frame - seen <= SpinGapFrames;
	}
	[[nodiscard]] auto Held(uint32_t frame) const noexcept -> bool { return !released && frame - aimed <= HostSilenceFrames; }
	auto ChargeDue(uint32_t frame) noexcept -> bool {
		if (static_cast<int32_t>(frame - charge) < 0) {
			return false;
		}
		charge = frame + ManaIntervalFrames;
		return true;
	}
};

}  // namespace pd2r::whirlwind_follow
