// BRODIABLO/pd2rX#114. A TCP/IP guest's click on a Maps or Bossing slot, from its request to the move, against the real watch,
// slot rules and merge. One process plays both sides: messages wait in two queues until the test delivers them. Every case
// also counts all units in the world: none may be lost or made.
#define PD2RX_COMPENDIUM_MAP_UI 1
#include "../core-ui/stash_affinity_parts/cells.cpp"
#include "../core-ui/stash_affinity_parts/stacking.cpp"
#include "../core-ui/stash_affinity_parts/routing.cpp"
#include "../core-ui/stash_affinity_parts/watch.cpp"
#include "../core-ui/stash_affinity_parts/deposit_all.cpp"
#include "../core-ui/stash_affinity_parts/withdrawal.cpp"
#include "../core-ui/stash_affinity_parts/guest_slots.cpp"

#include <deque>
#include <map>
#include <vector>

namespace {
using namespace stash_affinity;
using namespace D2RL;
using Result = Items::Result;
constexpr PlayerHandle Guest = 21, Host = 1;
constexpr net::PeerHandle PeerId = 11;

struct Item {
	items::ItemInfo info;
	int32_t units;
};
std::map<ItemHandle, Item> world;
ItemHandle nextItem = 1;
bool bagFull = false, wrongPlayer = false, moveBusy = false, cursorLate = false, uiHeld = false, uiGone = false;
std::vector<std::pair<D2RL::Threads::Callback, void*>> uiQueue;
int failures = 0, sounds = 0;
struct Packet {
	uint16_t id;
	std::vector<uint8_t> data;
};
std::deque<Packet> toHost, toGuest;
struct Native {
	items::ItemInfo item;
	items::ItemPlace to;
};
std::vector<Native> asked;
item_moves::Arrived arrived = nullptr;

void Check(bool ok, const char* name) {
	std::printf("%s %s\n", ok ? "PASS" : "FAIL", name);
	if (!ok) ++failures;
}

auto Add(uint32_t code, int32_t units, C where, uint32_t page = UINT32_MAX, int32_t x = 0, int32_t y = 0) -> ItemHandle {
	const auto handle = nextItem++;
	world[handle] = {{.structSize = items::ItemInfoSize, .handle = handle, .code = code, .runtimeId = static_cast<uint32_t>(handle),
	                  .container = where, .sharedStashPage = page, .x = x, .y = y, .quality = items::Quality::Normal, .quantity = 1}, units};
	return handle;
}
auto Home(uint32_t code, int32_t units) -> ItemHandle {
	const auto cell = aff::HomeOf(code);
	return Add(code, units, C::SharedStash, cell.page, cell.column < 0 ? 0 : cell.column, cell.row);
}
int32_t Total() {
	int32_t sum = 0;
	for (const auto& [handle, item] : world) sum += item.units;
	return sum;
}
auto Cursor() -> ItemHandle {
	for (const auto& [handle, item] : world) if (item.info.container == C::Cursor) return handle;
	return 0;
}
int32_t UnitsIn(ItemHandle handle) { return world.count(handle) ? world[handle].units : 0; }
C At(ItemHandle handle) { return world.count(handle) ? world[handle].info.container : C::Unknown; }

void DeliverHost() {
	while (!toHost.empty()) {
		const auto packet = toHost.front();
		toHost.pop_front();
		OnHostMessage(nullptr, 1, PeerId, packet.id, packet.data.data(), static_cast<uint32_t>(packet.data.size()), nullptr);
	}
}
void DeliverGuest() {
	while (!toGuest.empty()) {
		const auto packet = toGuest.front();
		toGuest.pop_front();
		OnClientMessage(nullptr, 1, packet.id, packet.data.data(), static_cast<uint32_t>(packet.data.size()), nullptr);
	}
}
void Tick() {
	DeliverHost();
	++g_updates;
	if (g_updates % TidyEvery == 0) ++g_updates;
	UpdatePeers(Host);
}
void Settle() {
	Tick();
	Tick();
	DeliverGuest();
}

// The server's half of the native move, with the command wrapper's refusal in front (inventory_lock.cpp, GuestDrop).
bool RunNative() {
	if (asked.size() != 1) return false;
	const auto move = asked[0];
	asked.clear();
	auto it = world.find(move.item.handle);
	if (it == world.end() || it->second.info.container != move.item.container) return false;
	auto& info = it->second.info;
	if (move.to.container == C::Inventory) {
		if (bagFull) return false;
		info.container = C::Inventory;
	} else if (move.to.container == C::Cursor) {
		if (Cursor()) return false;
		info.container = C::Cursor;
		info.sharedStashPage = UINT32_MAX;
	} else {
		// The wrapper skips the local player (inventory_lock.cpp, `!local`).
		if (g_remoteGuest && (move.to.page == aff::MapsPage || move.to.page == aff::BossingPage) &&
		    RefuseGuestPut(Guest, info.runtimeId, move.to.page, move.to.y << 16 | move.to.x)) return false;
		for (const auto& [handle, other] : world) {
			if (other.info.container == C::SharedStash && other.info.sharedStashPage == move.to.page &&
			    other.info.x == static_cast<int32_t>(move.to.x) && other.info.y == static_cast<int32_t>(move.to.y)) return false;
		}
		info.container = C::SharedStash;
		info.sharedStashPage = move.to.page;
		info.x = static_cast<int32_t>(move.to.x);
		info.y = static_cast<int32_t>(move.to.y);
	}
	arrived(info);
	return true;
}

// The guest opens the slot page of tier with these items in the world, and has its counts.
void Open(int tier) {
	g_viewPage = map_slots::viewPage(tier);
	map_slots::activeTier = tier;
	SendTabOpen(true);
	Settle();
}
void Fresh() {
	world.clear();
	asked.clear();
	toHost.clear();
	toGuest.clear();
	bagFull = moveBusy = cursorLate = false;
	sounds = 0;
	g_asked = {};
	map_slots::busy = false;
}
void Rejoin() {
	net::ConnectionEvent gone {};
	gone.state = net::ConnectionState::Disconnected;
	gone.peer = PeerId;
	OnConnection(nullptr, &gone, nullptr);
	ResetGuestSlots();
	g_connected = true;
}
bool Click(int action, bool modified = false, ItemHandle item = 0) {
	uint32_t held = Cursor() ? world[Cursor()].info.runtimeId : 0;
	return AskSlot(action, held, false, modified, static_cast<uint32_t>(item));
}
// The local player's click on a tall slot, up to the game thread's run: what QueueMapClick does, then RunMapClick. The UI
// thread's answer waits in uiQueue.
bool LocalClick(int action) {
	if (map_slots::busy.exchange(true)) return false;
	if (!AskLocalSlot(action, Cursor() ? world[Cursor()].info.runtimeId : 0)) {
		map_slots::busy = false;
		return false;
	}
	map_slots::clickCursor = Cursor() ? world[Cursor()].info.runtimeId : 0;
	map_slots::request = action;
	uiHeld = true;
	g_seen = g_generation;
	const bool ran = RunMapClick(g_generation);
	uiHeld = false;
	return ran;
}
void DeliverUi() {
	const auto waiting = std::exchange(uiQueue, {});
	for (const auto& [callback, user] : waiting) callback(nullptr, user);
}
}  // namespace

namespace stash_tabs {
auto HasPage(uint32_t) noexcept -> bool { return true; }
void PresentMapMove() noexcept {}
}
void hotkeys::MapSound(int) noexcept { ++sounds; }
namespace inventory_lock {
auto GuestMoveAllowed(D2RL::PlayerHandle, uint32_t, int32_t) noexcept -> bool { return true; }
}
bool item_moves::Busy() noexcept { return moveBusy; }
bool item_moves::Place(const items::ItemInfo& item, const items::ItemPlace& to, Arrived done) noexcept {
	asked.push_back({item, to});
	arrived = done;
	return true;
}
int stash_affinity::MapCursorSlot(uint32_t*, uint32_t*) noexcept { return 0; }

namespace {
void Services() {
	static UnitService units {.serviceSize = sizeof(UnitService), .serviceVersion = UnitService::AbiVersion};
	units.handleFromItem = [](const PluginContext*, ItemHandle item, UnitHandle* unit) noexcept {
		*unit = item;
		return D2RL::Units::Result::Success;
	};
	static StatService stats {.serviceSize = sizeof(StatService), .serviceVersion = StatService::AbiVersion};
	stats.readStat = [](const PluginContext*, UnitHandle unit, uint32_t, uint32_t, D2RL::Stats::ValueKind, int32_t* value) noexcept {
		*value = UnitsIn(unit);
		return world.count(unit) ? D2RL::Stats::Result::Success : D2RL::Stats::Result::NotFound;
	};
	stats.setStat = [](const PluginContext*, UnitHandle unit, uint32_t, uint32_t, int32_t value) noexcept {
		if (!world.count(unit)) return D2RL::Stats::Result::NotFound;
		world[unit].units = value;
		return D2RL::Stats::Result::Success;
	};
	static PluginApi api {.apiSize = PluginApiSize};
	api.queryService = [](const PluginContext*, ServiceId id, uint32_t, const void** found) noexcept {
		*found = id == UnitService::Id ? static_cast<const void*>(&units) : id == StatService::Id ? &stats : nullptr;
		return *found != nullptr ? ServiceQueryResult::Success : ServiceQueryResult::Unavailable;
	};
	static const PluginContext context {.contextSize = PluginContextSize, .api = &api};
	g_context = &context;
	static InventoryService inventory {};
	inventory.forEachInventoryItem = [](const PluginContext* ctx, PlayerHandle player, const Inventory::ItemFilter* filter,
	                                    Inventory::ItemCallback callback, void* user) noexcept {
		if (player != Guest) return Inventory::Result::Success;
		const auto now = world;
		for (const auto& [handle, item] : now) {
			if ((filter->containerMask & items::ContainerBit(item.info.container)) &&
			    callback(ctx, &item.info, user) == Inventory::IterationAction::Stop) break;
		}
		return Inventory::Result::Success;
	};
	inventory.getCursorItem = [](const PluginContext*, PlayerHandle player, ItemHandle* item) noexcept {
		if (player != Guest || cursorLate || !Cursor()) return Inventory::Result::NotFound;
		*item = Cursor();
		return Inventory::Result::Success;
	};
	inventory.getLocalPlayer = [](const PluginContext*, PlayerHandle* player) noexcept {
		*player = Guest;  // the guest's own side
		return Inventory::Result::Success;
	};
	g_inventory = &inventory;
	static ItemService service {};
	service.getItemInfo = [](const PluginContext*, ItemHandle id, items::ItemInfo* info) noexcept {
		if (!world.count(id)) return Result::Conflict;
		*info = world[id].info;
		return Result::Success;
	};
	service.executeExistingItemTransaction = [](const PluginContext*, const items::ExistingItemTransaction* tx,
	                                            items::ExistingItemTransactionResult*) noexcept {
		wrongPlayer |= tx->player != Guest;
		auto& info = world[tx->operations[0].item].info;
		const auto& to = tx->operations[0].move.destination;
		if (info.container == C::Cursor) return Result::Unsupported;  // as the loader does
		if (to.container == C::Inventory && bagFull) return Result::NoSpace;
		info.container = to.container;
		info.sharedStashPage = to.sharedStashPage;
		info.x = static_cast<int32_t>(to.x);
		info.y = static_cast<int32_t>(to.y);
		return Result::Success;
	};
	service.editNativeItem = [](const PluginContext* ctx, ItemHandle, items::NativeItemEditCallback, void*) noexcept {
		(void)ctx;
		return Result::Success;  // no map has a stat of its own here
	};
	service.editItem = [](const PluginContext*, PlayerHandle player, ItemHandle id, const items::ItemEdit* edit) noexcept {
		wrongPlayer |= player != Guest;
		if (!world.count(id) || edit->quantity > 50) return Result::Unsupported;
		if (edit->fields & items::EditFieldBit(items::EditField::Quantity)) world[id].units = static_cast<int32_t>(edit->quantity);
		return Result::Success;
	};
	service.destroyItem = [](const PluginContext*, PlayerHandle, ItemHandle id, items::SocketedItemPolicy) noexcept {
		return world.erase(id) ? Result::Success : Result::Conflict;
	};
	service.createItem = [](const PluginContext*, PlayerHandle, const items::ItemCreateSpec* spec, ItemHandle* made) noexcept {
		if (bagFull) return Result::NoSpace;
		*made = Add(spec->code, static_cast<int32_t>(spec->quantity), spec->destination.container);
		return Result::Success;
	};
	service.splitStack = [](const PluginContext*, const items::SplitStackRequest* request, items::SplitStackResult* result) noexcept {
		auto& source = world[request->sourceItem];
		if (Cursor() || source.info.container != C::Inventory || source.units > 50 || source.units <= static_cast<int32_t>(request->quantity)) {
			return Result::Unsupported;
		}
		source.units -= static_cast<int32_t>(request->quantity);
		result->cursorItem = Add(source.info.code, static_cast<int32_t>(request->quantity), C::Cursor);
		return Result::Success;
	};
	g_items = &service;
	static NetworkService network {};
	network.sendToHost = [](const PluginContext*, net::ChannelHandle, uint16_t id, const void* data, uint32_t size) noexcept {
		const auto* bytes = static_cast<const uint8_t*>(data);
		toHost.push_back({id, {bytes, bytes + size}});
		return net::Result::Success;
	};
	network.sendToClient = [](const PluginContext*, net::ChannelHandle, net::PeerHandle, uint16_t id, const void* data, uint32_t size) noexcept {
		const auto* bytes = static_cast<const uint8_t*>(data);
		toGuest.push_back({id, {bytes, bytes + size}});
		return net::Result::Success;
	};
	network.getPeerPlayer = [](const PluginContext*, net::ChannelHandle, net::PeerHandle peer, PlayerHandle* player) noexcept {
		*player = Guest;
		return peer == PeerId ? net::Result::Success : net::Result::Unavailable;
	};
	g_network = &network;
	static ThreadService threads {};
	threads.runOnUiThread = [](const PluginContext* ctx, Threads::Callback callback, void* user) noexcept {
		if (uiGone) return Threads::Result::Unavailable;
		if (uiHeld) uiQueue.push_back({callback, user});
		else callback(ctx, user);
		return Threads::Result::Success;
	};
	threads.runOnGameThread = [](const PluginContext*, Threads::Callback, void*) noexcept { return Threads::Result::Unavailable; };
	g_threads = &threads;
	d2r::sig::SetUnitStat.rva = 1;  // enable the split path; the fake stat service sets the counts
	g_connected = g_remoteGuest = true;
}
}  // namespace

int main() {
	Services();
	const uint32_t orb = aff::Code("irra"), essence = aff::Code("dcbl"), map = aff::Code("m12");
	const int orbSlot = map_slots::index(orb), essenceSlot = map_slots::index(essence), mapSlot = map_slots::index(map);
	const int mapTier = aff::BaseOf(map).tier;

	// takes and puts, 60 and 30 units, on a Maps and on a Bossing slot
	for (const auto& [code, slot, tier] : {std::tuple {orb, orbSlot, 0}, std::tuple {essence, essenceSlot, map_slots::materialsView}}) {
		Fresh();
		const auto home = Home(code, 60);
		Open(tier);
		Check(map_slots::total[slot] == 60 && map_slots::selectable(slot, map_slots::total[slot], 0), "counts reach the guest: the slot can be clicked");
		Check(Click(-slot), "quick take is asked");
		Settle();
		Check(UnitsIn(home) == 10 && At(home) == C::SharedStash && Total() == 60 && asked.empty() && map_slots::total[slot] == 10 && !map_slots::busy,
		      "quick take: 50 to the backpack, 10 stay");
		Fresh();
		const auto small = Home(code, 30);
		Settle();
		Click(slot, true);
		Settle();
		Check(At(small) == C::SharedStash && asked.size() == 1, "30 to the hand: the host names the stack, the guest moves it");
		Check(RunNative() && Cursor() == small && Total() == 30, "30 on the cursor");
		Settle();
		Check(map_slots::total[slot] == 0 && map_slots::acceptedCursor == small, "the slot is empty and takes the held stack");
		Check(Click(slot + map_slots::putOffset), "put is asked");
		Settle();
		Check(Cursor() == small && RunNative() && At(small) == C::SharedStash && Total() == 30, "30 back in the empty slot");
		Settle();
		Check(map_slots::total[slot] == 30 && world[small].info.x == aff::HomeOf(code).column && world[small].info.y == aff::HomeOf(code).row, "in its own cell");
		const auto held = Add(code, 20, C::Cursor);
		Settle();
		Check(map_slots::acceptedCursor == held, "a held stack is accepted on a stored one");
		Click(slot + map_slots::putOffset);
		Settle();
		Check(asked.empty() && !Cursor() && UnitsIn(small) == 50 && Total() == 50 && map_slots::total[slot] == 50, "merged by the host");
	}

	// one unit, with and without room
	Fresh();
	auto home = Home(orb, 60);
	Open(0);
	Click(orbSlot);
	Settle();
	Check(Cursor() && UnitsIn(Cursor()) == 1 && UnitsIn(home) == 59 && At(home) == C::SharedStash && Total() == 60 && map_slots::total[orbSlot] == 59, "plain take: one unit");
	Fresh();
	home = Home(orb, 60);
	bagFull = true;
	Settle();
	Check(Click(orbSlot), "asked with a full bag");
	Settle();
	Check(!Cursor() && UnitsIn(home) == 60 && At(home) == C::SharedStash && !map_slots::busy, "full bag: the stack stays and the slot answers again");
	Click(-orbSlot);
	Settle();
	Check(UnitsIn(home) == 60 && At(home) == C::SharedStash && Total() == 60, "full bag: quick take refused");

	// a map goes to and from its storage page
	Fresh();
	const auto stored = Add(map, 1, C::Cursor);
	Open(mapTier);
	Click(mapSlot + map_slots::putOffset);
	Settle();
	Check(asked.size() == 1 && asked[0].to.page == aff::HomeOf(map).page && RunNative() && At(stored) == C::SharedStash, "map stored");
	Settle();
	Check(map_slots::total[mapSlot] == 1, "map counted");
	Click(mapSlot);
	Settle();
	Check(RunNative() && Cursor() == stored && Total() == 1, "map taken");

	// a take that names its map (BRODIABLO/Diablo#1709): that one, not the first in storage order
	Fresh();
	const uint32_t mapPage = aff::HomeOf(map).page;
	const int32_t mapRow = aff::HomeOf(map).row;
	const auto firstMap = Add(map, 1, C::SharedStash, mapPage, 0, mapRow), named = Add(map, 1, C::SharedStash, mapPage, 3, mapRow);
	world[named].info.quality = items::Quality::Rare;
	Open(mapTier);
	Check(Click(-mapSlot, false, named), "a named quick take is asked");
	Settle();
	Check(At(named) == C::Inventory && At(firstMap) == C::SharedStash, "the named map is taken, not the first");
	Click(mapSlot, false, firstMap);
	world[firstMap].info.container = C::PersonalStash;  // someone else took it before the host ran the request
	const auto left = Add(map, 1, C::SharedStash, mapPage, 5, mapRow);
	Settle();
	Check(asked.empty() && At(left) == C::SharedStash && !map_slots::busy, "a map gone in between moves nothing");

	// a quick take of a white stack is one map in the backpack: the host splits it, the guest's client puts it there (#1709)
	for (const bool late : {false, true}) {
		Fresh();
		const auto white = Add(map, 10, C::SharedStash, mapPage, 0, mapRow);
		Open(mapTier);
		Check(Click(-mapSlot, false, white), "a quick take of a white stack is asked");
		Tick();
		Tick();
		const auto one = Cursor();
		cursorLate = late;  // the host's reply can reach the client before the split map does
		DeliverGuest();
		if (late) {
			Check(asked.empty() && map_slots::total[mapSlot] == 9, "nothing is asked before the map is on the cursor");
			cursorLate = false;
			TickGuestSlot();
		}
		Check(one && asked.size() == 1 && asked[0].to.container == C::Inventory && RunNative() && At(one) == C::Inventory &&
		          UnitsIn(one) == 1 && UnitsIn(white) == 9 && At(white) == C::SharedStash && Total() == 10,
		      late ? "a late map still goes to the backpack" : "one map in the backpack, 9 stay");
		TickGuestSlot();
		Check(asked.empty() && !map_slots::busy, "the move is asked once");
	}

	// no limit of 50 per base: the storage page is the only one
	Fresh();
	for (int32_t x = 0; x < 2; ++x) Add(map, 50, C::SharedStash, mapPage, x, mapRow);
	const auto extra = Add(map, 1, C::Cursor);
	Open(mapTier);
	Check(map_slots::total[mapSlot] == 100, "two full stacks are counted");
	Click(mapSlot + map_slots::putOffset);
	Settle();
	Check(RunNative() && At(extra) == C::SharedStash && Total() == 101, "a map past 50 is stored in a new cell");
	Fresh();
	for (int32_t i = 0; i < 100; ++i) {
		world[Add(map, 1, C::SharedStash, mapPage, i % 10, i / 10)].info.quality = items::Quality::Magic;
	}
	const auto refused = Add(map, 1, C::Cursor);
	Open(mapTier);
	Click(mapSlot + map_slots::putOffset);
	Settle();
	Check(asked.empty() && At(refused) == C::Cursor && Total() == 101, "a full storage page leaves the map in hand");

	// a repeated request runs once
	Fresh();
	home = Home(orb, 200);
	Open(0);
	Click(-orbSlot);
	const auto once = toHost.front();
	Tick();
	toHost.push_back(once);
	Settle();
	Check(UnitsIn(home) == 150 && Total() == 200, "a repeated request is not run again");
	// a second click while one is open
	Click(-orbSlot);
	Check(!Click(-orbSlot), "one question at a time");
	Settle();
	Check(UnitsIn(home) == 100, "one take");
	moveBusy = true;
	Check(!Click(-orbSlot), "no question while a native move is open");

	// a late reply, a lost one, and a reply for an old question
	Fresh();
	home = Home(orb, 30);
	Settle();
	Click(orbSlot, true);
	g_asked.deadline = 0;
	Settle();
	Check(asked.empty() && At(home) == C::SharedStash && !map_slots::busy, "late reply moves nothing");
	Click(orbSlot, true);
	Tick();
	toGuest.clear();  // lost
	g_asked.deadline = 0;
	Check(Click(orbSlot, true), "a lost reply does not block the slots");
	const SlotReply old {.sequence = g_asked.sequence - 1, .result = SlotResult::Take, .item = static_cast<uint32_t>(home), .slot = orbSlot,
	                     .page = aff::MapsPage, .x = world[home].info.x, .y = world[home].info.y};
	OnClientMessage(nullptr, 1, MessageSlotReply, &old, sizeof(old), nullptr);
	Check(asked.empty() && map_slots::busy, "an old reply answers nothing");
	Settle();
	Check(asked.size() == 1, "the open question is still answered");
	const auto reply = SlotReply {.sequence = g_sequence, .result = SlotResult::Take, .item = static_cast<uint32_t>(home), .slot = orbSlot, .page = aff::MapsPage,
	                              .x = world[home].info.x, .y = world[home].info.y};
	OnClientMessage(nullptr, 1, MessageSlotReply, &reply, sizeof(reply), nullptr);
	Check(asked.size() == 1, "a repeated reply asks for no second move");

	// a changed cursor, page or item
	Fresh();
	auto held = Add(orb, 5, C::Cursor);
	Settle();
	Click(orbSlot + map_slots::putOffset);
	world[held].info.runtimeId = 900;
	Settle();
	Check(asked.empty() && At(held) == C::Cursor, "another item on the cursor is not put down");
	home = Home(orb, 30);
	Settle();
	Click(orbSlot + map_slots::putOffset);
	world[held].info.runtimeId = 901;
	Settle();
	Check(UnitsIn(home) == 30 && UnitsIn(held) == 5, "another item on the cursor is not merged");
	world.erase(home);
	Settle();
	Click(orbSlot + map_slots::putOffset);
	Tick();
	g_viewPage = 0;  // the stash was closed
	DeliverGuest();
	Check(asked.empty() && At(held) == C::Cursor && !map_slots::busy, "a closed stash drops the reply");
	Fresh();
	home = Home(orb, 30);
	Open(0);
	Click(-orbSlot);
	DeliverHost();
	const uint8_t moved[] = {static_cast<uint8_t>(aff::BossingPage), 0, 0};
	OnHostMessage(nullptr, 1, PeerId, MessageTabOpen, moved, sizeof(moved), nullptr);
	Settle();
	Check(At(home) == C::SharedStash && !map_slots::busy, "a tab change on the host's side refuses the question");

	// disconnect with a question open, then the same peer number again
	Fresh();
	home = Home(orb, 200);
	Open(0);
	Click(-orbSlot);
	DeliverHost();
	Rejoin();
	Check(map_slots::total[orbSlot] == 0 && !map_slots::busy, "a new game starts without counts");
	Open(0);
	Check(UnitsIn(home) == 200 && map_slots::total[orbSlot] == 200, "a disconnect drops the question; the counts come back");
	Click(-orbSlot);
	Settle();
	Check(UnitsIn(home) == 150 && Total() == 200, "the next question runs");

	// hostile requests
	const auto send = [&](SlotRequest request, uint32_t size = sizeof(SlotRequest)) {
		OnHostMessage(nullptr, 1, PeerId, MessageSlot, &request, size, nullptr);
		const bool taken = g_peers[0].slot.sequence != 0;
		g_peers[0].slot = {};
		return taken;
	};
	const SlotRequest good {.sequence = 5000, .page = aff::MapsPage, .action = -orbSlot};
	auto bad = good;
	bool any = send(good, sizeof(good) - 1);
	bad.page = aff::BossingPage;
	any |= send(bad);
	for (const int32_t action : {0, map_slots::last + 1, map_slots::putOffset, map_slots::putOffset + map_slots::last + 1, -map_slots::last - 1, INT32_MIN, INT32_MAX}) {
		bad = good;
		bad.action = action;
		any |= send(bad);
	}
	bad = good;
	bad.tier = map_slots::materialsView + 1;
	any |= send(bad);
	bad = good;
	bad.sequence = 0;
	any |= send(bad);
	Check(!any && send(good), "a malformed request is not taken");
	// A guest takes and puts a tall item by its own native moves. The item's page is the Maps page while its slot is on the
	// Bossing view, which the host's put rule allows (BRODIABLO/Diablo#1797).
	for (const char* code : {"lsvl", "llmr"}) {
		const int slot = map_slots::index(aff::Code(code));
		Fresh();
		Rejoin();  // the malformed requests above left a sequence behind
		const auto item = Home(aff::Code(code), 1);
		Open(map_slots::materialsView);
		Check(Click(slot), "a guest's take of a tall item is asked");
		Settle();
		Check(RunNative() && Cursor() == item && Total() == 1, "the guest takes it to the cursor");
		Settle();
		Click(slot + map_slots::putOffset);
		Settle();
		Check(RunNative() && At(item) == C::SharedStash && world[item].info.sharedStashPage == aff::HomeOf(aff::Code(code)).page &&
		          Total() == 1,
		      "the guest puts it back in its own cell");
	}

	// The local player, single player or host: a tall item's hand moves are native ones too (BRODIABLO/Diablo#1797). The
	// game thread runs the click and the UI thread makes the move; busy holds in between.
	g_remoteGuest = false;
	for (const char* code : {"lsvl", "llmr"}) {
		const int slot = map_slots::index(aff::Code(code)), take = slot, put = slot + map_slots::putOffset;
		Fresh();
		Rejoin();  // the malformed requests above left a sequence behind
		const auto item = Home(aff::Code(code), 1);
		g_viewPage = aff::BossingPage;
		map_slots::activeTier = map_slots::materialsView;
		const auto whole = [&](C where) { return At(item) == where && UnitsIn(item) == 1 && Total() == 1; };

		Check(LocalClick(take) && whole(C::SharedStash) && map_slots::busy, "local take: the game thread moves nothing, busy holds");
		Check(!LocalClick(take), "a click before the answer is not queued");
		DeliverUi();
		Check(asked.size() == 1 && asked[0].to.container == C::Cursor && !map_slots::busy && RunNative() && whole(C::Cursor),
		      "the UI thread asks one native move to the cursor");
		Check(LocalClick(put) && map_slots::busy, "local put is queued");
		DeliverUi();
		Check(asked.size() == 1 && RunNative() && whole(C::SharedStash) && world[item].info.sharedStashPage == aff::HomeOf(aff::Code(code)).page &&
		          world[item].info.x == aff::HomeOf(aff::Code(code)).column && world[item].info.y == aff::HomeOf(aff::Code(code)).row,
		      "put back in its own cell");

		LocalClick(take);
		moveBusy = true;
		Check(!LocalClick(take), "no click while the last answer is pending");
		DeliverUi();
		Check(!map_slots::busy && !LocalClick(take) && !map_slots::busy, "no click while a native move is open");
		moveBusy = false;
		asked.clear();  // the move the server refused
		Check(whole(C::SharedStash) && !map_slots::busy && LocalClick(take), "after a refused move the item is in its cell and the slot answers");
		g_asked.deadline = 0;
		DeliverUi();
		Check(asked.empty() && whole(C::SharedStash) && !map_slots::busy, "a late answer moves nothing and frees the slot");

		uiGone = true;
		Check(LocalClick(take) && !map_slots::busy && whole(C::SharedStash), "an answer the UI thread refuses frees the slot");
		uiGone = false;

		LocalClick(take);
		map_slots::clear();  // a new game
		Check(!map_slots::busy && !map_slots::nativeAsk, "leaving the game clears the pending click");
		g_viewPage = 0;
		DeliverUi();
		Check(asked.empty() && whole(C::SharedStash), "its answer moves nothing");
	}

	Check(!wrongPlayer, "only the sender's items moved");
	return failures ? 1 : 0;
}
