// Native PD2 maps, B1 (#2360): the pure parts of the spell 16 open (native_open.cpp), with no engine types so the host
// check (plugin/tests/native_open_check.cpp) runs them.
//
// The use-consume patch is ported from Cartographer's src/core/consume_patch.h (d2r-tools, MIT, same owner):
// D2R's item-use handler (0x4f40c0, build 93847) calls ItemSpellUse (void) and then removes the item when byte +1 of its
// use descriptor is set:
//   +0  48 8B 44 24 78        mov rax, [rsp+0x78]       ; the descriptor
//   +5  44 88 65 A0           mov [rbp-0x60], r12b      ; r12 is 0 here: clears the handler's portal guard flag
//   +9  44 38 60 01           cmp [rax+1], r12b
//   +13 0F 84 rel32           je  keep                  ; skips the removal block
// The patch keeps the guard clear and also skips the removal when the use hook returned al = 0 (al = 0xFF consumes):
//   +0  44 88 65 A0           mov [rbp-0x60], r12b
//   +4  48 8B 4C 24 78        mov rcx, [rsp+0x78]       ; rcx is written again on every path before it is read
//   +9  22 41 01              and al, [rcx+1]
//   +12 0F 84 rel32+1         je  keep                  ; same target, one byte earlier
//   +18 90
#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <iterator>
#include <string>
#include <string_view>
#include <vector>

namespace native_open {

// --- Entry rules, in PD2's order (ProjectDiablo.dll 0x383060; old core-maps map_open.cpp Refusal) ---------------------

enum class Refusal : uint8_t { None, NoMap, NotHell, CharLevel, NoRite, NotHarrogath, AlreadyOpen, NoDs1 };

inline constexpr int32_t Hell = 2;
inline constexpr int32_t MinCharLevel = 80;
inline constexpr int32_t Harrogath = 109;

struct Facts {
	int32_t tier;        // TierOf(the item's len): 0 when it names no level a map opens
	int32_t difficulty;  // the game's
	int32_t charLevel;
	bool riteDone;       // Rite of Passage done in Hell
	int32_t where;       // the level the player stands in
	int32_t openings;    // the game's 'MAPS' counter: maps and uber areas opened so far
	bool ds1Installed = true;  // every preset DS1 of the level is in the mod (PD2R's, not PD2's: phase0-tables, lvlprest)
};

// PD2's gates, then ours: a level whose DS1 is not installed crashes D2R's portal open, so the map stays (plain install)
constexpr auto RefusalOf(const Facts& f) noexcept -> Refusal {
	return f.tier == 0                  ? Refusal::NoMap
	       : f.difficulty != Hell       ? Refusal::NotHell
	       : f.charLevel < MinCharLevel ? Refusal::CharLevel
	       : !f.riteDone                ? Refusal::NoRite
	       : f.where != Harrogath       ? Refusal::NotHarrogath
	       : f.openings > 0             ? Refusal::AlreadyOpen
	       : !f.ds1Installed            ? Refusal::NoDs1
	                                    : Refusal::None;
}

// The DS1 files (File1..File<Files>, as written) of `level`'s lvlprest row in the table's text; empty when no row names
// the level or the header lacks the columns.
inline auto Ds1Files(std::string_view text, int32_t level) -> std::vector<std::string> {
	const auto cells = [](std::string_view line) {
		std::vector<std::string_view> out;
		for (size_t start = 0;;) {
			const size_t tab = line.find('\t', start);
			out.push_back(line.substr(start, tab == std::string_view::npos ? std::string_view::npos : tab - start));
			if (tab == std::string_view::npos) {
				return out;
			}
			start = tab + 1;
		}
	};
	const auto lineAt = [&](size_t& pos) {
		const size_t end = std::min(text.find('\n', pos), text.size());
		std::string_view line = text.substr(pos, end - pos);
		pos = end + 1;
		return !line.empty() && line.back() == '\r' ? line.substr(0, line.size() - 1) : line;
	};
	size_t pos = 0;
	const std::vector<std::string_view> header = cells(lineAt(pos));
	const auto column = [&](std::string_view name) {
		const auto it = std::find(header.begin(), header.end(), name);
		return it == header.end() ? -1 : static_cast<int>(it - header.begin());
	};
	const int levelId = column("LevelId"), files = column("Files"), file1 = column("File1");
	if (levelId < 0 || files < 0 || file1 < 0) {
		return {};
	}
	const std::string id = std::to_string(level);
	while (pos < text.size()) {
		const std::vector<std::string_view> row = cells(lineAt(pos));
		if (static_cast<int>(row.size()) <= std::max(levelId, files) || row[levelId] != id) {
			continue;
		}
		std::vector<std::string> out;
		const int count = std::atoi(std::string(row[files]).c_str());
		for (int i = 0; i < count && file1 + i < static_cast<int>(row.size()) && i < 6; ++i) {
			out.emplace_back(row[file1 + i]);
		}
		return out;
	}
	return {};
}

// --- Tiers of the native map block 171-223 (PD2 s14; docs/research/pd2-native-maps/phase0-tables.md, section 2) ------
// 0: no map item opens it: the event level 220 (PD2 207). The 16 levels on PD2's map level types (lvltypes 36-47) open
// since #2370.
inline constexpr int32_t FirstTierLevel = 171;
inline constexpr int8_t Tiers[] = {
	2,           // 171 Ruined Cistern
	3, 2, 2, 1,  // 172 Siege, 173 Sewers, 174 Arcane, 175 Kurast
	3, 1, 1, 3,  // 176 River of Blood, 177 Lava, 178 Ice, 179 Desert
	1, 3, 2, 1,  // 180 Jungle, 181 Fortress, 182 Throne, 183 Tomb
	3, 1, 2, 1,  // 184 Graveyard, 185 Caldeum, 186 Pandemonium, 187 Spider
	2, 4, 4, 1,  // 188 Frozen Forest, 189 Realm of Terror, 190 Hole of Terror, 191 Library
	1, 3, 4, 4,  // 192 Westmarch, 193 Crypts, 194 Sanctuary of Sin, 195 Black Abyss
	2, 5, 5, 5,  // 196 Ashen Plains, 197 Zhar Library, 198 Zhar Rivers, 199 Zhar Ice
	5, 5, 5, 5,  // 200 Zhar Kurast, 201 Outer Void, 202 Hellcaves, 203 Hellcave Fortress
	5, 5, 4, 4,  // 204 Fallen Gardens, 205 Diamond Gate, 206 Kanemith Outside, 207 Kanemith Dungeon
	3, 3, 5, 2,  // 208 Skovos, 209 Demon Road, 210 Imperial Palace, 211 Halls of Torture
	5, 5, 5, 5,  // 212 Imperial Boss, 213 Ureh City, 214 Nemyr Monastery, 215 Djinn's Domain
	5, 5, 5, 3,  // 216 Djinn Red, 217 Djinn Boss, 218 Na-Krul, 219 Kyovashad
	0, 1, 2, 2,  // 220 Tomb Event (event level), 221 Poisoned Well, 222 Dark Temple, 223 Descent
};
inline constexpr int32_t TierLevels = static_cast<int32_t>(sizeof(Tiers));

constexpr auto TierOf(int32_t level) noexcept -> int32_t {
	return level >= FirstTierLevel && level < FirstTierLevel + TierLevels ? Tiers[level - FirstTierLevel] : 0;
}

// Horazon's portal level (PD2 0x377ca0, docs/pd2/map-system-dll.md section 4): a tiered map (T1-T3) of the dying
// monster's tier or the next, never `current`, and `built` (its DS1 is installed); the `roll`-th of them (mod their
// count). 0 when none or tier is not 1-3.
constexpr auto HorazonLevel(int32_t current, int32_t tier, uint32_t roll, bool (*built)(int32_t) noexcept) noexcept -> int32_t {
	if (tier < 1 || tier > 3) {
		return 0;
	}
	const auto fits = [&](int32_t level) {
		return level != current && TierOf(level) >= tier && TierOf(level) <= std::min(tier + 1, 3) && built(level);
	};
	uint32_t count = 0;
	for (int32_t level = FirstTierLevel; level < FirstTierLevel + TierLevels; ++level) {
		count += fits(level) ? 1 : 0;
	}
	for (int32_t level = FirstTierLevel, n = 0; count != 0 && level < FirstTierLevel + TierLevels; ++level) {
		if (fits(level) && static_cast<uint32_t>(n++) == roll % count) {
			return level;
		}
	}
	return 0;
}

// The 16 levels on PD2's map level types (levels.txt LevelType 36-47, #2370): they need core-ui's automap hook
inline constexpr int32_t MapTypeLevels[] = {192, 196, 202, 203, 206, 207, 209, 211, 215, 216, 217, 218, 219, 221, 222, 223};

constexpr auto OnMapType(int32_t level) noexcept -> bool {
	return std::find(std::begin(MapTypeLevels), std::end(MapTypeLevels), level) != std::end(MapTypeLevels);
}

// Every preset DS1 of the native map level is installed (native_open.cpp; false before its part has read lvlprest), and
// a level on a map type also has core-ui's automap hook (pd2r.level-types.v1)
auto LevelBuilt(int32_t level) noexcept -> bool;

// --- The map portal beside the waypoint (BRODIABLO/Diablo#1986) -----------------------------------------------------
// D2R opens the portal on the free spot nearest the player, who may stand on the waypoint: a click on the portal's
// middle then opens the waypoint menu. Coordinates are game tiles; x - y runs left to right on the screen, x + y down.

struct Spot {
	int32_t x, y;
	constexpr auto operator==(const Spot&) const noexcept -> bool = default;
};

inline constexpr int32_t WaypointSide = 10;  // x - y from the waypoint to a moved portal; 10 was clean in game

// The portal stands where the waypoint takes its clicks (measured in Harrogath)
constexpr auto OnWaypoint(Spot portal, Spot waypoint) noexcept -> bool {
	const int32_t dx = portal.x - waypoint.x, dy = portal.y - waypoint.y;
	return dx - dy > -9 && dx - dy < 9 && dx + dy > -8 && dx + dy < 15;
}

// The spot straight left or right of the waypoint (on the screen), as high as `portal`: the nearer side, or the other one.
// An odd height moves one tile toward the waypoint's, since both sums must be even.
constexpr auto BesideWaypoint(Spot portal, Spot waypoint, bool otherSide) noexcept -> Spot {
	const int32_t dx = portal.x - waypoint.x, dy = portal.y - waypoint.y;
	const int32_t down = (dx + dy) / 2;
	const bool right = (dx - dy > 0) != otherSide;
	const int32_t side = right ? WaypointSide / 2 : -WaypointSide / 2;
	return {waypoint.x + down + side, waypoint.y + down - side};
}

// Where the portal goes: `stock`, D2R's own spot, unless it is on the waypoint; then the free spot `search` finds near one
// side, else near the other, else `stock` after all. `search(Spot wanted, Spot* found)` is false when nothing is free.
template <typename Search>
constexpr auto PortalSpot(Spot stock, Spot waypoint, Search&& search) noexcept -> Spot {
	if (!OnWaypoint(stock, waypoint)) {
		return stock;
	}
	for (const bool otherSide : {false, true}) {
		Spot found {};
		if (search(BesideWaypoint(stock, waypoint, otherSide), &found) && !OnWaypoint(found, waypoint)) {
			return found;
		}
	}
	return stock;
}

// --- The use-consume patch (Cartographer's, see the top) ------------------------------------------------------------

inline constexpr const char* UseConsumeSignature = "48 8B 44 24 78 44 88 65 A0 44 38 60 01 0F 84 ?? ?? ?? ?? 8B 45 F0 85 C0";
inline constexpr size_t UseConsumePatchSize = 19;
inline constexpr uint8_t UseConsumeKeep = 0x00;    // the use hook's al: leave the item
inline constexpr uint8_t UseConsumeRemove = 0xFF;  // the use hook's al: the game removes the item as before

// Fills `out` from the live bytes at the site; false when they are not the recorded instructions (the patch stays off).
constexpr auto MakeUseConsumePatch(const uint8_t* live, uint8_t* out) noexcept -> bool {
	constexpr uint8_t head[] = {0x48, 0x8B, 0x44, 0x24, 0x78, 0x44, 0x88, 0x65, 0xA0, 0x44, 0x38, 0x60, 0x01, 0x0F, 0x84};
	constexpr uint8_t body[] = {0x44, 0x88, 0x65, 0xA0, 0x48, 0x8B, 0x4C, 0x24, 0x78, 0x22, 0x41, 0x01, 0x0F, 0x84};
	if (live == nullptr || out == nullptr) {
		return false;
	}
	for (size_t i = 0; i < sizeof(head); ++i) {
		if (live[i] != head[i]) {
			return false;
		}
	}
	const uint32_t raw = static_cast<uint32_t>(live[15]) | static_cast<uint32_t>(live[16]) << 8 |
	                     static_cast<uint32_t>(live[17]) << 16 | static_cast<uint32_t>(live[18]) << 24;
	if (raw >= 0x7fffffffu) {
		return false;  // the removal block follows the je: the target is forward (and rel + 1 must fit)
	}
	for (size_t i = 0; i < sizeof(body); ++i) {
		out[i] = body[i];
	}
	const uint32_t moved = raw + 1;
	for (size_t i = 0; i < 4; ++i) {
		out[14 + i] = static_cast<uint8_t>(moved >> (8 * i));
	}
	out[18] = 0x90;
	return true;
}

}  // namespace native_open
