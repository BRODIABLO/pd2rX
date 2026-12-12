// Bulk Skill Point Allocation (BRODIABLO/Diablo#859); the rule is in bulk_skill_points.h. Why a hook: D2R builds the
// allocate-skill packet (opcode 0x3b) in its five-byte packet sender (found by signature; value = skill id, extra = points after the
// first, 0xffff for Shift = all), and the SDK has no service that changes that packet. The hook sends D2R's packet with
// the Ctrl amount when Ctrl is held. The amount is core-ui's skillpoints.txt (a custom table, as automap.txt), read when
// the data tables load, so a changed file shows after the next load of them.
#include "bulk_skill_points.h"
#include "part_registry.h"

#include "log.h"
#include "sig_hook.h"

#include <D2RLPlugin/custom_tables.h>
#include <D2RLPlugin/lifecycle.h>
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

static_assert(ClampPerClick(5) == 5 && ClampPerClick(1) == 1 && ClampPerClick(1000) == 1000);
static_assert(ClampPerClick(0) == DefaultPerCtrlClick && ClampPerClick(1001) == DefaultPerCtrlClick &&
              ClampPerClick(-3) == DefaultPerCtrlClick);
static_assert(ExtraFor(true, 0, 5) == 4 && ExtraFor(true, 0, 1) == 0 && ExtraFor(false, 0, 5) == 0);
static_assert(ExtraFor(false, AssignAllExtra, 5) == AssignAllExtra && ExtraFor(true, AssignAllExtra, 5) == 4);

// Resolved at install by the entry bytes as a unique signature (no fixed RVA); the bytes are then the hook's check
constexpr char SendFiveBytePacketSignature[] = "48 83 ec 28 88 4c 24 48 48 8d 4c 24 48 66 89 54 24 49 ba 05 00 00 00 66 44 89 44 24 4b";
constexpr uint8_t SendFiveBytePacketEntry[] = {0x48, 0x83, 0xec, 0x28, 0x88, 0x4c, 0x24, 0x48, 0x48, 0x8d,
                                               0x4c, 0x24, 0x48, 0x66, 0x89, 0x54, 0x24, 0x49, 0xba, 0x05,
                                               0x00, 0x00, 0x00, 0x66, 0x44, 0x89, 0x44, 0x24, 0x4b};
constexpr uint8_t AllocateSkillOpcode = 0x3b;

using SendFn = void(__fastcall*)(uint8_t opcode, uint16_t value, uint16_t extra) noexcept;
SendFn g_send = nullptr;

// D2R's IsVirtualKeyDown (key code -> bool): sub rsp,0x28 / call GetAsyncKeyState / shr eax,15 / and eax,1 / add rsp,0x28 / ret
using KeyDownFn = uint32_t(__fastcall*)(int32_t) noexcept;
KeyDownFn g_keyDown = nullptr;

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
std::atomic<uint32_t> g_ctrlBatches {0}, g_singles {0}, g_notReady {0};

// D2R's own key-state read (the plugin asked it first): the test harness holds Ctrl through it, and it is what the game
// itself sees; the Win32 read covers a real keyboard.
auto NativeKeyDown(int32_t virtualKey) noexcept -> bool {
	if (g_keyDown == nullptr) {
		return false;
	}
	__try {
		return g_keyDown(virtualKey) != 0;
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		return false;
	}
}

// What each source says about Ctrl
struct CtrlReads {
	bool native, async, keyState;
	constexpr auto Held() const noexcept -> bool {
		return native || async || keyState;
	}
};
auto ReadCtrl() noexcept -> CtrlReads {
	return {NativeKeyDown(VK_CONTROL) || NativeKeyDown(VK_LCONTROL) || NativeKeyDown(VK_RCONTROL),
	        (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0,
	        (GetKeyState(VK_CONTROL) & 0x8000) != 0 || (GetKeyState(VK_LCONTROL) & 0x8000) != 0 ||
	            (GetKeyState(VK_RCONTROL) & 0x8000) != 0};
}

void __fastcall HookSend(uint8_t opcode, uint16_t value, uint16_t extra) noexcept {
	if (opcode != AllocateSkillOpcode) {
		g_send(opcode, value, extra);
		return;
	}
	const CtrlReads reads = ReadCtrl();
	const bool ctrl = reads.Held();
	const uint32_t perClick = g_perCtrlClick.load(std::memory_order_relaxed);
	const uint16_t send = ExtraFor(ctrl, extra, perClick);
	// Counters only: no per-click disk log (it is read by the counters line)
	(ctrl ? g_ctrlBatches : g_singles).fetch_add(1, std::memory_order_relaxed);
	g_send(opcode, value, send);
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
	uint64_t keyRva = 0;  // the call's rip-relative displacement differs per build, so it is a wildcard
	if (sigscan::ScanUnique(context->exeBase, "48 83 ec 28 ff 15 ?? ?? ?? ?? c1 e8 0f", 0, &keyRva) == 1) {
		g_keyDown = reinterpret_cast<KeyDownFn>(context->exeBase + keyRva);
	} else {
		plog::Warn("bulk skill points: D2R's key-state call was not found: only the Win32 Ctrl state counts");
	}
	uint64_t sendRva = 0;
	if (sigscan::ScanUnique(context->exeBase, SendFiveBytePacketSignature, 0, &sendRva) != 1) {
		std::snprintf(report, size, "FAILED (the five-byte packet sender signature is not unique or not found)");
		return;
	}
	if (!context->InstallInlineHook(sendRva, SendFiveBytePacketEntry, sizeof(SendFiveBytePacketEntry), HookSend,
	                                &g_send)) {
		std::snprintf(report, size, "FAILED (the five-byte packet sender bytes differ or the hook was refused)");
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

parts::PartReg g_part(170, "bulkskill", bulk_skill_points::Install);  // BRODIABLO/Diablo#859
parts::CountersReg g_counters(110, bulk_skill_points::Counters);

}  // namespace
