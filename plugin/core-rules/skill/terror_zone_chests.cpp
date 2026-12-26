// Chests in a terrorized Hell zone roll the last act's treasure class, so every rune can drop (BRODIABLO/Diablo#1700).
//
// D2R rolls a chest from its own act's class ("Act 1 (H) Chest A" to "Act 5 (H) Chest C"). A Terror Zone raises the item
// level, not the class, and each act's runes stop at its own tier: Act 1 at Vex, only Act 5 reaches Zod.
//
// A PluginSDK treasure roll listener swaps the class before the roll. The rule holds no odds: the class is looked up by
// name and brings its own Picks, so an edit to TreasureClassEx carries through. Only the 15 Hell act chest classes are
// swapped. That keeps Normal, Nightmare, quest and special chests (Lucion's, the arena's) as they are.
// The SDK does not say whether a level is terrorized: that stays D2R's own test, InTerrorZone.
// Drops run on the host (server), so TCP/IP clients get the same rule.
#include "common.h"
#include "registry.h"
#include "sig.h"

#include <D2RLPlugin/data_tables.h>
#include <D2RLPlugin/units.h>
#include <D2RLPlugin/world.h>

#include <cstdio>
#include <cstring>

namespace {

namespace dt = D2RL::DataTables;
namespace World = D2RL::World;

constexpr const char* HellChests[] = {
    "Act 1 (H) Chest A", "Act 1 (H) Chest B", "Act 1 (H) Chest C", "Act 2 (H) Chest A", "Act 2 (H) Chest B",
    "Act 2 (H) Chest C", "Act 3 (H) Chest A", "Act 3 (H) Chest B", "Act 3 (H) Chest C", "Act 4 (H) Chest A",
    "Act 4 (H) Chest B", "Act 4 (H) Chest C", "Act 5 (H) Chest A", "Act 5 (H) Chest B", "Act 5 (H) Chest C"};
constexpr const char* TerrorChest = "Act 5 (H) Chest C";
constexpr uint32_t TcRowSize = 0x150, TcPicks = 0x18;  // compiled treasure class row, as quest_drop_game.cpp

const D2RL::DataTableService* g_tables = nullptr;
const D2RL::UnitService* g_units = nullptr;
bool g_swapLogged = false, g_failLogged = false;  // host game thread only

struct ChestLevel {
	int32_t level;
	bool terrorized;  // out
};

void ReadTerror(const D2RL::PluginContext*, D2RL::Native::Game* game, D2RL::Native::Unit*, void* user) noexcept {
	auto& chest = *static_cast<ChestLevel*>(user);
	chest.terrorized = game != nullptr &&
	                   d2r::Engine<bool (*)(D2RL::Native::Game*, int32_t) noexcept>(d2r::sig::InTerrorZone)(game, chest.level);
}

auto FindClass(const D2RL::PluginContext* context, dt::Bank bank, const char* name, dt::RowView* view) noexcept -> bool {
	*view = {.structSize = dt::RowViewSize};
	return g_tables->findRowByName(context, bank, dt::TableId::TreasureClasses, name, view) == dt::Result::Success &&
	       view->row != nullptr && view->rowSize == TcRowSize;
}

auto IsHellChest(const D2RL::PluginContext* context, dt::Bank bank, uint32_t treasureClass) noexcept -> bool {
	dt::RowView row {};
	for (const char* name : HellChests) {
		if (FindClass(context, bank, name, &row) && row.rowIndex == treasureClass) {
			return true;
		}
	}
	return false;
}

auto __cdecl OnChestRoll(const D2RL::PluginContext* context, const World::TreasureRollEvent* event,
                         World::TreasureRollDecision* decision, void*) noexcept -> World::Result {
	if (event == nullptr || decision == nullptr || event->source != World::TreasureSource::Chest ||
	    decision->action != World::TreasureRollAction::Native) {
		return World::Result::Success;
	}
	D2RL::Units::UnitInfo info {.structSize = D2RL::Units::UnitInfoSize};
	if (g_units->getUnitInfo(context, event->unit, &info) != D2RL::Units::Result::Success || info.levelId == 0) {
		return World::Result::Success;
	}
	ChestLevel chest {.level = static_cast<int32_t>(info.levelId), .terrorized = false};
	if (g_units->withNativeUnit(context, event->unit, ReadTerror, &chest) != D2RL::Units::Result::Success ||
	    !chest.terrorized || !IsHellChest(context, info.bank, decision->treasureClass)) {
		return World::Result::Success;
	}
	dt::RowView row {};
	if (!FindClass(context, info.bank, TerrorChest, &row)) {
		if (!g_failLogged) {
			g_failLogged = true;
			plog::Warn("terror-chests: no treasure class '%s': chests keep their own; logged once", TerrorChest);
		}
		return World::Result::Success;
	}
	if (row.rowIndex == decision->treasureClass) {
		return World::Result::Success;
	}
	int32_t picks = 0;
	std::memcpy(&picks, static_cast<const uint8_t*>(row.row) + TcPicks, sizeof(picks));
	if (!g_swapLogged) {
		g_swapLogged = true;
		plog::Info("terror-chests: object %u in level %u, item level %u: TC %u (picks %d) -> %u (picks %d); logged once",
		           info.identity.classId, info.levelId, event->itemLevel, decision->treasureClass, decision->picks,
		           row.rowIndex, picks);
	}
	decision->treasureClass = row.rowIndex;
	decision->picks = picks;
	return World::Result::Success;
}

auto Listen(const D2RL::PluginContext* context) noexcept -> bool {
	const World::TreasureRollListenerRegistration listener {.structSize = World::TreasureRollListenerRegistrationSize,
	                                                        .callback = OnChestRoll};
	const D2RL::WorldService* world = nullptr;
	World::ListenerHandle handle {};
	return d2r::sig::InTerrorZone.state == sigscan::State::Ok &&
	       context->QueryService(&world) == D2RL::ServiceQueryResult::Success &&
	       D2RL::HasWorldServiceField(world, D2RL::WorldServiceRegisterTreasureRollListenerFieldEnd) &&
	       context->QueryService(&g_units) == D2RL::ServiceQueryResult::Success &&
	       D2RL::HasUnitServiceField(g_units, D2RL::UnitServiceGetUnitInfoFieldEnd) &&
	       D2RL::HasUnitServiceField(g_units, D2RL::UnitServiceWithNativeUnitFieldEnd) &&
	       context->QueryService(&g_tables) == D2RL::ServiceQueryResult::Success &&
	       D2RL::HasDataTableServiceField(g_tables, D2RL::DataTableServiceFindRowByNameFieldEnd) &&
	       world->registerTreasureRollListener(context, &listener, &handle) == World::Result::Success;
}

}  // namespace

auto InstallTerrorZoneChests(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> bool {
	const bool on = Listen(context);
	plog::Info("terror-chests: %s", on ? "on (treasure roll listener)" : "FAILED (service or signature)");
	const size_t used = std::strlen(report);
	if (used < reportSize) {
		std::snprintf(report + used, reportSize - used, "; terror zone chests%s", on ? "" : " FAILED");
	}
	return on;
}

PD2R_RULE(InstallTerrorZoneChests, 10130)
