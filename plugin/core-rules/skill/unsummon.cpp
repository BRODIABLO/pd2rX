// unsummon
#include "common.h"
#include "iron_golem_item.h"
#include "registry.h"

#include "ai_registry.h"
#include "../item_rules.h"
#include "host_game.h"
#include "kill_owner.h"
#include "line_spread.h"
#include "log.h"
#include "log_once.h"
#include "../missile_functions.h"
#include "parry_roll.h"
#include "pd2_engine.h"
#include "sig.h"
#include "sig_hook.h"
#include "site_hook.h"
#include "skill_router.h"
#include "../skill_functions.h"

#include <D2RLPlugin/data_tables.h>
#include <D2RLPlugin/inventory.h>
#include <D2RLPlugin/item.h>
#include <D2RLPlugin/lifecycle.h>
#include <D2RLPlugin/lifecycle_events.h>
#include <D2RLPlugin/localization.h>
#include <D2RLPlugin/mutations.h>
#include <D2RLPlugin/threads.h>
#include <D2RLPlugin/units.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <iterator>
#include <map>
#include <mutex>
#include <span>
#include <string>
#include <utility>

using namespace pd2r::skills;

namespace {

// --- Unsummon gives back the Iron Golem's item (PD2 srvdo 4, #1873) -------------------------------------------------
// Read from ProjectDiablo.dll 0x103ae650 (installed 0x103ae6c0), PD2's srvdo 4 over 1.13c's D2Game +0xa2ea0: when the
// used skill's target id is one of the caster's pets (D2Game +0x96600) and that monster is class 291 (irongolem), it
// copies the first item of the golem's inventory (D2Game +0x107e0: serialized and rebuilt with its socketed items),
// drops the copy at a free spot by the golem (D2Game +0xe930, +0xe990), then runs the vanilla unsummon (+0x97b50),
// which kills the golem and its original item with it. With no room or spot it returns 0 and the golem stays.
// D2R 93847's srvdo 4 (0x4305c0) is that vanilla unsummon, so this wraps it. The SDK's item services reach player
// storage only (no monster inventory, no ground destination for an existing item), so the steps are D2R's own calls,
// every one found by signature. pd2rX: the copy goes to the backpack when it has room (BRODIABLO/Diablo#2054, below).
// shortcut: PD2 first walks off a golem tile blocked by walls or doors (0x10389c20, mask 0x805); D2R's spot search
// alone is used, the same final step. Upgrade if a golem ever stands in a wall.
sigscan::Entry UnsummonD2R {"SrvDoUnsummon", "unsummon", sigscan::Kind::Code, 0, 0,
                            "48 89 5c 24 08 57 48 83 ec 20 48 8b f9 48 8b da 48 8b ca e8 ?? ?? ?? ?? 48 85 c0 75 0b 48 8b "
                            "5c 24 30 48 83 c4 20 5f c3 44 8b 40 30 41 b9 01 00 00 00"};  // 0x4305c0
// (caster, unit id) -> the pet type of the caster's pet with that id, 0 when it is not one (the unsummon's own test)
sigscan::Entry PetTypeOf {"PetTypeOf", "unsummon", sigscan::Kind::Code, 0, 0,
                          "48 89 5c 24 10 56 57 41 56 48 83 ec 20 8b f2 48 8b f9 e8 ?? ?? ?? ?? 48 8b d8 48 85 c0 75 13 48 "
                          "8d 4c 24 50 88 44 24 50 e8"};  // 0x4ff3b0
// (game, item) -> a new item with the same data and socketed items (Items.cpp, 1.13c's +0x107e0), or null
sigscan::Entry ItemCopy {"ItemCopy", "unsummon", sigscan::Kind::Code, 0, 0,
                         "48 89 5c 24 18 55 56 57 41 54 41 55 41 56 41 57 48 81 ec 80 04 00 00 48 8b 05 ?? ?? ?? ?? 48 33 "
                         "c4 48 89 84 24 70 04 00 00 48 8b e9 48 89 54 24"};  // 0x43d660
// The cursor drop's two steps, as invaders.cpp uses them: (game, room, xy*, out xy*, 1) -> room or null, the free
// floor spot by xy (1.13c's +0xe930); (game, dropper or null, item, room, x, y) puts the item there and tells the clients
sigscan::Entry GolemDropSpot {"ItemDropSpot", "unsummon", sigscan::Kind::Code, 0, 0,
                              "48 89 5c 24 08 48 89 6c 24 10 48 89 74 24 18 57 41 56 41 57 48 83 ec 40 83 b9 24 01 00 00 00"};

sigscan::Entry GolemDropOnFloor {"ItemDropOnFloor", "unsummon", sigscan::Kind::Code, 0, 0,
                                 "4d 85 c9 0f 84 ?? ?? ?? ?? 48 89 6c 24 10 48 89 74 24 18 4c 89 74 24 20 41 57 48 83 ec 20 "
                                 "49 8b e9"};

// --- A new Iron Golem gives back the old one's item (PD2 pet max update, #3365) ---------------------------------------
// PD2's pet max update (installed 0x103743e0 over 1.13c's D2Game +0x96ea0, docs/pd2/patch-table/records-outside-range-2.md)
// copies the old Iron Golem's first item and drops it by the golem before the kill, as Unsummon does. In D2R the Iron
// Golem do (srvdo 57, 0x55c3f0) makes the new golem, and the pet add (0x501550 -> 0x501830 -> 0x501bc0) kills the old one
// with RemovePet, its item with it. That happens inside the do, so this wraps it: the copy is made before and goes down
// only when the old golem is gone after; when the do made no golem the copy is freed (0x43ec10, the imbue's free).
// With no item copy or no free spot the cast does nothing, so neither item is lost.
sigscan::Entry IronGolemD2R {"SrvDoIronGolem", "unsummon", sigscan::Kind::Code, 0, 0,
                             "48 89 5c 24 08 48 89 74 24 10 48 89 7c 24 18 44 89 4c 24 20 55 41 54 41 55 41 56 41 57 48 8d "
                             "6c 24 c9 48 81 ec 90 00 00 00 45 33 ff 45 8b e0"};  // 0x55c3f0
// (game, item) frees an item that is in no room and no inventory
sigscan::Entry ItemFree {"ItemFree", "unsummon", sigscan::Kind::Code, 0, 0,
                         "48 89 5c 24 08 57 48 83 ec 20 48 8b f9 48 8b da 48 8b ca e8 ?? ?? ?? ?? 48 85 c0 74 14 48 8d 4c "
                         "24 40 c6 44 24 40 00 e8 ?? ?? ?? ?? 84 c0 74 01 cc 48 8b cb e8 ?? ?? ?? ?? 48 85 c0 74 14"};  // 0x43ec10

// (item, body location): the item's equipped slot (item data +0x54). The golem wears its item, and the copy keeps that
// slot; a floor item with one fails the pickup's test (0x471950 refuses a non-zero +0x54), so the copy gets 0
sigscan::Entry ItemSetBodyLoc {"ItemSetBodyLoc", "unsummon", sigscan::Kind::Code, 0, 0,
                               "48 89 5c 24 10 57 48 83 ec 20 0f b6 fa 48 8b d9 48 85 c9 74 0a e8 ?? ?? ?? ?? 83 f8 04 74 19 48 "
                               "8d 4c 24 30 c6 44 24 30 00 e8 ?? ?? ?? ?? 84 c0 74 01 cc 48 85 db 74 3c 48 8b cb e8 ?? ?? ?? ?? "
                               "83 f8 04 75 2f 48 8b cb e8 ?? ?? ?? ?? 48 85 c0 75 1e 48 8d 4c 24 30 88 44 24 30 e8 ?? ?? ?? ?? "
                               "84 c0 74 10 cc 48 8b 5c 24 38 48 83 c4 20 5f c3 40 88 78 54"};  // 0x36d730

constexpr int32_t IronGolemClass = 291;  // monstats irongolem: PD2's raw row and the merged row

constexpr int32_t IronGolemPetType = 3;  // pettype irongolem (#3050)

constexpr int32_t IronGolemSrvDo = 57;

constexpr int32_t UnitItem = 4;


// --- The item always comes back, to the backpack (pd2rX, BRODIABLO/Diablo#2054) ---------------------------------------
// iron_golem_item.h has the steps. Where each moment still sees the item (1.4.2 image):
// - Unsummon and a new Iron Golem: before D2R's own do, above.
// - The golem is killed: the death function (0x44d120) leaves its items on it, and they go with the unit later, so the
//   SDK's monster death notice still finds the item, and the AI link still names the owner.
// - The owner dies: the start of the Death mode removes the pets (0x4fe600 -> 0x500720 -> 0x5005b0), and that removal
//   frees a pet's items before it kills the pet. No SDK notice sits between a player's certain death and the removal of
//   the pets: UnitDeath and UnitKilled come before the death is certain (a listener can spare the unit, and the end of a
//   shape raises one), and a direct kill raises none (combat_statistics.cpp). So a site hook runs at the two places that
//   start a player's Death mode. The leave calls the same removal from a third place, which stays stock: Save and Exit
//   gives nothing back.
// The copy goes to the floor first, as before, and the SDK picks it up from there: no SDK call puts an item that a plugin
// did not create into a player's inventory.

// (game, unit) frees every item the unit holds: the pet removal's own first step
sigscan::Entry EmptyUnit {"UnitFreeItems", "unsummon", sigscan::Kind::Code, 0, 0,
                          "48 89 5c 24 08 57 48 83 ec 20 48 8b da 48 8b f9 48 85 d2 75 13 48 8d 4c 24 38 88 54 24 38 e8 ?? ?? "
                          "?? ?? 84 c0 74 01 cc 41 b8 d0 09 00 00"};  // 0x48f040

sigscan::Entry* const UnsummonEntries[] = {&UnsummonD2R,   &PetTypeOf,        &ItemCopy,
                                           &GolemDropSpot, &GolemDropOnFloor, &ItemSetBodyLoc,
                                           &EmptyUnit};

sigscan::Entry* const ReplaceEntries[] = {&IronGolemD2R, &ItemFree};

// mov rdx,rdi / mov rcx,rsi / call (remove a dying player's pets), with rsi the game and rdi the player. The compiler made
// two copies of the Death mode's start: its own function (0x429c9e) and one inside the mode setter (0x42d863). They differ
// only in their last instructions.
#define PD2RX_DEATH_START                                                                                                     \
	"48 8b d7 48 8b ce e8 ?? ?? ?? ?? 48 8b cf e8 ?? ?? ?? ?? ba 08 00 00 00 48 8b c8 48 8b d8 44 8d 42 f9 e8 ?? ?? ?? ?? "   \
	"ba 04 00 00 00 48 8b cb e8 ?? ?? ?? ?? 85 c0 74 08 48 8b ce e8 ?? ?? ?? ?? 41 b8 11 00 00 00 48 8b d7 48 8b ce e8 ?? "  \
	"?? ?? ?? 48 8b cf e8 ?? ?? ?? ?? 48 8b d7 48 8b ce e8 ?? ?? ?? ?? 48 8b d7 48 8b ce "
void __cdecl OnOwnerDeath(D2RL::Mutations::SiteContext* site, void*) noexcept;
constexpr sitehook::Site OwnerDeathSites[] = {
	{"player death start", PD2RX_DEATH_START "48 8b 5c 24 50", 0, 6, OnOwnerDeath},
	{"player death start in the mode setter", PD2RX_DEATH_START "e8 ?? ?? ?? ?? e9", 0, 6, OnOwnerDeath}};
#undef PD2RX_DEATH_START

const D2RL::PluginContext* g_context = nullptr;
const D2RL::UnitService* g_units = nullptr;          // null: every item goes to the floor
const D2RL::InventoryService* g_inventory = nullptr;
const D2RL::ItemService* g_items = nullptr;
const D2RL::DataTableService* g_tables = nullptr;    // null: a unique or set item is named by its base
const D2RL::LocalizationService* g_texts = nullptr;
bool g_retries = false;                              // the host frame callback runs

namespace gl = pd2rx::golem;

auto HandleOf(const Unit* unit) noexcept -> D2RL::UnitHandle {
	D2RL::UnitHandle handle = D2RL::InvalidUnitHandle;
	return g_units != nullptr && unit != nullptr &&
	               g_units->handleFromNative(g_context, reinterpret_cast<const D2RL::Native::Unit*>(unit), &handle) == D2RL::Units::Result::Success
	           ? handle
	           : D2RL::InvalidUnitHandle;
}

auto PickUpFor(D2RL::UnitHandle owner, D2RL::UnitHandle item) noexcept -> gl::Pickup {
	D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
	D2RL::ItemHandle handle = D2RL::InvalidItemHandle;
	if (owner == D2RL::InvalidUnitHandle || item == D2RL::InvalidUnitHandle ||
	    g_units->toPlayerHandle(g_context, owner, &player) != D2RL::Units::Result::Success ||
	    g_units->toItemHandle(g_context, item, &handle) != D2RL::Units::Result::Success) {
		return gl::Pickup::Refused;
	}
	const D2RL::Items::GroundPickupRequest request {.structSize = D2RL::Items::GroundPickupRequestSize,
	                                                .player = player,
	                                                .item = handle,
	                                                .placement = D2RL::Items::GroundPickupPlacement::Place,
	                                                .maxDistance = D2RL::Items::MaxGroundPickupDistance,
	                                                .place = {.structSize = D2RL::Items::ItemPlaceSize,
	                                                          .owner = owner,
	                                                          .container = D2RL::Items::ItemContainer::Inventory,
	                                                          .placement = D2RL::Items::Placement::Automatic}};
	D2RL::Items::GroundPickupResult picked {.structSize = D2RL::Items::GroundPickupResultSize};
	const auto result = g_items->pickUpGroundItem(g_context, &request, &picked);
	if (result == D2RL::Items::Result::Success) {
		return gl::Pickup::Taken;
	}
	static pd2::LogOnce once;
	if (once.First(pd2::Key(1 + static_cast<uint32_t>(result), static_cast<uint32_t>(picked.refusal)))) {
		plog::Info("iron golem item: pickup refused (result %u, refusal %u)", static_cast<unsigned>(result),
		           static_cast<unsigned>(picked.refusal));
	}
	return result == D2RL::Items::Result::NoSpace || picked.refusal == D2RL::Items::GroundPickupRefusal::NoSpace ? gl::Pickup::NoRoom
	                                                                                                            : gl::Pickup::Refused;
}

// The game's own calls under the steps of iron_golem_item.h. Host, game thread.
struct GameOps {
	using Unit = d2r::Unit*;
	using Item = d2r::Unit*;
	struct Spot {
		void* room = nullptr;
		int32_t at[2] = {};
		explicit operator bool() const noexcept { return room != nullptr; }
		auto operator!() const noexcept -> bool { return room == nullptr; }
	};

	Game* game;

	auto ItemOf(Unit golem) noexcept -> Item {
		void* inventory = d2r::Engine<void* (*)(Unit, const char*, int32_t) noexcept>(d2r::sig::UnitInventory)(golem, __FILE__, __LINE__);
		Item item = inventory != nullptr ? d2r::Engine<Item (*)(void*) noexcept>(d2r::sig::InventoryFirstItem)(inventory) : nullptr;
		return item != nullptr && At<int32_t>(item, d2r::rva::UnitType) == UnitItem ? item : nullptr;
	}
	auto Fits(Unit owner, Item item) noexcept -> bool {
		const auto player = HandleOf(owner);
		const auto handle = HandleOf(item);
		if (player == D2RL::InvalidUnitHandle || handle == D2RL::InvalidUnitHandle) {
			return false;
		}
		const D2RL::Items::ItemPlace backpack {.structSize = D2RL::Items::ItemPlaceSize,
		                                       .owner = player,
		                                       .container = D2RL::Items::ItemContainer::Inventory,
		                                       .placement = D2RL::Items::Placement::Automatic};
		D2RL::Items::ItemPlace found {.structSize = D2RL::Items::ItemPlaceSize};
		const auto result = g_inventory->findPlacement(g_context, handle, &backpack, &found);
		if (result != D2RL::Inventory::Result::Success && result != D2RL::Inventory::Result::NoSpace) {
			static std::atomic<bool> seen {false};
			LogFirst(seen, "iron golem item: the backpack was not read (result %u), the item goes to the ground", static_cast<unsigned>(result));
		}
		return result == D2RL::Inventory::Result::Success;
	}
	auto SpotBy(Unit unit) noexcept -> Spot {
		Spot spot;
		int32_t xy[2] = {};
		void* room = d2r::UnitXY(unit, &xy[0], &xy[1]) ? d2r::Engine<void* (*)(Unit) noexcept>(d2r::sig::UnitRoom)(unit) : nullptr;
		if (room != nullptr) {
			spot.room = d2r::Engine<void* (*)(Game*, void*, int32_t*, int32_t*, uint8_t) noexcept>(GolemDropSpot)(game, room, xy, spot.at, 1);
		}
		return spot;
	}
	auto Copy(Item item) noexcept -> Item { return d2r::Engine<Item (*)(Game*, Item) noexcept>(ItemCopy)(game, item); }
	void Free(Item item) noexcept { d2r::Engine<void (*)(Game*, Item) noexcept>(ItemFree)(game, item); }
	void Empty(Unit golem) noexcept { d2r::Engine<void (*)(Game*, Unit) noexcept>(EmptyUnit)(game, golem); }
	void Drop(Item item, const Spot& spot) noexcept {
		d2r::Engine<void (*)(Item, uint8_t) noexcept>(ItemSetBodyLoc)(item, 0);
		d2r::Engine<void (*)(Game*, Unit, Item, void*, int32_t, int32_t) noexcept>(GolemDropOnFloor)(game, nullptr, item, spot.room,
		                                                                                            spot.at[0], spot.at[1]);
		dropped = HandleOf(item);
	}
	auto PickUp(Unit owner, Item) noexcept -> gl::Pickup { return PickUpFor(HandleOf(owner), dropped); }
	auto IdOf(Unit unit) noexcept -> uint32_t {
		return static_cast<uint32_t>(
			d2r::Engine<int32_t (*)(Unit, const char*, int32_t) noexcept>(d2r::sig::UnitId)(unit, __FILE__, __LINE__));
	}
	auto IsPet(Unit owner, uint32_t id) noexcept -> bool {
		return d2r::Engine<int32_t (*)(Unit, uint32_t) noexcept>(PetTypeOf)(owner, id) != 0;
	}

	D2RL::UnitHandle dropped = D2RL::InvalidUnitHandle;
};

// --- The item's name, read on the host: the SDK names items on a client only -----------------------------------------
// shortcut: a magic, rare or crafted item is named by its base. Upgrade when the SDK names an item in host scope.

auto TextOf(const char* key, std::string& out) -> bool {
	char text[256] = "";
	out.clear();
	if (g_texts->getStringByKey(g_context, key, text, sizeof(text), nullptr) == D2RL::Localization::Result::Success) {
		out = gl::PlainName(text);
	}
	return !out.empty();
}

// The name key of a unique or set row is its `index` column
auto RowKey(const Unit* item, D2RL::DataTables::TableId table, int32_t row, char* key, size_t size) noexcept -> bool {
	namespace dt = D2RL::DataTables;
	dt::Bank bank {};
	dt::RowView view {.structSize = dt::RowViewSize};
	dt::ColumnInfo column {.structSize = dt::ColumnInfoSize};
	char index[64] = "";
	dt::ColumnValue value {.structSize = dt::ColumnValueSize, .type = dt::ColumnType::Ascii, .textSize = sizeof(index), .text = index};
	if (g_tables == nullptr || row < 0 || g_tables->getUnitBank(g_context, HandleOf(item), &bank) != dt::Result::Success ||
	    g_tables->getRow(g_context, bank, table, static_cast<uint32_t>(row), &view) != dt::Result::Success ||
	    g_tables->getColumnInfo(g_context, table, "index", &column) != dt::Result::Success ||
	    g_tables->readColumn(g_context, &view, &column, &value) != dt::Result::Success || index[0] == '\0') {
		return false;
	}
	std::snprintf(key, size, "d2r:%s", index);
	return true;
}

auto NameOf(const Unit* item) noexcept -> std::string {
	try {
		namespace it = D2RL::Items;
		it::ItemInfo info {.structSize = it::ItemInfoSize};
		const auto handle = HandleOf(item);
		if (g_items == nullptr || g_texts == nullptr || handle == D2RL::InvalidUnitHandle ||
		    g_items->getItemInfoForUnit(g_context, handle, &info) != it::Result::Success) {
			return {};
		}
		std::string name;
		if ((info.nativeFlags & it::ItemFlagRuneword) != 0) {
			char text[256] = "";
			if (g_texts->getStringById(g_context, info.prefixIds[0], text, sizeof(text), nullptr) == D2RL::Localization::Result::Success) {
				name = gl::PlainName(text);
			}
			if (!name.empty()) {
				return name;
			}
		}
		char key[80];
		const bool named = (info.stateFlags & it::ItemStateIdentified) != 0 &&
		                   (info.quality == it::Quality::Unique || info.quality == it::Quality::Set);
		if (named && RowKey(item, info.quality == it::Quality::Unique ? D2RL::DataTables::TableId::UniqueItems : D2RL::DataTables::TableId::SetItems,
		                    info.qualityRecordId, key, sizeof(key)) &&
		    TextOf(key, name)) {
			return name;
		}
		char code[5] = "";
		std::memcpy(code, &info.code, 4);
		for (int i = 3; i >= 0 && (code[i] == ' ' || code[i] == '\0'); --i) {
			code[i] = '\0';
		}
		std::snprintf(key, sizeof(key), "d2r:%s", code);
		TextOf(key, name);
		return name;
	} catch (...) {
		return {};
	}
}

// --- Telling the owner ------------------------------------------------------------------------------------------------

// The host writes the line to the owner's own client, so a guest reads it too
void Tell(Game* game, const Unit* owner, gl::Where where, const std::string& name) noexcept {
	using namespace d2r::rva;
	uint8_t packet[0x147] {};  // the server's chat message, as chat_commands.cpp sends it
	packet[0] = 0x26;
	packet[1] = 4;
	if (d2r::sig::SendChat.state != sigscan::State::Ok || d2r::sig::ClientUnit.state != sigscan::State::Ok ||
	    !gl::ChatLine(where, name, reinterpret_cast<char*>(packet + 0x47), 0xff)) {
		return;
	}
	auto* client = At<void*>(game, GameClients);
	for (int i = 0; client != nullptr && i < 16; ++i, client = At<void*>(client, ClientNext)) {
		if (d2r::Engine<Unit* (*)(void*, int32_t) noexcept>(d2r::sig::ClientUnit)(client, 0) == owner) {
			d2r::Engine<void (*)(void*, uint8_t*) noexcept>(d2r::sig::SendChat)(client, packet);
			return;
		}
	}
}

void Finish(Game* game, const Unit* owner, gl::Moment moment, gl::Where where, const std::string& name) noexcept {
	static constexpr const char* Moments[] = {"unsummon", "replace", "golem death", "owner death"};
	static constexpr const char* Places[] = {"no item", "NO COPY", "NO FREE SPOT", "kept by the old golem", "retry", "backpack",
	                                         "ground by the golem", "ground by the owner"};
	static pd2::LogOnce once;  // each outcome of each moment once a session
	if (where != gl::Where::NoItem && once.First(pd2::Key(1 + static_cast<uint32_t>(moment), static_cast<uint32_t>(where)))) {
		plog::Info("iron golem item: %s on %s: %s", name.empty() ? "(no name)" : name.c_str(), Moments[static_cast<size_t>(moment)],
		           Places[static_cast<size_t>(where)]);
	}
	Tell(game, owner, where, name);
}

// A pickup the game refused for another reason than room gets one more try, on the next host frame. The item lies at its
// owner's feet until then.
struct Waiting {
	D2RL::UnitHandle owner = D2RL::InvalidUnitHandle;
	D2RL::UnitHandle item = D2RL::InvalidUnitHandle;
	gl::Moment moment {};
	gl::Where floor {};
	std::string name;
};
std::array<Waiting, 8> g_waiting;  // one per player of a full game

void Settle(GameOps& ops, Unit* owner, gl::Moment moment, gl::Where where, gl::Where floor, std::string name) noexcept {
	if (where == gl::Where::Retry) {
		const auto handle = HandleOf(owner);
		const auto slot = std::find_if(g_waiting.begin(), g_waiting.end(), [](const Waiting& w) { return w.item == D2RL::InvalidUnitHandle; });
		if (g_retries && slot != g_waiting.end() && handle != D2RL::InvalidUnitHandle && ops.dropped != D2RL::InvalidUnitHandle) {
			*slot = {handle, ops.dropped, moment, floor, std::move(name)};
			return;
		}
		where = floor;
	}
	Finish(ops.game, owner, moment, where, name);
}

struct LastTry {
	const Waiting* wait;
	gl::Where where;
};

void __cdecl TellOwner(const D2RL::PluginContext*, D2RL::Native::Game* game, D2RL::Native::Unit* owner, void* data) noexcept {
	const auto& last = *static_cast<const LastTry*>(data);
	Finish(reinterpret_cast<Game*>(game), reinterpret_cast<const Unit*>(owner), last.wait->moment, last.where, last.wait->name);
}

void __cdecl OnHostFrame(const D2RL::PluginContext* context, const D2RL::Threads::HostFrameEvent*, void*) noexcept {
	for (Waiting& slot : g_waiting) {
		if (slot.item == D2RL::InvalidUnitHandle) {
			continue;
		}
		const Waiting wait = std::exchange(slot, {});
		const LastTry last {&wait, PickUpFor(wait.owner, wait.item) == gl::Pickup::Taken ? gl::Where::Backpack : wait.floor};
		g_units->withNativeUnit(context, wait.owner, TellOwner, const_cast<LastTry*>(&last));
	}
}

// --- The four moments -------------------------------------------------------------------------------------------------

auto GiveBack(Game* game, Unit* golem, Unit* owner, gl::Moment moment) noexcept -> gl::Where {
	GameOps ops {game};
	const auto plan = gl::MakePlan(ops, golem, owner);
	std::string name = plan.item != nullptr ? NameOf(plan.item) : std::string();
	const gl::Where where = gl::GiveBack(ops, golem, owner, plan);
	Settle(ops, owner, moment, where, plan.floor, std::move(name));
	return where;
}

auto SrvDoUnsummon(Game* game, Unit* unit, int32_t skillId, int32_t level) noexcept -> int64_t {
	using namespace d2r::rva;
	const auto unsummon = [&] { return d2r::Engine<SrvDoFn>(UnsummonD2R)(game, unit, skillId, level); };
	const uint8_t* skill =
		game != nullptr && unit != nullptr ? d2r::Engine<uint8_t* (*)(Unit*) noexcept>(d2r::sig::CurrentSkill)(unit) : nullptr;
	if (skill == nullptr) {
		return unsummon();
	}
	const uint32_t id = At<uint32_t>(skill, USkillTargetId);
	Unit* golem = d2r::Engine<int32_t (*)(Unit*, uint32_t) noexcept>(PetTypeOf)(unit, id) != 0
		? d2r::Engine<Unit* (*)(Game*, int32_t, uint32_t) noexcept>(d2r::sig::FindUnit)(game, UnitMonster, id)
		: nullptr;
	if (golem == nullptr || At<int32_t>(golem, UnitClassId) != IronGolemClass) {
		return unsummon();
	}
	// PD2: no spot, no unsummon (the golem keeps its item)
	return GiveBack(game, golem, unit, gl::Moment::Unsummon) == gl::Where::NoPlace ? 0 : unsummon();
}

auto SrvDoIronGolem(Game* game, Unit* unit, int32_t skillId, int32_t level) noexcept -> int64_t {
	using namespace d2r::rva;
	int64_t made = 0;
	const auto summon = [&] { made = d2r::Engine<SrvDoFn>(IronGolemD2R)(game, unit, skillId, level); };
	Unit* old = game != nullptr && unit != nullptr && At<int32_t>(unit, UnitType) == 0
		? d2r::Engine<Unit* (*)(Game*, Unit*, int32_t, int32_t) noexcept>(d2r::sig::FirstPet)(game, unit, IronGolemPetType, 1)
		: nullptr;
	if (old == nullptr || At<int32_t>(old, UnitClassId) != IronGolemClass) {
		summon();
		return made;
	}
	GameOps ops {game};
	const auto plan = gl::MakePlan(ops, old, unit);
	std::string name = plan.item != nullptr ? NameOf(plan.item) : std::string();
	const gl::Where where = gl::Replace(ops, old, unit, plan, summon);
	Settle(ops, unit, gl::Moment::Replace, where, plan.floor, std::move(name));
	return made;
}

void __cdecl OnGolemDeath(const D2RL::PluginContext*, const D2RL::Lifecycle::MonsterDeathEvent* event, void*) noexcept {
	using namespace D2RL::Lifecycle;
	if (event->monster.type != UnitType::Monster || event->monster.classId != static_cast<uint32_t>(IronGolemClass) || event->gameId > 0xffff) {
		return;
	}
	Game* game = d2r::HostGameById(static_cast<uint16_t>(event->gameId)).game;
	Unit* golem = game != nullptr
		? d2r::Engine<Unit* (*)(Game*, int32_t, uint32_t) noexcept>(d2r::sig::FindUnit)(game, d2r::rva::UnitMonster, event->monster.id)
		: nullptr;
	Unit* owner = golem != nullptr ? pd2::lan::PlayerOwner(game, event->monster) : nullptr;
	if (owner != nullptr) {
		GiveBack(game, golem, owner, gl::Moment::GolemDeath);
	}
}

void __cdecl OnOwnerDeath(D2RL::Mutations::SiteContext* site, void*) noexcept {
	auto* game = reinterpret_cast<Game*>(site->rsi);
	auto* owner = reinterpret_cast<Unit*>(site->rdi);
	if (game == nullptr || owner == nullptr || At<int32_t>(owner, d2r::rva::UnitType) != 0) {
		return;
	}
	Unit* golem = d2r::Engine<Unit* (*)(Game*, Unit*, int32_t, int32_t) noexcept>(d2r::sig::FirstPet)(game, owner, IronGolemPetType, 1);
	if (golem != nullptr && At<int32_t>(golem, d2r::rva::UnitClassId) == IronGolemClass) {
		GiveBack(game, golem, owner, gl::Moment::OwnerDeath);
	}
}

// Null when the backpack can be filled, else what is missing; the items go to the ground then.
auto BackpackServices(const D2RL::PluginContext* context) noexcept -> const char* {
	constexpr auto Ok = D2RL::ServiceQueryResult::Success;
	const D2RL::UnitService* units = nullptr;
	const D2RL::InventoryService* inventory = nullptr;
	const D2RL::ItemService* items = nullptr;
	if (context->QueryService(&units) != Ok || !D2RL::HasUnitServiceField(units, D2RL::UnitServiceWithNativeUnitFieldEnd)) {
		return "unit service";
	}
	if (context->QueryService(&inventory) != Ok || !D2RL::HasInventoryServiceField(inventory, D2RL::InventoryServicePlacesFieldEnd)) {
		return "inventory service";
	}
	if (context->QueryService(&items) != Ok || !D2RL::HasItemServiceField(items, D2RL::ItemServiceUnitReadsFieldEnd)) {
		return "item service";
	}
	g_inventory = inventory;
	g_items = items;
	g_units = units;
	if (context->QueryService(&g_tables) != Ok || !D2RL::HasDataTableServiceField(g_tables, D2RL::DataTableServiceReadColumnFieldEnd)) {
		g_tables = nullptr;
	}
	if (context->QueryService(&g_texts) != Ok || !D2RL::HasLocalizationServiceField(g_texts, D2RL::LocalizationServiceRequiredSize)) {
		g_texts = nullptr;
	}
	const D2RL::ThreadService* threads = nullptr;
	const D2RL::Threads::HostFrameCallbackRegistration frame {
	    .structSize = D2RL::Threads::HostFrameCallbackRegistrationSize, .everyFrames = 1, .callback = OnHostFrame};
	D2RL::Threads::CallbackHandle handle = D2RL::Threads::InvalidCallbackHandle;
	g_retries = context->QueryService(&threads) == Ok &&
	            D2RL::HasThreadServiceField(threads, D2RL::ThreadServiceRegisterHostFrameCallbackFieldEnd) &&
	            threads->registerHostFrameCallback(context, &frame, &handle) == D2RL::Threads::Result::Success;
	return nullptr;
}

auto ListenForGolemDeaths(const D2RL::PluginContext* context) noexcept -> bool {
	const D2RL::LifecycleService* lifecycle = nullptr;
	const D2RL::Lifecycle::MonsterDeathListener listener {.structSize = D2RL::Lifecycle::MonsterDeathListenerSize,
	                                                      .callback = OnGolemDeath};
	D2RL::Lifecycle::ListenerHandle handle = D2RL::Lifecycle::InvalidHandle;
	return d2r::sig::GameKey.state == sigscan::State::Ok && d2r::sig::GameById.state == sigscan::State::Ok &&
	       context->QueryService(&lifecycle) == D2RL::ServiceQueryResult::Success &&
	       D2RL::HasLifecycleServiceField(lifecycle, D2RL::LifecycleServiceRequiredSize) &&
	       lifecycle->registerMonsterDeathListener(context, &listener, &handle) == D2RL::Lifecycle::Result::Success;
}

}  // namespace

auto InstallUnsummon(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> bool {
	size_t used = std::strlen(report);
	g_context = context;
	// Unsummon's do is D2R's: the expected slot value is the function its signature found, which the wrapper calls
	sigscan::Resolve(UnsummonEntries, std::size(UnsummonEntries), context->exeBase, nullptr, 0);
	const bool found = d2r::sig::SrvDoTable.rva != 0 &&
	                   std::all_of(std::begin(UnsummonEntries), std::end(UnsummonEntries),
	                               [](const sigscan::Entry* e) { return e->state == sigscan::State::Ok; });
	const char* noBackpack = found ? BackpackServices(context) : nullptr;
	if (noBackpack != nullptr) {
		plog::Warn("iron golem item: goes to the ground only (%s)", noBackpack);
	}
	const bool golemItem = found && sdk_functions::Replace(d2r::sig::SrvDoTable, 4, UnsummonD2R.address,
	                                                       reinterpret_cast<const void*>(static_cast<SrvDoFn>(SrvDoUnsummon)));
	plog::Info("unsummon: iron golem item comes back %s",
	           golemItem ? "on" : found ? "FAILED (srvdo 4 slot is not D2R's)" : "FAILED (signature)");
	// The replacement needs the unsummon's entries too (copy, spot, drop, pet test)
	sigscan::Resolve(ReplaceEntries, std::size(ReplaceEntries), context->exeBase, nullptr, 0);
	const bool replaceFound = found && std::all_of(std::begin(ReplaceEntries), std::end(ReplaceEntries),
	                                               [](const sigscan::Entry* e) { return e->state == sigscan::State::Ok; });
	const bool replaceItem =
		replaceFound && sdk_functions::Replace(d2r::sig::SrvDoTable, IronGolemSrvDo, IronGolemD2R.address,
	                                       reinterpret_cast<const void*>(static_cast<SrvDoFn>(SrvDoIronGolem)));
	plog::Info("unsummon: iron golem item on replace %s",
	           replaceItem ? "on" : replaceFound ? "FAILED (srvdo 57 slot is not D2R's)" : "FAILED (signature)");
	const bool golemDeath = found && ListenForGolemDeaths(context);
	char why[96] = "signature";
	const bool ownerDeath = found && sitehook::Install(context, OwnerDeathSites, std::size(OwnerDeathSites), why, sizeof(why));
	plog::Info("unsummon: iron golem item on golem death %s, on owner death %s%s%s", golemDeath ? "on" : "FAILED",
	           ownerDeath ? "on" : "FAILED", ownerDeath ? "" : ": ", ownerDeath ? "" : why);
	used = std::strlen(report);
	if (used < reportSize) {
		std::snprintf(report + used, reportSize - used, "; unsummon golem item%s%s%s%s", golemItem ? "" : " FAILED",
		              replaceItem ? "" : "; golem replace item FAILED", golemDeath ? "" : "; golem death item FAILED",
		              ownerDeath ? "" : "; owner death item FAILED");
	}
	return golemItem && replaceItem && golemDeath && ownerDeath;
}

PD2R_RULE(InstallUnsummon, -20)
