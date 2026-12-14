// PD2's stack-aware cube matching: a stack counts as its quantity toward a recipe (cube_stacks.cpp).
#pragma once

#include "pd2_engine.h"

#include <D2RLPlugin/api.h>
#include <D2RLPlugin/item.h>

#include <cstddef>
#include <cstdint>

// Installs the matcher hook and the numinputs patch; `report` gets one entry. Returns 1 when both are in.
auto InstallCubeStacks(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> int;
// Before D2R's executor runs `record`: a row that leaves units of a stack is queued to run whole in a game-thread job
// (#2658). False: run nothing now (deferred or refused). In that job: keeps the units for MakeCubeLeftovers, true.
auto KeepCubeLeftovers(d2r::Game* game, d2r::Unit* player, const uint8_t* record) noexcept -> bool;
// In cube_stacks' job, once the whole press ran (both corruption steps): makes the units KeepCubeLeftovers kept back (no-op outside the job).
auto MakeCubeLeftovers() noexcept -> void;
// cube_rules.cpp: the cube search again and, when it still finds `record`, the executor hook's body. False: nothing ran.
auto RunCubeRecipe(d2r::Game* game, d2r::Unit* player, const uint8_t* record) noexcept -> bool;
auto CubeStackCounters(char* out, size_t size) noexcept -> void;

// Shared by deferred stack recipes and Demonic Cube rerolls on the host.
auto CubeJobLookups() noexcept -> bool;
auto CubeLocalPlayerId() noexcept -> uint32_t;
auto CubePresser(uint32_t gameId, uint32_t playerId, d2r::Game*& game) noexcept -> d2r::Unit*;

// What a cube item counts as (BRODIABLO/Diablo#851, ported from My Reimagined's Core UI cube counting). PD2R counts a stack
// as its quantity (stat 70). A tome (`tbk`, `ibk`: its quantity is its scrolls), a throwable (itemtypes `thro` and the types
// under it: javelins, throwing knives, throwing axes and throwing potions, `tpot`) and ammo (`misl`: arrows and bolts, a
// quiver's quantity) count as one, so a recipe that takes one tome, one throwing potion or one stack of arrows takes it
// whole, and a stack of 20 arrows is not 20 inputs. The type numbers are the rows ItemIsType takes, as pd2rX's core-ui
// stack split uses them.
namespace pd2::cubecount {

inline constexpr int32_t TypeThrown = 48, TypeMissile = 56;  // itemtypes rows thro, misl

// `one`: the item is a tome, a throwable or ammo. A quantity of 0 or 1 (an item without a quantity, an empty tome) is one.
constexpr auto Counted(int32_t quantity, bool one) noexcept -> int32_t {
	return !one && quantity > 1 ? quantity : 1;
}

// A tome, by item code; the type tests need the game thread and D2R's own ItemIsType (equivalence included)
constexpr auto IsTomeCode(uint32_t code) noexcept -> bool {
	return code == D2RL::Items::MakeItemCode("tbk") || code == D2RL::Items::MakeItemCode("ibk");
}

template <class IsType>
constexpr auto CountsAsOne(uint32_t code, IsType isType) noexcept -> bool {
	return IsTomeCode(code) || isType(TypeThrown) || isType(TypeMissile);
}

// What KeepCubeLeftovers makes back for a stack that counts as `quantity` (Counted), holds `raw` units (stat 70) and gives
// the row `use`. A stack counted as one that the row does not take (a cube input matched more stacks than it needs) comes
// back whole: the executor still consumes it, so `rest` and `original` are its raw quantity, not 1.
struct Rest {
	int32_t rest;      // units to make back
	int32_t original;  // the stack's quantity before the press
};

constexpr auto RestOf(int32_t quantity, int32_t raw, int32_t use) noexcept -> Rest {
	if (quantity == 1 && raw > 1 && use == 0) {
		return {raw, raw};
	}
	return {quantity - use, quantity};
}

static_assert(RestOf(1, 60, 0).rest == 60 && RestOf(1, 60, 0).original == 60);
static_assert(RestOf(1, 60, 1).rest == 0 && RestOf(1, 1, 0).rest == 1 && RestOf(5, 5, 2).rest == 3);

static_assert(Counted(40, false) == 40 && Counted(40, true) == 1 && Counted(0, false) == 1 && Counted(0, true) == 1);
static_assert(CountsAsOne(D2RL::Items::MakeItemCode("tbk"), [](int32_t) { return false; }));
static_assert(CountsAsOne(D2RL::Items::MakeItemCode("aqv"), [](int32_t t) { return t == TypeMissile; }));
static_assert(CountsAsOne(D2RL::Items::MakeItemCode("jav"), [](int32_t t) { return t == TypeThrown; }));
static_assert(!CountsAsOne(D2RL::Items::MakeItemCode("r01"), [](int32_t) { return false; }));

}  // namespace pd2::cubecount
