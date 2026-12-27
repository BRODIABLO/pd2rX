// Console `core-ui stash <word>` over the pause menu (BRODIABLO/Diablo#1733). A stash opened there stays drawn, D2R does
// not count it as open, so Esc does not close it, and Save and Exit asserts. The words that open the stash are refused
// while the menu is up; `count` opens nothing.
#pragma once
#include <cstdint>

namespace stash_console {

// Requests are 1-4 Personal/Materials/Maps/Bossing, 5 Gems / Runes (no word), 6 count, 100 + n shared page n
inline constexpr int32_t CombinedGems = 5, Count = 6;
inline constexpr char PauseReply[] = "core-ui stash: close the pause menu first";

constexpr auto PauseRefuses(int32_t request, bool pauseUp) noexcept -> bool {
	return pauseUp && request != Count;
}

}  // namespace stash_console
