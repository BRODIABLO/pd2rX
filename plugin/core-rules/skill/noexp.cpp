// S14 ProjectDiablo.dll 0x10373210 gates the player kill award on PlayerData+0x264.
// Its xp save section writes this byte at 0x1039dedc. Use a character-saved base
// stat so Loader carries it with the same character through SP and TCP/IP saves.
#include "../chat_commands.h"
#include "../item_rules.h"
#include "registry.h"

#include <D2RLPlugin/data_tables.h>
#include <atomic>
#include <cstdio>

#include <D2RLPlugin/stats.h>

namespace {

constexpr uint32_t NoExpStat = 654;
const D2RL::PluginContext* g_context = nullptr;
const D2RL::StatService* g_stats = nullptr;
uint64_t g_type = 0;
const D2RL::DataTableService* g_tables = nullptr;
bool g_available = false;
std::atomic<bool> g_registered {false};

constexpr auto ContainsFlag(uint32_t rows) noexcept -> bool { return NoExpStat < rows; }
static_assert(!ContainsFlag(368) && !ContainsFlag(NoExpStat) && ContainsFlag(NoExpStat + 1));

auto Read(d2r::Unit* player, int32_t& value) noexcept -> bool {
	// The install mirrors itemstatcost for all three banks. Incomplete or older
	// base banks cannot encode this new ID in a native save (#1825).
	const auto bank = static_cast<D2RL::DataTables::Bank>(d2r::api.unitDataFlag(player));
	D2RL::DataTables::TableView view {.structSize = D2RL::DataTables::TableViewSize};
	if (g_tables->getTable(g_context, bank, D2RL::DataTables::TableId::ItemStatCost, &view) !=
		D2RL::DataTables::Result::Success || !ContainsFlag(view.rowCount)) return false;
	return g_stats->readUnitStat(g_context, reinterpret_cast<D2RL::Native::Unit*>(player), NoExpStat, 0, D2RL::Stats::ValueKind::Base, &value) ==
		   D2RL::Stats::Result::Success;
}

// No SDK pre-award callback exists. The shared 95032 kill-XP award rejects
// nonplayers before changing last XP, total XP or level. Preserve its native
// type decision and use the same exit for a player who disabled XP.
auto AwardType(d2r::Unit* player) noexcept -> int32_t {
	const auto type = reinterpret_cast<int32_t (*)(d2r::Unit*) noexcept>(g_type)(player);
	int32_t disabled = 0;
	return type == 0 && g_registered.load() && Read(player, disabled) && disabled ? 1 : type;
}

}  // namespace

auto InstallNoExp(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> bool {
	if (context->QueryService(&g_stats) != D2RL::ServiceQueryResult::Success ||
		!D2RL::HasStatServiceField(g_stats, D2RL::StatServiceRequiredSize) ||
		context->QueryService(&g_tables) != D2RL::ServiceQueryResult::Success ||
		!D2RL::HasDataTableServiceField(g_tables, D2RL::DataTableServiceRequiredSize) ||
		!d2r::api.unitDataFlag) {
		std::snprintf(report, reportSize, "/noexp: stat or data table service unavailable");
		return false;
	}
	g_context = context;
	g_available = RedirectCall(context,
		"4c 8b f1 41 8b f9 48 8b ca 45 8b f8 48 8b ea e8 ?? ?? ?? ?? 85 c0 0f 85 ?? ?? ?? ?? 48 89 9c 24 a0 00 00 00 8d 50 0d",
		15, reinterpret_cast<uint64_t>(&AwardType), &g_type);
	std::snprintf(report, reportSize, "/noexp: player award gate %s", g_available ? "ready" : "unavailable");
	return g_available;
}

auto NoExpAwardAvailable() noexcept -> bool { return g_available; }
void SetNoExpCommandAvailable(bool registered) noexcept { g_registered.store(registered); }

auto ToggleNoExp(d2r::Unit* player) noexcept -> const char* {
	int32_t disabled = 0;
	if (!g_registered.load() || !Read(player, disabled) ||
		g_stats->setUnitStat(g_context, reinterpret_cast<D2RL::Native::Unit*>(player), NoExpStat, 0, disabled ? 0 : 1) != D2RL::Stats::Result::Success)
		return "Experience toggle is unavailable.";
	return disabled ? "Your character gains experience again." : "Your character no longer gains experience.";
}

PD2R_RULE(InstallNoExp, 490)
