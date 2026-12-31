// core-ui: pd2rX, an ethereal weapon or armor that a corruption turns into a rare stays ethereal (BRODIABLO/Diablo#2181), as PD2's
// Cube does it (ProjectDiablo.dll 0x3671a9, 0x367275). cubemain.txt holds the rule: a row with input `eth` and output
// `usetype,rar,eth` stands ahead of each `usetype,rar` row. D2R's Cube reads the flag itself (0x52766b); the right click
// (core-ui binds/shard_corrupt.cpp) creates its item through the SDK and asks here. No engine types.
#pragma once

#include <cstdint>
#include <cstring>

namespace pd2rx::ethereal {

inline constexpr int CubeOutputFlags = 0x5e;      // uint16 in a cubemain record: output A's flags
inline constexpr uint16_t CubeOutputEthereal = 4;  // `eth`

// Whether a compiled cubemain row makes an ethereal item
inline auto RowMakesEthereal(const uint8_t* record) noexcept -> bool {
	uint16_t flags = 0;
	std::memcpy(&flags, record + CubeOutputFlags, sizeof(flags));
	return (flags & CubeOutputEthereal) != 0;
}

}  // namespace pd2rx::ethereal
