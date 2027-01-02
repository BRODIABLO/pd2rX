// What a take from the Maps tab moves (plugin/common/map_watch.inc, BRODIABLO/Diablo#1709), with SDK doubles: a white stack
// gives one map per click, to the cursor or, for a quick take (Ctrl+click, Shift+right click on a grid cell), to the backpack.
#include "../core-ui/stash_affinity_parts/shared.h"
#include "map_slots.h"
#include "map_transfer.h"

#include <cstdio>
#include <cstring>

namespace hotkeys { void MapSound(int) noexcept {} }

namespace stash_affinity::detail {
#include "map_piece.inc"
#include "map_watch.inc"
}  // namespace stash_affinity::detail

namespace {
using namespace stash_affinity;
using namespace D2RL;
using Inv = Inventory::Result;
using Result = Items::Result;
constexpr PlayerHandle Player = 23;
constexpr ItemHandle Source = 7, Piece = 8;

struct Item {
	bool there;
	C at;
	int32_t count;
};
Item source, cut;
bool full, noPage, guest, paged;
SlotReply answer;
items::ItemInfo stack;
int failures = 0;

Item& Of(ItemHandle handle) { return handle == Source ? source : cut; }

auto Info(const PluginContext*, ItemHandle handle, items::ItemInfo* info) noexcept -> Result {
	*info = stack;
	info->handle = handle;
	info->runtimeId = static_cast<uint32_t>(handle);
	info->container = Of(handle).at;
	info->quantity = Of(handle).count;
	return Of(handle).there ? Result::Success : Result::Conflict;
}
auto Cursor(const PluginContext*, PlayerHandle, ItemHandle* item) noexcept -> Inv {
	*item = cut.there && cut.at == C::Cursor ? Piece : source.at == C::Cursor ? Source : InvalidItemHandle;
	return *item ? Inv::Success : Inv::NotFound;
}
auto Split(const PluginContext*, const items::SplitStackRequest* request, items::SplitStackResult* result) noexcept -> Result {
	if (source.at == C::SharedStash || source.count < 2 || request->quantity != 1) return Result::Conflict;
	--source.count;
	cut = {true, C::Cursor, 1};
	result->cursorItem = Piece;
	return Result::Success;
}
auto NativeEdit(const PluginContext*, ItemHandle, Items::NativeItemEditCallback, void*) noexcept -> Result { return Result::Success; }
auto CursorMove_(const PluginContext*, Inventory::PageRegistrationHandle, const Inventory::LocalPlayerPageMoveRequest* request) noexcept -> Inv {
	const bool down = request->kind == CursorMove::CursorToPage;
	if (noPage) return Inv::Conflict;
	for (auto* item : {&cut, &source}) {
		if (item->there && item->at == (down ? C::Cursor : C::CustomPage)) {
			item->at = down ? C::CustomPage : C::Cursor;
			return Inv::Success;
		}
	}
	return Inv::Conflict;
}

auto Take(uint32_t code, int count, bool quick, bool modified, items::Quality quality = items::Quality::Normal) noexcept -> SlotReply {
	stack = {.structSize = items::ItemInfoSize, .handle = Source, .code = code, .runtimeId = 7, .container = C::SharedStash,
	         .sharedStashPage = aff::HomeOf(code).page, .x = 0, .y = 0, .quality = quality};
	source = {true, C::SharedStash, count};
	cut = {};
	const int id = map_slots::index(code);
	if (id > 40) {
		stack.x = aff::HomeOf(code).column;
		stack.y = aff::HomeOf(code).row;
	}
	const int tier = id > 40 ? 0 : aff::BaseOf(code).tier;
	g_pass.reservedCount = 1;
	g_pass.reserved[0] = stack;
	SlotReply reply {.sequence = 1};
	const SlotUser who {guest ? &reply : nullptr, map_slots::viewPage(tier), tier, 0, modified, 7};
	RefreshSlots(Player, quick ? -id : id, who);
	return reply;
}

void Check(bool ok, const char* name) {
	std::printf("%s %s\n", ok ? "PASS" : "FAIL", name);
	if (!ok) ++failures;
}
}  // namespace

namespace stash_affinity {
void WithdrawGuest(D2RL::PlayerHandle, const GuestWithdrawal&) noexcept {}
}  // namespace stash_affinity

namespace stash_affinity::detail {
auto At(uint32_t, int32_t, int32_t) noexcept -> int32_t& {
	static int32_t cell = -1;
	return cell;
}
void Use(uint32_t, int32_t, int32_t, bool) noexcept {}
auto Quantity(ItemHandle handle) noexcept -> int32_t { return Of(handle).count; }
auto SetQuantity(PlayerHandle, ItemHandle handle, int32_t count) noexcept -> Result {
	Of(handle).count = count;
	return Result::Success;
}
auto Move(PlayerHandle, ItemHandle handle, const items::ItemDestination& to) noexcept -> Result {
	if (!Of(handle).there || (to.container == C::Inventory && full)) return Result::Conflict;
	Of(handle).at = to.container;
	paged = paged || to.container == C::CustomPage;
	return Result::Success;
}
auto MoveTo(PlayerHandle, items::ItemInfo&, uint32_t, int32_t, int32_t) noexcept -> Result { return Result::Conflict; }
auto ToStorage(PlayerHandle, items::ItemInfo&) noexcept -> Result { return Result::Conflict; }
auto Merge(PlayerHandle, items::ItemInfo&, items::ItemInfo&, bool, bool*) noexcept -> Result { return Result::Conflict; }
bool StackAllowed(const items::ItemInfo&, const items::ItemInfo&) noexcept { return false; }
void Withdraw(PlayerHandle, const Noted&) noexcept {}
void ResendCursor(PlayerHandle, uint32_t) noexcept {}
void CollectMapStats(const PluginContext*, D2RL::Native::Unit*, void*) noexcept {}
}  // namespace stash_affinity::detail

int main() {
	const InventoryService inventory {.executeLocalPlayerMove = CursorMove_, .getCursorItem = Cursor};
	const ItemService service {.getItemInfo = Info, .editNativeItem = NativeEdit, .splitStack = Split};
	g_inventory = &inventory;
	g_items = &service;
	map_transfer::service = &inventory;
	map_transfer::page = 1;
	const uint32_t map = aff::Code("m13");

	Take(map, 10, false, false);
	Check(source.at == C::SharedStash && source.count == 9 && cut.at == C::Cursor && cut.count == 1,
	      "a click on a white stack puts one map on the cursor");
	Take(map, 10, true, false);
	Check(source.at == C::SharedStash && source.count == 9 && cut.at == C::Inventory && cut.count == 1,
	      "a quick take from a white stack puts one map in the backpack");
	full = true;
	Take(map, 10, true, false);
	Check(source.at == C::SharedStash && source.count == 10 && !cut.there, "a full backpack takes nothing");
	full = false;
	noPage = true;
	Take(map, 10, true, false);
	Check(source.at == C::SharedStash && source.count == 9 && cut.at == C::Cursor, "a refused transfer leaves the one map on the cursor");
	noPage = false;
	Take(map, 1, true, false);
	Check(source.at == C::Inventory && !cut.there, "a quick take of a single map moves that item");
	Take(map, 10, false, true);
	Check(source.at == C::Cursor && source.count == 10 && !cut.there, "a modified click still takes the whole stack");
	Take(aff::Code(pd2::affinity::MapMaterials[0]) , 10, true, false);
	Check(source.at == C::Inventory && source.count == 10 && !cut.there, "a quick take of map materials still takes the stack");

	// single maps: the item itself goes to the backpack, for the host and a guest
	const struct {
		const char* code;
		items::Quality quality;
		const char* name;
	} singles[] {{"m13", items::Quality::Normal, "white"}, {"m13", items::Quality::Rare, "rare"}, {"m13", items::Quality::Magic, "magic"},
	             {"m30", items::Quality::Rare, "tier 4"}, {"m33", items::Quality::Unique, "unique"}};
	for (const bool remote : {false, true}) {
		guest = remote;
		for (const auto& one : singles) {
			const SlotReply reply = Take(aff::Code(one.code), 1, true, false, one.quality);
			char name[96];
			std::snprintf(name, sizeof name, "a quick take of a single %s map moves it to the backpack (%s)", one.name, remote ? "guest" : "host");
			Check(source.at == C::Inventory && source.count == 1 && !cut.there && (!remote || reply.result == SlotResult::Done), name);
		}
	}

	// a tall item never crosses the private page: its hand move is the client's own (BRODIABLO/Diablo#1712)
	guest = false;
	for (const char* code : {"lsvl", "llmr", "ubtm"}) {
		const bool tall = map_slots::tall(map_slots::index(aff::Code(code)));
		stack = {.structSize = items::ItemInfoSize, .handle = Source, .code = aff::Code(code), .runtimeId = 7, .container = C::SharedStash,
		         .sharedStashPage = aff::HomeOf(aff::Code(code)).page, .x = aff::HomeOf(aff::Code(code)).column,
		         .y = aff::HomeOf(aff::Code(code)).row, .quality = items::Quality::Normal};
		source = {true, C::SharedStash, 1};
		cut = {};
		answer = {};
		paged = false;
		g_pass.reservedCount = 1;
		g_pass.reserved[0] = stack;
		g_viewPage.store(aff::BossingPage);
		map_slots::activeTier.store(map_slots::materialsView);
		bool native = RunLocalSlot(Player, map_slots::index(stack.code), answer);
		char name[96];
		std::snprintf(name, sizeof name, "a click on %s %s", code, tall ? "asks for the native move" : "uses the private page");
		Check(tall ? native && !paged && source.at == C::SharedStash && answer.result == SlotResult::Take && answer.item == 7 && answer.y == stack.y
		           : !native && paged && source.at == C::Cursor, name);
		if (!tall) continue;
		source.at = C::Cursor;
		stack.container = C::Cursor;
		g_pass.reservedCount = 0;
		map_slots::clickCursor.store(7);
		native = RunLocalSlot(Player, map_slots::putOffset + map_slots::index(stack.code), answer);
		std::snprintf(name, sizeof name, "a put of %s asks for the native move to its cell", code);
		Check(native && !paged && source.at == C::Cursor && answer.result == SlotResult::Put && answer.x == aff::HomeOf(stack.code).column &&
		          answer.y == aff::HomeOf(stack.code).row, name);
		At(0, 0, 0) = 0;  // another item is in the cell
		native = RunLocalSlot(Player, map_slots::putOffset + map_slots::index(stack.code), answer);
		At(0, 0, 0) = -1;
		std::snprintf(name, sizeof name, "a full cell refuses the put of %s, which stays on the cursor", code);
		Check(native && !paged && source.at == C::Cursor && answer.result == SlotResult::Refused, name);
		map_slots::clickCursor.store(0);
		// one already waiting on the private page: the next click brings it to the cursor, as before
		source.at = C::CustomPage;
		map_transfer::recover.store(true);
		g_pass.reservedCount = 0;
		native = RunLocalSlot(Player, map_slots::index(stack.code), answer);
		std::snprintf(name, sizeof name, "a %s waiting on the transfer page is recovered to the cursor", code);
		Check(!native && source.at == C::Cursor && !map_transfer::recover.load(), name);
	}

	guest = true;
	const SlotReply quick = Take(map, 10, true, false);
	Check(source.at == C::SharedStash && source.count == 9 && cut.at == C::Cursor && quick.result == SlotResult::Bag &&
	          quick.item == 8 && quick.slot == 13 && quick.count == 9,
	      "a guest's quick take leaves one map on the cursor and names it for the backpack");
	const SlotReply hand = Take(map, 10, false, false);
	Check(source.count == 9 && cut.at == C::Cursor && hand.result == SlotResult::Done, "a guest's click is unchanged");
	full = true;
	const SlotReply refused = Take(map, 10, true, false);
	Check(source.at == C::SharedStash && source.count == 10 && !cut.there && refused.result == SlotResult::Refused,
	      "a guest with a full backpack gets nothing");
	return failures ? 1 : 0;
}
