// The operating player and its waypoint record, through the SDK (BRODIABLO/Diablo#853): UnitService says who operates and
// in which game, WorldService reads and sets the waypoints one level at a time. No native memory. A slot is a bit of the
// mask by layout.h's LevelForSlot, so check VerifyLayout before either mask call. Host game thread only.
#pragma once

#include "layout.h"
#include "policy.h"

#include <D2RLPlugin/units.h>
#include <D2RLPlugin/world.h>

#include <cstdint>
#include <optional>

namespace pd2::waypoints {

struct Character {
	uint32_t unit = 0;
	CharacterMode mode {};
	Difficulty difficulty {};
	D2RL::DataTables::Bank bank {};
};

// False when the services lack a call this file makes.
inline auto RecordServicesReady(const D2RL::UnitService* units, const D2RL::WorldService* world) noexcept -> bool {
	return units != nullptr && D2RL::HasUnitServiceField(units, D2RL::UnitServiceGetSessionInfoFieldEnd) && world != nullptr &&
	       D2RL::HasWorldServiceField(world, D2RL::WorldServiceActivateWaypointFieldEnd);
}

// The player that operates a waypoint, when sharing applies to it: an offline or hosted TCP/IP game, and not a dead
// Hardcore character.
inline auto ReadCharacter(const D2RL::PluginContext* context, const D2RL::UnitService* units, D2RL::UnitHandle player) noexcept
    -> std::optional<Character> {
	namespace un = D2RL::Units;
	un::SessionInfo session {.structSize = un::SessionInfoSize};
	un::UnitInfo unit {.structSize = un::UnitInfoSize};
	un::PlayerInfo info {.structSize = un::PlayerInfoSize};
	if (units->getSessionInfo(context, &session) != un::Result::Success ||
	    (session.role != un::SessionRole::SinglePlayer && session.role != un::SessionRole::MultiplayerHost) || session.difficulty > 2 ||
	    session.bank < D2RL::DataTables::Bank::Classic || session.bank > D2RL::DataTables::Bank::Rotw ||
	    units->getUnitInfo(context, player, &unit) != un::Result::Success ||
	    units->getPlayerInfo(context, player, &info) != un::Result::Success) {
		return std::nullopt;
	}
	const bool hardcore = (info.flags & un::PlayerHardcore) != 0;
	if (!SharesWaypoints(hardcore, (unit.flags & un::UnitDeadOrDying) != 0)) {
		return std::nullopt;
	}
	return Character {info.unitId, hardcore ? CharacterMode::Hardcore : CharacterMode::Softcore,
	                  static_cast<Difficulty>(session.difficulty), session.bank};
}

// The slots the player has in the game's difficulty; nullopt when one cannot be read, so a partial record is never pooled.
// `unreadable` then takes that slot's level.
inline auto ReadSlots(const D2RL::PluginContext* context, const D2RL::WorldService* world, D2RL::UnitHandle player,
                      unsigned* unreadable) noexcept -> std::optional<WaypointMask> {
	WaypointMask mask = 0;
	for (unsigned slot = 0; slot < SlotCount; ++slot) {
		bool active = false;
		if (world->isWaypointActive(context, player, static_cast<uint32_t>(LevelForSlot[slot]), &active) != D2RL::World::Result::Success) {
			*unreadable = static_cast<unsigned>(LevelForSlot[slot]);
			return std::nullopt;
		}
		mask |= active ? WaypointMask {1} << slot : 0;
	}
	return mask;
}

// Sets `slots` and returns those the game took.
inline auto ActivateSlots(const D2RL::PluginContext* context, const D2RL::WorldService* world, D2RL::UnitHandle player,
                          WaypointMask slots) noexcept -> WaypointMask {
	WaypointMask set = 0;
	for (unsigned slot = 0; slot < SlotCount; ++slot) {
		const WaypointMask bit = WaypointMask {1} << slot;
		if ((slots & bit) != 0 &&
		    world->activateWaypoint(context, player, static_cast<uint32_t>(LevelForSlot[slot])) == D2RL::World::Result::Success) {
			set |= bit;
		}
	}
	return set;
}

}  // namespace pd2::waypoints
