// Twister/Tornado shorten Gust's running cooldown by Param6 frames (#2222, PD2 srvdo 118).
// CombatService gives the result of each host cast and the cooldown itself (BRODIABLO/Diablo#1421): the loader updates the
// other cooldowns' expiry and sends the player's client the new value, so the rule has no client half.
#include "common.h"
#include "registry.h"

#include "gust_cooldown.h"

#include <D2RLPlugin/combat.h>
#include <D2RLPlugin/data_tables.h>

#include <cstdio>

namespace {

namespace combat = D2RL::Combat;
namespace dt = D2RL::DataTables;
namespace gust = pd2::gust;

const D2RL::CombatService* g_combat = nullptr;
const D2RL::DataTableService* g_tables = nullptr;
int g_logged = 0;                  // host game thread only
constexpr int LogLimit = 8;        // a line costs a disk flush on the game thread

// The cast skill's Param6 in the caster's tables, or 0
auto ReadFrames(const D2RL::PluginContext* context, D2RL::UnitHandle caster, uint32_t skillId) noexcept -> int32_t {
	dt::Bank bank {};
	dt::RowView row {.structSize = dt::RowViewSize};
	dt::ColumnInfo column {.structSize = dt::ColumnInfoSize};
	dt::ColumnValue value {.structSize = dt::ColumnValueSize, .type = dt::ColumnType::Int32};
	if (g_tables->getUnitBank(context, caster, &bank) != dt::Result::Success ||
	    g_tables->findRowById(context, bank, dt::TableId::Skills, skillId, &row) != dt::Result::Success ||
	    g_tables->getColumnInfo(context, dt::TableId::Skills, "Param6", &column) != dt::Result::Success ||
	    g_tables->readColumn(context, &row, &column, &value) != dt::Result::Success) {
		return 0;
	}
	return static_cast<int32_t>(value.integer);
}

void SkillResult(const D2RL::PluginContext* context, const combat::SkillResultEvent* event, void*) noexcept {
	if (event == nullptr || event->structSize < combat::SkillResultEventSize || !gust::Shortens(event->cast.skillId) ||
	    (event->outcome != combat::SkillCastOutcome::Done && event->outcome != combat::SkillCastOutcome::Handled)) {
		return;
	}
	const D2RL::UnitHandle caster = event->cast.caster;
	int32_t left = 0;  // a caster that is no player has no cooldown to read
	if (g_combat->getSkillCooldown(context, caster, gust::Gust, &left) != combat::Result::Success || left <= 0) {
		return;
	}
	const int32_t frames = ReadFrames(context, caster, event->cast.skillId);
	const int32_t shortened = gust::Shorten(left, frames);
	if (frames > 0 && shortened == left) {
		return;
	}
	const auto result = frames > 0 ? g_combat->setSkillCooldown(context, caster, gust::Gust, shortened) : combat::Result::Success;
	if (g_logged >= LogLimit) {
		return;
	}
	++g_logged;
	if (frames <= 0) {
		plog::Warn("gust-cooldown: no reduction read for skill %u", event->cast.skillId);
	} else if (result != combat::Result::Success) {
		plog::Warn("gust-cooldown: skill %u: Gust stays at %d frames (result %d)", event->cast.skillId, left, static_cast<int>(result));
	} else {
		plog::Info("gust-cooldown: skill %u: Gust %d -> %d frames", event->cast.skillId, left, shortened);
	}
}

// Null when the listener is in, else why not
auto Listen(const D2RL::PluginContext* context) noexcept -> const char* {
	if (context->QueryService(&g_combat) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasCombatServiceField(g_combat, D2RL::CombatServiceSetSkillCooldownFieldEnd)) {
		return "no skill cooldown service";
	}
	if (context->QueryService(&g_tables) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasDataTableServiceField(g_tables, D2RL::DataTableServiceReadColumnFieldEnd)) {
		return "no table column service";
	}
	const combat::SkillResultListener listener {.structSize = combat::SkillResultListenerSize, .callback = SkillResult};
	combat::ListenerHandle handle = combat::InvalidHandle;
	return g_combat->registerSkillResultListener(context, &listener, &handle) == combat::Result::Success ? nullptr
	                                                                                                     : "listener refused";
}

}  // namespace

auto InstallGustCooldown(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> bool {
	const char* why = Listen(context);
	if (why == nullptr) {
		plog::Info("gust-cooldown: Twister/Tornado reduction on (skill result listener)");
	} else {
		plog::Error("gust-cooldown: Twister/Tornado reduction FAILED (%s)", why);
	}
	const size_t used = std::strlen(report);
	if (used < reportSize) {
		std::snprintf(report + used, reportSize - used, "; gust-cooldown: %s", why == nullptr ? "on" : "FAILED");
	}
	return why == nullptr;
}

PD2R_RULE(InstallGustCooldown, 400)
