// pd2rX (BRODIABLO/Diablo#1417): runs PD2's monster AI on D2RLoader 1.4.2 and later.
//
// From 1.4.2 the game reads the loader's own copy of the regular monster AI table, so a think written into D2R's table
// never runs. The AI files still write D2R's table, as they do on 1.4.1. Two parts around them carry the result over:
//   "aitable" (before every other part)  copies the table's init and think columns;
//   "monsterai" (after every other part) wraps each row whose think changed with the SDK's wrapMonsterAi, then puts
//                                        D2R's pointers back, so the loader sees no edit.
// A wrapped row runs the function the AI file wrote, for every monster on the row. That function already leaves the
// monsters it does not know to D2R's think, which it calls by address: a wrapper another plugin adds below ours on such
// a row does not run.
// The SDK gives a wrapper no tick block, and PD2's thinks read it (target, distance, monstats record). D2R still builds
// it in its AI dispatcher (0x4a2a00) and passes the same block to its pre-think steps, where NoteTick picks it up.
// The init column has no service. Blade Sentinel hooks its init and Decoy uses summon_ai's hook when Active() is true;
// an init pointer that still changed is reported. No pd2rX file changes a special AI state.
// On 1.4.1 the loader has no wrapMonsterAi and both parts do nothing.
#include "monster_ai.h"

#include <D2RLPlugin/api.h>
#include <D2RLPlugin/game_functions.h>
#include <D2RLPlugin/units.h>

#include "log.h"
#include "part_registry.h"
#include "sig.h"

#include <atomic>
#include <cstdio>
#include <cstring>
#include <iterator>

namespace monster_ai {
namespace {

namespace gf = D2RL::GameFunctions;

constexpr int Rows = d2r::rva::AiRows;
enum Column : int { Init, Think, ColumnCount };

struct Wrapped {
	uint32_t row;
	AiFn think;
	std::atomic<int32_t> seen[12] {};  // the monstats classes logged once, as class + 1
};

const D2RL::GameFunctionService* g_service = nullptr;  // null: the game reads D2R's table, nothing to carry over
const D2RL::UnitService* g_units = nullptr;
uint64_t g_before[Rows][ColumnCount] {};
Wrapped g_wrapped[Rows] {};
std::atomic<uint32_t> g_thinks {0}, g_missed {0};
std::atomic<AiFn> g_afterShadowMasterInit {nullptr};

struct Noted {
	d2r::Game* game;
	d2r::Unit* unit;
	uint8_t* tick;
};
thread_local Noted t_noted {};

// D2R's rows are {kind, init, think, next}; the signature entry points at row 0's think
auto SlotRva(int row, int column) noexcept -> uint64_t {
	return d2r::sig::AiTable.rva + static_cast<uint64_t>(row) * d2r::rva::AiRowSize - (column == Init ? 8 : 0);
}

auto ReadSlot(int row, int column) noexcept -> uint64_t {
	uint64_t value = 0;
	std::memcpy(&value, reinterpret_cast<const void*>(d2r::imageBase + SlotRva(row, column)), sizeof(value));
	return value;
}

void LogFirst(Wrapped& wrapped, int32_t classId) noexcept {
	for (auto& slot : wrapped.seen) {
		int32_t seen = slot.load(std::memory_order_relaxed);
		if (seen == classId + 1) {
			return;
		}
		if (seen == 0) {
			if (slot.compare_exchange_strong(seen, classId + 1)) {
				plog::Info("monsterai: monai %u runs our think for class %d", wrapped.row, classId);
			}
			return;
		}
	}
}

void __cdecl RunThink(const D2RL::PluginContext* context, uint32_t record, const gf::MonsterAiCall* call, void* userData) noexcept {
	auto& wrapped = *static_cast<Wrapped*>(userData);
	const Noted noted = t_noted;
	t_noted = {};
	D2RL::UnitHandle handle = D2RL::InvalidUnitHandle;
	if (noted.unit == nullptr || noted.tick == nullptr ||
	    g_units->handleFromNative(context, reinterpret_cast<const D2RL::Native::Unit*>(noted.unit), &handle) != D2RL::Units::Result::Success ||
	    handle != call->monster) {
		if (g_missed.fetch_add(1) < 5) {
			plog::Error("monsterai: monai %u think without its tick block; D2R's think runs", record);
		}
		(void)g_service->callPreviousFunction(context, call->call, nullptr);
		return;
	}
	g_thinks.fetch_add(1, std::memory_order_relaxed);
	LogFirst(wrapped, d2r::At<int32_t>(noted.unit, d2r::rva::UnitClassId));
	wrapped.think(noted.game, noted.unit, noted.tick);
}

void CopyTable(const D2RL::PluginContext* context, char* report, size_t size) noexcept {
	const D2RL::GameFunctionService* service = nullptr;
	if (context->QueryService(&service) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasGameFunctionServiceField(service, D2RL::GameFunctionServiceUnwrapMonsterAiFieldEnd)) {
		std::snprintf(report, size, "the game reads its own table; not needed");
		return;
	}
	if (d2r::sig::AiTable.state != sigscan::State::Ok ||
	    context->QueryService(&g_units) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasUnitServiceField(g_units, D2RL::UnitServiceHandleFromNativeFieldEnd)) {
		std::snprintf(report, size, "FAILED: no AI table or unit service; custom monster AI does not run");
		plog::Error("aitable %s", report);
		return;
	}
	for (int row = 0; row < Rows; ++row) {
		for (int column = 0; column < ColumnCount; ++column) {
			g_before[row][column] = ReadSlot(row, column);
		}
	}
	g_service = service;
	std::snprintf(report, size, "%d rows copied", Rows);
}

auto PutBack(const D2RL::PluginContext* context, int row, int column, uint64_t now) noexcept -> bool {
	return context->PatchWriteU64(SlotRva(row, column), &now, sizeof(now), g_before[row][column]);
}

void WrapThinks(const D2RL::PluginContext* context, char* report, size_t size) noexcept {
	if (g_service == nullptr) {
		std::snprintf(report, size, "off: the game reads its own table");
		return;
	}
	int changed = 0, wrapped = 0, kept = 0;
	for (int row = 0; row < Rows; ++row) {
		if (const uint64_t init = ReadSlot(row, Init); init != g_before[row][Init]) {
			plog::Error("monsterai: the init of monai %d changed in D2R's table; it does not run", row);
			kept += PutBack(context, row, Init, init) ? 0 : 1;
		}
		const uint64_t think = ReadSlot(row, Think);
		if (think == g_before[row][Think]) {
			continue;
		}
		++changed;
		Wrapped& own = g_wrapped[row];
		own.row = static_cast<uint32_t>(row);
		own.think = reinterpret_cast<AiFn>(think);
		const gf::MonsterAiWrapRegistration registration {.structSize = gf::MonsterAiWrapRegistrationSize,
		                                                  .records = &own.row,
		                                                  .count = 1,
		                                                  .callback = RunThink,
		                                                  .userData = &own};
		gf::MonsterAiWrapHandle handle = gf::InvalidMonsterAiWrapHandle;
		const gf::Result result = g_service->wrapMonsterAi(context, &registration, &handle);
		if (result == gf::Result::Success) {
			++wrapped;
		} else {
			plog::Error("monsterai: monai %d not wrapped (%u)", row, static_cast<uint32_t>(result));
		}
		if (!PutBack(context, row, Think, think)) {
			++kept;
			plog::Error("monsterai: monai %d keeps our pointer in D2R's table", row);
		}
	}
	std::snprintf(report, size, "%d/%d thinks wrapped, %d pointers not put back", wrapped, changed, kept);
}

void Counters(char* out, size_t size) noexcept {
	std::snprintf(out, size, "monster ai: thinks %u, without tick %u", g_thinks.load(), g_missed.load());
}

parts::PartReg g_copy(2, "aitable", parts::Reported<CopyTable>);
parts::PartReg g_wrap(1010, "monsterai", parts::Reported<WrapThinks>);
parts::CountersReg g_counters(1010, Counters);

}  // namespace

auto Active() noexcept -> bool {
	return g_service != nullptr;
}

auto SwapThink(const D2RL::PluginContext* context, int row, AiFn think, AiFn* stock) noexcept -> bool {
	if (d2r::sig::AiTable.state != sigscan::State::Ok || row < 0 || row >= Rows) {
		return false;
	}
	const uint64_t before = ReadSlot(row, Think);
	if (before == 0) {
		return false;
	}
	*stock = reinterpret_cast<AiFn>(before);
	return context->PatchWriteU64(SlotRva(row, Think), &before, sizeof(before), reinterpret_cast<uint64_t>(think));
}

void NoteTick(d2r::Game* game, d2r::Unit* unit, uint8_t* tick) noexcept {
	t_noted = {game, unit, tick};
}

void SetAfterShadowMasterInit(AiFn after) noexcept {
	g_afterShadowMasterInit.store(after);
}

ShadowMasterInitScope::~ShadowMasterInitScope() noexcept {
	if (const AiFn after = g_afterShadowMasterInit.load(); after != nullptr) {
		after(game, unit, tick);
	}
}

}  // namespace monster_ai
