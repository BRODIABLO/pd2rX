// Merc Belt's pure rules: belt rows, which potion to drink, what it heals, and where a potion falls. No engine types;
// tests/merc_belt_check.cpp checks them.
#pragma once

#include <array>
#include <cstdint>
#include <cstdio>
#include <string>
#include <string_view>

namespace merc_belt {

inline constexpr int Columns = 4, Rows = 4, Cells = Columns * Rows;

// The page's row 3 is the belt's first row, as in the player's belt: rows open from the bottom up.
inline constexpr auto RowOpen(int y, int rows) noexcept -> bool { return y >= Rows - rows; }

// belts.txt numboxes (4 a row) to rows; a mercenary with no belt has one row, as a player has.
inline constexpr auto RowsOf(int boxes) noexcept -> int {
	const int rows = boxes / Columns;
	return rows < 1 ? 1 : rows > Rows ? Rows : rows;
}

// The monster classes of hireling.txt.
inline constexpr uint32_t Hirelings[] = {271, 338, 359, 560, 561, 1073, 1322};
inline constexpr auto IsHireling(uint32_t monster) noexcept -> bool {
	for (const uint32_t id : Hirelings) {
		if (id == monster) {
			return true;
		}
	}
	return false;
}

enum class Kind : uint8_t { None, Healing, Rejuvenation, Other };

inline constexpr auto Code(const char (&text)[4]) noexcept -> uint32_t {
	return static_cast<uint32_t>(static_cast<uint8_t>(text[0])) | static_cast<uint32_t>(static_cast<uint8_t>(text[1])) << 8 |
	       static_cast<uint32_t>(static_cast<uint8_t>(text[2])) << 16 | 0x20000000u;
}

// armor.txt's belts and their `belt` value, a belts.txt row: the SDK gives no column of the merged item table.
struct WornBelt {
	uint32_t code;
	uint32_t row;
};
inline constexpr WornBelt Belts[] = {
	{Code("lbl"), 1}, {Code("vbl"), 4}, {Code("mbl"), 0}, {Code("tbl"), 5}, {Code("hbl"), 3},
	{Code("zlb"), 6}, {Code("zvb"), 6}, {Code("zmb"), 6}, {Code("ztb"), 6}, {Code("zhb"), 6},
	{Code("ulc"), 6}, {Code("uvc"), 6}, {Code("umc"), 6}, {Code("utc"), 6}, {Code("uhc"), 6},
};
// The belts.txt row of a belt; -1 for no belt.
inline constexpr auto BeltRow(uint32_t code) noexcept -> int {
	for (const WornBelt& b : Belts) {
		if (b.code == code) {
			return static_cast<int>(b.row);
		}
	}
	return -1;
}

// The potions of misc.txt: a healing potion's stat1 (hpregen) and len, a rejuvenation potion's percent of life.
struct Potion {
	uint32_t code;
	Kind kind;
	int amount;
	int frames;
};
inline constexpr Potion Potions[] = {
	{Code("hp1"), Kind::Healing, 30, 192},      {Code("hp2"), Kind::Healing, 60, 160},
	{Code("hp3"), Kind::Healing, 100, 171},     {Code("hp4"), Kind::Healing, 180, 192},
	{Code("hp5"), Kind::Healing, 320, 256},     {Code("rvs"), Kind::Rejuvenation, 35, 0},
	{Code("rvl"), Kind::Rejuvenation, 65, 0},
};
inline constexpr auto Find(uint32_t code) noexcept -> const Potion* {
	for (const Potion& p : Potions) {
		if (p.code == code) {
			return &p;
		}
	}
	return nullptr;
}

// The game's potion function gives a unit that is no player twice the healing potion's life, spread over its length,
// and stores life in 1/256 points. This is the hpregen value of the healing state.
inline constexpr auto RegenPerFrame(const Potion& p) noexcept -> int { return p.frames > 0 ? p.amount * 2 * 256 / p.frames : 0; }

// A rejuvenation potion's life in 1/256 points, stopped at the maximum.
inline constexpr auto RejuvenationLife(const Potion& p, int32_t life, int32_t maxLife) noexcept -> int32_t {
	const auto add = static_cast<int64_t>(maxLife) * p.amount / 100;
	const auto room = static_cast<int64_t>(maxLife) - life;
	return static_cast<int32_t>(add < room ? add : room > 0 ? room : 0);
}

struct Settings {
	bool on = true;
	int healing = 50;       // percent of life; 0 never drinks
	int rejuvenation = 25;
};
inline constexpr auto Percent(int v) noexcept -> int { return v < 0 ? 0 : v > 100 ? 100 : v; }

inline constexpr auto Below(int32_t life, int32_t maxLife, int percent) noexcept -> bool {
	return static_cast<int64_t>(life) * 100 < static_cast<int64_t>(maxLife) * percent;
}

using Grid = std::array<Kind, Cells>;  // y * Columns + x

// The first potion of a kind, bottom row first, then left to right; -1 when there is none.
inline constexpr auto FirstOf(const Grid& grid, Kind kind) noexcept -> int {
	for (int y = Rows - 1; y >= 0; --y) {
		for (int x = 0; x < Columns; ++x) {
			if (grid[static_cast<size_t>(y * Columns + x)] == kind) {
				return y * Columns + x;
			}
		}
	}
	return -1;
}

// The cell to drink now, or -1. Rejuvenation comes first; a healing potion waits until the running one ends.
inline constexpr auto Drink(const Settings& s, const Grid& grid, int32_t life, int32_t maxLife, bool healing) noexcept -> int {
	if (!s.on || life <= 0 || maxLife <= 0) {
		return -1;
	}
	if (Below(life, maxLife, s.rejuvenation)) {
		if (const int cell = FirstOf(grid, Kind::Rejuvenation); cell >= 0) {
			return cell;
		}
	}
	return !healing && Below(life, maxLife, s.healing) ? FirstOf(grid, Kind::Healing) : -1;
}

// The free cell a sent potion goes to: the lowest open row first, then left to right; -1 when the open rows are full.
inline constexpr auto FreeCell(const Grid& grid, int rows) noexcept -> int {
	for (int y = Rows - 1; y >= 0 && RowOpen(y, rows); --y) {
		for (int x = 0; x < Columns; ++x) {
			if (grid[static_cast<size_t>(y * Columns + x)] == Kind::None) {
				return y * Columns + x;
			}
		}
	}
	return -1;
}

// One potion to move: down its column to the lowest free cell, else out of a closed row to a free open cell, else out of
// the belt (to == Out). from == -1: nothing to move.
inline constexpr int Out = Cells;
struct Move {
	int from = -1;
	int to = -1;
};
inline constexpr auto NextMove(const Grid& grid, int rows) noexcept -> Move {
	const auto at = [&](int x, int y) { return grid[static_cast<size_t>(y * Columns + x)]; };
	for (int x = 0; x < Columns; ++x) {
		for (int y = Rows - 1; y > 0; --y) {
			if (at(x, y) != Kind::None) {
				continue;
			}
			for (int above = y - 1; above >= 0; --above) {
				if (at(x, above) != Kind::None) {
					return {above * Columns + x, y * Columns + x};
				}
			}
		}
	}
	for (int y = 0; y < Rows && !RowOpen(y, rows); ++y) {
		for (int x = 0; x < Columns; ++x) {
			if (at(x, y) == Kind::None) {
				continue;
			}
			const int free = FreeCell(grid, rows);
			return {y * Columns + x, free >= 0 ? free : Out};
		}
	}
	return {};
}

// The settings file: three "key = value" lines; an unknown or broken line keeps the default.
inline auto Text(const Settings& s) -> std::string {
	char text[160];
	std::snprintf(text, sizeof(text), "drink_potions = %s\nhealing_below = %d\nrejuvenation_below = %d\n", s.on ? "true" : "false",
	              s.healing, s.rejuvenation);
	return text;
}
inline auto Parse(std::string_view text) -> Settings {
	Settings s;
	while (!text.empty()) {
		const size_t end = text.find('\n');
		const std::string line(text.substr(0, end));
		text = end == std::string_view::npos ? std::string_view {} : text.substr(end + 1);
		char word[8] {};
		int value = 0;
		if (std::sscanf(line.c_str(), " drink_potions = %7[a-z]", word) == 1) {
			s.on = std::string_view(word) != "false";
		} else if (std::sscanf(line.c_str(), " healing_below = %d", &value) == 1) {
			s.healing = Percent(value);
		} else if (std::sscanf(line.c_str(), " rejuvenation_below = %d", &value) == 1) {
			s.rejuvenation = Percent(value);
		}
	}
	return s;
}

}  // namespace merc_belt
