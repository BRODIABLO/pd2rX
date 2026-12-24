// Monster curse cast (#2003): PD2's srvdo 112 (ProjectDiablo.dll 0x103b02d0, PD2.gpr; 0x103b0340 installed; Oblivion
// Knights and the void knights) picks unit rand & 3 from {MonAmplifyDamage, MonWeaken, MonLowerRes, MonDecrepify}
// (PD2 raw 424, 420, 585, 427 at 0x10450600), fills 1.13c's curse context from that row (auralencalc frames,
// aurarangecalc radius, auratargetstate, aurastatcalc1-5 at the cast level; decrepify also sets the context's animation
// rate flag), then runs the stock area curse callback (1.13c D2Game +0x50250).
// D2R's srvdo 112 (93847 0x5794b0) picks from the player curses instead, with fixed values. D2R's own curse do, srvdo 30
// (0x55c840), is PD2's fill for whichever row it is given: the same area call (0x434390, around the caster's target
// point, callback 0x55a7e0) with the row's radius, length, state and stats, and the rate flag when one of the stats has
// itemstatcost's UpdateAnimRate (velocitypercent and attackrate: decrepify alone). So the whole srvdo 112 is replaced by
// one srvdo 30 of the picked row (BRODIABLO/Diablo#1574). SDK 0.6.0's castSkill is not used: it casts by the item path and
// sends the cast to the clients, which already draw MonCurseCast's own.
// The SDK registers the function and binds it to srvdofunc 112's rows (sdk_functions.cpp), finds the rows by PD2's names,
// as the merge moved them, and rolls the caster's seed.
#include "common.h"
#include "registry.h"

#include "log.h"

#include <D2RLPlugin/data_tables.h>
#include <D2RLPlugin/units.h>

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <iterator>

namespace {

using d2r::Game;
using d2r::Unit;
namespace dt = D2RL::DataTables;
namespace units = D2RL::Units;

constexpr int MonsterCurseDo = 112;
constexpr int CurseDo = 30;
constexpr const char* Curses[] = {"MonAmplifyDamage", "MonWeaken", "MonLowerRes", "MonDecrepify"};

const D2RL::PluginContext* g_context = nullptr;
const D2RL::DataTableService* g_tables = nullptr;
const D2RL::UnitService* g_units = nullptr;
bool g_logged[std::size(Curses)] = {};  // host game thread only: one line per curse in a session
bool g_failed = false;

// The picked curse's skills row and its name's place in Curses; false when the SDK can't say
auto Pick(Unit* unit, uint32_t* pick, int32_t* skillId) noexcept -> bool {
	D2RL::UnitHandle handle {};
	dt::Bank bank {};
	dt::RowView row {.structSize = dt::RowViewSize};
	if (g_units->handleFromNative(g_context, reinterpret_cast<const D2RL::Native::Unit*>(unit), &handle) != units::Result::Success ||
	    g_tables->getUnitBank(g_context, handle, &bank) != dt::Result::Success ||
	    g_units->rollUnitRandom(g_context, handle, static_cast<uint32_t>(std::size(Curses)), pick) != units::Result::Success ||
	    g_tables->findRowByName(g_context, bank, dt::TableId::Skills, Curses[*pick], &row) != dt::Result::Success) {
		return false;
	}
	*skillId = static_cast<int32_t>(row.rowIndex);
	return true;
}

auto SrvDoMonsterCurse(Game* game, Unit* unit, int32_t, int32_t level) noexcept -> int64_t {
	if (game == nullptr || unit == nullptr) {
		return 0;
	}
	uint32_t pick = 0;
	int32_t skillId = 0;
	if (!Pick(unit, &pick, &skillId)) {
		if (!g_failed) {
			g_failed = true;
			plog::Error("monster curse: no curse picked, so none is cast (no unit, table row or roll from the SDK)");
		}
		return 0;  // PD2's exit for a missing row: no cast
	}
	const auto curse = pd2r::skills::VanillaSlot<SrvDoFn>(d2r::sig::SrvDoTable.rva, CurseDo);
	const int64_t done = curse(game, unit, skillId, level);
	if (!g_logged[pick]) {
		g_logged[pick] = true;
		plog::Info("monster curse: %s (skill %d) cast at level %d, result %d", Curses[pick], skillId, level, static_cast<int>(done));
	}
	return done;
}

// Null when srvdo 112 is ours, else why not
auto Install(const D2RL::PluginContext* context) noexcept -> const char* {
	g_context = context;
	if (context->QueryService(&g_units) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasUnitServiceField(g_units, D2RL::UnitServiceRollUnitRandomFieldEnd)) {
		return "no unit service";
	}
	if (context->QueryService(&g_tables) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasDataTableServiceField(g_tables, D2RL::DataTableServiceFindRowByNameFieldEnd) ||
	    !D2RL::HasDataTableServiceField(g_tables, D2RL::DataTableServiceGetUnitBankFieldEnd)) {
		return "no data table service";
	}
	if (d2r::sig::SrvDoTable.state != sigscan::State::Ok) {
		return "no srvdo table";
	}
	const auto own = pd2r::skills::VanillaSlot<uint64_t>(d2r::sig::SrvDoTable.rva, MonsterCurseDo);
	return pd2r::skills::SwapSlot(context, d2r::sig::SrvDoTable.rva + MonsterCurseDo * sizeof(own), own,
	                              reinterpret_cast<const void*>(&SrvDoMonsterCurse))
	           ? nullptr
	           : "srvdo 112 refused";
}

}  // namespace

auto InstallMonsterCurse(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> bool {
	const char* why = Install(context);
	if (why == nullptr) {
		plog::Info("monster curse: pd2 list on (srvdo 112 casts the picked curse's own row)");
	} else {
		plog::Error("monster curse: pd2 list FAILED (%s)", why);
	}
	const size_t used = std::strlen(report);
	if (used < reportSize) {
		std::snprintf(report + used, reportSize - used, "; monster curse list%s", why == nullptr ? "" : " FAILED");
	}
	return why == nullptr;
}

PD2R_RULE(InstallMonsterCurse, 10)
