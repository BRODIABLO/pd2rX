// Bulk Skill Point Allocation (BRODIABLO/Diablo#859); the rule is in bulk_skill_points.h. D2R sends the allocate-skill
// command (opcode 0x3b; skill id, then the points after the first, 0xffff for Shift = all). An SDK outgoing command
// wrapper sends it on with the Ctrl amount when Ctrl is held (#1577). The amount is core-ui's skillpoints.txt (a custom table, as automap.txt), read when
// the data tables load, so a changed file shows after the next load of them.
#include "bulk_skill_points.h"
#include "part_registry.h"

#include "log.h"

#include <D2RLPlugin/custom_tables.h>
#include <D2RLPlugin/input.h>
#include <D2RLPlugin/lifecycle.h>
#include <D2RLPlugin/network.h>
#include <D2RLPlugin/resources.h>
#include <D2RLPlugin/api.h>

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <iterator>

namespace bulk_skill_points {

namespace {

namespace net = D2RL::Network;

static_assert(ClampPerClick(5) == 5 && ClampPerClick(1) == 1 && ClampPerClick(1000) == 1000);
static_assert(ClampPerClick(0) == DefaultPerCtrlClick && ClampPerClick(1001) == DefaultPerCtrlClick &&
              ClampPerClick(-3) == DefaultPerCtrlClick);
static_assert(ExtraFor(true, 0, 5) == 4 && ExtraFor(true, 0, 1) == 0 && ExtraFor(false, 0, 5) == 0);
static_assert(ExtraFor(false, AssignAllExtra, 5) == AssignAllExtra && ExtraFor(true, AssignAllExtra, 5) == 4);

const D2RL::InputService* g_input = nullptr;

struct Row {
	uint32_t perCtrlClick;
};
// The default when no skillpoints.txt ships: one row with the plugin's default
constexpr char DefaultTable[] = "SkillPointsPerCtrlClick\n5\n";
constexpr const char* TablePath = "data/global/excel/d2rloader/core-ui/skillpoints.txt";
const D2RL::CustomTables::ColumnDefinition Columns[] = {
	{.structSize = D2RL::CustomTables::ColumnDefinitionSize,
	 .name = "SkillPointsPerCtrlClick",
	 .type = D2RL::CustomTables::ColumnType::Dword,
	 .offset = static_cast<uint32_t>(offsetof(Row, perCtrlClick))},
};

const D2RL::CustomTableService* g_tables = nullptr;
D2RL::CustomTables::TableHandle g_table = D2RL::CustomTables::InvalidHandle;
std::atomic<uint32_t> g_perCtrlClick {DefaultPerCtrlClick};
std::atomic<uint32_t> g_ctrlBatches {0}, g_singles {0}, g_notReady {0}, g_refused {0};

// What each source says about Ctrl: the loader's key state of the last client update, then Win32 for a key pressed since
struct CtrlReads {
	bool loader, async, keyState;
	constexpr auto Held() const noexcept -> bool {
		return loader || async || keyState;
	}
};
auto ReadCtrl(const D2RL::PluginContext* context) noexcept -> CtrlReads {
	D2RL::Input::InputState state {.structSize = D2RL::Input::InputStateSize};
	const bool read = g_input != nullptr && g_input->getInputState(context, &state) == D2RL::Input::Result::Success;
	return {read && D2RL::Input::IsKeyHeld(state, VK_CONTROL),
	        (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0,
	        (GetKeyState(VK_CONTROL) & 0x8000) != 0 || (GetKeyState(VK_LCONTROL) & 0x8000) != 0 ||
	            (GetKeyState(VK_RCONTROL) & 0x8000) != 0};
}

// UI thread, for each allocate-skill command D2R sends. PassThrough reports the next layer's result, and runs that layer
// with D2R's own bytes when callNextWith did not.
auto __cdecl OnAllocate(const D2RL::PluginContext* context, const net::OutgoingClientCommandRequest* request, void*) noexcept
    -> net::OutgoingClientCommandOutcome {
	const CtrlReads reads = ReadCtrl(context);
	const uint32_t perClick = g_perCtrlClick.load(std::memory_order_relaxed);
	Command send {};
	if (!reads.Held() || !Rewrite(request->bytes, request->size, true, perClick, &send) ||
	    !net::HasOutgoingClientCommandRequestField(request, net::OutgoingClientCommandRequestCallNextWithFieldEnd)) {
		g_singles.fetch_add(1, std::memory_order_relaxed);
		return net::OutgoingClientCommandOutcome::PassThrough;
	}
	if (request->callNextWith(request, send.bytes, CommandSize) == net::OutgoingClientCommandCallNextError) {
		if (plog::Sample(g_refused)) {
			plog::Warn("bulk skill points: the Ctrl amount was refused: this click spends D2R's own amount");
		}
	} else if (g_ctrlBatches.fetch_add(1, std::memory_order_relaxed) == 0) {  // once per process
		plog::Info("bulk skill points: ctrl-batch: skill %u, %u point(s) (Ctrl: loader %d, async %d, key state %d)",
		           static_cast<uint32_t>(send.bytes[1] | send.bytes[2] << 8), perClick, reads.loader, reads.async, reads.keyState);
	}
	return net::OutgoingClientCommandOutcome::PassThrough;
}

void __cdecl OnTablesLoaded(const D2RL::PluginContext* context, const D2RL::Lifecycle::DataTablesLoadedEvent*,
                            void*) noexcept {
	using namespace D2RL::CustomTables;
	TableInfo info {.structSize = TableInfoSize};
	if (g_tables->getTableInfo(context, g_table, TableBank::Rotw, &info) != Result::Success ||
	    info.state != TableState::Ready || info.rowSize != sizeof(Row) || info.rowCount < 1 ||
	    info.byteCount != static_cast<uint64_t>(info.rowCount) * sizeof(Row)) {
		if (plog::Sample(g_notReady)) {
			plog::Warn("bulk skill points: table not ready (state %u, rows %u): Ctrl + click spends %u", static_cast<uint32_t>(info.state),
			           info.rowCount, g_perCtrlClick.load());
		}
		return;
	}
	Row row {};
	if (g_tables->copyRows(context, g_table, TableBank::Rotw, info.revision, &row, sizeof(Row)) != Result::Success) {
		plog::Warn("bulk skill points: copying the table failed");
		return;
	}
	const uint32_t perClick = ClampPerClick(row.perCtrlClick);
	g_perCtrlClick.store(perClick, std::memory_order_relaxed);
	plog::Info("bulk skill points: Ctrl + click spends %u point(s)%s", perClick,
	           perClick != row.perCtrlClick ? " (the table's value is outside 1-1000: default)" : "");
}

}  // namespace

void Install(const D2RL::PluginContext* context, char* report, size_t size) noexcept {
	const D2RL::ResourceService* resources = nullptr;
	const D2RL::LifecycleService* lifecycle = nullptr;
	bool tableOk = context->QueryService(&g_tables) == D2RL::ServiceQueryResult::Success &&
	               D2RL::HasCustomTableServiceField(g_tables, D2RL::CustomTableServiceRequiredSize) &&
	               context->QueryService(&resources) == D2RL::ServiceQueryResult::Success &&
	               D2RL::HasResourceServiceField(resources, D2RL::ResourceServiceRequiredSize) &&
	               context->QueryService(&lifecycle) == D2RL::ServiceQueryResult::Success &&
	               D2RL::HasLifecycleServiceField(lifecycle, D2RL::LifecycleServiceRequiredSize);
	if (tableOk) {
		const D2RL::Resources::ResourceRegistration fallback {.structSize = D2RL::Resources::ResourceRegistrationSize,
		                                                      .path = TablePath,
		                                                      .bytes = DefaultTable,
		                                                      .byteCount = sizeof(DefaultTable) - 1};
		D2RL::Resources::RegistrationHandle resource = D2RL::Resources::InvalidHandle;
		const D2RL::CustomTables::TableRegistration table {.structSize = D2RL::CustomTables::TableRegistrationSize,
		                                                   .name = "skillpoints",
		                                                   .banks = D2RL::CustomTables::TableBank::Rotw,
		                                                   .rowSize = sizeof(Row),
		                                                   .columns = Columns,
		                                                   .columnCount = static_cast<uint32_t>(std::size(Columns)),
		                                                   .columnStride = D2RL::CustomTables::ColumnDefinitionSize};
		const D2RL::Lifecycle::DataTablesLoadedListener listener {
			.structSize = D2RL::Lifecycle::DataTablesLoadedListenerSize, .callback = OnTablesLoaded};
		D2RL::Lifecycle::ListenerHandle listening = D2RL::Lifecycle::InvalidHandle;
		tableOk = resources->registerResource(context, &fallback, &resource) == D2RL::Resources::Result::Success &&
		          g_tables->registerTable(context, &table, &g_table) == D2RL::CustomTables::Result::Success &&
		          lifecycle->registerDataTablesLoadedListener(context, &listener, &listening) ==
		              D2RL::Lifecycle::Result::Success;
	}
	if (context->QueryService(&g_input) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasInputServiceField(g_input, D2RL::InputServiceGetInputStateFieldEnd)) {
		g_input = nullptr;
		plog::Warn("bulk skill points: no loader key state: only the Win32 Ctrl state counts");
	}
	const D2RL::NetworkService* network = nullptr;
	const net::OutgoingClientCommandWrapperRegistration wrapper {
	    .structSize = net::OutgoingClientCommandWrapperRegistrationSize, .opcode = AllocateSkillOpcode, .callback = OnAllocate};
	net::OutgoingClientCommandWrapperHandle wrapping = net::InvalidOutgoingClientCommandWrapperHandle;
	if (context->QueryService(&network) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasNetworkServiceField(network, D2RL::NetworkServiceWrapOutgoingClientCommandFieldEnd) ||
	    network->wrapOutgoingClientCommand(context, &wrapper, &wrapping) != net::Result::Success) {
		std::snprintf(report, size, "FAILED (the outgoing command wrapper was refused)");
		return;
	}
	std::snprintf(report, size, "Ctrl + click on a skill spends %s%s", tableOk ? "the amount of " : "5 points: custom table not registered: ",
	              TablePath);
}

void Counters(char* out, size_t size) noexcept {
	std::snprintf(out, size, "bulk skill points: %u points per Ctrl + click, %u Ctrl batches, %u single clicks", g_perCtrlClick.load(),
	              g_ctrlBatches.load(), g_singles.load());
}

}  // namespace bulk_skill_points

namespace {

parts::PartReg g_part(170, "bulkskill", false, bulk_skill_points::Install);  // BRODIABLO/Diablo#859
parts::CountersReg g_counters(110, bulk_skill_points::Counters);

}  // namespace
