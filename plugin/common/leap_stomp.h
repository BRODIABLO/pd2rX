// Which landing stomp of Enhanced Effects a Leap or Leap Attack landing starts (BRODIABLO/Diablo#1984). No engine or SDK
// types, so tests/leap_stomp_check.cpp builds it on the host.
#pragma once

#include <cstddef>
#include <cstdint>

namespace pd2::leap_stomp {

// Sounds.txt row numbers, as the SoundService listener gives them (tools/tests/test_sounds.py holds them to the table).
inline constexpr uint32_t LeapTakeoffRow = 2514;  // barbarian_leap_1, Leap's stsoundclass: Leap Attack has none
inline constexpr uint32_t LandingRow = 2517;      // barbarian_leap_land: every landing of both skills

// How long a Leap takeoff waits for its landing. A flight takes under a second; a Leap that never lands (death, a new
// game) must not give the next Leap Attack its stomp.
inline constexpr uint64_t FlightMs = 3000;

// The units in a Leap. One thread only.
class Landings {
public:
	void Takeoff(uint64_t unit, uint64_t now) noexcept {
		Flight* slot = &flights_[0];
		for (Flight& flight : flights_) {
			if (flight.unit == unit) {
				slot = &flight;
				break;
			}
			if (flight.until < slot->until) {
				slot = &flight;  // else a free one, else the oldest
			}
		}
		*slot = {unit, now + FlightMs};
	}

	// The Sounds.txt name of the one stomp of this landing. It uses the takeoff up.
	auto Land(uint64_t unit, uint64_t now) noexcept -> const char* {
		for (Flight& flight : flights_) {
			if (flight.unit == unit && flight.until >= now) {
				flight = {};
				return "leapstomp_hd1";
			}
		}
		return "warstomp_hd1";
	}

private:
	struct Flight {
		uint64_t unit = 0;  // 0: free (D2RL::InvalidUnitHandle)
		uint64_t until = 0;
	};
	Flight flights_[16] = {};  // one per player and a few to spare
};

}  // namespace pd2::leap_stomp
