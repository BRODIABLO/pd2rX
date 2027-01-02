// A Hell Terror Zone holds as many monsters as PD2's corrupted zone (BRODIABLO/Diablo#2401). PD2's ProjectDiablo.dll
// (0x102ffb39-0x102ffc65) multiplies the MonDen of each level of the corrupted group; 0x1019a710 fills its 37 groups of
// levels and 0x1019b0e0 the multipliers. Level ids 1-131 are the same in D2R. A level PD2 never corrupts keeps its own density.
// No engine types, so plugin/tests/terror_density_check.cpp runs it; map_events.cpp applies it per room.
#pragma once

#include "native_area.h"

#include <cstdint>

namespace terror_density {

constexpr uint8_t Hell = 2;

struct Zone {
	int16_t level;
	float by;
};
inline constexpr Zone Zones[] = {
	{2, 3.5f}, {8, 3.0f},
	{3, 3.0f}, {9, 2.5f}, {13, 2.5f},
	{4, 3.5f}, {38, 3.5f},
	{5, 2.8f}, {10, 2.5f}, {14, 2.5f},
	{6, 3.4f}, {11, 2.5f}, {15, 4.0f},
	{7, 3.0f}, {12, 2.0f}, {16, 2.0f},
	{17, 3.5f}, {18, 2.7f}, {19, 2.7f},
	{21, 3.0f}, {22, 3.0f}, {23, 3.0f}, {24, 3.0f}, {25, 3.0f},
	{26, 3.0f}, {27, 2.5f}, {28, 2.5f},
	{29, 4.0f}, {30, 4.0f}, {31, 4.0f}, {32, 3.0f}, {33, 3.0f},
	{34, 4.5f}, {35, 4.0f}, {36, 4.5f}, {37, 2.5f},
	{39, 1.0f},
	{41, 2.5f}, {55, 2.5f}, {59, 2.5f},
	{42, 3.0f}, {56, 2.0f}, {57, 2.0f}, {60, 2.0f},
	{43, 3.0f}, {62, 2.0f}, {63, 2.0f}, {64, 2.0f},
	{44, 3.0f}, {58, 2.0f}, {61, 2.5f}, {65, 2.5f},
	{46, 1.8f}, {66, 2.0f}, {67, 2.0f}, {68, 2.0f}, {69, 2.0f}, {70, 2.0f}, {71, 2.0f}, {72, 2.0f},
	{47, 2.5f}, {48, 2.5f}, {49, 2.5f}, {51, 2.5f}, {52, 3.0f}, {53, 3.0f}, {54, 3.0f},
	{74, 1.5f},
	{76, 1.5f}, {84, 2.2f}, {85, 2.2f},
	{77, 1.5f}, {86, 1.5f}, {87, 1.5f}, {90, 3.0f},
	{78, 1.1f}, {88, 2.2f}, {89, 2.2f}, {91, 2.2f},
	{79, 3.3f}, {92, 3.7f}, {93, 3.7f},
	{80, 2.8f}, {94, 3.0f}, {95, 3.0f},
	{81, 3.0f}, {96, 3.0f}, {97, 3.0f},
	{82, 3.0f}, {83, 2.0f}, {98, 3.0f}, {99, 3.0f},
	{100, 3.2f}, {101, 3.5f}, {102, 3.5f},
	{104, 2.0f}, {105, 2.0f},
	{106, 2.3f}, {107, 2.0f},
	{108, 2.5f},
	{110, 2.0f}, {111, 2.0f},
	{112, 2.5f}, {113, 2.0f}, {114, 2.0f},
	{115, 2.2f}, {116, 2.7f}, {117, 2.5f},
	{118, 2.3f}, {119, 2.5f},
	{121, 2.0f}, {122, 2.0f}, {123, 2.0f}, {124, 2.0f},
	{125, 1.0f}, {126, 1.0f}, {127, 1.0f},
	{128, 3.0f}, {129, 3.0f}, {130, 3.0f}, {131, 2.5f},
};

constexpr auto Multiplier(int32_t level) noexcept -> float {
	for (const Zone& zone : Zones) {
		if (zone.level == level) {
			return zone.by;
		}
	}
	return 1.0f;
}

// Raises a level's MonDen while one room takes its monsters, then puts it back: the zone rotates during a game, so a
// room filled after the rotation must not keep the last zone's density.
class RoomDensity {
public:
	RoomDensity(uint32_t* den, uint8_t difficulty, int32_t level, bool terrorized) noexcept {
		if (den != nullptr && difficulty == Hell && terrorized && Multiplier(level) != 1.0f) {
			den_ = den;
			before_ = *den;
			*den = native_area::Scaled(before_, Multiplier(level));
		}
	}
	~RoomDensity() {
		if (den_ != nullptr) {
			*den_ = before_;
		}
	}
	RoomDensity(const RoomDensity&) = delete;
	auto operator=(const RoomDensity&) -> RoomDensity& = delete;
	[[nodiscard]] auto Raised() const noexcept -> bool { return den_ != nullptr; }
	[[nodiscard]] auto Before() const noexcept -> uint32_t { return before_; }

private:
	uint32_t* den_ = nullptr;
	uint32_t before_ = 0;
};

}  // namespace terror_density
