// core-ui: pd2rX, the identify cursor while a right-click material is armed (BRODIABLO/Diablo#1899).
// The game keeps one picture handle per cursor mode. Pointing the hand's four modes at the identify picture changes
// what is drawn and nothing else: the game stays in its own mode, so a click is still a plain click and identifies nothing.
// No engine or SDK types, so plugin/tests/armed_cursor_check.cpp covers it.
#pragma once

#include <cstddef>
#include <cstdint>

namespace pd2rx::armed_cursor {

// The game's cursor table, one entry per mode
struct Mode {
	int32_t art, next;
	float frames;
	uint32_t flags;
	uint64_t picture;
};
static_assert(sizeof(Mode) == 24 && offsetof(Mode, picture) == 16);

inline constexpr size_t HandModes = 4;  // 0 the hand, 3 the hand at rest after five idle seconds, 1 and 2 to and from it. 5 and 6 aim.
// Mode 3 also carries an item. A material cannot be armed or stay armed with one on the cursor.

class Swap {
public:
	// Each frame. `identify` 0: the game has not made that picture, so the hand stays. Returns whether the picture is on.
	auto Set(Mode* modes, uint64_t identify, bool armed) noexcept -> bool {
		if (!armed || identify == 0 || (on_ != 0 && on_ != identify)) {
			Restore(modes);
			if (!armed || identify == 0) {
				return false;
			}
		}
		for (size_t i = 0; i < HandModes; ++i) {
			if (modes[i].picture != identify) {  // the first frame, or the game made its pictures again
				own_[i] = modes[i].picture;
				modes[i].picture = identify;
			}
		}
		on_ = identify;
		return true;
	}

private:
	void Restore(Mode* modes) noexcept {
		for (size_t i = 0; on_ != 0 && i < HandModes; ++i) {
			if (modes[i].picture == on_) {  // anything else is the game's own newer picture
				modes[i].picture = own_[i];
			}
		}
		on_ = 0;
	}

	uint64_t on_ = 0;  // the identify picture written over the hand, 0 when it is not
	uint64_t own_[HandModes] {};
};

}  // namespace pd2rx::armed_cursor
