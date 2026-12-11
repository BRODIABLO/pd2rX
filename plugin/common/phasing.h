// core-rules: PD2's phasing rules without engine types, so a host check covers them (plugin/tests/phasing_check.cpp).
// Read from ProjectDiablo.dll (docs/research/items/ir7-equipped-items.md, Blaze phasing): srvdo 23's wrapper turns
// phasing on after the cast, and the timed-list expiry's wrapper turns it off once neither phasing state is left.
#pragma once

#include <cstdint>
#include <map>

namespace d2r {
struct Game;
struct Unit;
}

namespace pd2::phasing {

// The engine half, defined in core-rules item/equip.cpp and used by skill/blaze_phasing.cpp (the host check links neither).
auto SetPhasing(d2r::Unit* unit, bool on) noexcept -> bool;  // PD2's 0x10380c50; true when the mask changed
auto PhasingFromItem(d2r::Unit* unit) noexcept -> bool;      // Phasing SelfAura worn (Spectral Plate)
auto UnitKey(d2r::Game* game, d2r::Unit* unit) noexcept -> uintptr_t;  // game id, unit type and id
auto KeyedUnit(uintptr_t key, d2r::Game** game) noexcept -> d2r::Unit*;  // the live unit a key names, or null

inline constexpr int32_t StateBlaze = 13;  // states.txt blaze, Blaze's aurastate (PD2 13)
inline constexpr int32_t StatePhasing = 290;  // states.txt phasing, Phasing SelfAura's aurastate (PD2 244)

// PD2's 0x103aec60 (srvdo 23): after a cast that returned non-zero, phasing goes on for a unit with a path. PD2 does it
// for every srvdo 23 skill; the port only for a cast that left the unit in Blaze's state (the deviation row).
constexpr auto OnAfterCast(int64_t result, bool hasPath, bool blaze) noexcept -> bool {
	return result != 0 && hasPath && blaze;
}

// What the collision mask should say: Blaze's state, or Phasing SelfAura from an item (Spectral Plate). PD2's expiry
// wrapper (0x10345ee0) keeps it on while state 13 or 244 is left and turns it off once neither is.
constexpr auto Wanted(bool blaze, bool phasingItem) noexcept -> bool {
	return blaze || phasingItem;
}

// The watch that replaces PD2's expiry wrapper runs once per game update while the unit is in Blaze's state. A watch
// that has not run for StaleFrames frames, or was queued in another game (a game id and unit id can come back in a new
// game), was dropped (the session's queued work goes with a game), so a new cast queues a fresh one; a live watch is
// never queued twice.
inline constexpr int32_t StaleFrames = 25;
constexpr auto WatchIsStale(uintptr_t lastGame, int32_t lastFrame, uintptr_t game, int32_t now) noexcept -> bool {
	const int32_t gap = now - lastFrame;
	return lastGame != game || gap > StaleFrames || gap < 0;
}

struct Watch {
	uintptr_t game;
	int32_t frame;
};

// Queued work disappears with its game. Sweep all keys on a cast, including units that never cast again.
template <class Lookup>
void PruneWatches(std::map<uintptr_t, Watch>& watches, Lookup lookup) {
	std::erase_if(watches, [&](const auto& entry) {
		const Watch live = lookup(entry.first);
		return live.game == 0 || WatchIsStale(entry.second.game, entry.second.frame, live.game, live.frame);
	});
}

// When the watch cannot be queued (the first time or again), nothing would turn Blaze's phasing off: only an item keeps it.
constexpr auto AfterQueueFailure(bool phasingItem) noexcept -> bool {
	return Wanted(false, phasingItem);
}

}  // namespace pd2::phasing
