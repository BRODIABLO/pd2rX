// The quick upgrade of a stash tab's stack (binds/stash_upgrade.h).
#include "stash_upgrade.h"

#include "cube_owner.h"
#include "cube_recipes.h"
#include "item_moves.h"
#include "log.h"
#include "transfer.h"

#include <D2RLPlugin/data_tables.h>
#include <D2RLPlugin/localization.h>
#include <D2RLPlugin/threads.h>
#include <D2RLPlugin/units.h>

#include <atomic>
#include <cstring>
#include <mutex>
#include <vector>

namespace hotkeys::stash_upgrade {
namespace {
namespace items = D2RL::Items;
namespace dt = D2RL::DataTables;

const D2RL::PluginContext* g_context = nullptr;
const D2RL::InventoryService* g_inventory = nullptr;
const D2RL::ItemService* g_items = nullptr;
const D2RL::UnitService* g_units = nullptr;
const D2RL::DataTableService* g_tables = nullptr;
const D2RL::ThreadService* g_threads = nullptr;
const D2RL::LocalizationService* g_strings = nullptr;
std::atomic<bool> g_off {true};  // also set when the counts after an upgrade are not what it should leave

// The upgrades of the last table read, for the UI and the game thread
struct Book {
	std::mutex guard;
	pd2::cuberecipes::TablePtr table;
	std::vector<Upgrade> upgrades;
};
Book g_book;

// Both runes, both gems (a skull is a gem type) or both rejuvenation potions. False when the game cannot say.
auto SameFamily(const Upgrade& u, bool* same) noexcept -> bool {
	*same = false;
	// D2RLoader 1.4.2 compares the four bytes with the loaded ItemTypes row as they are, and D2R fills a short code there with
	// blanks: "gem " is the gem type, and "gem" with the zero byte of the SDK's header matches nothing. Both are asked, so a loader
	// that does as the header says works too.
	for (const auto type : {inv::MakeItemTypeFourCC("rune"), inv::MakeItemTypeFourCC("gem "), inv::MakeItemTypeFourCC("gem"), inv::MakeItemTypeFourCC("rpot")}) {
		bool from = false, to = false;
		if (g_items->isItemClassOfType(g_context, u.from, type, &from) != items::Result::Success ||
		    g_items->isItemClassOfType(g_context, u.to, type, &to) != items::Result::Success) return false;
		*same = *same || (from && to);
	}
	return true;
}

auto Find(D2RL::UnitHandle unit, uint32_t classId, Upgrade* out, dt::Bank* bank) noexcept -> bool {
	if (g_off || g_tables->getUnitBank(g_context, unit, bank) != dt::Result::Success) return false;
	const auto table = pd2::cuberecipes::Get(static_cast<uint32_t>(*bank));
	const std::scoped_lock lock(g_book.guard);
	if (g_book.table != table) {
		try {
			std::vector<Upgrade> found;
			for (int32_t i = 0; i < table->Count(); ++i) {
				Upgrade u {};
				bool same = false;
				if (!ReadRow(table->Row(i), *bank == dt::Bank::Classic, &u)) continue;
				if (!SameFamily(u, &same)) return false;  // read again at the next ask
				if (same) found.push_back(u);
			}
			g_book.upgrades = std::move(found);
			g_book.table = table;
		} catch (...) {
			return false;
		}
	}
	for (const Upgrade& u : g_book.upgrades) {  // the first row wins, as in the Cube
		if (u.from != classId) continue;
		*out = u;
		return true;
	}
	return false;
}

auto Entry(D2RL::UnitHandle unit, uint32_t classId, inv::AdvancedStashEntry* entry) noexcept -> const inv::AdvancedStashEntry* {
	*entry = {.structSize = inv::AdvancedStashEntrySize};
	return g_inventory->getAdvancedStashEntry(g_context, unit, classId, entry) == inv::Result::Success ? entry : nullptr;
}

// Reads both counts. Only Unavailable says that the target has no entry; no other error may start a made item.
auto Look(D2RL::UnitHandle unit, const Upgrade& u, inv::AdvancedStashEntry* from, inv::AdvancedStashEntry* to) noexcept -> State {
	const auto* source = Entry(unit, u.from, from);
	*to = {.structSize = inv::AdvancedStashEntrySize};
	const auto read = g_inventory->getAdvancedStashEntry(g_context, unit, u.to, to);
	if (read != inv::Result::Success && read != inv::Result::Unavailable) return State::Closed;
	return Check(source, read == inv::Result::Success ? to : nullptr, u.cost);
}

auto Code(dt::Bank bank, uint32_t classId, uint32_t* code) noexcept -> bool {
	dt::RowView row {.structSize = dt::RowViewSize};
	if (g_tables->getRow(g_context, bank, dt::TableId::Items, classId, &row) != dt::Result::Success || row.row == nullptr) return false;
	std::memcpy(code, static_cast<const uint8_t*>(row.row) + d2r::rva::ItCode, sizeof *code);
	return true;
}

// One item of this code in the backpack, else in the player's Cube. Only Conflict (no room) tries the Cube.
auto Make(D2RL::PlayerHandle player, uint32_t code, D2RL::ItemHandle* made) noexcept -> items::Result {
	items::ItemCreateSpec spec {.structSize = items::ItemCreateSpecSize, .code = code, .quality = items::Quality::Normal,
	                            .qualityRecordId = items::RandomQualityRecord, .itemLevel = 99, .quantity = items::DefaultValue,
	                            .durability = items::DefaultValue, .stateFlags = items::ItemStateIdentified,
	                            .destination = {.structSize = items::ItemDestinationSize, .container = items::ItemContainer::Inventory,
	                                            .placement = items::Placement::Automatic}};
	const auto status = g_items->createItem(g_context, player, &spec, made);
	if (status != items::Result::Conflict || !pd2::cube_owner::Owned(g_context, g_inventory, player)) return status;
	spec.destination.container = items::ItemContainer::Cube;
	return g_items->createItem(g_context, player, &spec, made);
}

auto Local(D2RL::PlayerHandle* player, D2RL::UnitHandle* unit) noexcept -> bool {
	return !g_off && g_inventory->getLocalPlayer(g_context, player) == inv::Result::Success &&
	       g_units->handleFromPlayer(g_context, *player, unit) == D2RL::Units::Result::Success;
}

auto Name(dt::Bank bank, uint32_t classId) -> std::string {
	uint32_t packed = 0;
	if (!Code(bank, classId, &packed)) return {};
	char code[5] = "";
	std::memcpy(code, &packed, sizeof packed);
	for (char& c : code) c = c == ' ' ? '\0' : c;
	// pd2rX names these two by what they heal, "35%" and "65%"
	if (std::strcmp(code, "rvs") == 0) return "Rejuvenation";
	if (std::strcmp(code, "rvl") == 0) return "Full Rejuvenation";
	char text[512] = "";
	const std::string key = std::string("d2r:") + code;
	const auto got = g_strings->getStringByKey(g_context, key.c_str(), text, sizeof text, nullptr);
	const std::string name = got == D2RL::Localization::Result::Success ? ShortName(text) : std::string();
	return name.empty() ? code : name;
}

void RunLocal(const D2RL::PluginContext*, void* token) noexcept {
	D2RL::PlayerHandle player {};
	if (g_inventory->getLocalPlayer(g_context, &player) == inv::Result::Success) Run(player, static_cast<uint32_t>(reinterpret_cast<uintptr_t>(token)));
}
}  // namespace

bool Has(uint32_t classId) noexcept {
	D2RL::PlayerHandle player {};
	D2RL::UnitHandle unit {};
	Upgrade u {};
	dt::Bank bank {};
	return Local(&player, &unit) && Find(unit, classId, &u, &bank);
}

bool Click(uint32_t classId) noexcept {
	D2RL::PlayerHandle player {};
	D2RL::UnitHandle unit {};
	D2RL::ItemHandle held {};
	if (!Local(&player, &unit) || g_inventory->getCursorItem(g_context, player, &held) != inv::Result::NotFound) return false;
	// the host reads recipe and counts again; what comes of the ask, the click stays ours
	if (item_moves::Guest()) binds::SendUpgrade(classId);
	else g_threads->runOnGameThread(g_context, RunLocal, reinterpret_cast<void*>(uintptr_t {classId}));
	return true;
}

bool Run(D2RL::PlayerHandle player, uint32_t classId) noexcept {
	D2RL::UnitHandle unit {};
	Upgrade u {};
	dt::Bank bank {};
	if (g_off || g_units->handleFromPlayer(g_context, player, &unit) != D2RL::Units::Result::Success || !Find(unit, classId, &u, &bank)) return false;
	inv::AdvancedStashEntry from {}, to {}, fromAfter {}, toAfter {};
	const State state = Look(unit, u, &from, &to);
	if (state != State::Ready && state != State::First) {
		if (item_moves::MayLog()) plog::Info("stash upgrade: class %u to %u x%u: nothing done (state %u)", u.from, u.to, u.cost, static_cast<unsigned>(state));
		return false;
	}
	items::ExistingItemOperation ops[2];
	for (auto& op : ops) op = {.structSize = items::ExistingItemOperationSize, .kind = items::ExistingItemOperationKind::AdvancedStashChange};
	ops[0].stashChange = {.classId = u.from, .delta = -static_cast<int32_t>(u.cost)};
	ops[1].stashChange = {.classId = u.to, .delta = 1};
	if (state == State::First) {  // as item_moves::Deposit: the Place makes the entry, with a count of 1
		uint32_t code = 0;
		D2RL::ItemHandle made = D2RL::InvalidItemHandle;
		const auto status = Code(bank, u.to, &code) ? Make(player, code, &made) : items::Result::Unavailable;
		if (status != items::Result::Success) {
			if (item_moves::MayLog()) plog::Info("stash upgrade: class %u to %u: no first item made (result %u)", u.from, u.to, static_cast<unsigned>(status));
			return false;
		}
		ops[1] = {.structSize = items::ExistingItemOperationSize, .kind = items::ExistingItemOperationKind::Place, .item = made};
		ops[1].place = {.structSize = items::ItemPlaceSize, .owner = unit, .container = items::ItemContainer::AdvancedStash, .placement = items::Placement::Automatic};
	}
	const items::ExistingItemTransaction transaction {.structSize = items::ExistingItemTransactionSize, .player = player, .operationCount = 2, .operations = ops};
	items::ExistingItemTransactionResult result {.structSize = items::ExistingItemTransactionResultSize};
	const auto status = g_items->executeExistingItemTransaction(g_context, &transaction, &result);
	const bool done = status == items::Result::Success;
	if (!done && state == State::First) {
		if (const auto gone = g_items->destroyItem(g_context, player, ops[1].item, items::SocketedItemPolicy::RejectIfNotEmpty); gone != items::Result::Success) {
			g_off = true;
			plog::Error("stash upgrade: off until the next start. Result %u, and the made item of class %u could not be removed (result %u)",
			            static_cast<unsigned>(status), u.to, static_cast<unsigned>(gone));
		}
	}
	// The counts must say the same as the answer. If they ever do not, no further click may lose or make items.
	const auto* source = Entry(unit, u.from, &fromAfter);
	const auto* target = Entry(unit, u.to, &toAfter);
	const uint32_t left = source != nullptr ? source->count : 0, now = target != nullptr ? target->count : 0;
	if (left != from.count - (done ? u.cost : 0) || now != to.count + (done ? 1 : 0)) {
		g_off = true;
		plog::Warn("stash upgrade: off until the next start. Result %u, but class %u went %u to %u and class %u went %u to %u", static_cast<unsigned>(status), u.from,
		           from.count, left, u.to, to.count, now);
	} else if (item_moves::MayLog()) {
		plog::Info("stash upgrade: class %u x%u to %u: result %u, %u and %u now", u.from, u.cost, u.to, static_cast<unsigned>(status), left, now);
	}
	return done;
}

auto What(const items::ItemInfo& stack) -> std::string {
	D2RL::PlayerHandle player {};
	D2RL::UnitHandle unit {};
	Upgrade u {};
	dt::Bank bank {};
	inv::AdvancedStashEntry from {}, to {};
	if (!Local(&player, &unit) || !Find(unit, stack.classId, &u, &bank)) return {};
	const State state = Look(unit, u, &from, &to);
	// a first one needs a cell for a moment; every item with an upgrade is 1x1, so the stack itself tells whether there is one
	const auto room = [&] {
		return item_moves::Fits(stack, items::ItemContainer::Inventory) ||
		       (pd2::cube_owner::Owned(g_context, g_inventory, player) && item_moves::Fits(stack, items::ItemContainer::Cube));
	};
	if (state != State::Ready && (state != State::First || !room())) return {};
	return "Upgrade (" + std::to_string(u.cost) + " " + Name(bank, u.from) + " - 1 " + Name(bank, u.to) + ")";
}

bool Install(const D2RL::PluginContext* context, const D2RL::InventoryService* inventory, const D2RL::ItemService* service) noexcept {
	using D2RL::ServiceQueryResult;
	g_context = context;
	g_inventory = inventory;
	g_items = service;
	g_off = !D2RL::HasInventoryServiceField(inventory, D2RL::InventoryServiceAdvancedStashFieldEnd) || !D2RL::HasItemServiceField(service, D2RL::ItemServiceSize) ||
	        context->QueryService(&g_units) != ServiceQueryResult::Success || context->QueryService(&g_threads) != ServiceQueryResult::Success ||
	        context->QueryService(&g_tables) != ServiceQueryResult::Success ||
	        !D2RL::HasDataTableServiceField(g_tables, D2RL::DataTableServiceGetUnitBankFieldEnd) || context->QueryService(&g_strings) != ServiceQueryResult::Success;
	return !g_off;
}
}  // namespace hotkeys::stash_upgrade
