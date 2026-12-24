// Shared Waypoints (BRODIABLO/Diablo#853, decided in #834; ported from the Suite's public plugin, RuffnecKk-D2RLoader-Suite
// 04760c1 plugins/shared-waypoints, vanilla 39-slot layout): a waypoint one offline character found is usable by the
// others of the same save folder, character mode and difficulty.
//
// When a player operates a waypoint, its record for the game's difficulty (player data +0x58 + 8 * difficulty: version
// 0x102, then the slot mask at +2) is merged with the save folder's ledger (shared_waypoints/store.h) before D2R runs the
// operate: the recipient's own slots go into the pool, and the pool's slots it may use (shared_waypoints/policy.h: acts it
// reached through its own town waypoints, no quest-gated slot) are set in its record, so D2R's menu, travel check and save
// see them as found. After D2R's operate a slot that operate just set (a new discovery) goes into the pool too.
// Sharing runs only in an offline game (game +0x101 is 3), for a character that is not a dead Hardcore one, when the
// active bank's compiled ActInfo, Levels and LevelDefs hold the layout of shared_waypoints/layout.h and the game's
// slot-to-bit table is the one the record uses; anything else leaves the operate to D2R untouched.
//
// The rule wraps the stock operate of every objects.txt row with OperateFn 23 (sdk_functions/object_functions.h). The uber
// areas' missing waypoints do not collide with it: uber_entry.cpp refuses those objects when their room spawns.
// The tables come from the DataTableService.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "../sdk_functions/object_functions.h"
#include "../shared_waypoints/layout.h"
#include "../shared_waypoints/policy.h"
#include "../shared_waypoints/profile.h"
#include "../shared_waypoints/store.h"

#include "registry.h"
#include "save_folder.h"

#include "part_registry.h"

#include "log.h"
#include "log_once.h"
#include "pd2_engine.h"
#include "set_home.h"
#include "sig.h"

#include <D2RLPlugin/data_tables.h>

#include <windows.h>
#include <knownfolders.h>
#include <shlobj.h>
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "ole32.lib")

#include <atomic>
#include <bit>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>

namespace {

using namespace pd2::waypoints;

constexpr int GameMode = 0x101;  // uint8: 3 for an offline game (the save decoder's single-player branch tests it)
constexpr uint8_t OfflineGame = 3;
constexpr int PlayerWaypoints = 0x58;  // player data: one record pointer per difficulty
constexpr uint16_t RecordVersion = 0x102;
constexpr int RecordMask = 2;          // the slot mask: 48 bits after the version word
constexpr int ClientStatus = 0x0e;     // uint16: the save header's status word
constexpr uint32_t UnitPlayer = 0;

// The waypoint bit setter's table read (93847 0x3d68f9): lea rdx,[rbx*4] / lea r8,[slot table] / movzx eax,word [rdx+r8] /
// lea rcx,[rdi+rax*2] / movzx eax,word [rdx+r8+2] / or [rcx],ax. The table address is the lea's rip operand.
constexpr const char* MaskTablePattern =
    "48 8d 14 9d 00 00 00 00 4c 8d 05 ?? ?? ?? ?? 42 0f b7 04 02 48 8d 0c 47 42 0f b7 44 02 02 66 09 01";
constexpr int MaskTableDisp = 11, MaskTableNext = 15;

using PlayerClientFn = void* (*)(void* player) noexcept;

const D2RL::PluginContext* g_context = nullptr;
const D2RL::DataTableService* g_tables = nullptr;
PlayerClientFn g_playerClient = nullptr;
const uint8_t* g_maskTable = nullptr;
std::filesystem::path g_folder;
std::atomic<uint32_t> g_inherited {0}, g_discovered {0}, g_refused {0};
// The last merge's recipient mask before and after, for the status line.
std::atomic<uint64_t> g_lastBefore {0}, g_lastAfter {0};

struct Interaction {
	uint8_t* record = nullptr;
	CharacterMode mode {};
	Difficulty difficulty {};
};

void WarnSharingOff(const char* why, unsigned value) noexcept {
	if (g_refused.fetch_add(1, std::memory_order_relaxed) < 3) {
		plog::Warn("shared waypoints: sharing off for this waypoint (%s %u); the game handles it normally", why, value);
	}
}

auto LayoutVerified(uint8_t bank) noexcept -> bool {
	using namespace D2RL::DataTables;
	TableView menu {.structSize = TableViewSize}, levels {.structSize = TableViewSize}, defs {.structSize = TableViewSize};
	const auto b = static_cast<Bank>(bank);
	if (g_tables->getTable(g_context, b, TableId::ActInfo, &menu) != Result::Success ||
	    g_tables->getTable(g_context, b, TableId::Levels, &levels) != Result::Success ||
	    g_tables->getTable(g_context, b, TableId::LevelDefs, &defs) != Result::Success) {
		WarnSharingOff("compiled tables unavailable, bank", bank);
		return false;
	}
	if (!VerifyLayout(menu, levels, defs) || !VerifyMaskTable(g_maskTable)) {
		WarnSharingOff("waypoint layout not verified, bank", bank);
		return false;
	}
	static std::atomic_bool announced {false};
	if (!announced.exchange(true)) {
		plog::Info("shared waypoints: layout verified (39 slots, bank %u), ledger %s", bank, LedgerFile);
	}
	return true;
}

// The operating player's record when sharing applies to this operate; record null otherwise.
auto Resolve(const ObjectOperate* operation) noexcept -> Interaction {
	auto* game = reinterpret_cast<uint8_t*>(operation->game);
	auto* player = reinterpret_cast<uint8_t*>(operation->player);
	if (game == nullptr || player == nullptr || d2r::At<uint32_t>(player, d2r::rva::UnitType) != UnitPlayer ||
	    d2r::At<uint8_t>(game, GameMode) != OfflineGame) {
		return {};
	}
	const uint8_t difficulty = d2r::At<uint8_t>(game, d2r::rva::GameDifficulty);
	const uint8_t bank = d2r::At<uint8_t>(game, d2r::rva::GameDataFlag);
	if (difficulty > 2 || bank < static_cast<uint8_t>(D2RL::DataTables::Bank::Classic) ||
	    bank > static_cast<uint8_t>(D2RL::DataTables::Bank::Rotw)) {
		return {};
	}
	void* client = g_playerClient(player);
	auto* data = d2r::At<uint8_t*>(player, d2r::rva::UnitData);
	if (client == nullptr || data == nullptr) {
		return {};
	}
	const auto status = d2r::At<uint16_t>(client, ClientStatus);
	if (!SharesWaypoints(status)) {
		return {};
	}
	auto* record = d2r::At<uint8_t*>(data, PlayerWaypoints + difficulty * 8);
	if (record == nullptr || d2r::At<uint16_t>(record, 0) != RecordVersion || !LayoutVerified(bank)) {
		return {};
	}
	return {record, (status & HardcoreStatus) != 0 ? CharacterMode::Hardcore : CharacterMode::Softcore,
	        static_cast<Difficulty>(difficulty)};
}

auto ReadMask(const uint8_t* record) noexcept -> WaypointMask {
	WaypointMask mask = 0;
	std::memcpy(&mask, record + RecordMask, 6);
	return mask;
}

// What the step before stock left for the step after it, on the game thread
struct Pending {
	bool on = false;
	WaypointMask applied = 0;
};
thread_local Pending t_pending;

int32_t BeforeWaypoint(ObjectOperate* operation) noexcept {
	t_pending = {};
	const Interaction interaction = Resolve(operation);
	if (interaction.record == nullptr) {
		return 0;
	}
	const WaypointMask own = ReadMask(interaction.record);
	WaypointMask applied = own;
	try {
		WaypointMask pool = 0;
		if (const auto merged = MergeLedger(g_folder, interaction.mode, interaction.difficulty, own, Eligible(own), &pool)) {
			applied = *merged;
			if (applied != own) {
				std::memcpy(interaction.record + RecordMask, &applied, 6);
				const auto count = static_cast<uint32_t>(std::popcount(applied & ~own));
				g_lastBefore.store(own, std::memory_order_relaxed);
				g_lastAfter.store(applied, std::memory_order_relaxed);
				g_inherited.fetch_add(count, std::memory_order_relaxed);
				static pd2::LogOnce once;  // the first of a session; the counters carry the rest
				if (once.First(1)) {
					plog::Info("shared waypoints: %u inherited, 0x%llX -> 0x%llX", count, static_cast<unsigned long long>(own),
					           static_cast<unsigned long long>(applied));
				}
			}
		}
	} catch (...) {
		static pd2::LogOnce once;
		if (once.First(1)) {
			plog::Warn("shared waypoints: could not read the ledger");
		}
	}
	t_pending = {true, applied};
	return 1;
}

void AfterWaypoint(ObjectOperate* operation, int32_t result) noexcept {
	const Pending pending = t_pending;
	t_pending = {};
	const Interaction interaction = pending.on && result != 0 ? Resolve(operation) : Interaction {};
	if (interaction.record == nullptr) {
		return;
	}
	const WaypointMask now = ReadMask(interaction.record);
	if ((now & ~pending.applied & Slots) == 0) {
		return;
	}
	try {
		WaypointMask pool = 0;
		if (MergeLedger(g_folder, interaction.mode, interaction.difficulty, now, 0, &pool)) {
			g_discovered.fetch_add(1, std::memory_order_relaxed);
			static pd2::LogOnce once;  // the first of a session; the counters carry the rest
			if (once.First(1)) {
				plog::Info("shared waypoints: discovery shared, 0x%llX -> 0x%llX", static_cast<unsigned long long>(pending.applied),
				           static_cast<unsigned long long>(now));
			}
		}
	} catch (...) {
		static pd2::LogOnce once;
		if (once.First(1)) {
			plog::Warn("shared waypoints: could not record the discovery");
		}
	}
}

}  // namespace

namespace pd2::waypoints {

// The ledger's folder: the mod's modinfo.json savepath under Saved Games (shared_waypoints/profile.h); empty, and sharing
// off, on any doubt. Revives that come back (revive_persist.cpp, BRODIABLO/Diablo#1115) keep their record there too.
auto ModSaveFolder(const D2RL::PluginContext* context, const char** why) -> std::filesystem::path {
	*why = "a -save argument on the command line";
	if (!PermitsSaveArguments(GetCommandLineW())) {
		return {};
	}
	*why = "a -save argument in d2rloader.toml";
	std::wstring exe(32768, L'\0');
	const DWORD length = GetModuleFileNameW(nullptr, exe.data(), static_cast<DWORD>(exe.size()));
	if (length == 0 || length >= exe.size()) {
		return {};
	}
	exe.resize(length);
	const auto config = std::filesystem::path(exe).parent_path() / L"d2rloader" / L"config" / L"d2rloader.toml";
	std::error_code error;
	if (std::filesystem::exists(config, error)) {
		std::ifstream input(config, std::ios::binary);
		const std::string text((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
		const auto arguments = ConfiguredLaunchArguments(text);
		if (!input.good() && !input.eof()) {
			return {};
		}
		if (!arguments || !PermitsSaveArguments(std::wstring(arguments->begin(), arguments->end()))) {
			return {};
		}
	} else if (error) {
		return {};
	}
	*why = "no modinfo.json savepath";
	if (context->modDirectory == nullptr || context->activeMod == nullptr || context->activeMod[0] == '\0') {
		return {};
	}
	const std::filesystem::path mod = context->modDirectory;
	std::ifstream info(mod / "modinfo.json", std::ios::binary);
	if (!info) {
		info.open(mod / (std::string(context->activeMod) + ".mpq") / "modinfo.json", std::ios::binary);
	}
	char json[8192] {};
	char savepath[260] {};
	if (!info) {
		return {};
	}
	info.read(json, sizeof(json) - 1);
	if (info.bad() || !info.eof() || !pd2::sethome::SavePath(json, savepath, sizeof(savepath))) {
		return {};
	}
	const auto name = SaveFolderName(savepath);
	*why = "the Saved Games folder";
	PWSTR raw = nullptr;
	const HRESULT found = SHGetKnownFolderPath(FOLDERID_SavedGames, 0, nullptr, &raw);
	const std::unique_ptr<wchar_t, decltype(&CoTaskMemFree)> saved(raw, CoTaskMemFree);
	if (!name || FAILED(found) || !saved) {
		return {};
	}
	// The folder may not exist before D2R's first save: the ledger lock then fails and sharing waits for it.
	const auto mods = std::filesystem::weakly_canonical(std::filesystem::path(saved.get()) / L"Diablo II Resurrected" / L"mods", error);
	if (error) {
		return {};
	}
	const std::u8string utf8(name->begin(), name->end());
	const auto folder = std::filesystem::weakly_canonical(mods / std::filesystem::path(utf8), error);
	return !error && folder.parent_path() == mods ? folder : std::filesystem::path {};
}

}  // namespace pd2::waypoints

namespace {

void SharedWaypointsCounters(char* out, size_t size) noexcept {
	std::snprintf(out, size, "shared waypoints inherited %u, discoveries %u, refused %u, last merge 0x%llX -> 0x%llX",
	              g_inherited.load(), g_discovered.load(), g_refused.load(), static_cast<unsigned long long>(g_lastBefore.load()),
	              static_cast<unsigned long long>(g_lastAfter.load()));
}

parts::CountersReg g_counters(180, SharedWaypointsCounters);

}  // namespace

auto InstallSharedWaypoints(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> bool {
	const char* why = nullptr;
	try {
		g_context = context;
		const D2RL::DataTableService* tables = nullptr;
		if (context->QueryService(&tables) != D2RL::ServiceQueryResult::Success ||
		    !D2RL::HasDataTableServiceField(tables, D2RL::DataTableServiceRequiredSize) || tables->getTable == nullptr) {
			why = "DataTableService";
		}
		g_playerClient = d2r::Engine<PlayerClientFn>(d2r::sig::PlayerClient);
		uint64_t site = 0;
		if (why == nullptr && (g_playerClient == nullptr || sigscan::ScanUnique(context->exeBase, MaskTablePattern, 0, &site) != 1)) {
			why = "player client or slot table signature";
		}
		if (why == nullptr) {
			int32_t disp = 0;
			std::memcpy(&disp, reinterpret_cast<const void*>(context->exeBase + site + MaskTableDisp), sizeof(disp));
			g_maskTable = reinterpret_cast<const uint8_t*>(context->exeBase + site + MaskTableNext + disp);
		}
		if (why == nullptr) {
			g_folder = ModSaveFolder(context, &why);
			if (!g_folder.empty()) {
				why = nullptr;
			}
		}
		if (why == nullptr) {
			g_tables = tables;
			if (!object_functions::Wrap(context, "sharedWaypoints", d2r::rva::OperateWaypoint, BeforeWaypoint, AfterWaypoint)) {
				why = "operate function, see the objects lines";
			}
		}
	} catch (...) {
		why = "initialization";
	}
	if (why != nullptr) {
		plog::Warn("shared waypoints: off (%s)", why);
		std::snprintf(report, reportSize, "shared waypoints FAILED (%s)", why);
		return false;
	}
	plog::Info("shared waypoints: on, ledger %s in the mod's save folder", LedgerFile);
	std::snprintf(report, reportSize, "shared waypoints, operate %d", d2r::rva::OperateWaypoint);
	return true;
}

PD2R_RULE(InstallSharedWaypoints, 10020)
