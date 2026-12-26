// core-events: the ear an Invader drops on its death (BRODIABLO/Diablo#1712). No engine types, so the build proves it.
#pragma once

#include <cstdint>

namespace pd2::invader_ear {

// D2R's item code: the four characters, the first in the low byte
constexpr auto Code(const char (&s)[5]) noexcept -> uint32_t {
	return static_cast<uint32_t>(s[0]) | static_cast<uint32_t>(s[1]) << 8 | static_cast<uint32_t>(s[2]) << 16 |
	       static_cast<uint32_t>(s[3]) << 24;
}

// By Invader class: Amazon, Assassin, Barbarian, Druid, Necromancer, Paladin, Sorceress
inline constexpr uint32_t ClassEars[] = {Code("ivez"), Code("ivea"), Code("iveb"), Code("ived"),
                                         Code("iven"), Code("ivep"), Code("ives")};
// No Invader is a Warlock: each one has a 1 in WarlockOdds chance to drop the Warlock's ear in place of its own, so all
// eight ears are equally common
inline constexpr uint32_t WarlockEar = Code("ivew");
inline constexpr uint32_t WarlockOdds = 8;

// The one ear of an Invader of class `which` (0-6), from a uniform roll
constexpr auto EarOf(int32_t which, uint32_t roll) noexcept -> uint32_t {
	return roll % WarlockOdds == 0 ? WarlockEar : ClassEars[which];
}

static_assert([] {  // over every class and roll: 7 of 56 the Warlock's (1 in 8), and 7 of 56 each class's own
	int warlock = 0, own[7] = {};
	for (int32_t c = 0; c < 7; ++c) {
		for (uint32_t r = 0; r < WarlockOdds; ++r) {
			const uint32_t ear = EarOf(c, r);
			if (ear == WarlockEar) {
				++warlock;
			} else if (ear == ClassEars[c]) {
				++own[c];
			} else {
				return false;
			}
		}
	}
	for (const int n : own) {
		if (n != 7) {
			return false;
		}
	}
	return warlock == 7;
}());

}  // namespace pd2::invader_ear
