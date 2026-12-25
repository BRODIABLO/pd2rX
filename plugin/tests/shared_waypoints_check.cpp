// Host self-check of core-rules/shared_waypoints/ (BRODIABLO/Diablo#853): the sharing policy, the compiled layout check,
// the ledger file and the save-folder text rules, plus the layout against pd2rX's own levels.txt.
//   cmake -S plugin -B plugin/build -A x64 && cmake --build plugin/build --config Release --target shared_waypoints_check
#include "shared_waypoints/guests.h"
#include "shared_waypoints/layout.h"
#include "shared_waypoints/policy.h"
#include "shared_waypoints/profile.h"
#include "shared_waypoints/store.h"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

using namespace pd2::waypoints;

namespace {

constexpr WaypointMask Bit(unsigned slot) { return WaypointMask {1} << slot; }
constexpr WaypointMask ActOne = Bit(9) - 1;

// Compiled tables holding the layout, to be changed by a case.
struct Tables {
	std::vector<std::byte> menu = std::vector<std::byte>(5 * ActInfoRowSize);
	std::vector<std::byte> levels = std::vector<std::byte>(140 * LevelsRowSize);
	std::vector<std::byte> defs = std::vector<std::byte>(140 * LevelDefsRowSize);
	Tables() {
		for (uint32_t level = 0; level < 140; ++level) {
			levels[level * LevelsRowSize + LevelsWaypoint] = std::byte {NoWaypoint};
		}
		for (unsigned slot = 0; slot < SlotCount; ++slot) {
			const auto level = static_cast<size_t>(LevelForSlot[slot]);
			levels[level * LevelsRowSize + LevelsAct] = std::byte {SlotAct(slot)};
			levels[level * LevelsRowSize + LevelsWaypoint] = static_cast<std::byte>(slot);
			std::memcpy(&defs[level * LevelDefsRowSize + LevelDefsQuestFlag], &QuestFlags[slot], 4);
			std::memcpy(&defs[level * LevelDefsRowSize + LevelDefsQuestFlagEx], &QuestFlags[slot], 4);
		}
		for (size_t act = 0; act < 5; ++act) {
			for (size_t entry = 0; entry < 9; ++entry) {
				const int slot = ActMenu[act][entry];
				const int32_t level = slot < 0 ? -1 : LevelForSlot[slot];
				std::memcpy(&menu[act * ActInfoRowSize + ActInfoWaypoints + entry * 4], &level, 4);
			}
		}
	}
	auto View(std::vector<std::byte>& rows, uint32_t rowSize) const {
		D2RL::DataTables::TableView view {.structSize = D2RL::DataTables::TableViewSize};
		view.rows = rows.data();
		view.rowSize = rowSize;
		view.rowCount = static_cast<uint32_t>(rows.size() / rowSize);
		view.revision = 7;
		return view;
	}
	auto Verify() {
		return VerifyLayout(View(menu, ActInfoRowSize), View(levels, LevelsRowSize), View(defs, LevelDefsRowSize));
	}
};

// levels.txt rows of pd2rX: Id -> (Waypoint, Act, QuestFlag, QuestFlagEx), from the committed table.
auto ShippedLayoutMatches(std::string* why) -> bool {
	// The check runs from plugin/build/<config>/: walk up from the executable to the checkout holding files/data.
	wchar_t exe[MAX_PATH] {};
	GetModuleFileNameW(nullptr, exe, MAX_PATH);
	const auto relative = std::filesystem::path("files") / "data" / "global" / "excel" / "levels.txt";
	std::filesystem::path path;
	for (auto dir = std::filesystem::path(exe).parent_path(); !dir.empty() && dir != dir.parent_path(); dir = dir.parent_path()) {
		if (std::filesystem::exists(dir / relative)) {
			path = dir / relative;
			break;
		}
	}
	std::ifstream input(path, std::ios::binary);
	if (!input) {
		*why = "levels.txt not found";
		return false;
	}
	std::string line;
	std::getline(input, line);
	const auto split = [](const std::string& text) {
		std::vector<std::string> cells;
		std::stringstream stream(text);
		std::string cell;
		while (std::getline(stream, cell, '\t')) {
			if (!cell.empty() && cell.back() == '\r') {
				cell.pop_back();
			}
			cells.push_back(cell);
		}
		return cells;
	};
	const auto header = split(line);
	const auto column = [&header](const char* name) {
		for (size_t i = 0; i < header.size(); ++i) {
			if (header[i] == name) {
				return static_cast<int>(i);
			}
		}
		return -1;
	};
	const int id = column("Id"), act = column("Act"), waypoint = column("Waypoint"), quest = column("QuestFlag"), questEx = column("QuestFlagEx");
	if (id < 0 || act < 0 || waypoint < 0 || quest < 0 || questEx < 0) {
		*why = "levels.txt columns";
		return false;
	}
	const auto number = [](const std::string& cell) { return cell.empty() ? 0 : std::stoi(cell); };
	unsigned seen = 0;
	while (std::getline(input, line)) {
		const auto cells = split(line);
		if (cells.size() <= static_cast<size_t>(questEx) || cells[waypoint].empty() || cells[waypoint] == "255") {
			continue;
		}
		const int slot = number(cells[waypoint]);
		const int level = number(cells[id]);
		if (slot < 0 || slot >= static_cast<int>(SlotCount) || LevelForSlot[slot] != level || number(cells[act]) != SlotAct(slot) ||
		    number(cells[quest]) != static_cast<int>(QuestFlags[slot]) || number(cells[questEx]) != static_cast<int>(QuestFlags[slot])) {
			*why = "level " + cells[id] + " slot " + cells[waypoint];
			return false;
		}
		++seen;
	}
	*why = std::to_string(seen) + " waypoint levels";
	return seen == SlotCount;
}

}  // namespace

int main() {
	int fail = 0;
	const auto check = [&](const char* name, bool ok) { std::printf("%s  %s\n", ok ? "PASS" : "FAIL", name); fail += ok ? 0 : 1; };

	// Policy
	check("a fresh character may inherit Act I only, quest gates never", Eligible(1) == ActOne);
	check("Lut Gholein opens Act II but not its quest-gated slots",
	      Eligible(Bit(9)) == ((Bit(18) - 1) & ~(Bit(15) | Bit(16) | Bit(17))));
	check("a town waypoint without the one before it opens nothing", Eligible(Bit(30)) == ActOne);
	check("Harrogath opens every slot but the quest-gated ones",
	      Eligible(Bit(9) | Bit(18) | Bit(27) | Bit(30)) == (Slots & ~QuestGates));
	check("only a dead Hardcore character is out of play",
	      SharesWaypoints(0) && SharesWaypoints(DeadStatus) && SharesWaypoints(HardcoreStatus) && SharesWaypoints(0x0f08) &&
	          !SharesWaypoints(HardcoreStatus | DeadStatus));
	{
		Ledger ledger;
		const bool donor = ledger.Merge(CharacterMode::Softcore, Difficulty::Normal, Bit(0) | Bit(1) | Bit(9), 0) == (Bit(0) | Bit(1) | Bit(9));
		check("a donor's discoveries go into its pool", donor);
		check("a recipient inherits only its eligible slots",
		      ledger.Merge(CharacterMode::Softcore, Difficulty::Normal, Bit(0), ActOne) == (Bit(0) | Bit(1)));
		check("pools are separate by mode and difficulty",
		      ledger.Merge(CharacterMode::Hardcore, Difficulty::Normal, 0, ActOne) == 0 &&
		          ledger.Merge(CharacterMode::Softcore, Difficulty::Nightmare, 0, ActOne) == 0 &&
		          ledger.Merge(CharacterMode::Softcore, Difficulty::Hell, 0, ActOne) == 0);
		check("an out-of-range mode or difficulty is refused",
		      !ledger.Merge(static_cast<CharacterMode>(2), Difficulty::Normal, 0, ActOne) &&
		          !ledger.Merge(CharacterMode::Softcore, static_cast<Difficulty>(3), 0, ActOne));
	}

	// Layout
	{
		Tables t;
		check("the layout verifies", t.Verify());
	}
	{
		Tables t;
		const uint32_t vanilla = 18;
		std::memcpy(&t.defs[101 * LevelDefsRowSize + LevelDefsQuestFlag], &vanilla, 4);
		check("a changed quest flag is refused", !t.Verify());
	}
	{
		Tables t;
		t.levels[2 * LevelsRowSize + LevelsWaypoint] = std::byte {3};
		check("a second level owning a slot is refused", !t.Verify());
	}
	{
		Tables t;
		t.levels[2 * LevelsRowSize + LevelsWaypoint] = std::byte {39};
		check("an extra waypoint slot is refused", !t.Verify());
	}
	{
		Tables t;
		const int32_t cow = 39;
		std::memcpy(&t.menu[3 * ActInfoRowSize + ActInfoWaypoints + 3 * 4], &cow, 4);
		check("a changed act menu is refused", !t.Verify());
	}
	{
		Tables t;
		t.levels[1 * LevelsRowSize + LevelsAct] = std::byte {1};
		check("a slot in another act is refused", !t.Verify());
	}
	{
		Tables t;
		auto menu = t.View(t.menu, ActInfoRowSize);
		auto levels = t.View(t.levels, LevelsRowSize);
		auto defs = t.View(t.defs, LevelDefsRowSize);
		levels.revision = 8;
		check("tables of different revisions are refused", !VerifyLayout(menu, levels, defs));
	}
	{
		uint8_t table[SlotCount * 4] {};
		for (unsigned slot = 0; slot < SlotCount; ++slot) {
			const uint16_t word = static_cast<uint16_t>(slot / 16 + 1), bit = static_cast<uint16_t>(1u << (slot % 16));
			std::memcpy(table + slot * 4, &word, 2);
			std::memcpy(table + slot * 4 + 2, &bit, 2);
		}
		const bool ok = VerifyMaskTable(table);
		table[5 * 4 + 2] = 0;
		check("the slot-to-bit table verifies, and a changed bit is refused", ok && !VerifyMaskTable(table));
	}
	{
		std::string why;
		const bool ok = ShippedLayoutMatches(&why);
		std::printf("      (%s)\n", why.c_str());
		check("pd2rX's levels.txt holds the layout's 39 waypoint levels", ok);
	}

	// Save folder text rules
	check("modinfo savepath gives one folder name",
	      SaveFolderName("pd2rX/") == std::optional<std::string>("pd2rX") && SaveFolderName("pd2rX-s3") == std::optional<std::string>("pd2rX-s3"));
	check("an empty, nested or odd savepath is refused",
	      !SaveFolderName("") && !SaveFolderName("/") && !SaveFolderName("a/b") && !SaveFolderName("..") && !SaveFolderName("x.") &&
	          !SaveFolderName("c:x"));
	check("a -save argument refuses sharing",
	      !PermitsSaveArguments(L"\"C:\\Games\\D2R\\D2RLoader.exe\" -mod pd2rX -savepath x") && !PermitsSaveArguments(L"/SAVEDIR") &&
	          PermitsSaveArguments(L"\"C:\\Games\\D2R\\D2RLoader.exe\" -mod pd2rX -txt") && PermitsSaveArguments(L""));
	check("launch_arguments is read from [d2rloader] only",
	      ConfiguredLaunchArguments("[d2rloader]\nlaunch_arguments = \"-mod pd2rX -txt\"\n") == std::optional<std::string>("-mod pd2rX -txt") &&
	          ConfiguredLaunchArguments("[other]\nlaunch_arguments = \"-save x\"\n") == std::optional<std::string>("") &&
	          ConfiguredLaunchArguments("[d2rloader]\r\nlaunch_arguments='-save x' # c\r\n") == std::optional<std::string>("-save x") &&
	          ConfiguredLaunchArguments("[d2rloader]\nlaunch_arguments_more = 1\n") == std::optional<std::string>(""));
	check("a launch_arguments value not read here refuses",
	      !ConfiguredLaunchArguments("[d2rloader]\nlaunch_arguments = \"\"\"x\"\"\"\n") &&
	          !ConfiguredLaunchArguments("[d2rloader]\nlaunch_arguments = \"a\\\"b\"\n") &&
	          !ConfiguredLaunchArguments("[d2rloader]\nlaunch_arguments = 3\n"));
check("a commented [d2rloader] header and a quoted launch_arguments key are read",
      ConfiguredLaunchArguments("[d2rloader] # loader\nlaunch_arguments = \"-save x\"\n") == std::optional<std::string>("-save x") &&
          ConfiguredLaunchArguments("[ d2rloader ]\n\"launch_arguments\" = \"-save x\"\n") == std::optional<std::string>("-save x") &&
          ConfiguredLaunchArguments("[d2rloader]\n'launch_arguments' = '-txt'\n[d2rloader.advanced] # x\n") ==
              std::optional<std::string>("-txt"));
check("a d2rloader.toml not read reliably refuses",
      !ConfiguredLaunchArguments("[\"d2rloader\"]\nlaunch_arguments = \"-save x\"\n") &&
          !ConfiguredLaunchArguments("[d2rloader] junk\nlaunch_arguments = \"-save x\"\n") &&
          !ConfiguredLaunchArguments("[d2rloader\nlaunch_arguments = \"-save x\"\n") &&
          !ConfiguredLaunchArguments("[d2rloader]\n\"launch\\u005farguments\" = \"-save x\"\n") &&
          !ConfiguredLaunchArguments("d2rloader.launch_arguments = \"-save x\"\n") &&
          !ConfiguredLaunchArguments("d2rloader = { launch_arguments = \"-save x\" }\n") &&
          !ConfiguredLaunchArguments("[other]\nnote = '''\n[other2]\n'''\n[d2rloader]\nlaunch_arguments = \"-save x\"\n"));

	// Ledger file
	{
		const auto folder = std::filesystem::temp_directory_path() / ("pd2rx-shared-waypoints-check-" + std::to_string(GetCurrentProcessId()));
		std::filesystem::remove_all(folder);
		check("no folder yet: the transaction is refused", !MergeLedger(folder, CharacterMode::Softcore, Difficulty::Normal, 1, ActOne));
		std::filesystem::create_directories(folder);
		WaypointMask pool = 0;
		const bool donor = MergeLedger(folder, CharacterMode::Softcore, Difficulty::Normal, Bit(0) | Bit(1), 0, &pool) == (Bit(0) | Bit(1)) &&
		                   pool == (Bit(0) | Bit(1));
		check("a donor's discoveries are written", donor && std::filesystem::file_size(folder / LedgerFile) == 56);
		check("a recipient reads them back and keeps its bits above the 39 slots",
		      MergeLedger(folder, CharacterMode::Softcore, Difficulty::Normal, Bit(0) | Bit(45), ActOne) == (Bit(0) | Bit(1) | Bit(45)));
		check("another mode sees nothing", MergeLedger(folder, CharacterMode::Hardcore, Difficulty::Normal, Bit(0), ActOne) == Bit(0));
		{
			std::ofstream corrupt(folder / LedgerFile, std::ios::binary | std::ios::trunc);
			corrupt << "not a ledger";
		}
		check("a corrupt ledger is refused and kept",
		      !MergeLedger(folder, CharacterMode::Softcore, Difficulty::Normal, Bit(2), ActOne) &&
		          std::filesystem::file_size(folder / LedgerFile) == 12);
		std::filesystem::remove_all(folder);
	}

	// TCP/IP guests (BRODIABLO/Diablo#1340): the host and the guest each have their own save folder
	{
		constexpr auto Soft = CharacterMode::Softcore;
		constexpr auto Normal = Difficulty::Normal;
		constexpr uint32_t Host = 1, Guest = 2;
		const auto root = std::filesystem::temp_directory_path() / ("pd2rx-shared-waypoints-guest-" + std::to_string(GetCurrentProcessId()));
		std::filesystem::remove_all(root);
		const auto hostFolder = root / "host", guestFolder = root / "guest";
		std::filesystem::create_directories(hostFolder);
		std::filesystem::create_directories(guestFolder);
		const auto poolOf = [](const std::filesystem::path& folder) {
			WaypointMask pool = 0;
			MergeLedger(folder, CharacterMode::Softcore, Difficulty::Normal, 0, 0, &pool);
			return pool;
		};
		MergeLedger(hostFolder, Soft, Normal, Bit(1), 0);
		MergeLedger(guestFolder, Soft, Normal, Bit(3), 0);

		PoolMessage offer {};
		check("the guest offers its own pool", LoadPool(guestFolder, Soft, Normal, &offer, sizeof(offer)) == sizeof(offer) &&
		                                           offer.pool == Bit(3) && offer.mode == 0 && offer.difficulty == 0);

		GuestPools guests;
		const auto operate = [&](uint32_t unit, WaypointMask own) {
			return ShareOperate(guests, hostFolder, unit, Host, Soft, Normal, own, Eligible(own));
		};
		check("a player that offered nothing gets no sharing and writes nothing",
		      !operate(Guest, Bit(0) | Bit(4)) && poolOf(hostFolder) == Bit(1));

		const char* why = "";
		PoolMessage bad[5] {offer, offer, offer, offer, offer};
		bad[0].mode = 2;
		bad[1].difficulty = 3;
		bad[2].reserved[5] = 1;
		bad[3].pool = Bit(39);
		bad[4].difficulty = 2;  // well formed, another difficulty
		bool refused = !guests.Join(Guest, &offer, sizeof(offer) - 1, Soft, Normal, &why) &&
		               !guests.Join(Guest, &offer, sizeof(offer) + 1, Soft, Normal, &why) &&
		               !guests.Join(Guest, &offer, sizeof(offer), CharacterMode::Hardcore, Normal, &why);
		for (const auto& entry : bad) {
			refused = refused && !guests.Join(Guest, &entry, sizeof(entry), Soft, Normal, &why);
		}
		check("a malformed or refused pool changes nothing", refused && why[0] != '\0' && guests.Find(Guest) == nullptr);
		check("an empty record is taken and gives no pool", guests.Join(Guest, nullptr, 0, Soft, Normal, &why) && !guests.Find(Guest));

		check("the guest's pool is taken", guests.Join(Guest, &offer, sizeof(offer), Soft, Normal, &why));
		check("a guest gets the waypoints of its own pool and none of the host's",
		      operate(Guest, Bit(0) | Bit(4)) == (Bit(0) | Bit(3) | Bit(4)));
		check("a guest's discovery never reaches the host's ledger", poolOf(hostFolder) == Bit(1));
		const PoolMessage* held = guests.Find(Guest);
		check("a guest's discovery reaches the guest's ledger", held && held->pool == (Bit(0) | Bit(3) | Bit(4)) &&
		                                                            StorePool(guestFolder, held, sizeof(*held)) &&
		                                                            poolOf(guestFolder) == (Bit(0) | Bit(3) | Bit(4)));
		check("the host still gets its own pool and nothing of the guest's", operate(Host, Bit(0)) == (Bit(0) | Bit(1)));
		check("a guest's pool is not used in another difficulty",
		      !ShareOperate(guests, hostFolder, Guest, Host, Soft, Difficulty::Hell, Bit(0), ActOne));
		check("a malformed pool from the host changes nothing",
		      !StorePool(guestFolder, &bad[3], sizeof(bad[3])) && !StorePool(guestFolder, nullptr, 0) &&
		          poolOf(guestFolder) == (Bit(0) | Bit(3) | Bit(4)));
		// guest_record retries a refused store for ever: the store has to end it
		{
			GuestStore store;
			const char* dropped = nullptr;
			const PoolMessage grown = MakePoolMessage(Soft, Normal, Bit(5));
			check("a malformed pool is dropped at once, not asked for again",
			      store.Store(guestFolder, &bad[3], sizeof(bad[3]), &dropped) && dropped != nullptr);
			const HANDLE lock = CreateFileW((guestFolder / (std::wstring(LedgerName) + L".lock")).c_str(), GENERIC_WRITE, 0, nullptr,
			                                OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
			bool later = lock != INVALID_HANDLE_VALUE;
			for (uint32_t i = 1; i < GuestStore::StoreTries; ++i) {
				later = later && !store.Store(guestFolder, &grown, sizeof(grown), &dropped) && dropped == nullptr;
			}
			check("a ledger in use is tried again", later);
			check("a ledger that never takes the pool ends the retries",
			      store.Store(guestFolder, &grown, sizeof(grown), &dropped) && dropped != nullptr &&
			          store.Store(guestFolder, &grown, sizeof(grown), &dropped) && dropped != nullptr);
			CloseHandle(lock);
			check("the next pool is kept once the ledger is free",
			      store.Store(guestFolder, &grown, sizeof(grown), &dropped) && dropped == nullptr &&
			          poolOf(guestFolder) == (Bit(0) | Bit(3) | Bit(4) | Bit(5)));
		}
		{
			std::ofstream corrupt(guestFolder / LedgerFile, std::ios::binary | std::ios::trunc);
			corrupt << "not a ledger";
		}
		check("a corrupt guest ledger offers nothing and is kept",
		      LoadPool(guestFolder, Soft, Normal, &offer, sizeof(offer)) == 0 && std::filesystem::file_size(guestFolder / LedgerFile) == 12);
		guests.Forget(Guest);
		check("a guest that left has no pool", !operate(Guest, Bit(0)));
		std::filesystem::remove_all(root);
	}

	std::printf(fail == 0 ? "all passed\n" : "%d failed\n", fail);
	return fail == 0 ? 0 : 1;
}
