// core-rules: Twister and Tornado shorten Gust's running cooldown (#2222, PD2 srvdo 118): the numbers, without engine types,
// so tests/gust_cooldown_check.cpp builds them on the host.
#pragma once

#include <algorithm>
#include <cstdint>

namespace pd2::gust {

constexpr uint32_t Gust = 442, Twister = 240, Tornado = 245;

constexpr auto Shortens(uint32_t skillId) noexcept -> bool { return skillId == Twister || skillId == Tornado; }

// The frames left after a cast that takes `frames` off. At least one stays, as in PD2; no cooldown never becomes one.
constexpr auto Shorten(int32_t left, int32_t frames) noexcept -> int32_t {
	if (left <= 0 || frames <= 0) {
		return left;
	}
	return static_cast<int32_t>(std::max(int64_t {1}, int64_t {left} - frames));
}

}  // namespace pd2::gust
