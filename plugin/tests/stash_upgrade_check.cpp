// BRODIABLO/Diablo#2055: the quick upgrade of a stash tab's stack, from the committed cubemain.txt: which upgrades it finds, what one
// click changes, when it changes nothing, and the tooltip line. The stash is a fake that refuses what the loader refuses. No game.
#define _CRT_SECURE_NO_WARNINGS
#include "../core-ui/hotkeys.cpp"
#include "hotkey_fakes.h"
#include "corruption_lines.h"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <vector>

namespace {
using namespace D2RL;
namespace items = D2RL::Items;
namespace up = hotkeys::stash_upgrade;
namespace dt = D2RL::DataTables;
namespace lines = pd2::corruption_lines;
using lines::Table;
using C = items::ItemContainer;
using Entry = Inventory::AdvancedStashEntry;
constexpr int Size = d2r::rva::CubeRecordSize;
constexpr uint32_t Cap = 255;

int failures = 0;
void Check(bool ok, const char* name) {
	std::printf("%s  %s\n", ok ? "PASS" : "FAIL", name);
	failures += ok ? 0 : 1;
}

// ---- the committed tables ----
std::filesystem::path excel;
auto Text(const char* file) -> std::string {
	std::ifstream in(excel / file, std::ios::binary);
	std::stringstream s;
	s << in.rdbuf();
	return s.str();
}

std::vector<std::string> codes, types;  // by item class: weapons, armor, misc
std::map<std::string, uint32_t> classes;
std::map<std::string, std::vector<std::string>> parents;  // an item type's wider types

auto IsA(const std::string& type, const std::string& wanted) -> bool {
	if (type == wanted) return true;
	for (const auto& wider : parents[type]) if (IsA(wider, wanted)) return true;
	return false;
}

void ReadItems() {
	const std::string text = Text("itemtypes.txt");
	const Table t = lines::ParseTable(text);
	for (const auto& row : t.rows) {
		parents[std::string(Table::Cell(row, t.Column("Code")))];  // a type without a wider one is a type too
		for (const char* column : {"Equiv1", "Equiv2"}) {
			if (const auto wider = Table::Cell(row, t.Column(column)); !wider.empty()) parents[std::string(Table::Cell(row, t.Column("Code")))].emplace_back(wider);
		}
	}
	for (const char* file : {"weapons.txt", "armor.txt", "misc.txt"}) {
		const std::string itemText = Text(file);
		const Table of = lines::ParseTable(itemText);
		for (const auto& row : of.rows) {
			const std::string code(Table::Cell(row, of.Column("code")));
			if (code.empty()) continue;  // the "Expansion" row
			classes.emplace(code, static_cast<uint32_t>(codes.size()));
			codes.push_back(code);
			types.emplace_back(Table::Cell(row, of.Column("type")));
		}
	}
}

// What the game compiles from one input or output cell, as far as the upgrades read it
struct Part {
	uint16_t flags = 0;
	int32_t id = 0;
	uint8_t quality = 0, count = 0, kind = 0;
};
auto Compile(std::string_view cell) -> Part {
	Part part;
	std::string text(cell);
	std::erase(text, '"');
	std::stringstream words(text);
	std::string word;
	for (bool first = true; std::getline(words, word, ','); first = false) {
		if (!first) {
			if (word.starts_with("qty=")) part.count = static_cast<uint8_t>(std::stoi(word.substr(4)));
			else if (word == "nos" || word == "sock" || word.starts_with("sock=") || word == "eth" || word == "noe") part.flags |= 4;
			else part.quality = 2;
		} else if (const auto item = classes.find(word); item != classes.end()) {
			part.flags = 1, part.id = static_cast<int32_t>(item->second), part.kind = 0xfc;
		} else {
			part.flags = 2, part.id = 1, part.kind = word == "useitem" ? 0xff : word == "usetype" ? 0xfe : 0xfd;
		}
	}
	return part;
}

template <class T> void Put(uint8_t* row, int at, T value) { std::memcpy(row + at, &value, sizeof value); }

auto CompileCube(const std::string& text) -> std::vector<uint8_t> {
	using namespace d2r::rva;
	const Table t = lines::ParseTable(text);
	std::vector<uint8_t> out(t.rows.size() * Size);
	const auto place = [](uint8_t* at, const Part& part) {
		Put(at, 0, part.flags), Put(at, 2, part.id);
		at[6] = part.quality, at[7] = part.count;
	};
	for (size_t i = 0; i < t.rows.size(); ++i) {
		uint8_t* row = out.data() + i * Size;
		const auto cell = [&](const char* name) { return Table::Cell(t.rows[i], t.Column(name)); };
		const auto number = [&](const char* name) { return lines::Number(cell(name)); };
		row[CubeEnabled] = static_cast<uint8_t>(number("enabled"));
		row[up::CubeMinDiff] = static_cast<uint8_t>(number("min diff"));
		row[up::CubeClass] = cell("class").empty() ? 0xff : 1;
		row[CubeOp] = static_cast<uint8_t>(number("op"));
		row[CubeNumInputs] = static_cast<uint8_t>(number("numinputs"));
		Put(row, up::CubeVersion, static_cast<uint16_t>(number("version")));
		Put(row, up::CubeFirstSeason, static_cast<uint16_t>(number("firstLadderSeason")));
		Put(row, up::CubeLastSeason, static_cast<uint16_t>(number("lastLadderSeason")));
		for (int n = 0; n < 7; ++n) place(row + CubeInputs + n * CubeInputSize, Compile(Table::Cell(t.rows[i], t.Column("input 1") + n)));
		int n = 0;
		for (const char* name : {"output", "output b", "output c"}) {
			const Part part = Compile(cell(name));
			uint8_t* at = row + up::CubeOutputs + n++ * up::CubeOutputSize;
			place(at, part);
			at[9] = part.kind;
		}
		for (int m = 0; m < 5; ++m) Put(row, CubeOutMods + m * CubeModSize, cell(("mod " + std::to_string(m + 1)).c_str()).empty() ? -1 : 7);
	}
	return out;
}

void Load(const std::vector<uint8_t>& rows) {
	pd2::cuberecipes::g_state.banks[3] = std::make_shared<const pd2::cuberecipes::Table>(rows.data(), static_cast<uint32_t>(rows.size() / Size));
}

// ---- the stash ----
std::map<uint32_t, Entry> tab;
int asked = 0;
bool holding = false, refuse = false, half = false;
char pad = ' ';  // what fills a type code of under four characters in the loaded table
// A target that was never stored: the one item made for it, and where there is room for that
constexpr ItemHandle Made = 77;
bool bagRoom = true, cubeRoom = true, ownsCube = true, stuck = false, uncounted = false;
auto unreadable = Inventory::Result::Success;
int created = 0, destroyed = 0;
C madeIn = C::Unknown;
uint32_t madeClass = 0;
auto Loose() -> int { return created - destroyed; }  // made items that are not in the tab
void Set(const char* code, uint32_t count, uint32_t flags = Inventory::AdvancedStashTabAvailable) {
	tab[classes[code]] = {.structSize = Inventory::AdvancedStashEntrySize, .flags = flags, .classId = classes[code], .count = count, .capacity = Cap};
}
auto Has(const char* code) -> uint32_t { return tab.contains(classes[code]) ? tab[classes[code]].count : 0; }
auto Sum() -> uint64_t {
	uint64_t sum = 0;
	for (const auto& [id, entry] : tab) sum = sum * 1000 + entry.count;
	return sum;
}

auto __cdecl Transact(const PluginContext*, const items::ExistingItemTransaction* t, items::ExistingItemTransactionResult*) noexcept -> items::Result {
	++asked;
	if (refuse) return items::Result::Conflict;
	auto next = tab;
	bool placed = false;
	for (uint32_t i = 0; i < t->operationCount; ++i) {
		const auto& op = t->operations[i];
		if (op.kind == items::ExistingItemOperationKind::Place) {
			if (op.item != Made || Loose() != 1 || op.place.container != C::AdvancedStash || op.place.placement != items::Placement::Automatic || op.place.owner != 21) return items::Result::InvalidArgument;
			auto& entry = next.try_emplace(madeClass, Entry {.structSize = Inventory::AdvancedStashEntrySize, .flags = Inventory::AdvancedStashTabAvailable, .classId = madeClass, .capacity = Cap}).first->second;
			if (!uncounted) ++entry.count;
			placed = true;
			continue;
		}
		if (op.kind != items::ExistingItemOperationKind::AdvancedStashChange || op.item != InvalidItemHandle) return items::Result::InvalidArgument;
		const auto at = next.find(op.stashChange.classId);
		if (at == next.end()) return items::Result::Unavailable;
		const int64_t count = int64_t {at->second.count} + op.stashChange.delta;
		if (count < 0) return items::Result::InsufficientQuantity;
		if (count > at->second.capacity) return items::Result::NoSpace;
		at->second.count = static_cast<uint32_t>(count);
		if (half && i == 0) tab = next;
	}
	if (half) return items::Result::Conflict;
	if (placed) ++destroyed;  // it is in the tab now
	tab = next;
	return items::Result::Success;
}

auto __cdecl Create(const PluginContext*, PlayerHandle player, const items::ItemCreateSpec* spec, ItemHandle* out) noexcept -> items::Result {
	const C where = spec->destination.container;
	if (player != 21 || spec->structSize != items::ItemCreateSpecSize || spec->qualityRecordId != items::RandomQualityRecord || spec->itemLevel == 0 ||
	    spec->destination.structSize != items::ItemDestinationSize || spec->destination.placement != items::Placement::Automatic) return items::Result::InvalidArgument;
	if (where != C::Inventory && where != C::Cube) return items::Result::Unsupported;
	if (!(where == C::Inventory ? bagRoom : cubeRoom)) return items::Result::Conflict;
	std::string code(reinterpret_cast<const char*>(&spec->code), 4);
	while (code.ends_with(' ')) code.pop_back();
	madeClass = classes.at(code), madeIn = where, ++created;
	*out = Made;
	return items::Result::Success;
}
auto __cdecl Destroy(const PluginContext*, PlayerHandle player, ItemHandle item, items::SocketedItemPolicy) noexcept -> items::Result {
	if (player != 21 || item != Made || Loose() != 1) return items::Result::StaleHandle;
	if (stuck) return items::Result::Unavailable;
	++destroyed;
	return items::Result::Success;
}

auto Tip(const char* code, C where = C::AdvancedStash) -> std::string;
items::ItemInfo hovered {};
}  // namespace

auto inventory_lock::IsLocked() noexcept -> bool { return false; }
auto inventory_lock::HoldsHostItem(uint32_t, int32_t) noexcept -> bool { return false; }
auto inventory_lock::GuestMoveAllowed(PlayerHandle, uint32_t, int32_t) noexcept -> bool { return true; }

namespace {
auto Tip(const char* code, C where) -> std::string {
	hovered = {.structSize = items::ItemInfoSize, .classId = classes[code], .runtimeId = 9, .container = where, .inventoryPage = where == C::Belt ? -1 : 0};
	char text[256] = "";
	SharedEvents::ItemTooltipEvent event {.structSize = SharedEvents::ItemTooltipEventSize, .item = 1, .text = text, .capacity = sizeof text};
	hotkeys::cube_clicks::AddLine(nullptr, &event, nullptr);
	return hotkeys::identify::Plain(std::string_view(text, event.length));
}
}  // namespace

int main(int, char** argv) {
	for (auto dir = std::filesystem::absolute(argv[0]).parent_path(); excel.empty() && dir != dir.parent_path(); dir = dir.parent_path()) {
		if (std::filesystem::exists(dir / "files/data/global/excel/cubemain.txt")) excel = dir / "files/data/global/excel";
	}
	if (const char* given = std::getenv("PD2RX_EXCEL"); excel.empty() && given != nullptr) excel = given;
	ReadItems();

	static InventoryService inventory {.serviceSize = InventoryServiceSize, .serviceVersion = InventoryService::AbiVersion};
	inventory.getLocalPlayer = [](const PluginContext*, PlayerHandle* out) noexcept { *out = 21; return Inventory::Result::Success; };
	inventory.getCursorItem = [](const PluginContext*, PlayerHandle, ItemHandle*) noexcept { return holding ? Inventory::Result::Success : Inventory::Result::NotFound; };
	inventory.getAdvancedStashEntry = [](const PluginContext*, UnitHandle, uint32_t classId, Entry* out) noexcept {
		if (!tab.contains(classId)) return unreadable != Inventory::Result::Success ? unreadable : Inventory::Result::Unavailable;
		*out = tab[classId];
		return Inventory::Result::Success;
	};
	static ItemService service {.serviceSize = ItemServiceSize, .serviceVersion = ItemService::AbiVersion};
	service.getItemInfo = [](const PluginContext*, ItemHandle, items::ItemInfo* out) noexcept { *out = hovered; return items::Result::Success; };
	service.executeExistingItemTransaction = Transact;
	service.createItem = Create;
	service.destroyItem = Destroy;
	inventory.forEachInventoryItem = [](const PluginContext* context, PlayerHandle, const Inventory::ItemFilter*, Inventory::ItemCallback visit, void* user) noexcept {
		const items::ItemInfo cube {.structSize = items::ItemInfoSize, .code = items::MakeItemCode('b', 'o', 'x', ' '), .container = C::PersonalStash};
		if (ownsCube) visit(context, &cube, user);
		return Inventory::Result::Success;
	};
	g_fits = [](const items::ItemInfo&, C where) { return where == C::Cube ? cubeRoom : bagRoom; };
	service.isItemClassOfType = [](const PluginContext*, uint32_t classId, Inventory::ItemTypeFourCC type, bool* yes) noexcept {
		// D2RLoader 1.4.2 compares the four bytes as they are with the table's own, which D2R fills with blanks: "gem" and a zero
		// byte is no type at all. An unknown code is Success and false.
		*yes = false;
		for (const auto& entry : parents) {
			std::string code = entry.first;
			code.resize(4, pad);
			if (std::memcmp(code.data(), type.value, 4) == 0) *yes = IsA(types.at(classId), entry.first);
		}
		return items::Result::Success;
	};
	static UnitService units {.serviceSize = sizeof(UnitService), .serviceVersion = UnitService::AbiVersion};
	units.handleFromPlayer = [](const PluginContext*, PlayerHandle player, UnitHandle* out) noexcept { *out = player; return Units::Result::Success; };
	static ThreadService threads {.serviceSize = ThreadServiceSize, .serviceVersion = ThreadService::AbiVersion};
	threads.runOnGameThread = [](const PluginContext* context, Threads::Callback fn, void* data) noexcept { fn(context, data); return Threads::Result::Success; };
	static DataTableService tables {.serviceSize = sizeof(DataTableService), .serviceVersion = DataTableService::AbiVersion};
	tables.getUnitBank = [](const PluginContext*, UnitHandle, dt::Bank* bank) noexcept { *bank = dt::Bank::Rotw; return dt::Result::Success; };
	tables.getRow = [](const PluginContext*, dt::Bank, dt::TableId, uint32_t index, dt::RowView* view) noexcept {
		static uint8_t row[d2r::rva::ItCode + 4];
		std::memset(row + d2r::rva::ItCode, ' ', 4);
		std::memcpy(row + d2r::rva::ItCode, codes.at(index).data(), codes.at(index).size());
		view->row = row;
		return dt::Result::Success;
	};
	static LocalizationService strings {.serviceSize = sizeof(LocalizationService), .serviceVersion = LocalizationService::AbiVersion};
	strings.getStringByKey = [](const PluginContext*, const char* key, char* out, uint32_t size, uint32_t*) noexcept {
		// as the committed item-runes.json and item-names.json write them
		static const std::map<std::string, const char*> names {
		    {"d2r:r07", "\xC3\xBF" "c8\xEE\xA4\x8E\xEE\xA4\xB3 Tal Rune"}, {"d2r:r08", "\xC3\xBF" "c8\xEE\xA4\x8E\xEE\xA4\xB3 Ral Rune"},
		    {"d2r:r33", "\n       \xC3\xBF" "c8\xEE\xA4\x8D\xEE\xA4\xB3 Zod Rune       \n"}, {"d2r:glr", "\xC3\xBF" "c1\xEE\xA4\x92\xEE\xA4\x86\xC3\xBF" "c0 Flawless Ruby"},
		    {"d2r:gpr", "\xEE\x81\xBE" "1\xEE\xA4\x93\xEE\xA4\x86 Perfect Ruby"}, {"d2r:rvs", "\xC3\xBF" "c;\xEE\xA4\x81 \xC3\xBF" "c035%"}};
		const auto at = names.find(key);
		if (at == names.end()) return Localization::Result::NotFound;
		strcpy_s(out, size, at->second);
		return Localization::Result::Success;
	};
	static const std::pair<ServiceId, const void*> services[] = {{UnitService::Id, &units}, {ThreadService::Id, &threads}, {DataTableService::Id, &tables}, {LocalizationService::Id, &strings}};
	PluginApi api {.apiSize = PluginApiSize};
	api.queryService = [](const PluginContext*, ServiceId id, uint32_t, const void** out) noexcept {
		for (const auto& [known, pointer] : services) {
			if (known == id) return *out = pointer, ServiceQueryResult::Success;
		}
		return ServiceQueryResult::Unavailable;
	};
	const PluginContext context {.contextSize = PluginContextSize, .api = &api};
	hotkeys::cube_clicks::g_inventory = &inventory;
	hotkeys::cube_clicks::g_items = &service;
	hotkeys::g_panel = [](int) noexcept -> uint8_t { return 0; };
	Check(!up::Has(classes["r07"]) && !up::Click(classes["r07"]), "before the install no stack has an upgrade");
	Check(up::Install(&context, &inventory, &service), "the services are there");
	Check(!up::Has(classes["r07"]), "no cube table: no upgrade");

	// ---- the committed recipes ----
	std::string cubemain = Text("cubemain.txt");
	const auto committed = CompileCube(cubemain);
	Load(committed);
	std::set<std::string> wanted, found;
	const auto want = [&](uint32_t cost, const std::string& from, const std::string& to) { wanted.insert(std::to_string(cost) + " " + from + " " + to); };
	const auto rune = [](int n) { return (n < 10 ? "r0" : "r") + std::to_string(n); };
	for (int n = 1; n <= 32; ++n) want(n <= 20 ? 3 : 2, rune(n), rune(n + 1));  // El to Lem 3, Pul to Cham 2
	for (const auto& chain : {std::array {"gcv", "gfv", "gsv", "gzv", "gpv"}, {"gcw", "gfw", "gsw", "glw", "gpw"}, {"gcg", "gfg", "gsg", "glg", "gpg"}, {"gcr", "gfr", "gsr", "glr", "gpr"},
	                          {"gcb", "gfb", "gsb", "glb", "gpb"}, {"gcy", "gfy", "gsy", "gly", "gpy"}, {"skc", "skf", "sku", "skl", "skz"}}) {
		for (size_t i = 0; i + 1 < chain.size(); ++i) want(3, chain[i], chain[i + 1]);
	}
	want(3, "rvs", "rvl");
	for (uint32_t id = 0; id < codes.size(); ++id) {
		if (up::Upgrade u; up::Has(id)) {
			dt::Bank bank;
			up::Find(21, id, &u, &bank);
			found.insert(std::to_string(u.cost) + " " + codes[u.from] + " " + codes[u.to]);
		}
	}
	for (const auto& one : found) if (!wanted.contains(one)) std::printf("      too much: %s\n", one.c_str());
	for (const auto& one : wanted) if (!found.contains(one)) std::printf("      missing: %s\n", one.c_str());
	Check(wanted.size() == 61 && found == wanted, "the committed cubemain.txt gives exactly the ticket's 61 upgrades");
	for (const char* top : {"r33", "gpr", "gpv", "skz", "rvl"}) {
		Set(top, 9);
		Check(!up::Has(classes[top]) && Tip(top).empty(), "the top of a chain has no upgrade and no line");
	}

	// ---- one click ----
	const auto reset = [] {
		tab.clear();
		for (const auto& code : codes) if (code.size() == 3) Set(code.c_str(), 9);
		asked = created = destroyed = 0;
	};
	const struct {
		const char *from, *to, *line;
		uint32_t cost;
	} steps[] = {{"r07", "r08", "Shift + Right Click to Upgrade (3 Tal - 1 Ral)", 3}, {"r21", "r22", "Shift + Right Click to Upgrade (2 r21 - 1 r22)", 2},
	             {"glr", "gpr", "Shift + Right Click to Upgrade (3 Flawless Ruby - 1 Perfect Ruby)", 3}, {"rvs", "rvl", "Shift + Right Click to Upgrade (3 Rejuvenation - 1 Full Rejuvenation)", 3}};
	for (const auto& step : steps) {
		reset();
		auto expected = tab;
		expected[classes[step.from]].count = 9 - step.cost;
		expected[classes[step.to]].count = 10;
		Check(Tip(step.from) == step.line, step.line);
		Check(up::Click(classes[step.from]) && asked == 1, "the click is one transaction");
		bool same = true;
		for (const auto& [id, entry] : expected) same = same && tab[id].count == entry.count;
		Check(same, "its cost is gone, one of the next is there, and no gem, key or other count changed");
	}
	Check(Tip("r07", C::Belt).empty(), "an item in a belt has no line");

	const auto nothing = [&](const char* code, const char* what) {
		const auto before = Sum();
		asked = 0;
		Check(Tip(code).empty() && up::Click(classes[code]) && Sum() == before && asked == 0 && created == 0, what);
	};
	reset(), Set("r07", 2);
	nothing("r07", "too few: no line, and the click changes nothing");
	reset(), Set("r07", 3);
	Check(!Tip("r07").empty() && up::Click(classes["r07"]) && Has("r07") == 0 && Has("r08") == 10, "exactly the cost: the stack is used up");
	nothing("r07", "nothing left: nothing changes");
	reset(), Set("r08", Cap);
	nothing("r07", "a full target cell: no line, and the click changes nothing");
	reset(), Set("r08", Cap - 1);
	Check(!Tip("r07").empty() && up::Click(classes["r07"]) && Has("r08") == Cap, "room for one: it goes in");
	// ---- a target that was never stored ----
	const auto never = [&](const char* target) { reset(), tab.erase(classes[target]); };
	for (const auto& step : steps) {
		never(step.to);
		Check(Tip(step.from) == step.line, "a target that was never stored: the same line");
		Check(up::Click(classes[step.from]) && Has(step.from) == 9 - step.cost && Has(step.to) == 1 && asked == 1, "the click pays the cost and the tab has its first one");
		Check(created == 1 && madeIn == C::Inventory && Loose() == 0, "and no item is left in the backpack");
	}
	Check(up::Click(classes["rvs"]) && Has("rvs") == 3 && Has("rvl") == 2 && created == 1, "the next click needs no new item");
	never("r08"), bagRoom = false;
	Check(!Tip("r07").empty() && up::Click(classes["r07"]) && Has("r08") == 1 && madeIn == C::Cube && Loose() == 0, "a full backpack: it is made in the Cube");
	never("r08"), cubeRoom = false;
	nothing("r07", "no room in the backpack or the Cube: no line, and the click changes nothing");
	never("r08"), cubeRoom = true, ownsCube = false;
	nothing("r07", "no room and no Cube owned: no line, and the click changes nothing");
	bagRoom = ownsCube = true;
	never("r08"), Set("r07", 2);
	nothing("r07", "too few for a target that was never stored: no line, and nothing is made");
	never("r08"), unreadable = Inventory::Result::StaleHandle;
	nothing("r07", "a target that cannot be read for another reason: no line, and nothing is made");
	unreadable = Inventory::Result::Success;
	never("r08"), refuse = true;
	Check(up::Click(classes["r07"]) && asked == 1 && Has("r07") == 9 && !tab.contains(classes["r08"]) && created == 1 && Loose() == 0 && up::Has(classes["r07"]),
	      "a refused first upgrade: the cost stays and the made item is gone");
	refuse = false;
	reset(), Set("r07", 9, Inventory::AdvancedStashTabAvailable | Inventory::AdvancedStashRemoveOnly);
	nothing("r07", "a remove-only tab: no line, and the click changes nothing");
	reset(), refuse = true;
	const auto before = Sum();
	Check(up::Click(classes["r07"]) && asked == 1 && Sum() == before && up::Has(classes["r07"]), "a refused transaction changes nothing");
	refuse = false;
	holding = true;
	Check(!up::Click(classes["r07"]) && asked == 1, "an item on the cursor: the click is D2R's");
	holding = false;

	// ---- a TCP/IP guest ----
	reset(), g_guest = true;
	Check(!Tip("r07").empty() && up::Click(classes["r07"]) && g_sentUpgrade == classes["r07"] && asked == 0, "a guest asks the host, and changes nothing itself");
	g_guest = false;
	hotkeys::binds::Request request {.session = 1, .serial = 1, .id = classes["r07"], .from = C::AdvancedStash};
	hotkeys::binds::ExecuteUpgrade(21, request);
	Check(Has("r07") == 6 && Has("r08") == 10, "the host makes the guest's upgrade");
	request.id = classes["r33"];
	hotkeys::binds::ExecuteUpgrade(21, request);
	request.id = 0xffffff;
	hotkeys::binds::ExecuteUpgrade(21, request);
	Check(asked == 1, "a class without an upgrade: nothing is asked");

	// ---- the other padding, as the SDK header describes it ----
	pad = '\0';
	Load(committed);
	reset();
	Check(Tip("glr") == "Shift + Right Click to Upgrade (3 Flawless Ruby - 1 Perfect Ruby)" && up::Has(classes["gcr"]) && up::Has(classes["r07"]), "a loader that wants zero bytes gives the gems too");
	pad = ' ';

	// ---- a changed recipe ----
	const auto change = [&](std::string_view from, std::string_view to) {
		std::string changed = cubemain;
		for (size_t at = 0; (at = changed.find(from, at)) != std::string::npos; at += to.size()) changed.replace(at, from.size(), to);
		Load(CompileCube(changed));
		reset();
	};
	change("\t3\tr07,qty=3\t", "\t5\tr07,qty=5\t");
	Check(Tip("r07") == "Shift + Right Click to Upgrade (5 Tal - 1 Ral)", "a recipe of 5 changes the line");
	Check(up::Click(classes["r07"]) && Has("r07") == 4 && Has("r08") == 10, "and the cost");
	nothing("r07", "4 are too few then");
	change("r07,qty=3", "r07,qty=3,nos");
	Check(!up::Has(classes["r07"]), "a recipe with a wish is not used");
	change("\t3\tr07,qty=3\t\t", "\t4\tr07,qty=3\tgcr,qty=1\t");
	Check(!up::Has(classes["r07"]) && up::Has(classes["r08"]), "a recipe that also takes a gem is not used");
	change("\t3\tr07,qty=3\t\t\t\t\t\t\tr08\t", "\t3\tr07,qty=3\t\t\t\t\t\t\tgcr\t");
	Check(!up::Has(classes["r07"]) && up::Has(classes["r08"]), "a recipe that turns a rune into a gem is not used");
	auto off = committed;
	for (size_t at = 0; at < off.size(); at += Size) {
		if (up::Upgrade u; up::ReadRow(off.data() + at, false, &u) && u.from == classes["r07"]) off[at + d2r::rva::CubeEnabled] = 0;
	}
	Load(off);
	Check(!up::Has(classes["r07"]) && up::Has(classes["r08"]), "a recipe that is switched off is not used");
	Load(committed);
	reset();

	half = true;
	up::Click(classes["r07"]);
	half = false;
	Check(!up::Has(classes["r07"]) && !up::Click(classes["r07"]), "counts that do not match the answer switch the upgrade off");

	Check(up::Install(&context, &inventory, &service), "on again");
	never("r08"), refuse = stuck = true;
	up::Click(classes["r07"]);
	refuse = stuck = false;
	Check(Loose() == 1 && Has("r07") == 9 && !up::Has(classes["r07"]) && !up::Click(classes["r07"]), "a made item that cannot be removed switches the upgrade off");
	Check(up::Install(&context, &inventory, &service), "on again");
	never("r08"), uncounted = true;
	up::Click(classes["r07"]);
	uncounted = false;
	Check(!up::Has(classes["r07"]), "a first one that the tab does not count switches the upgrade off");

	std::printf(failures == 0 ? "all passed\n" : "%d failed\n", failures);
	return failures == 0 ? 0 : 1;
}
