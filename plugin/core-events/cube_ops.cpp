// PD2's cube op 30 (ProjectDiablo.dll 0x365fe0 and 0x366f40; docs/pd2/map-system-dll.md, section 3): when
// an op-30 row's inputs all match the cube's contents, the transmute stops and nothing is made. The row shadows the
// rows after it: the map recipes use it to refuse normal maps (heroic, corrupt, fortify, Catalyst, ears) and unique
// maps (ears), and to stop the generic gem and skull rerolls from duplicating stacked maps.
//
// PD2 checks op-30 rows before its other filters, so difficulty, class, the input count and the stackable check do not
// apply to them; the blocks with a qty input (3 perfect gems, 6 perfect skulls) depend on that, as their numinputs is 2.
// D2R's search applies those filters to every row and has no op 30 (unknown ops pass), so this hook runs D2R's
// search, then walks the op-30 rows up to the row it found (or all of them) through D2R's own input matcher. The first
// op-30 row whose inputs all match turns the result into "no recipe".
//
// pd2rX's Soul gate (BRODIABLO/Diablo#917): a found row whose first output mod grants a Soul tier skill (cube_ops.h) runs
// only when the Beacon of Hope in the cube holds exactly the tier below; otherwise the result turns into "no recipe" too.
// The row is told by its mod, not a custom op, so PD2R's table validator sees only D2R ops. The search is the hook point because D2R's own filters have no item-stat test, and it already
// carries op 30; the gate only reads the Beacon, so a search that no transmute follows changes nothing.
//
// PD2's refusals (BRODIABLO/Diablo#1489, common/cube_refusals.h): PD2 collects no recipe at all when the cube holds a pair it
// forbids (a corrupted item with a Demonic Cube, a fortified map with an Orb of Fortification...). Here a found row turns into
// "no recipe" on the same contents, so nothing is made or used, op 31 and the corruption's second pass included: both search
// through this hook.
#include "cube_ops.h"

#include "cube_refusals.h"
#include "pd2_engine.h"
#include "log.h"

#include <array>
#include <atomic>
#include <cstdio>

namespace {

using d2r::At;
using d2r::Game;
using d2r::Unit;

constexpr uint8_t OpBlock = 30;
constexpr uint8_t QualityCrafted = 8;  // a `crf` output
constexpr int Inputs = 7;

struct SearchResult {
	int32_t row;
	uint8_t found;
};

// The search's out: one {item, int32, int32} entry per output, filled by the input matcher
struct MatchOut {
	uint64_t words[6];
};

using SearchFn = void (*)(SearchResult* result, Game* game, Unit* player, MatchOut* out) noexcept;
using MatchFn = uint64_t (*)(Game* game, void* inventory, const uint8_t* row, int32_t input, MatchOut* out,
                             int32_t* used) noexcept;

SearchFn g_searchOriginal = nullptr;
std::atomic<uint32_t> g_searches {0};
std::atomic<uint32_t> g_blocks {0};
std::atomic<uint32_t> g_soulRuns {0};
std::atomic<uint32_t> g_soulRefusals {0};
std::atomic<uint32_t> g_refusals {0};
std::atomic<uint32_t> g_lastRefusal {0};  // pd2::cuberefuse::Refusal

auto InputsMatch(Game* game, void* inventory, const uint8_t* row) noexcept -> bool {
	// Own buffers, as the search zeroes its own per row: the row the search found keeps its out untouched
	MatchOut out {};
	int32_t used[d2r::rva::CubeMatchUsedSlots] = {};
	const auto match = d2r::Engine<MatchFn>(d2r::sig::CubeInputMatch);
	for (int input = 0; input < Inputs; ++input) {
		if (match(game, inventory, row, input, &out, used) == 0) {
			return false;
		}
	}
	return true;
}

// The first enabled op-30 row at or before `last` whose inputs all match, or -1.
// The op-30 rows are version 2 with no ladder season, so D2R's version and ladder filters would pass them too.
auto BlockingRow(Game* game, Unit* player, int32_t last) noexcept -> int32_t {
	using namespace d2r::rva;
	const uint32_t dataFlag = d2r::DataFlag(game);
	void* inventory = d2r::Engine<void* (*)(Unit*, const char*, int32_t) noexcept>(d2r::sig::UnitInventory)(
		player, __FILE__, __LINE__);
	if (inventory == nullptr) {
		return -1;
	}
	const auto record = d2r::Engine<const uint8_t* (*)(uint32_t, int32_t) noexcept>(d2r::sig::CubeRecipe);
	for (int32_t i = 0; i <= last; ++i) {
		const uint8_t* row = record(dataFlag, i);
		if (row == nullptr) {
			break;
		}
		if (At<uint8_t>(row, CubeOp) == OpBlock && At<uint8_t>(row, CubeEnabled) != 0 &&
		    InputsMatch(game, inventory, row)) {
			return i;
		}
	}
	return -1;
}

// The Beacon of Hope in the player's cube, or null
auto CubeBeacon(Unit* player) noexcept -> Unit* {
	using namespace d2r::rva;
	void* inventory = d2r::Engine<void* (*)(Unit*, const char*, int32_t) noexcept>(d2r::sig::UnitInventory)(player, __FILE__, __LINE__);
	if (inventory == nullptr) {
		return nullptr;
	}
	const auto next = d2r::Engine<Unit* (*)(Unit*) noexcept>(d2r::sig::InventoryNextItem);
	for (Unit* item = d2r::Engine<Unit* (*)(void*) noexcept>(d2r::sig::InventoryFirstItem)(inventory); item != nullptr; item = next(item)) {
		if (d2r::Engine<uint8_t (*)(Unit*) noexcept>(d2r::sig::ItemPage)(item) == CubePageCube &&
		    d2r::Engine<uint32_t (*)(Unit*) noexcept>(d2r::sig::ItemCode)(item) == pd2rx::soul::BeaconCode) {
			return item;
		}
	}
	return nullptr;
}

// The tier skill a row's first output mod grants (+1 to it), or 0 when the row is no Soul recipe
auto SoulGrant(const uint8_t* row) noexcept -> int32_t {
	using namespace d2r::rva;
	const int32_t skill = At<int16_t>(row, CubeOutMods + 4);
	return pd2rx::soul::LineOf(skill) != 0 && At<int16_t>(row, CubeOutMods + 6) == 1 ? skill : 0;
}

// A Soul recipe runs only on a Beacon at the tier below the one it grants
auto SoulAllows(Unit* player, int32_t grants) noexcept -> bool {
	Unit* beacon = CubeBeacon(player);
	if (beacon == nullptr) {
		return false;
	}
	const auto stat = d2r::Engine<int32_t (*)(Unit*, int32_t, int32_t) noexcept>(d2r::sig::UnitStat);
	return pd2rx::soul::Allows(grants, [&](int32_t skill) { return stat(beacon, pd2rx::soul::StatOskill, skill); });
}

// PD2's refusal of what the player's cube holds; `crafts`: the found row makes a crafted item
auto RefusedContents(Unit* player, bool crafts) noexcept -> pd2::cuberefuse::Refusal {
	using namespace d2r::rva;
	namespace refuse = pd2::cuberefuse;
	void* inventory = d2r::Engine<void* (*)(Unit*, const char*, int32_t) noexcept>(d2r::sig::UnitInventory)(player, __FILE__, __LINE__);
	if (inventory == nullptr) {
		return refuse::Refusal::None;
	}
	const auto next = d2r::Engine<Unit* (*)(Unit*) noexcept>(d2r::sig::InventoryNextItem);
	const auto stat = d2r::Engine<int32_t (*)(Unit*, int32_t, int32_t) noexcept>(d2r::sig::UnitStat);
	const auto isType = d2r::Engine<int32_t (*)(Unit*, int32_t) noexcept>(d2r::sig::ItemIsType);
	std::array<refuse::Item, 256> items;  // more than the cube has cells
	size_t count = 0;
	for (Unit* item = d2r::Engine<Unit* (*)(void*) noexcept>(d2r::sig::InventoryFirstItem)(inventory); item != nullptr && count < items.size();
	     item = next(item)) {
		if (d2r::Engine<uint8_t (*)(Unit*) noexcept>(d2r::sig::ItemPage)(item) != CubePageCube) {
			continue;
		}
		items[count++] = {
			.code = d2r::Engine<uint32_t (*)(Unit*) noexcept>(d2r::sig::ItemCode)(item),
			.quality = d2r::Engine<int32_t (*)(Unit*) noexcept>(d2r::sig::ItemQuality)(item),
			.mirrored = stat(item, refuse::StatMirrored, 0) != 0,
			.corrupted = stat(item, refuse::StatCorrupted, 0) != 0,
			.fortified = stat(item, refuse::StatFortified, 0) != 0,
			.forcedEvent = stat(item, refuse::StatForceEvent, refuse::ForceEventLayer) != 0,
			.indestructible = stat(item, refuse::StatIndestructible, 0) != 0,
			.bow = isType(item, refuse::TypeBow) != 0 || isType(item, refuse::TypeCrossbow) != 0,
			.throwingPotion = isType(item, refuse::TypeThrowingPotion) != 0,
			.circlet = isType(item, refuse::TypeCirclet) != 0,
		};
	}
	return refuse::Check(items.data(), count, crafts);
}

auto RecipeSearch(SearchResult* result, Game* game, Unit* player, MatchOut* out) noexcept -> void {
	g_searchOriginal(result, game, player, out);
	if (result == nullptr || game == nullptr || player == nullptr) {
		return;
	}
	++g_searches;
	if (result->found != 0) {
		const uint8_t* row =
			d2r::Engine<const uint8_t* (*)(uint32_t, int32_t) noexcept>(d2r::sig::CubeRecipe)(d2r::DataFlag(game), result->row);
		const auto refusal = RefusedContents(player, row != nullptr && row[d2r::rva::CubeOutQuality] == QualityCrafted);
		if (refusal != pd2::cuberefuse::Refusal::None) {
			++g_refusals;
			g_lastRefusal = static_cast<uint32_t>(refusal);
			result->found = 0;
			return;
		}
		const int32_t grants = row != nullptr ? SoulGrant(row) : 0;
		if (grants != 0) {
			if (!SoulAllows(player, grants)) {
				++g_soulRefusals;
				result->found = 0;
				return;
			}
			++g_soulRuns;
		}
	}
	const int32_t count = d2r::Engine<int32_t (*)(uint32_t) noexcept>(d2r::sig::CubeRecipeCount)(d2r::DataFlag(game));
	const int32_t last = result->found != 0 ? result->row : count - 1;
	const int32_t block = BlockingRow(game, player, last);
	if (block < 0) {
		return;
	}
	++g_blocks;
	result->found = 0;
}

}  // namespace

auto InstallCubeOps(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> int {
	using namespace d2r::rva;
	const bool hook = context->InstallInlineHook(d2r::sig::CubeRecipeSearch.rva, CubeRecipeSearchEntry, sizeof(CubeRecipeSearchEntry),
	                                             RecipeSearch, &g_searchOriginal);
	std::snprintf(report, reportSize, "op 30 block, Soul gate, PD2 refusals%s", hook ? "" : " FAILED (bytes differ)");
	return hook ? 1 : 0;
}

auto CubeOpCount() noexcept -> int {
	return 1;
}

auto CubeOpCounters(char* out, size_t size) noexcept -> void {
	std::snprintf(out, size, "cube searches %u, op 30 blocks %u, Soul gate runs %u, refusals %u, PD2 refusals %u (last rule %u)", g_searches.load(),
	              g_blocks.load(), g_soulRuns.load(), g_soulRefusals.load(), g_refusals.load(), g_lastRefusal.load());
}
