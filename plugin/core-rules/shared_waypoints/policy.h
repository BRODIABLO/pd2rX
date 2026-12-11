// Shared Waypoints policy (BRODIABLO/Diablo#853, decided in #834): which discovered waypoints one offline character may
// inherit from the others, ported from the Suite's public plugin (RuffnecKk-D2RLoader-Suite 04760c1,
// plugins/shared-waypoints/src/waypoint_policy.hpp and waypoint_profile.hpp), vanilla 39-slot layout only.
// No engine types: the host check (plugin/tests/shared_waypoints_check.cpp) builds it.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace pd2::waypoints {

// A difficulty's waypoint record holds one bit per waypoint slot (levels.txt Waypoint).
using WaypointMask = uint64_t;
inline constexpr unsigned SlotCount = 39;
inline constexpr WaypointMask Slots = (WaypointMask {1} << SlotCount) - 1;

// Slots whose inheritance waits on a quest the plugin cannot prove for the recipient: the Act II Arcane, Palace and
// Valley entries (15, 16, 17), the Durance of Hate (26), the Halls of Pain (35, Anya's portal, although its LevelDefs
// quest columns are zero) and the Worldstone Keep (38). A character keeps its own discoveries of them.
inline constexpr WaypointMask QuestGates = (WaypointMask {1} << 15) | (WaypointMask {1} << 16) | (WaypointMask {1} << 17) |
                                           (WaypointMask {1} << 26) | (WaypointMask {1} << 35) | (WaypointMask {1} << 38);

// The slots a recipient may inherit given its own record. Town waypoints are the game's act progression: they are never
// inherited before the recipient set them itself, so sharing cannot open an act.
constexpr auto Eligible(WaypointMask own) noexcept -> WaypointMask {
	constexpr WaypointMask lutGholein = WaypointMask {1} << 9, kurastDocks = WaypointMask {1} << 18,
	                       fortress = WaypointMask {1} << 27, harrogath = WaypointMask {1} << 30;
	WaypointMask acts = Slots;
	if ((own & lutGholein) == 0) {
		acts = lutGholein - 1;
	} else if ((own & kurastDocks) == 0) {
		acts = kurastDocks - 1;
	} else if ((own & fortress) == 0) {
		acts = fortress - 1;
	} else if ((own & harrogath) == 0) {
		acts = harrogath - 1;
	}
	return acts & ~QuestGates;
}

enum class CharacterMode : uint8_t { Softcore, Hardcore };
enum class Difficulty : uint8_t { Normal, Nightmare, Hell };

// The client's save status word (client +0x0e, written from the save header).
inline constexpr uint16_t HardcoreStatus = 0x04;
inline constexpr uint16_t DeadStatus = 0x08;

// D2R keeps the dead bit on a Softcore character after any death, and that character stays playable: only a dead
// Hardcore character is out of play.
constexpr auto SharesWaypoints(uint16_t status) noexcept -> bool {
	constexpr uint16_t deadHardcore = HardcoreStatus | DeadStatus;
	return (status & deadHardcore) != deadHardcore;
}

// One ledger per save folder: a pool of discoveries per character mode and difficulty.
class Ledger {
public:
	using Pools = std::array<std::array<WaypointMask, 3>, 2>;

	constexpr Ledger() = default;
	constexpr explicit Ledger(Pools pools) noexcept : pools_(pools) {}
	constexpr auto pools() const noexcept -> const Pools& { return pools_; }

	// Adds `discoveries` (the recipient's own record) to the pool of its mode and difficulty and returns the record with
	// the pool's `eligible` slots added; nullopt for a mode or difficulty out of range, which leaves the ledger intact.
	constexpr auto Merge(CharacterMode mode, Difficulty difficulty, WaypointMask discoveries, WaypointMask eligible) noexcept
	    -> std::optional<WaypointMask> {
		const auto m = static_cast<size_t>(mode);
		const auto d = static_cast<size_t>(difficulty);
		if (m >= pools_.size() || d >= pools_.front().size()) {
			return std::nullopt;
		}
		auto& pool = pools_[m][d];
		pool |= discoveries & Slots;
		return discoveries | (pool & eligible & Slots);
	}

private:
	Pools pools_ {};
};

}  // namespace pd2::waypoints
