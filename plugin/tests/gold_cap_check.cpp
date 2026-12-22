// The flat 5,000,000 carried gold cap on D2RLoader 1.4.2 (BRODIABLO/Diablo#1407). OnBankGold runs against a double of the
// loader's stash gold handler with that handler's own rules: it refuses a withdrawal past level x 10000 and, on a deposit
// that leaves more than that, sets the carried gold to 0. OnIdentify runs against a double of its NPC identify handler, which
// takes the fee off, saves, puts it back, and sets the carried gold to 0 at both steps above its limit.
#include "../core-rules/skill/gold_cap.cpp"

#include <array>
#include <cstdio>

namespace {

int g_failures = 0;
void Check(bool ok, const char* what) {
	std::printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
	g_failures += ok ? 0 : 1;
}

struct FakeUnit {
	uint32_t type = 0, row = 0, id = 0;
	int32_t gold = 0, bank = 0;
};
FakeUnit g_player {0, 0, 7}, g_page {0, 0, 900};
int32_t g_limit = 10000;
int32_t g_pageLimit = 25000000, g_personalLimit = 2500000;
bool g_reach = true;
int g_calls = 0;

alignas(8) std::array<uint8_t, 0x800> g_game {}, g_client {};

auto Of(Unit* unit) noexcept -> FakeUnit& { return *reinterpret_cast<FakeUnit*>(unit); }
auto FakeStat(Unit* unit, uint32_t stat, uint32_t) noexcept -> int32_t {
	return stat == 14 ? Of(unit).gold : stat == 15 ? Of(unit).bank : -1;
}
void FakeSetStat(Unit* unit, uint32_t stat, int32_t value, uint32_t) noexcept {
	(stat == 14 ? Of(unit).gold : Of(unit).bank) = value;
}
auto FakeId(Unit* unit) noexcept -> uint32_t { return Of(unit).id; }
auto FakeFind(Game*, int32_t type, uint32_t id) noexcept -> Unit* {
	return type == 0 && id == g_page.id ? reinterpret_cast<Unit*>(&g_page) : nullptr;
}
auto FakeClientUnit(void*, int32_t) noexcept -> Unit* { return reinterpret_cast<Unit*>(&g_player); }
auto FakeKey(uint16_t id) noexcept -> uint64_t { return id == 1 ? 1 : 0; }
auto FakeGame(uint64_t) noexcept -> Game* { return reinterpret_cast<Game*>(g_game.data()); }
auto FakeLimit(Unit*) noexcept -> int32_t { return g_limit; }

// D2RLoader 1.4.2's handler (D2RCore, client command 0x27)
auto Loader(const uint8_t* bytes) noexcept -> int64_t {
	++g_calls;
	cmd::BankGoldCommand c {};
	std::memcpy(&c, bytes, sizeof(c));
	FakeUnit& stash = c.stashId == g_player.id ? g_player : g_page;
	if (!g_reach || c.bankGold != static_cast<uint32_t>(stash.bank) || c.carriedGold != static_cast<uint32_t>(g_player.gold)) {
		return 1;
	}
	const int32_t field = static_cast<int32_t>(c.amount), amount = (field < 0 ? ~field : field) + 1;
	if (field >= 0) {
		if (amount > stash.bank || amount > g_limit - g_player.gold) {
			return 1;
		}
		stash.bank -= amount;
		g_player.gold += amount;
		return 0;
	}
	if (amount > g_player.gold || amount > (&stash == &g_player ? g_personalLimit : g_pageLimit) - stash.bank) {
		return 1;
	}
	stash.bank += amount;
	const int32_t left = g_player.gold - amount;
	g_player.gold = left > g_limit ? 0 : left;
	return 0;
}
auto Next(const net::ClientCommandRequest* request) noexcept -> int64_t { return Loader(request->bytes); }
auto NextWith(const net::ClientCommandRequest*, const uint8_t* bytes, uint32_t size) noexcept -> int64_t {
	return size == sizeof(cmd::BankGoldCommand) ? Loader(bytes) : net::ClientCommandCallNextError;
}
auto NextWithRefused(const net::ClientCommandRequest*, const uint8_t*, uint32_t) noexcept -> int64_t {
	return net::ClientCommandCallNextError;
}

// Its handler for client command 0x34 (D2RCore 0x4d1140): the fee off, a save, the fee back. Payment follows later.
int32_t g_fee = 0, g_saved = -1;
bool g_npcRefuses = false;
auto FakeSave(Game*) noexcept -> int64_t {
	g_saved = g_player.gold;
	return 77;
}
auto IdentifyNext(const net::ClientCommandRequest*) noexcept -> int64_t {
	++g_calls;
	if (g_npcRefuses) {
		return 1;
	}
	const int32_t paid = g_player.gold - g_fee;
	g_player.gold = paid < 0 || paid > g_limit ? 0 : paid;
	SaveGame(reinterpret_cast<Game*>(g_game.data()));  // the game's save function, with the rule's hook in
	const int32_t back = g_player.gold + g_fee;
	g_player.gold = back > g_limit ? 0 : back;
	return 0;
}
auto IdentifyNotRun(const net::ClientCommandRequest*) noexcept -> int64_t { return net::ClientCommandCallNextError; }

// Carried gold and saved gold after one identify, and the wrapper's answer
struct Identified {
	int32_t gold, saved;
	net::ClientCommandOutcome outcome;
	bool operator==(const Identified&) const = default;
};
auto Identify(int32_t gold, int32_t fee, decltype(&IdentifyNext) next = IdentifyNext) -> Identified {
	g_player.gold = gold;
	g_fee = fee;
	g_saved = -1;
	g_calls = 0;
	net::ClientCommandRequest request {};
	request.structSize = net::ClientCommandRequestSize;
	request.opcode = cmd::IdentifyTransactionOpcode;
	request.clientId = 3;
	request.callNext = next;
	const auto outcome = OnIdentify(nullptr, &request, nullptr);
	if (outcome == net::ClientCommandOutcome::PassThrough && g_calls == 0) {
		next(&request);  // as the SDK does
	}
	return {g_player.gold, g_saved, outcome};
}

struct State {
	int32_t gold, bank;
	bool operator==(const State&) const = default;
};
// One transfer of `amount` (negative: a deposit) from `before`
auto Move(FakeUnit& stash, State before, int32_t amount, int32_t claimedGold = -1, decltype(&NextWith) nextWith = NextWith) -> State {
	g_player.gold = before.gold;
	stash.bank = before.bank;
	const cmd::BankGoldCommand c {cmd::BankGoldOpcode, stash.id, static_cast<uint32_t>(before.bank),
	                              static_cast<uint32_t>(claimedGold < 0 ? before.gold : claimedGold),
	                              goldcap::Encode(amount < 0 ? -amount : amount, amount < 0)};
	net::ClientCommandRequest request {};
	request.structSize = net::ClientCommandRequestSize;
	request.opcode = cmd::BankGoldOpcode;
	request.clientId = 3;
	request.size = sizeof(c);
	request.bytes = reinterpret_cast<const uint8_t*>(&c);
	request.callNext = Next;
	request.callNextWith = nextWith;
	g_calls = 0;
	if (OnBankGold(nullptr, &request, nullptr) == net::ClientCommandOutcome::PassThrough && g_calls == 0) {
		Next(&request);  // as the SDK does
	}
	return {g_player.gold, stash.bank};
}

template <typename Fn> void Bind(sigscan::Entry& entry, Fn fn) {
	entry.address = reinterpret_cast<uint64_t>(fn);
	entry.state = sigscan::State::Ok;
}

}  // namespace

int main() {
	Bind(d2r::sig::UnitStat, FakeStat);
	Bind(d2r::sig::SetUnitStat, FakeSetStat);
	Bind(d2r::sig::UnitId, FakeId);
	Bind(d2r::sig::FindUnit, FakeFind);
	Bind(d2r::sig::ClientUnit, FakeClientUnit);
	Bind(d2r::sig::GameKey, FakeKey);
	Bind(d2r::sig::GameById, FakeGame);
	const uint16_t gameId = 1;
	const uint32_t clientId = 3;
	uint8_t* client = g_client.data();
	std::memcpy(g_game.data() + d2r::rva::GameIdField, &gameId, sizeof(gameId));
	std::memcpy(g_game.data() + d2r::rva::GameClients, &client, sizeof(client));
	std::memcpy(g_client.data(), &clientId, sizeof(clientId));

	Check(FlatCap(reinterpret_cast<Unit*>(&g_player)) == 5000000, "the wrap answers 5,000,000");
	Check(goldcap::Amount(goldcap::Encode(1, false)) == 1 && goldcap::Amount(goldcap::Encode(1, true)) == 1 &&
	          !goldcap::IsDeposit(goldcap::Encode(5000000, false)) && goldcap::IsDeposit(goldcap::Encode(5000000, true)) &&
	          goldcap::Encode(1, true) == 0xffffffffu,
	      "the amount field round-trips");

	Check(Move(g_page, {3000000, 0}, -1000) == State {0, 1000}, "wrap off: the loader's handler drops the carried gold");
	g_saveGameOriginal = FakeSave;
	constexpr auto Handled = net::ClientCommandOutcome::PassThrough;
	Check(Identify(5000000, 100) == Identified {100, 0, Handled}, "wrap off: the loader's identify drops the carried gold");
	g_loaderLimit = FakeLimit;

	for (const int32_t limit : {10000, 990000, 50505, 4999995}) {  // level 1, level 99, and carried_gold_limit = 50505 at 1 and 99
		g_limit = limit;
		char name[96];
		const auto check = [&](const char* what, bool ok) {
			std::snprintf(name, sizeof(name), "loader limit %d: %s", limit, what);
			Check(ok, name);
		};
		check("a shared page withdraws up to the cap", Move(g_page, {0, 20000000}, 5000000) == State {5000000, 15000000});
		check("a withdrawal reaches the cap from below", Move(g_page, {4999999, 100}, 1) == State {5000000, 99});
		check("one gold past the cap is refused", Move(g_page, {5000000, 100}, 1) == State {5000000, 100});
		check("a withdrawal past the cap is refused whole", Move(g_page, {1, 6000000}, 5000000) == State {1, 6000000});
		check("the personal stash withdraws past the loader limit", Move(g_player, {2500000, 2500000}, 2500000) == State {5000000, 0});
		check("a small deposit keeps the rest", Move(g_page, {5000000, 0}, -1) == State {4999999, 1});
		check("a personal deposit keeps the rest", Move(g_player, {5000000, 0}, -2500000) == State {2500000, 2500000});
		check("a whole deposit empties the purse", Move(g_page, {5000000, 7}, -5000000) == State {0, 5000007});
		check("a small transfer still works", Move(g_page, {100, 100}, 50) == State {150, 50} && Move(g_page, {100, 100}, -50) == State {50, 150});
		check("a deposit past the stash limit changes nothing",
		      Move(g_player, {5000000, 2499999}, -2) == State {5000000, 2499999});
		check("more than the stash holds is refused", Move(g_page, {0, 10}, 11) == State {0, 10});
		check("more than the purse holds is refused", Move(g_page, {3000000, 0}, -3000001) == State {3000000, 0});
		check("a stale amount is refused", Move(g_page, {3000000, 9}, -5, 2999999) == State {3000000, 9});
		g_reach = false;
		check("no stash in reach changes nothing", Move(g_page, {3000000, 6000000}, 2000000) == State {3000000, 6000000} &&
		                                               Move(g_page, {3000000, 6000000}, -5) == State {3000000, 6000000});
		g_reach = true;
		check("identify at the cap keeps the gold and saves it less the fee", Identify(5000000, 100) == Identified {5000000, 4999900, Handled});
		check("a free identify keeps the gold", Identify(5000000, 0) == Identified {5000000, 5000000, Handled});
		check("identify at the loader limit", Identify(std::min(limit, 5000000), 100).gold == std::min(limit, 5000000));
		check("identify one above the loader limit", Identify(limit + 1, 100) == Identified {limit + 1, limit - 99, Handled});
		check("identify with little gold", Identify(500, 100) == Identified {500, 400, Handled});
		g_npcRefuses = true;
		check("a refused identify changes nothing", Identify(5000000, 100) == Identified {5000000, -1, Handled});
		g_npcRefuses = false;
		check("a save outside an identify is untouched", (g_player.gold = 1234, SaveGame(nullptr)) == 77 && g_saved == 1234);
	}
	// Level 99 with carried_gold_limit = 50505: only the last 5 gold are above the loader's limit.
	g_limit = 4999995;
	for (int32_t gold = 4999995; gold <= 5000000; ++gold) {
		const int32_t room = 5000000 - gold;
		char name[96];
		const auto check = [&](const char* what, bool ok) {
			std::snprintf(name, sizeof(name), "level 99 with %d gold: %s", gold, what);
			Check(ok, name);
		};
		check("a withdrawal fills the cap", room == 0 || Move(g_page, {gold, 50}, room) == State {5000000, 50 - room});
		check("one more is refused", Move(g_page, {gold, 50}, room + 1) == State {gold, 50});
		check("a deposit of 1 keeps the rest", Move(g_page, {gold, 50}, -1) == State {gold - 1, 51});
		check("a paid identify keeps the gold", Identify(gold, 100) == Identified {gold, gold - 100, Handled});
		check("a fee of 1 keeps the gold", Identify(gold, 1) == Identified {gold, gold - 1, Handled});
		check("a free identify keeps the gold", Identify(gold, 0) == Identified {gold, gold, Handled});
	}
	g_limit = 10000;
	Check(Move(g_page, {3000000, 6000000}, 2000000, -1, NextWithRefused) == State {3000000, 6000000} && g_calls == 0 &&
	          Move(g_page, {3000000, 6000000}, -5, -1, NextWithRefused) == State {3000000, 6000000} && g_calls == 0,
	      "a refused callNextWith restores both and never runs the raw transfer");
	Check(Identify(5000000, 100, IdentifyNotRun) == Identified {5000000, -1, net::ClientCommandOutcome::Rejected},
	      "an identify the loader did not run is not sent again with all the gold");
	return g_failures == 0 ? 0 : 1;
}
