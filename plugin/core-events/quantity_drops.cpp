// Item Quantity (#1596): a kill rolls the monster's own TC once more per 100 of the killer's item_quantity stat, plus a
// percent chance of one more for the rest, so every item the TC can give is included. Cartographer puts the stat on the
// player in an unidentified map (+30%); any item can carry it too (property `item-quantity`).
// The extra rolls are PluginSDK ones (#1424): the loader's treasure roll notice gives the TC class and item level of the
// monster's own drop (source Monster, or Quest for a quest TC), which D2R raises before the death notice, and
// key_drops' monster-death listener then asks rollTreasureClass for that class again, credited to the same player.
// Those rolls come back as source Plugin, so they are never multiplied again.
#include "quantity_drops.h"

#include "kill_owner.h"
#include "quantity_rolls.h"
#include "log.h"
#include "sig.h"

#include <D2RLPlugin/units.h>
#include <D2RLPlugin/world.h>

#include <atomic>
#include <climits>
#include <cstdio>

namespace {

using d2r::At;
using d2r::Unit;
namespace World = D2RL::World;
namespace Units = D2RL::Units;

const D2RL::WorldService* g_world = nullptr;
const D2RL::UnitService* g_units = nullptr;
const D2RL::PluginContext* g_context = nullptr;
pd2::quantity::StockRolls g_stock;  // server thread only: the roll notice and the death notice both run there
std::atomic<uint32_t> g_kills {0}, g_rolls {0}, g_items {0}, g_lost {0};

auto Ready() noexcept -> bool {
	using sigscan::State;
	return d2r::sig::FindUnit.state == State::Ok && d2r::sig::MissileOwner.state == State::Ok &&
	       d2r::sig::UnitStat.state == State::Ok;
}

// Runs last among the listeners, so the decision holds the class D2R is about to roll.
auto __cdecl OnTreasureRoll(const D2RL::PluginContext* context, const World::TreasureRollEvent* event,
                            World::TreasureRollDecision* decision, void*) noexcept -> World::Result {
	if (event == nullptr || decision == nullptr || decision->action != World::TreasureRollAction::Native ||
	    (event->source != World::TreasureSource::Monster && event->source != World::TreasureSource::Quest)) {
		return World::Result::Success;
	}
	Units::UnitInfo info {};
	info.structSize = Units::UnitInfoSize;
	if (g_units->getUnitInfo(context, event->unit, &info) == Units::Result::Success &&
	    info.identity.type == D2RL::Lifecycle::UnitType::Monster) {
		g_stock.Note({info.identity.id, decision->treasureClass, event->itemLevel});
	}
	return World::Result::Success;
}

// The monster's own TC `rolls` more times, at the monster, credited to `killer`
auto RollAgain(const DeathContext& death, Unit* killer, const pd2::quantity::StockRoll& stock, int32_t rolls) noexcept
	-> void {
	World::TreasureRollRequest request {};
	request.structSize = World::TreasureRollRequestSize;
	request.treasureClass = stock.treasureClass;
	request.itemLevel = stock.itemLevel <= 127 ? stock.itemLevel : 0;
	const bool ready = stock.treasureClass != 0 &&
	                   g_units->handleFromNative(g_context, reinterpret_cast<const D2RL::Native::Unit*>(death.monster),
	                                             &request.source) == Units::Result::Success &&
	                   g_units->handleFromNative(g_context, reinterpret_cast<const D2RL::Native::Unit*>(killer),
	                                             &request.player) == Units::Result::Success;
	for (int32_t i = 0; i < rolls; ++i) {
		uint32_t items = 0;
		const auto result = ready ? g_world->rollTreasureClass(g_context, &request, &items) : World::Result::NotFound;
		if (result != World::Result::Success) {
			if (plog::Sample(g_lost)) {
				plog::Warn("item quantity: an extra roll was lost: TC %u, result %u (%u so far)", stock.treasureClass,
				           static_cast<uint32_t>(result), g_lost.load());
			}
			continue;
		}
		g_items.fetch_add(items, std::memory_order_relaxed);
		if (g_rolls.fetch_add(1, std::memory_order_relaxed) == 0) {
			plog::Info("item quantity: first extra roll: TC %u, item level %u, %u items", stock.treasureClass,
			           request.itemLevel, items);
		}
	}
}

}  // namespace

auto KillerPlayer(const DeathContext& death) noexcept -> Unit* {
	using namespace d2r::rva;
	if (!Ready() || (At<uint32_t>(death.monster, UnitMainFlags) & UnitNoTreasure) != 0) {
		return nullptr;
	}
	return pd2::lan::PlayerOwner(death.game, death.event->killer);
}

auto InstallQuantityDrops(const D2RL::PluginContext* context) noexcept -> bool {
	if (context->QueryService(&g_world) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasWorldServiceField(g_world, D2RL::WorldServiceRequiredSize) ||
	    context->QueryService(&g_units) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasUnitServiceField(g_units, D2RL::UnitServiceGetUnitInfoFieldEnd) ||
	    !D2RL::HasUnitServiceField(g_units, D2RL::UnitServiceHandleFromNativeFieldEnd)) {
		return false;
	}
	World::TreasureRollListenerRegistration listener {};
	listener.structSize = World::TreasureRollListenerRegistrationSize;
	listener.priority = INT32_MIN;
	listener.callback = OnTreasureRoll;
	World::ListenerHandle handle {};
	if (g_world->registerTreasureRollListener(context, &listener, &handle) != World::Result::Success) {
		return false;
	}
	g_context = context;
	return true;
}

auto QuantityDrops(const DeathContext& death) noexcept -> void {
	using namespace d2r::rva;
	if (g_context == nullptr) {
		return;
	}
	const pd2::quantity::StockRoll stock = g_stock.Take(At<uint32_t>(death.monster, UnitIdField));
	// Only a player carries the stat
	Unit* killer = KillerPlayer(death);
	if (killer == nullptr) {
		return;
	}
	const int32_t percent =
		d2r::Engine<int32_t (*)(Unit*, int32_t, int32_t) noexcept>(d2r::sig::UnitStat)(killer, StatItemQuantity, 0);
	if (percent <= 0) {
		return;
	}
	g_kills.fetch_add(1, std::memory_order_relaxed);
	const int32_t rolls = pd2::quantity::ExtraRolls(percent, d2r::RandomBelow(death.seed, 100));
	if (rolls > 0) {
		RollAgain(death, killer, stock, rolls);
	}
}

auto QuantityDropsCounters(char* out, size_t size) noexcept -> void {
	std::snprintf(out, size, "item quantity: %u kills with the stat, %u extra TC rolls, %u items, %u rolls lost",
	              g_kills.load(), g_rolls.load(), g_items.load(), g_lost.load());
}
