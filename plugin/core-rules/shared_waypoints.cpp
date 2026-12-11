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
// No SDK service runs code on a waypoint operate, so the waypoints' slot (23) of D2R's object operate table is pointed at
// this function; the table resolves by the toolkit's signature, the slot must hold D2R's waypoint operate (its entry
// bytes are checked), and the patch keeps the stock pointer as its expected value. No other pd2rX part writes slot 23.
// The tables come from the DataTableService.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "shared_waypoints/layout.h"
#include "shared_waypoints/policy.h"
#include "shared_waypoints/profile.h"
#include "shared_waypoints/store.h"

#include "part_registry.h"

#include "log.h"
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

// D2R's waypoint operate (93847 0x58fe00, rva::OperateWaypoint's slot): mov [rsp+0x18],rsi / push rdi / sub rsp,0x40 /
// mov rdi,rcx / mov rcx,[rcx+8] / call (the object's level) / cmp eax,2 / ja.
constexpr uint8_t WaypointOperateEntry[] = {0x48, 0x89, 0x74, 0x24, 0x18, 0x57, 0x48, 0x83, 0xec, 0x40, 0x48, 0x8b, 0xf9, 0x48, 0x8b, 0x49,
                                            0x08, 0xe8, 0x4a, 0xad, 0xdb, 0xff, 0x83, 0xf8, 0x02, 0x0f, 0x87, 0x1a, 0x01, 0x00, 0x00, 0x48};
// The waypoint bit setter's table read (93847 0x3d68f9): lea rdx,[rbx*4] / lea r8,[slot table] / movzx eax,word [rdx+r8] /
// lea rcx,[rdi+rax*2] / movzx eax,word [rdx+r8+2] / or [rcx],ax. The table address is the lea's rip operand.
constexpr const char* MaskTablePattern =
    "48 8d 14 9d 00 00 00 00 4c 8d 05 ?? ?? ?? ?? 42 0f b7 04 02 48 8d 0c 47 42 0f b7 44 02 02 66 09 01";
constexpr int MaskTableDisp = 11, MaskTableNext = 15;

using OperateFn = int32_t (*)(void* operation, int32_t argument) noexcept;
using PlayerClientFn = void* (*)(void* player) noexcept;

const D2RL::PluginContext* g_context = nullptr;
const D2RL::DataTableService* g_tables = nullptr;
OperateFn g_original = nullptr;
PlayerClientFn g_playerClient = nullptr;
const uint8_t* g_maskTable = nullptr;
std::filesystem::path g_folder;
std::atomic<uint32_t> g_inherited {0}, g_discovered {0}, g_refused {0};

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
auto Resolve(void* operation) noexcept -> Interaction {
	if (operation == nullptr) {
		return {};
	}
	auto* game = d2r::At<uint8_t*>(operation, 0);
	auto* object = d2r::At<void*>(operation, 8);
	auto* player = d2r::At<uint8_t*>(operation, 0x10);
	if (game == nullptr || object == nullptr || player == nullptr || d2r::At<uint32_t>(player, d2r::rva::UnitType) != UnitPlayer ||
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

int32_t OperateWaypoint(void* operation, int32_t argument) noexcept {
	const Interaction interaction = Resolve(operation);
	if (interaction.record == nullptr) {
		return g_original(operation, argument);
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
				g_inherited.fetch_add(count, std::memory_order_relaxed);
				plog::Info("shared waypoints: merge [mode=%u difficulty=%u]: inherited %u waypoint(s), recipient 0x%llX -> 0x%llX, "
				           "withheld from ledger 0x%llX",
				           static_cast<unsigned>(interaction.mode), static_cast<unsigned>(interaction.difficulty), count,
				           static_cast<unsigned long long>(own), static_cast<unsigned long long>(applied),
				           static_cast<unsigned long long>(pool & ~applied & Slots));
			}
		}
	} catch (...) {
		plog::Warn("shared waypoints: could not read the ledger");
	}

	const int32_t result = g_original(operation, argument);
	if (result != 0) {
		const WaypointMask now = ReadMask(interaction.record);
		const WaypointMask found = now & ~applied & Slots;
		if (found != 0) {
			try {
				WaypointMask pool = 0;
				if (MergeLedger(g_folder, interaction.mode, interaction.difficulty, now, 0, &pool)) {
					g_discovered.fetch_add(1, std::memory_order_relaxed);
					plog::Info("shared waypoints: discovery [mode=%u difficulty=%u]: slots 0x%llX added, ledger pool 0x%llX",
					           static_cast<unsigned>(interaction.mode), static_cast<unsigned>(interaction.difficulty),
					           static_cast<unsigned long long>(found), static_cast<unsigned long long>(pool));
				}
			} catch (...) {
				plog::Warn("shared waypoints: could not record the discovery");
			}
		}
	}
	return result;
}

// The ledger's folder: the mod's modinfo.json savepath under Saved Games (shared_waypoints/profile.h); empty, and sharing
// off, on any doubt.
auto SaveFolder(const D2RL::PluginContext* context, const char** why) -> std::filesystem::path {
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

auto InstallSharedWaypoints(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> int {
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
		uint64_t slot = 0, stock = 0;
		if (why == nullptr) {
			int32_t disp = 0;
			std::memcpy(&disp, reinterpret_cast<const void*>(context->exeBase + site + MaskTableDisp), sizeof(disp));
			g_maskTable = reinterpret_cast<const uint8_t*>(context->exeBase + site + MaskTableNext + disp);
			slot = d2r::sig::ObjectOperateTable.rva + static_cast<uint64_t>(d2r::rva::OperateWaypoint) * 8;
			std::memcpy(&stock, reinterpret_cast<const void*>(context->exeBase + slot), sizeof(stock));
			if (stock <= context->exeBase ||
			    !context->CheckExpectedBytes(stock - context->exeBase, WaypointOperateEntry, sizeof(WaypointOperateEntry))) {
				why = "the waypoint operate slot differs";
			}
		}
		if (why == nullptr) {
			g_folder = SaveFolder(context, &why);
			if (!g_folder.empty()) {
				why = nullptr;
			}
		}
		if (why == nullptr) {
			g_tables = tables;
			g_original = reinterpret_cast<OperateFn>(stock);
			if (!context->PatchWriteU64(slot, &stock, sizeof(stock), reinterpret_cast<uint64_t>(&OperateWaypoint))) {
				why = "operate slot patch";
			}
		}
	} catch (...) {
		why = "initialization";
	}
	if (why != nullptr) {
		plog::Warn("shared waypoints: off (%s)", why);
		std::snprintf(report, reportSize, "shared waypoints FAILED (%s)", why);
		return 0;
	}
	plog::Info("shared waypoints: on, ledger %s in the mod's save folder", LedgerFile);
	std::snprintf(report, reportSize, "shared waypoints, operate slot %d", d2r::rva::OperateWaypoint);
	return 1;
}

void SharedWaypointsCounters(char* out, size_t size) noexcept {
	std::snprintf(out, size, "shared waypoints inherited %u, discoveries %u, refused %u", g_inherited.load(), g_discovered.load(),
	              g_refused.load());
}

sigscan::Entry* const SharedWaypointsUses[] = {&d2r::sig::ObjectOperateTable, &d2r::sig::PlayerClient};
parts::PartReg g_part(180, "waypoints", parts::Counted<InstallSharedWaypoints, 1>, SharedWaypointsUses);
parts::CountersReg g_counters(180, SharedWaypointsCounters);

}  // namespace
