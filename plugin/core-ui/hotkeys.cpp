// PD2's inventory hotkeys, configurable (#1567). Defaults, in the inventory, stash and Cube:
//   Ctrl + right click          identify it with a Horadric Almanac, a Scroll of Identify (inventory or belt) or a Tome of Identify
//   Shift + right click         move it to the stash, or back to the inventory when it is in the stash or Cube
//   Ctrl + Shift + left click   move it to the Cube (Cube open or not), or from the Cube back to the inventory; a potion that
//                               the mercenary's belt takes is left to Merc Belt
// Fixed: Shift + right click on the Horadric Cube empties it into the inventory (BRODIABLO/Diablo#2055, binds/cube_clicks.cpp),
// and on a stash tab's stack with a Cube upgrade it makes one upgrade (binds/stash_upgrade.cpp).
// Off by default: drop, PD2's Ctrl + right click (pd2rX gives that click to identify, BRODIABLO/Diablo#1564).
// d2rloader\config\core-ui-hotkeys.toml (written on first run) rebinds each action as "modifiers+button", e.g. cube = "alt+right".
//
// Left clicks come from the SDK's item interaction event. D2R sends no such event for a right click, so the SDK input listener in
// binds/item_moves.cpp hands it to GridClick here, before D2R acts (#1423), and a left click that is the Cube bind too. Local moves and drops are SDK item
// transactions on the game thread; a joined client asks for its moves with SDK move requests. Identify runs on the host
// (binds/identify.cpp), a guest's through binds/transfer.cpp. Every action plays its game sound (identify: sounds.txt 13; moves: the item's drop sound).
// The stash move sends Gems/Materials/Runes tab items to their tab (#1774), and maps,
// map currency and bossing items to their reserved shared page (stash affinity).
// shortcut: other items go to the personal stash (no tab pick).
#include "hotkeys.h"
#include "binds/transfer.h"
#include "part_registry.h"
#include "binds/identify.h"
#include "hotkey_gate.h"
#include "binds/guest_stash.h"
#include "binds/cube_clicks.h"
#include "binds/stash_upgrade.h"
#include "binds/cube_owner.h"
#include "binds/item_moves.h"
#include "binds/receipt.h"
#include "binds/shard_corrupt.h"
#include "stash_tabs.h"

#include "inventory_lock.h"

#include "log.h"
#include "pd2_engine.h"
#include "sig.h"
#include "stash_affinity.h"
#include "map_slots.h"
#include "stash_home.h"

#include <D2RLPlugin/game_rules.h>
#include <D2RLPlugin/inventory.h>
#include <D2RLPlugin/item_interactions.h>
#include <D2RLPlugin/sounds.h>
#include <D2RLPlugin/lifecycle_events.h>
#include <D2RLPlugin/threads.h>

#include <atomic>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <windows.h>
#include <string>

namespace hotkeys {

namespace {

namespace items = D2RL::Items;
using D2RL::ItemInteractions::Modifier;
using D2RL::ItemInteractions::ModifierBit;

using pd2::hotkey_gate::Act;
struct Bind {
	uint32_t mods = 0;
	bool right = true;
	bool on = false;
};
constexpr const char* ActName[] = {"drop", "stash", "cube", "identify"};
Bind g_binds[static_cast<int>(Act::Count)];

const D2RL::PluginContext* g_context = nullptr;
const D2RL::ItemService* g_items = nullptr;
const D2RL::ThreadService* g_threads = nullptr;
const D2RL::InventoryService* g_inventory = nullptr;
const D2RL::GameRuleService* g_rules = nullptr;  // optional: without it a Cube move caps at aff::WithdrawMax

constexpr char DefaultFile[] =
    "# pd2rX layout 3\n"
    "# PD2 inventory hotkeys (core-ui). Each action is \"modifiers+button\": modifiers shift, ctrl, alt; button left or right.\n"
    "# \"off\" turns an action off. Restart the game after a change.\n"
    "# drop is off, or exactly \"ctrl+right\" with identify on another click.\n"
    "drop = \"off\"\n"
    "stash = \"shift+right\"\n"
    "cube = \"ctrl+shift+left\"\n"
    "identify = \"ctrl+right\"\n";

auto Parse(const std::string& value, Bind* bind) noexcept -> bool {
	Bind b;
	size_t at = 0;
	bool button = false;
	while (at <= value.size()) {
		size_t end = value.find('+', at);
		if (end == std::string::npos) end = value.size();
		const std::string word = value.substr(at, end - at);
		if (word == "shift") b.mods |= ModifierBit(Modifier::Shift);
		else if (word == "ctrl" || word == "control") b.mods |= ModifierBit(Modifier::Control);
		else if (word == "alt") b.mods |= ModifierBit(Modifier::Alt);
		else if (word == "left" || word == "right") { b.right = word == "right"; button = true; }
		else return false;
		at = end + 1;
	}
	if (!button || b.mods == 0) return false;  // a bare click would take over every click
	b.on = true;
	*bind = b;
	return true;
}

void LoadConfig(const wchar_t* configPath) noexcept {
	const char* defaults[] = {"off", "shift+right", "ctrl+shift+left", "ctrl+right"};
	for (int i = 0; i < static_cast<int>(Act::Count); ++i) Parse(defaults[i], &g_binds[i]);  // "off" is no bind: it stays off
	bool ownCube = false;  // the file has a Cube line that can be read
	if (configPath != nullptr) {
		std::wstring path = configPath;
		const size_t slash = path.find_last_of(L"\\/");
		path = (slash == std::wstring::npos ? L"" : path.substr(0, slash + 1)) + L"core-ui-hotkeys.toml";
		FILE* file = _wfopen(path.c_str(), L"rb");
		if (file == nullptr) {
			if ((file = _wfopen(path.c_str(), L"wb")) != nullptr) {
				std::fwrite(DefaultFile, 1, sizeof DefaultFile - 1, file);
				std::fclose(file);
			}
		} else {
			std::string whole;
			char line[256];
			while (std::fgets(line, sizeof line, file) != nullptr) whole += line;
			std::fclose(file);
			identify::Moved moved;
			const std::string now = identify::Migrate(whole, &moved);
			if (now != whole) {  // written once: the new file carries the layout line
				if ((file = _wfopen(path.c_str(), L"wb")) != nullptr) {
					std::fwrite(now.data(), 1, now.size(), file);
					std::fclose(file);
				}
				plog::Info("hotkeys: core-ui-hotkeys.toml moved to pd2rX's layout 3%s%s", moved.identify ? ": the old identify and drop defaults are Ctrl + right click and off" : "",
				           moved.cube ? "; the Cube bind is now Ctrl + Shift + left click" : "");
				if (moved.cubeKept) plog::Warn("hotkeys: the Cube bind stays Ctrl + Shift + right click: another action has Ctrl + Shift + left click");
			}
			for (size_t at = 0; at < now.size();) {
				size_t end = now.find('\n', at);
				if (end == std::string::npos) end = now.size();
				const std::string each = now.substr(at, end - at);
				at = end + 1;
				std::string text;
				for (const char* c = each.c_str(); *c != '\0' && *c != '#'; ++c) {
					if (!std::isspace(static_cast<unsigned char>(*c)) && *c != '"' && *c != '\'') text += static_cast<char>(std::tolower(static_cast<unsigned char>(*c)));
				}
				const size_t eq = text.find('=');
				if (eq == std::string::npos) continue;
				const std::string key = text.substr(0, eq);
				const std::string value = text.substr(eq + 1);
				for (int i = 0; i < static_cast<int>(Act::Count); ++i) {
					if (key != ActName[i]) continue;
					if (value == "off" || value.empty()) {
						g_binds[i].on = false;
					} else if (!Parse(value, &g_binds[i])) {
						plog::Warn("hotkeys: %s = \"%s\" is not modifiers+button; the default stays", key.c_str(), value.c_str());
						continue;
					}
					ownCube = ownCube || i == static_cast<int>(Act::Cube);
				}
			}
		}
	}
	// no Cube line, and the default's click is the player's for something else: that one keeps it
	Bind& cube = g_binds[static_cast<int>(Act::Cube)];
	for (const Act other : {Act::Stash, Act::Identify}) {
		const Bind& b = g_binds[static_cast<int>(other)];
		if (!ownCube && cube.on && b.on && !b.right && !cube.right && b.mods == cube.mods) {
			cube.right = true;
			plog::Warn("hotkeys: %s has Ctrl + Shift + left click, so the Cube bind is Ctrl + Shift + right click", ActName[static_cast<int>(other)]);
		}
	}
	for (int i = 0; i < static_cast<int>(Act::Count); ++i) {
		for (int j = i + 1; j < static_cast<int>(Act::Count); ++j) {
			if (g_binds[i].on && g_binds[j].on && g_binds[i].mods == g_binds[j].mods && g_binds[i].right == g_binds[j].right) {
				plog::Warn("hotkeys: %s and %s share one bind; the first wins", ActName[i], ActName[j]);
			}
		}
	}
	Bind& drop = g_binds[static_cast<int>(Act::Drop)];
	if (drop.on && (!drop.right || drop.mods != ModifierBit(Modifier::Control))) {
		plog::Warn("hotkeys: drop must be exactly ctrl+right; it is off");
		drop.on = false;
	}
	for (int i = 0; i < static_cast<int>(Act::Count); ++i) {
		plog::Info("hotkeys: %s %s mods %u %s", ActName[i], g_binds[i].on ? "on" : "off", g_binds[i].mods, g_binds[i].right ? "right" : "left");
	}
}

// The binds in force, written as in the config file: "drop ctrl+right, stash shift+right, cube off, ..."
auto BindText() noexcept -> std::string {
	std::string text;
	for (int i = 0; i < static_cast<int>(Act::Count); ++i) {
		const Bind& b = g_binds[i];
		if (i != 0) text += ", ";
		text += ActName[i];
		text += ' ';
		if (!b.on) {
			text += "off";
			continue;
		}
		if ((b.mods & ModifierBit(Modifier::Control)) != 0) text += "ctrl+";
		if ((b.mods & ModifierBit(Modifier::Shift)) != 0) text += "shift+";
		if ((b.mods & ModifierBit(Modifier::Alt)) != 0) text += "alt+";
		text += b.right ? "right" : "left";
	}
	return text;
}

auto Match(uint32_t mods, bool right) noexcept -> int {
	for (int i = 0; i < static_cast<int>(Act::Count); ++i) {
		if (g_binds[i].on && g_binds[i].mods == mods && g_binds[i].right == right) return i;
	}
	return -1;
}

auto Chord(const Bind& bind) -> std::string {
	std::string text;
	if ((bind.mods & ModifierBit(Modifier::Control)) != 0) text += "Ctrl + ";
	if ((bind.mods & ModifierBit(Modifier::Shift)) != 0) text += "Shift + ";
	if ((bind.mods & ModifierBit(Modifier::Alt)) != 0) text += "Alt + ";
	return text + (bind.right ? "Right Click" : "Left Click");
}

// ---- the game-thread job ----
struct Job {
	Act act;
	D2RL::PlayerHandle player;
	uint32_t code;
	uint32_t runtimeId;
	items::ItemContainer container;
	int sound;  // played after the action succeeds
	bool empty = false;  // #2055: the item is the Cube, to be emptied; act is not read
};
Job g_job {};
std::atomic<bool> g_busy {false};

struct Find {
	uint32_t code;       // 0: any code
	uint32_t runtimeId;  // 0: any item of the code with quantity >= minQuantity
	int32_t minQuantity = 2;
	D2RL::ItemHandle found = D2RL::InvalidItemHandle;
	items::ItemInfo info {};
};

auto FindItem(const D2RL::PluginContext*, const items::ItemInfo* item, void* user) noexcept -> D2RL::Inventory::IterationAction {
	auto* find = static_cast<Find*>(user);
	if ((find->code == 0 || item->code == find->code) && (find->runtimeId != 0 ? item->runtimeId == find->runtimeId : item->quantity >= find->minQuantity)) {
		find->found = item->handle;
		find->info = *item;
		return D2RL::Inventory::IterationAction::Stop;
	}
	return D2RL::Inventory::IterationAction::Continue;
}

auto Look(D2RL::PlayerHandle player, uint32_t mask, Find* find) noexcept -> bool {
	const D2RL::Inventory::ItemFilter filter {.structSize = D2RL::Inventory::ItemFilterSize, .containerMask = mask};
	return g_inventory->forEachInventoryItem(g_context, player, &filter, FindItem, find) == D2RL::Inventory::Result::Success &&
	       find->found != D2RL::InvalidItemHandle;
}

const D2RL::SoundService* g_sounds = nullptr;
std::atomic<uint32_t> g_played {0};
// Gap (#1423): SDK 0.6.0 plays a sound but has no public source for an item's drop sound (the Items "dropsound" column reads
// Unsupported, and a unique can have its own), so D2R's own lookup stays: 93847 0x1c3420, client item unit -> sound id.
using ItemSoundFn = int (*)(void*) noexcept;
ItemSoundFn g_itemSound = nullptr;
constexpr int SoundIdentify = 13;  // sounds.txt cursor_identify_item
void PlayUi(int id) noexcept {
	if (g_sounds == nullptr || id <= 0) return;
	const D2RL::Sounds::SoundRequest request {.structSize = D2RL::Sounds::SoundRequestSize, .kind = D2RL::Sounds::SoundKind::Row,
	                                          .soundId = static_cast<uint32_t>(id), .volume = 1.0F};
	D2RL::Sounds::SoundInstance instance {};
	if (g_sounds->playSound(g_context, &request, &instance) == D2RL::Sounds::Result::Success) ++g_played;
}
int ItemSound(uint32_t runtimeId) noexcept {
	if (g_itemSound == nullptr || d2r::sig::ClientFindUnit.rva == 0) return 0;
	void* unit = d2r::Engine<void* (*)(uint32_t, int32_t) noexcept>(d2r::sig::ClientFindUnit)(runtimeId, 4);
	return unit != nullptr ? g_itemSound(unit) : 0;
}
// A map whose base the Maps tab shows (shown: its code, 0 none) is sent onto the Maps page, the rest to their home page
constexpr auto ToMapsPage(pd2::affinity::Category category, uint32_t code, uint32_t shown) noexcept -> bool {
	return category == pd2::affinity::Category::Maps && shown != 0 && pd2::affinity::Normal(code) == pd2::affinity::Normal(shown);
}
static_assert(ToMapsPage(pd2::affinity::HomeOf(pd2::affinity::Code("m01")).category, pd2::affinity::Code("m01"), pd2::affinity::Code("m01")));
static_assert(!ToMapsPage(pd2::affinity::HomeOf(pd2::affinity::Code("m01")).category, pd2::affinity::Code("m01"), pd2::affinity::Code("m04")));
static_assert(!ToMapsPage(pd2::affinity::HomeOf(pd2::affinity::Code("m01")).category, pd2::affinity::Code("m01"), 0));
static_assert(!ToMapsPage(pd2::affinity::HomeOf(pd2::affinity::Code("imma")).category, pd2::affinity::Code("imma"), pd2::affinity::Code("m01")));

}  // namespace

auto CubeSplit(D2RL::PlayerHandle player, const items::ItemInfo& item, items::Result* status, bool requireStack) noexcept -> bool {
	// the count off the native item: ItemInfo.quantity misreads PD2's map currency and boss parts (#1628)
	const int32_t native = stash_affinity::StackCount(item.handle);
	const int32_t had = pd2::affinity::CubeCount(item.quantity, native, requireStack);
	if (requireStack && !had) {  // #2955: the pad deferred its stack check until stat 70 was available
		*status = items::Result::Unsupported;
		return true;
	}
	uint32_t max = 0;
	if (pd2::affinity::HomeOf(item.code).category != pd2::affinity::Category::None) {
		max = pd2::affinity::WithdrawMax;  // a reserved page's stack (#1763)
	} else if (g_rules == nullptr || g_rules->getTotalMaxStack(g_context, item.handle, &max) != D2RL::GameRules::Result::Success) {
		max = 0;
	}
	const int32_t take = pd2::affinity::CubeTake(had, static_cast<int32_t>(max));
	if (take >= had) return false;
	if (g_items == nullptr) {  // hotkeys did not install: fail closed rather than move the stack whole
		*status = items::Result::Unavailable;
		return true;
	}
	// the take is made new: an item with rolls (or a map's stats) would lose them, so it stays home whole
	if (item.quality != items::Quality::Normal || pd2::affinity::HomeOf(item.code).category == pd2::affinity::Category::Maps) {
		plog::Info("cube take: a stack of %d %08x past its max stack %d not sent: it is not a plain stack", had, item.code, take);
		*status = items::Result::Unsupported;
		return true;
	}
	*status = TakeToCube(item.quantity == had, [&]() noexcept {
		// the SDK reads the count right: one transaction debits the take in place and makes it in the Cube, or does nothing
		const items::TransactionInput input {.item = item.handle, .quantity = static_cast<uint32_t>(take)};
		const items::ItemCreateSpec spec {.structSize = items::ItemCreateSpecSize,
		                                  .code = item.code,
		                                  .quality = items::Quality::Normal,
		                                  .qualityRecordId = items::RandomQualityRecord,
		                                  .itemLevel = item.itemLevel,
		                                  .seedMode = items::SeedMode::Random,
		                                  .quantity = static_cast<uint32_t>(take),
		                                  .durability = items::DefaultValue,
		                                  .stateFlags = item.stateFlags,
		                                  .destination = {.structSize = items::ItemDestinationSize, .container = items::ItemContainer::Cube,
		                                                  .placement = items::Placement::Automatic}};
		D2RL::ItemHandle made = D2RL::InvalidItemHandle;
		const items::Transaction transaction {.structSize = items::TransactionSize, .player = player, .inputCount = 1, .outputCount = 1,
		                                      .inputs = &input, .outputs = &spec, .outputItems = &made, .outputCapacity = 1};
		items::TransactionResult result {.structSize = items::TransactionResultSize};
		return g_items->executeTransaction(g_context, &transaction, &result);
	}, [&]() noexcept { return stash_affinity::CutToCube(player, item, had, take); });  // a misread count or a host's stash input
	plog::Info("cube take: %08x x%d: %d to the Cube, %d stay (result %u)", item.code, had, take,
	           *status == items::Result::Success ? had - take : had, static_cast<uint32_t>(*status));
	return true;
}

namespace {

void SoundOnUi(int id) noexcept {
	// D2R's sound player belongs on the UI thread, not this authoritative game update
	g_threads->runOnUiThread(g_context, [](const D2RL::PluginContext*, void* sound) noexcept { PlayUi(static_cast<int>(reinterpret_cast<intptr_t>(sound))); },
	                         reinterpret_cast<void*>(static_cast<intptr_t>(id)));
}

void Run(const Job& job, const binds::Request* guest = nullptr) noexcept {
	if (job.empty) {
		if (cube_clicks::Empty(job.player, job.runtimeId, job.container) > 0 && job.sound > 0) SoundOnUi(job.sound);
		return;
	}
	if (job.act == Act::Identify) {
		if (identify::Run(job.player, job.runtimeId, job.code)) SoundOnUi(job.sound);
		return;
	}
	Find find {job.code, job.runtimeId};
	if (!Look(job.player, items::ContainerBit(job.container), &find)) {
		if (!guest) plog::Info("hotkeys: %s failed: item not found", ActName[static_cast<int>(job.act)]);
		return;
	}
	if (guest) {
		// The host's panel and guest's selected tab cannot prove access to stored items.
		D2RL::ItemHandle held {};
		const int bottom = binds::BottomRow(find.info);
		if (!binds::Matches(*guest, find.info) || bottom < 0 ||
		    g_inventory->getCursorItem(g_context, job.player, &held) != D2RL::Inventory::Result::NotFound ||
		    !pd2::cube_owner::Owned(g_context, g_inventory, job.player) ||
		    (job.container == items::ItemContainer::Inventory && !inventory_lock::GuestMoveAllowed(job.player, find.info.runtimeId, bottom))) return;
	}
	items::ExistingItemOperation ops[1] {};
	bool done = false;  // CubeSplit (#2899) or item_moves::Deposit ran the move, with this result
	items::Result direct = items::Result::Success;
	bool wasHomed = false;
	if (job.act == Act::Drop) {
		if (find.info.y >= d2r::CharmFirstRow && find.info.container == items::ItemContainer::Inventory && inventory_lock::IsLocked() &&
		    !item_moves::MayDropLocked(find.info)) {
			if (item_moves::MayLog()) plog::Info("hotkeys: drop refused: inventory lock, charm row %d", find.info.y + 1);
			return;
		}
		ops[0].structSize = items::ExistingItemOperationSize;
		ops[0].kind = items::ExistingItemOperationKind::Place;  // one step to the ground at the player's feet, without the cursor
		ops[0].item = find.found;
		ops[0].place = {.structSize = items::ItemPlaceSize, .container = items::ItemContainer::Ground, .placement = items::Placement::Automatic};
	} else {
		if (job.act == Act::Cube && find.info.code == items::MakeItemCode('b', 'o', 'x', ' ')) return;  // the Horadric Cube never goes into itself
		const items::ItemContainer from = job.container;
		// the padlock (#1727) also keeps charms in the charm rows put: this move never reaches the hooked message dispatch
		if (!guest && from == items::ItemContainer::Inventory && inventory_lock::HoldsHostItem(find.info.runtimeId, find.info.y)) {
			plog::Info("hotkeys: %s refused: inventory lock, charm row %d", ActName[static_cast<int>(job.act)], find.info.y + 1);
			return;
		}
		const items::ItemContainer to = job.act == Act::Cube ? (from == items::ItemContainer::Cube ? items::ItemContainer::Inventory : items::ItemContainer::Cube)
		                                                     : (from == items::ItemContainer::Inventory ? items::ItemContainer::PersonalStash : items::ItemContainer::Inventory);
		// #1792: nothing is sent into a Cube the player does not own
		if (to == items::ItemContainer::Cube && !pd2::cube_owner::Owned(g_context, g_inventory, job.player)) {
			if (item_moves::MayLog()) plog::Info("hotkeys: Cube refused: no Horadric Cube");
			return;
		}
		done = to == items::ItemContainer::Cube && CubeSplit(job.player, find.info, &direct);
		ops[0].structSize = items::ExistingItemOperationSize;
		ops[0].kind = items::ExistingItemOperationKind::Move;
		ops[0].item = find.found;
		ops[0].move.destination = {.structSize = items::ItemDestinationSize, .container = to, .placement = items::Placement::Automatic};
		// stash affinity (#1724): a map, map currency or bossing item goes to its home tab, as a quick-move does; Automatic on that page
		// puts it down anywhere there and the affinity watch then sets its cell
		const auto home = pd2::affinity::HomeOf(find.info.code);
		if (job.act == Act::Stash && from == items::ItemContainer::Inventory && pd2::affinity::Normal(find.info.code)!=pd2::affinity::Code("rtmf") && home.category != pd2::affinity::Category::None) {
			ops[0].move.destination.container = items::ItemContainer::SharedStash;
			// #1773: a map of the base the Maps tab shows goes to the Maps page, as a quick-move from that tab does; on its storage
			// row it was home already, so the watch left it off the Maps view until a tier switch swapped it in
			ops[0].move.destination.sharedStashPage = ToMapsPage(home.category, find.info.code, stash_affinity::WantedBase()) ? pd2::affinity::MapsPage : home.page;
			wasHomed = true;
		} else if (job.act == Act::Stash && from == items::ItemContainer::Inventory && item_moves::TabItem(find.found)) {
			// #1774: a Gems, Materials or Runes item goes to its tab cell; a full cell refuses it and it stays put
			const int32_t units = pd2::affinity::CubeCount(find.info.quantity, stash_affinity::StackCount(find.found), false);
			direct = item_moves::Deposit(job.player, find.info, units > 1 ? units : 1);
			done = direct != items::Result::Unavailable;  // no such tab: the personal stash
		}
	}
	const items::ExistingItemTransaction transaction {
		.structSize = items::ExistingItemTransactionSize, .player = job.player, .operationCount = 1, .operations = ops};
	items::ExistingItemTransactionResult result {.structSize = items::ExistingItemTransactionResultSize};
	items::Result status = done ? direct : g_items->executeExistingItemTransaction(g_context, &transaction, &result);
	if (wasHomed && status != items::Result::Success) {  // its page is full or missing (add_shared_tabs): the personal stash; the watch then fails to route it there and sends it back to the inventory, as a quick-move ends
		ops[0].move.destination.container = items::ItemContainer::PersonalStash;
		ops[0].move.destination.sharedStashPage = 0;
		status = g_items->executeExistingItemTransaction(g_context, &transaction, &result);
	}
	if (status != items::Result::Success && item_moves::MayLog()) {
		plog::Warn("hotkeys: %s failed (%u)", ActName[static_cast<int>(job.act)], static_cast<uint32_t>(status));
	}
	if (item_moves::MayLog()) {
		plog::Info("item move: %s %.4s id %u from container %u%s: result %u", ActName[static_cast<int>(job.act)], reinterpret_cast<const char*>(&job.code),
		           job.runtimeId, static_cast<unsigned>(job.container), guest ? " for a guest" : "", static_cast<uint32_t>(status));
	}
	if (status == items::Result::Success && job.sound > 0 && !(wasHomed && map_slots::index(job.code))) {
		SoundOnUi(job.sound);
	}
}

void GameThreadJob(const D2RL::PluginContext*, void*) noexcept {
	const Job job = g_job;
	g_busy = false;
	Run(job);
}

// The SDK discards a job still queued when the game ends (#3824): g_busy left set would swallow every later bind
void GameLeft(const D2RL::PluginContext*, const D2RL::Lifecycle::GameplayEvent*, void*) noexcept {
	g_busy = false;
}

constexpr uint32_t Ours = items::ContainerBit(items::ItemContainer::Inventory) | items::ContainerBit(items::ItemContainer::Cube) |
                          items::ContainerBit(items::ItemContainer::PersonalStash) | items::ContainerBit(items::ItemContainer::SharedStash) |
                          items::ContainerBit(items::ItemContainer::CustomPage);

// UI thread. True when the job was queued, or swallowed because one is still waiting.
auto QueueJob(const Job& job) noexcept -> bool {
	if (g_busy.exchange(true)) return true;
	g_job = job;
	if (g_threads->runOnGameThread(g_context, GameThreadJob, nullptr) != D2RL::Threads::Result::Success) {
		g_busy = false;
		return false;
	}
	return true;
}

// UI thread. True when the action was queued or deliberately swallowed (the caller then drops D2R's own click).
auto Queue(Act act, D2RL::PlayerHandle player, const items::ItemInfo& info, int sound, bool quick = false) noexcept -> bool {
	// Equipment, belt and the like are not ours: let D2R act
	if ((items::ContainerBit(info.container) & Ours) == 0) return false;
	if (act == Act::Identify && (info.stateFlags & items::ItemStateIdentified) != 0) return false;  // nothing to identify
	if (!quick && SendGuestTransfer(act, info)) {
		// a guest's host runs the move with no sound of its own; the guest checked the source, so sound the request (#2130)
		PlayUi(sound);
		return true;
	}
	return QueueJob({act, player, info.code, info.runtimeId, info.container, sound});
}

// UI thread, Shift + right click on the Cube. The click is ours whatever comes of it: D2R's own would act on the Cube.
void EmptyClick(D2RL::PlayerHandle player, const items::ItemInfo& cube) noexcept {
	if (!cube_clicks::CanEmpty(player)) return;  // empty, or nothing in it fits
	const int sound = ItemSound(cube.runtimeId);
	if (!item_moves::Guest()) QueueJob({.act = Act::Cube, .player = player, .code = cube.code, .runtimeId = cube.runtimeId, .container = cube.container, .sound = sound, .empty = true});
	else if (!item_moves::Busy() && binds::SendEmpty(cube)) PlayUi(sound);  // as SendGuestTransfer: the host plays no sound
}

// ---- left click ----
bool g_gridClicks = false;  // the input listener is up, so the Cube bind on the left button comes through GridClick
auto PanelOpen(int id) noexcept -> bool;
constexpr int PanelStash = 0x18, PanelCube = 0x19;
auto __cdecl OnActivate(const D2RL::PluginContext*, const D2RL::ItemInteractions::ItemInteractionEvent* event, void*) noexcept
	-> D2RL::ItemInteractions::Decision {
	using D2RL::ItemInteractions::Decision;
	if (event->inputSource != D2RL::ItemInteractions::InputSource::KeyboardMouse) return Decision::Continue;
	if (shard::Armed()) {  // pd2rX: a right-clicked Worldstone Shard waits for the item to corrupt
		items::ItemInfo target {.structSize = items::ItemInfoSize};
		if (g_items->getItemInfo(g_context, event->item, &target) == items::Result::Success && shard::LeftClick(target, event->modifiers)) return Decision::Consume;
	}
	// #2115: D2R's Ctrl+click quick-move does nothing for a map or bossing item while a Gems/Materials/Runes tab is up (no grid to
	// land in), so the affinity watch never saw it move. With the stash up and no real Cube (panel 0x19 reads shut on the stack tabs), send it home as the stash bind does.
	// #2619: a stash bind on the left button needs the stash open too, as on the right
	const auto [act, quick] = pd2::hotkey_gate::LeftAct(Match(event->modifiers, false), event->modifiers == ModifierBit(Modifier::Control),
	                                                    event->container == items::ItemContainer::Inventory, g_binds[static_cast<int>(Act::Stash)].on,
	                                                    PanelOpen(PanelStash), PanelOpen(PanelCube));
	if (act < 0 || (g_gridClicks && act == static_cast<int>(Act::Cube))) return Decision::Continue;
	items::ItemInfo info {.structSize = items::ItemInfoSize};
	D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
	if (g_items->getItemInfo(g_context, event->item, &info) != items::Result::Success) return Decision::Continue;
	if (act == static_cast<int>(Act::Cube) && cube_clicks::BeltTakes(info, event->modifiers, false, cube_clicks::BeltLoaded())) return Decision::Continue;
	if (quick && pd2::affinity::Normal(info.code)==pd2::affinity::Code("rtmf")) return Decision::Continue;
	if (quick && pd2::affinity::HomeOf(info.code).category == pd2::affinity::Category::None) return Decision::Continue;
	// Joined clients cannot queue #2115 on a local game thread. Only consume a reserved Ctrl-click
	// once the host transport accepts it. Other tabs and all explicit binds keep their existing path.
	if (quick && stash_affinity::SendGuestDeposit(info.runtimeId, info.code, info.x, info.y)) return Decision::Consume;
	if (g_inventory->getLocalPlayer(g_context, &player) != D2RL::Inventory::Result::Success) return Decision::Continue;
	if (act == static_cast<int>(Act::Identify) && !identify::HasSource(player)) return Decision::Continue;
	if (!Queue(static_cast<Act>(act), player, info, act == static_cast<int>(Act::Identify) ? SoundIdentify : ItemSound(info.runtimeId), quick)) return Decision::Continue;
	return Decision::Consume;
}

// ---- right click ----
// D2R's own key and panel reads: Ui() hands both to binds/shard_corrupt.cpp, which takes D2R's panel numbers
using KeyFn = int (*)(int) noexcept;  // D2R's "is this virtual key down" wrapper (93847 0x120a100)
KeyFn g_key = nullptr;
using PanelFn = uint8_t (*)(int) noexcept;  // D2R's "is panel N open" (93847 0xce500)
PanelFn g_panel = nullptr;
// panel ids, read in game: inventory 1, stash 24 (0x18), Cube 25 (0x19), vendor panels 0x16, 0xd, 0xb
constexpr int PanelInventory = 1;
auto PanelOpen(int id) noexcept -> bool { return g_panel != nullptr && g_panel(id) != 0; }
}  // namespace

auto StashPanelsOpen() noexcept -> bool {
	return PanelOpen(PanelStash) && PanelOpen(PanelInventory) && !PanelOpen(0xb) && !PanelOpen(0x16) && !PanelOpen(0xd);
}

namespace {

// The ordinary tab the stash shows: true with its container and page. The Gems, Maps and other views are not ordinary.
bool ShownTab(items::ItemContainer* container, uint32_t* page) noexcept {
	*container = items::ItemContainer::PersonalStash;
	*page = 0;
	if (stash_tabs::OrdinaryView(false, 0) != 0) return true;
	*container = items::ItemContainer::SharedStash;
	for (; *page < pd2::affinity::FirstReservedPage; ++*page) {
		if (stash_tabs::OrdinaryView(true, *page) != 0) return true;
	}
	return false;
}

// UI thread, a joined client's stash bind. The client checks the destination first, so a full one sends nothing.
void GuestStash(D2RL::PlayerHandle player, const items::ItemInfo& item) noexcept {
	if (!StashPanelsOpen()) return;
	auto to = items::ItemContainer::Inventory;
	uint32_t page = 0;
	if (item.container == items::ItemContainer::Inventory) {
		if (item_moves::TabItem(item.handle)) to = items::ItemContainer::AdvancedStash;
		else if (!guest_stash::Ordinary(item.container, item.code, stash_affinity::ViewPage()) || !ShownTab(&to, &page)) return;
	} else if (!guest_stash::Ordinary(item.container, item.code, stash_affinity::ViewPage())) {
		return;
	}
	item_moves::Start(item, to, page);
}

}  // namespace

auto GridClick(const items::ItemInfo* item, uint32_t mods, bool right) noexcept -> bool {
	if (!right && (item == nullptr || !IsCubeLeft(mods))) return false;
	if (item != nullptr && Match(mods, right) == static_cast<int>(Act::Cube) && cube_clicks::BeltTakes(*item, mods, right, cube_clicks::BeltLoaded())) return false;
	if (mods == 0 && (item == nullptr || item->container != items::ItemContainer::Cube)) {
		// pd2rX: a bare right click on a Worldstone Shard arms it
		if (shard::RightClick(item != nullptr ? item->runtimeId : 0)) return true;
	} else {
		shard::PutAway();
	}
	const int act = mods == 0 ? -1 : Match(mods, right);
	const bool empties = item != nullptr && cube_clicks::IsEmptyClick(mods, right) && cube_clicks::IsCube(*item);
	D2RL::PlayerHandle player = D2RL::InvalidPlayerHandle;
	D2RL::ItemHandle cursor = D2RL::InvalidItemHandle;
	// Only with an empty cursor and an item under the mouse; any doubt is D2R's own click
	if ((act < 0 && !empties) || item == nullptr || (items::ContainerBit(item->container) & Ours) == 0 ||
	    g_inventory->getLocalPlayer(g_context, &player) != D2RL::Inventory::Result::Success ||
	    g_inventory->getCursorItem(g_context, player, &cursor) != D2RL::Inventory::Result::NotFound) return false;
	if (empties) {  // before the stash bind, which has the same click by default: with the stash open or shut
		EmptyClick(player, *item);
		return true;
	}
	const Act what = static_cast<Act>(act);
	// a stash move needs the stash panel open (no remote stash), else the click is D2R's (#2619); a Cube move works with the Cube shut and any panel up
	if (!pd2::hotkey_gate::Runs(what, PanelOpen(PanelStash))) return false;
	if (what == Act::Identify) {
		// ours on every item: D2R's own Ctrl + right click would drop an identified one, or one with nothing to identify it
		if (identify::Target(*item) && identify::HasSource(player)) Queue(what, player, *item, SoundIdentify);
		return true;
	}
	const bool backpack = item->container == items::ItemContainer::Inventory;
	if (what == Act::Drop && !backpack && item->container != items::ItemContainer::Cube) return true;  // only the player's own inventory or Cube
	if (backpack && item->y >= d2r::CharmFirstRow && inventory_lock::IsLocked() &&
	    !item_moves::MayDropLocked(*item)) {
		if (item_moves::MayLog()) plog::Info("hotkeys: %s refused: inventory lock, charm row %d", ActName[act], item->y + 1);
		return true;
	}
	if (!item_moves::Guest()) {
		return Queue(what, player, *item, what == Act::Drop ? 0 : ItemSound(item->runtimeId));
	}
	// A guest's request is still open: its item may be on the way, so a second click does nothing.
	if (item_moves::Busy()) return true;
	if (what == Act::Drop) {
		item_moves::Drop(*item);
		return true;
	}
	if (what == Act::Cube && (item->container == binds::C::PersonalStash || item->container == binds::C::SharedStash)) {
		if (binds::CanStage(*item) && pd2::cube_owner::Owned(g_context, g_inventory, player)) item_moves::Start(*item, items::ItemContainer::Cube);
		return true;
	}
	// The host moves reserved items and backpack to Cube in one step (its plugin channels); the rest are requests.
	if (Queue(what, player, *item, ItemSound(item->runtimeId))) return true;
	if (what == Act::Stash) GuestStash(player, *item);
	return what == Act::Stash || what == Act::Cube;
}

void DropSound(uint32_t runtimeId) noexcept { PlayUi(ItemSound(runtimeId)); }

void binds::Execute(D2RL::PlayerHandle player, const binds::Request& request) noexcept {
	if (binds::Valid(request)) Run({Act::Cube, player, request.code, request.id, request.from, 0}, &request);
}

void binds::ExecuteIdentify(D2RL::PlayerHandle player, const binds::Request& request) noexcept {
	identify::Run(player, request.id, request.code);
}

void binds::ExecuteEmpty(D2RL::PlayerHandle player, const binds::Request& request) noexcept {
	D2RL::ItemHandle held {};
	if (!binds::ValidEmpty(request) || g_inventory->getCursorItem(g_context, player, &held) != D2RL::Inventory::Result::NotFound) return;
	Run({.act = Act::Cube, .player = player, .code = request.code, .runtimeId = request.id, .container = request.from, .sound = 0, .empty = true});
}

void binds::ExecuteUpgrade(D2RL::PlayerHandle player, const binds::Request& request) noexcept {
	if (binds::ValidUpgrade(request)) stash_upgrade::Run(player, request.id);
}

auto SendGuestTransfer(Act act, const items::ItemInfo& item) noexcept -> bool {
	if (act == Act::Cube) return binds::Send(item);
	if (act == Act::Identify) return binds::SendIdentify(item);
	return act == Act::Stash && item.container == items::ItemContainer::Inventory &&
	       pd2::affinity::HomeOf(item.code).category != pd2::affinity::Category::None &&
	       stash_affinity::SendGuestDeposit(item.runtimeId, item.code, item.x, item.y);
}

void Install(const D2RL::PluginContext* context, char* report, size_t size) noexcept {
	g_context = context;
	const D2RL::ItemInteractionService* interactions = nullptr;
	if (context->QueryService(&interactions) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasItemInteractionServiceField(interactions, D2RL::ItemInteractionServiceRequiredSize) ||
	    context->QueryService(&g_items) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasItemServiceField(g_items, D2RL::ItemServiceSplitStackFieldEnd) ||
	    context->QueryService(&g_threads) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasThreadServiceField(g_threads, D2RL::ThreadServiceRequiredSize) ||
	    context->QueryService(&g_inventory) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasInventoryServiceField(g_inventory, D2RL::InventoryServiceRequiredSize)) {
		std::snprintf(report, size, "FAILED (an item, item interaction, inventory or thread service is missing)");
		return;
	}
	if (context->QueryService(&g_rules) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasGameRuleServiceField(g_rules, D2RL::GameRuleServiceRequiredSize)) {
		g_rules = nullptr;
	}
	namespace life = D2RL::Lifecycle;
	const D2RL::LifecycleService* lifecycle = nullptr;
	const life::GameplayEventListener left {.structSize = life::GameplayEventListenerSize,
	    .kind = life::GameplayEventKind::GameLeft, .callback = GameLeft};
	life::ListenerHandle leftHandle {};
	if (context->QueryService(&lifecycle) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasLifecycleServiceField(lifecycle, D2RL::LifecycleServiceRequiredSize) ||
	    lifecycle->registerGameplayEventListener(context, &left, &leftHandle) != life::Result::Success) {
		std::snprintf(report, size, "FAILED (no game leave listener)");
		return;
	}
	LoadConfig(context->pluginConfigPath);
	const bool identifies = identify::Install(context);
	if (!identifies) plog::Warn("hotkeys: identify is off (an SDK service or D2R's identify call is missing)");
	uint32_t mask = D2RL::ItemInteractions::DefaultContainerMask;
	if (D2RL::HasItemInteractionServiceField(interactions, D2RL::ItemInteractionServiceSupportedContainerMaskFieldEnd)) {
		mask |= interactions->supportedContainerMask & items::ContainerBit(items::ItemContainer::SharedStash);
	}
	const D2RL::ItemInteractions::ItemInteractionListener listener {
		.structSize = D2RL::ItemInteractions::ItemInteractionListenerSize, .priority = 50, .callback = OnActivate, .containerMask = mask};
	D2RL::ItemInteractions::ListenerHandle handle = D2RL::ItemInteractions::InvalidHandle;
	if (interactions->registerListener(context, &listener, &handle) != D2RL::ItemInteractions::Result::Success) {
		std::snprintf(report, size, "FAILED (no item interaction listener)");
		return;
	}
	if (!binds::Install(context, g_threads)) plog::Warn("hotkeys: guest Cube transfers unavailable");
	uint64_t key = 0;
	if (sigscan::ScanUnique(context->exeBase, "48 83 ec 28 ff 15 ?? ?? ?? ?? c1 e8 0f", 0, &key) == 1) g_key = reinterpret_cast<KeyFn>(context->exeBase + key);
	if (context->QueryService(&g_sounds) != D2RL::ServiceQueryResult::Success) g_sounds = nullptr;
	uint64_t panel = 0;
	if (sigscan::ScanUnique(context->exeBase, "48 63 c1 48 8d 0d ?? ?? ?? ?? 0f b6 04 08 c3 cc 48 8b c4 48 89 50 10 4c 89 40 18", 0, &panel) == 1) g_panel = reinterpret_cast<PanelFn>(context->exeBase + panel);
	uint64_t at = 0;
	if (sigscan::ScanUnique(context->exeBase, "48 89 5c 24 08 48 89 74 24 10 57 48 83 ec 20 48 8b f9 33 db e8 ?? ?? ?? ?? 41 b8 9b 02 00 00", 0, &at) == 1) g_itemSound = reinterpret_cast<ItemSoundFn>(context->exeBase + at);
	if (g_sounds == nullptr || g_itemSound == nullptr) plog::Warn("hotkeys: item sounds are off (no sound service, or the signature was not found)");
	// last: the listener can call GridClick as soon as it is registered
	const bool right = item_moves::Install(context);
	g_gridClicks = right;
	if (!right) plog::Warn("hotkeys: right-click binds, stack tab clicks and guest moves are off (an SDK 0.6.0 service is missing)");
	if (const Bind& cube = g_binds[static_cast<int>(Act::Cube)]; right && !cube_clicks::Install(context, g_inventory, g_items, {cube.mods, cube.right, cube.on, Chord(cube)})) {
		plog::Warn("hotkeys: the tooltip's Cube lines are off (no tooltip service)");
	}
	if (right && !stash_upgrade::Install(context, g_inventory, g_items)) plog::Warn("hotkeys: stash tab upgrades are off (an SDK 0.6.0 service is missing)");
	const Bind& bind = g_binds[static_cast<int>(Act::Identify)];
	if (identifies && bind.on && (right || !bind.right)) {
		// D2R's drop line names Ctrl + right click, so it goes only when that click is ours and does not drop
		const int ctrlRight = Match(ModifierBit(Modifier::Control), true);
		if (!identify::ShowHint(context, Chord(bind), right && ctrlRight >= 0 && ctrlRight != static_cast<int>(Act::Drop))) {
			plog::Warn("hotkeys: the tooltip's identify line is off, or its drop line stays (no tooltip or string service)");
		}
	}
	std::snprintf(report, size, "inventory hotkeys: %s (core-ui-hotkeys.toml)%s", BindText().c_str(),
	              right ? "" : "; right-click binds off");
}

auto Ui() noexcept -> GridUi { return {g_panel, g_key, PlayUi}; }

auto IsStashRight(uint32_t mods) noexcept -> bool { return mods != 0 && Match(mods, true) == static_cast<int>(Act::Stash); }

auto IsCubeLeft(uint32_t mods) noexcept -> bool { return mods != 0 && Match(mods, false) == static_cast<int>(Act::Cube); }

auto StashBindIsShiftRight() noexcept -> bool {
	const Bind& b = g_binds[static_cast<int>(Act::Stash)];
	return b.on && b.right && b.mods == ModifierBit(Modifier::Shift);
}

// Only the confirmed move plays a sound, after affinity has accepted it.
void MapSound(int id) noexcept {
    static constexpr int sounds[]{235,243,243,243,243,243,243,243,243,243,243,243,243,243,243,243,243,243,243,243,243,243,243,243,243,243,243,243,243,243,243,243,243,243,243,243,243,243,243,243,243,205,205,205,205,205,205,205,205,205,205,205,205,205,205,240,233,233,233,233,233,233,233,214,233,205,240,240,232,237,240,232,217,232,240,217,217,233,217,237,205};
    static_assert(std::size(sounds) == map_slots::last + 1);
    if(!g_threads || !g_sounds || id<0 || id>map_slots::last) return;
    g_threads->runOnUiThread(g_context,[](const D2RL::PluginContext*,void* value) noexcept {
        stash_tabs::PresentMapMove();
        PlayUi(static_cast<int>(reinterpret_cast<intptr_t>(value)));
    },reinterpret_cast<void*>(static_cast<intptr_t>(sounds[id])));
}
}  // namespace hotkeys

namespace {

// Inventory hotkeys: Ctrl and Shift + right click identify and stash, Ctrl + Shift + left click moves to the Cube;
// configurable (#1567)
parts::PartReg g_part(30, "hotkeys", false, hotkeys::Install);
parts::CountersReg g_counters(35, [](char* out, size_t size) noexcept { std::snprintf(out, size, "hotkeys: %u item sounds played", hotkeys::g_played.load()); });

}  // namespace
