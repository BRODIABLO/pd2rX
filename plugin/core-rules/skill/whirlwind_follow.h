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
inline constexpr uint64_t HoldGraceMs = 120;    // a held button reports once per frame; this long without one is a release
inline constexpr uint64_t AimIntervalMs = 40;   // one game frame between two aims
// The client's grace in game frames, one for rounding and one for the way to the host
inline constexpr uint32_t HostGraceFrames = static_cast<uint32_t>((HoldGraceMs + 39) / 40 + 2);
inline constexpr uint32_t ManaIntervalFrames = 25;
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

// One player's spin on the host, in game frames. The first frame counts as an aim, so a click spins for the grace.
struct HostSpin {
	const void* unit = nullptr;
	uint32_t seen = 0;
	uint32_t aimed = 0;
	uint32_t charge = 0;

	void Start(const void* who, uint32_t frame) noexcept {
		*this = {who, frame, frame, frame + ManaIntervalFrames};
	}
	// Whirlwind's do function runs every frame of a spin: a longer gap is a new spin
	[[nodiscard]] auto Continues(const void* who, uint32_t frame) const noexcept -> bool {
		return unit == who && frame - seen <= HostGraceFrames;
	}
	[[nodiscard]] auto Held(uint32_t frame) const noexcept -> bool { return frame - aimed <= HostGraceFrames; }
	auto ChargeDue(uint32_t frame) noexcept -> bool {
		if (static_cast<int32_t>(frame - charge) < 0) {
			return false;
		}
		charge = frame + ManaIntervalFrames;
		return true;
	}
};

}  // namespace pd2r::whirlwind_follow
