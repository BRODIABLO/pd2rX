// #1423. A guest's move requests against a fake SDK: what follows each result, and that a move with an unknown outcome is never
// asked for again. Then the take from a tab: 50 at most (#2899), and carried stacks filled without changing the total.
#include "../core-ui/binds/item_moves.cpp"

#include <cstdio>
#include <vector>

namespace {
using namespace item_moves;
using D2RL::PluginContext;
items::ItemInfo g_now {};
bool g_known = true;
std::vector<inv::ItemMoveRequest> g_asked;
inv::Result g_accept = inv::Result::Success;
unsigned g_sounds {}, g_cancels {}, g_arrived {};
std::vector<items::ItemInfo> g_bag;
bool g_failDebit = false;
}  // namespace

bool controller_split::ModifierAndRbHeld() noexcept { return false; }
bool controller_split::RbAloneHeld() noexcept { return false; }
void inventory_lock::CancelStock() noexcept { ++g_cancels; }
bool inventory_lock::GuestStock(D2RL::PlayerHandle, uint32_t, uint32_t, uint32_t) noexcept { return true; }
bool hotkeys::StashBindIsShiftRight() noexcept { return true; }
bool hotkeys::RightClick(const items::ItemInfo*, uint32_t) noexcept { return false; }
void hotkeys::DropSound(uint32_t) noexcept { ++g_sounds; }

namespace {
static_assert(TabTake(255, 50) == 50 && TabTake(255, 200) == 50 && TabTake(7, 50) == 7 && TabTake(80, 5) == 5 && TabTake(0, 50) == 0);
static_assert(TopUp(20, 50) == 30 && TopUp(49, 5) == 1 && TopUp(50, 5) == 0 && TopUp(255, 5) == 0 && TopUp(3, 0) == 0);
static_assert(After(Step::Drop, Outcome::TimedOut, Where::Cursor) == Next::Stop);
static_assert(After(Step::PickUp, Outcome::Cancelled, Where::Cursor) == Next::Stop);
static_assert(After(Step::Return, Outcome::Refused, Where::Cursor) == Next::Stop);
static_assert(After(Step::PickUp, Outcome::Applied, Where::Source) == Next::Stop);
static_assert(After(Step::Single, Outcome::Refused, Where::Lost) == Next::Stop);

items::ItemInfo Cap() {
	return {.handle = 17, .code = items::MakeItemCode('c', 'a', 'p', ' '), .runtimeId = 9, .container = Container::Inventory, .x = 2, .y = 1, .quantity = 1};
}

void Begin(items::ItemInfo item) {
	g_now = item;
	g_known = true;
	g_asked.clear();
	g_accept = inv::Result::Success;
	g_sounds = g_cancels = g_arrived = 0;
	g_move = {};
}

// The host's answer while the item is in container (Inventory: its old cell)
void Answer(Outcome outcome, Container container) {
	g_now.container = container;
	const inv::ItemMoveResult result {.structSize = inv::ItemMoveResultSize, .outcome = outcome,
	                                  .item = g_known ? D2RL::ItemHandle {17} : D2RL::InvalidItemHandle};
	g_asked.back().callback(nullptr, &result, g_asked.back().userData);
}

bool Home(const inv::ItemMoveRequest& request) {
	return request.target.container == Container::Inventory && request.target.placement == items::Placement::Exact && request.target.x == 2 && request.target.y == 1;
}

int Moves() {
	const auto stash = [] { Begin(Cap()); return Start(Cap(), Container::PersonalStash, 0, [](const items::ItemInfo&) noexcept { ++g_arrived; }); };
	if (!stash() || !Busy() || Start(Cap(), Container::Cube) || Drop(Cap()) || g_asked.size() != 1) return 1;
	Answer(Outcome::Applied, Container::PersonalStash);
	if (Busy() || g_asked.size() != 1 || g_sounds != 1 || g_arrived != 1) return 2;
	stash();
	Answer(Outcome::Refused, Container::Inventory);  // in place
	if (Busy() || g_asked.size() != 1 || g_sounds || g_arrived) return 3;
	stash();
	Answer(Outcome::Refused, Container::Cursor);  // the second command failed: back to its cell, once
	if (!Busy() || g_asked.size() != 2 || !Home(g_asked[1])) return 4;
	Answer(Outcome::Refused, Container::Cursor);
	if (Busy() || g_asked.size() != 2 || g_sounds || g_arrived) return 5;
	stash();
	g_known = false;  // gone
	Answer(Outcome::Refused, Container::PersonalStash);
	if (Busy() || g_asked.size() != 1 || g_arrived) return 6;
	for (const auto at : {Container::Inventory, Container::Cursor, Container::PersonalStash}) {
		for (const auto outcome : {Outcome::TimedOut, Outcome::Cancelled}) {
			stash();
			Answer(outcome, at);
			if (Busy() || g_asked.size() != 1 || g_arrived) return 7;
		}
	}
	Begin(Cap());
	g_accept = inv::Result::NoSpace;  // full: refused before anything is sent
	if (Start(Cap(), Container::PersonalStash) || Busy() || g_asked.size() != 1) return 8;
	return 0;
}

int Drops() {
	const auto pick = [] { Begin(Cap()); return Drop(Cap()) && g_asked[0].target.container == Container::Cursor; };
	if (!pick()) return 20;
	Answer(Outcome::Applied, Container::Cursor);
	if (!Busy() || g_asked.size() != 2 || g_asked[1].target.container != Container::Ground) return 21;
	Answer(Outcome::Refused, Container::Unknown);  // as measured: it is on the ground, reported as Refused
	if (Busy() || g_asked.size() != 2) return 22;
	pick();
	Answer(Outcome::Applied, Container::Cursor);
	Answer(Outcome::Refused, Container::Cursor);
	if (!Busy() || g_asked.size() != 3 || !Home(g_asked[2])) return 23;
	Answer(Outcome::Applied, Container::Inventory);
	if (Busy() || g_asked.size() != 3) return 24;
	pick();
	Answer(Outcome::Applied, Container::Cursor);
	Answer(Outcome::TimedOut, Container::Cursor);  // it may still land on the ground
	if (Busy() || g_asked.size() != 2) return 25;
	pick();
	Answer(Outcome::Refused, Container::Inventory);
	if (Busy() || g_asked.size() != 1) return 26;
	return 0;
}

int Total() {
	int sum = 0;
	for (const auto& item : g_bag) sum += item.quantity;
	return sum;
}

int Fills() {
	const auto stack = [](D2RL::ItemHandle handle, int32_t count) {
		return items::ItemInfo {.handle = handle, .classId = 640, .runtimeId = static_cast<uint32_t>(handle), .container = Container::Inventory, .quantity = count};
	};
	g_bag = {stack(1, 20), stack(2, 50), stack(3, 50)};
	FillCarried(1, 3);
	if (g_bag[0].quantity != 50 || g_bag[1].quantity != 50 || g_bag[2].quantity != 20) return 40;
	g_bag = {stack(1, 47), stack(2, 48), stack(3, 5)};
	FillCarried(1, 3);
	if (g_bag.size() != 2 || Total() != 100) return 41;
	g_bag = {stack(1, 20), stack(3, 50)};
	g_failDebit = true;
	FillCarried(1, 3);
	g_failDebit = false;
	return g_bag[0].quantity == 20 && g_bag[1].quantity == 50 ? 0 : 42;
}
}  // namespace

int main() {
	static D2RL::InventoryService inventory {};
	static D2RL::ItemService itemService {};
	inventory.requestItemMove = [](const PluginContext*, const inv::ItemMoveRequest* request, uint64_t* id) noexcept {
		g_asked.push_back(*request);
		*id = g_asked.size();
		return g_accept;
	};
	inventory.forEachInventoryItem = [](const PluginContext* context, D2RL::PlayerHandle, const inv::ItemFilter*, inv::ItemCallback visit, void* user) noexcept {
		for (const auto& item : g_bag) visit(context, &item, user);
		return inv::Result::Success;
	};
	itemService.getItemInfo = [](const PluginContext*, D2RL::ItemHandle handle, items::ItemInfo* out) noexcept {
		if (handle == 17) *out = g_now;
		for (const auto& item : g_bag) if (item.handle == handle) *out = item;
		return items::Result::Success;
	};
	itemService.editItem = [](const PluginContext*, D2RL::PlayerHandle, D2RL::ItemHandle handle, const items::ItemEdit* edit) noexcept {
		if (g_failDebit && handle == 3) return items::Result::Conflict;
		for (auto& item : g_bag) if (item.handle == handle) item.quantity = static_cast<int32_t>(edit->quantity);
		return items::Result::Success;
	};
	itemService.destroyItem = [](const PluginContext*, D2RL::PlayerHandle, D2RL::ItemHandle handle, items::SocketedItemPolicy) noexcept {
		std::erase_if(g_bag, [handle](const auto& item) { return item.handle == handle; });
		return items::Result::Success;
	};
	g_inventory = &inventory;
	g_items = &itemService;
	int failed = Moves();
	if (failed == 0) failed = Drops();
	if (failed == 0) failed = Fills();
	if (failed != 0) std::printf("item_moves_check: case %d failed\n", failed);
	return failed;
}
