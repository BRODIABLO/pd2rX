// PD2's 2000 life and 2000 mana limit on a rejuvenation potion (BRODIABLO/Diablo#2185). OnUsePotion runs against doubles of the
// PluginSDK services and of the game's own handler, which gives the percentage of the maximum and stops at the maximum.
#include "../core-rules/item/rejuvenation_cap.cpp"

#include <algorithm>

namespace {

int g_failures = 0;
void Check(bool ok, const char* what) {
	std::printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
	g_failures += ok ? 0 : 1;
}

struct Body {
	int32_t life, maxLife, mana, maxMana;
};
constexpr int32_t P = 256;
constexpr uint32_t PlayerId = 1, PotionId = 7;
constexpr D2RL::UnitHandle PlayerUnit = 101, OtherUnit = 102, MercenaryUnit = 103, PotionUnit = 104;
// The command's unit type at +6: the game's handler reads it before it compares the id (0x4f4837).
enum Who : uint8_t { ForPlayer = 0, ForMercenary = 1, OnItem = 4 };
Body g_player {}, g_mercenary {};
uint32_t g_code = 0, g_mercenaryId = PlayerId;  // ids repeat between unit types: in a game both were 1
Who g_who = ForPlayer;
int g_runs = 0, g_writes = 0;
bool g_refuse = false;

auto Of(D2RL::UnitHandle unit) noexcept -> Body* { return unit == PlayerUnit ? &g_player : unit == MercenaryUnit ? &g_mercenary : nullptr; }

auto __cdecl FromIdentity(const D2RL::PluginContext*, const D2RL::Lifecycle::UnitIdentity* identity, D2RL::UnitHandle* out) noexcept -> units::Result {
	using T = UnitType;
	*out = identity->type == T::Item && identity->id == PotionId          ? PotionUnit
	       : identity->type == T::Player && identity->id == PlayerId      ? PlayerUnit
	       : identity->type == T::Player && identity->id == g_mercenaryId ? OtherUnit  // another player with the mercenary's id
	       : identity->type == T::Monster && identity->id == g_mercenaryId ? MercenaryUnit
	                                                                      : D2RL::InvalidUnitHandle;
	return *out == D2RL::InvalidUnitHandle ? units::Result::NotFound : units::Result::Success;
}
auto __cdecl FromPlayer(const D2RL::PluginContext*, D2RL::PlayerHandle, D2RL::UnitHandle* out) noexcept -> units::Result {
	*out = PlayerUnit;
	return units::Result::Success;
}
auto __cdecl ItemInfoFor(const D2RL::PluginContext*, D2RL::UnitHandle, D2RL::Items::ItemInfo* item) noexcept -> D2RL::Items::Result {
	item->code = g_code;
	return D2RL::Items::Result::Success;
}
auto __cdecl Vitals(const D2RL::PluginContext*, D2RL::UnitHandle unit, stats::StatVitals* v) noexcept -> stats::Result {
	const Body* b = Of(unit);
	if (b == nullptr) return stats::Result::NotFound;
	v->life = b->life, v->maxLife = b->maxLife, v->mana = b->mana, v->maxMana = b->maxMana;
	return stats::Result::Success;
}
auto __cdecl Add(const D2RL::PluginContext*, D2RL::UnitHandle unit, uint32_t stat, uint32_t, int32_t delta, int32_t*) noexcept -> stats::Result {
	++g_writes;
	(stat == 6 ? Of(unit)->life : Of(unit)->mana) += delta;
	return stats::Result::Success;
}

// D2R 0x57f790: percent of the maximum, cut to the room that is left.
auto __cdecl Handler(const net::ClientCommandRequest*) noexcept -> int64_t {
	if (g_refuse) return net::ClientCommandCallNextError;
	++g_runs;
	const int percent = g_code == D2RL::Items::MakeItemCode("rvs") ? 35 : 65;
	Body& b = g_who == ForMercenary ? g_mercenary : g_player;
	b.life += std::min(static_cast<int32_t>(int64_t {b.maxLife} * percent / 100), b.maxLife - b.life);
	b.mana += std::min(static_cast<int32_t>(int64_t {b.maxMana} * percent / 100), b.maxMana - b.mana);
	return 0;
}

constexpr Body Untouched {3000 * P, 9000 * P, 3000 * P, 9000 * P};

// Drinks in points; a result above 0 is the gain of life, and `mana` that of mana.
struct Gain {
	int32_t life, mana;
	auto operator==(const Gain&) const -> bool = default;
};
auto Drink(const char* code, Who who, Body points) noexcept -> Gain {
	g_code = D2RL::Items::MakeItemCode(code[0], code[1], code[2], ' '), g_who = who, g_runs = g_writes = 0;
	const uint32_t target = who == ForPlayer ? PlayerId : who == ForMercenary ? g_mercenaryId : PotionId;
	Body& b = who == ForMercenary ? g_mercenary : g_player;
	Body& other = who == ForMercenary ? g_player : g_mercenary;
	b = {points.life * P, points.maxLife * P, points.mana * P, points.maxMana * P};
	other = Untouched;
	uint8_t bytes[rejuvenation::UseItemSize] {D2RL::ClientCommands::UseItemOpcode};
	std::memcpy(bytes + 2, &target, 4);
	bytes[6] = who;
	std::memcpy(bytes + 0xa, &PotionId, 4);
	net::ClientCommandRequest request {};
	request.player = 1, request.bytes = bytes, request.size = sizeof bytes, request.callNext = Handler;
	const auto outcome = OnUsePotion(nullptr, &request, nullptr);
	// The loader runs the handler after a PassThrough that did not call it.
	if (outcome == net::ClientCommandOutcome::PassThrough && g_runs == 0) Handler(&request);
	Check(other.life == Untouched.life && other.mana == Untouched.mana, "  the other unit keeps its life and mana");
	return {b.life / P - points.life, b.mana / P - points.mana};
}

}  // namespace

auto main() -> int {
	static D2RL::UnitService unitService {};
	static D2RL::ItemService itemService {};
	static D2RL::StatService statService {};
	unitService.handleFromIdentity = FromIdentity, unitService.handleFromPlayer = FromPlayer;
	itemService.getItemInfoForUnit = ItemInfoFor;
	statService.readVitals = Vitals, statService.addStat = Add;
	g_potionUnits = &unitService, g_potionItems = &itemService, g_potionStats = &statService;

	Check(Drink("rvl", ForPlayer, {100, 3000, 100, 3000}) == Gain {1950, 1950} && g_writes == 0, "under the limit nothing changes");
	Check(Drink("rvs", ForPlayer, {0, 5700, 0, 5700}) == Gain {1995, 1995} && g_writes == 0, "the small potion under the limit");
	Check(Drink("rvl", ForPlayer, {100, 5000, 100, 5000}) == Gain {2000, 2000} && g_runs == 1, "above the limit: 2000 of 3250");
	Check(Drink("rvs", ForPlayer, {100, 6000, 100, 6000}) == Gain {2000, 2000}, "the small potion above the limit: 2000 of 2100");
	Check(Drink("rvl", ForPlayer, {3000, 5000, 3000, 5000}) == Gain {2000, 2000} && g_writes == 0, "a gain of exactly 2000 stays");
	Check(Drink("rvl", ForPlayer, {4000, 5000, 4900, 5000}) == Gain {1000, 100} && g_writes == 0, "near full it stops at the maximum");
	Check(Drink("rvl", ForPlayer, {100, 5000, 100, 1000}) == Gain {2000, 650} && g_writes == 1, "life above, mana under");
	Check(Drink("rvl", ForPlayer, {100, 1000, 100, 5000}) == Gain {650, 2000} && g_writes == 1, "mana above, life under");
	Check(Drink("rvl", ForMercenary, {1880, 9400, 0, 0}) == Gain {2000, 0}, "the mercenary, whose id is the player's own");
	Check(Drink("rvl", ForMercenary, {100, 3000, 0, 0}) == Gain {1950, 0} && g_writes == 0, "the mercenary under the limit");
	g_mercenaryId = 40;
	Check(Drink("rvl", ForMercenary, {1880, 9400, 0, 0}) == Gain {2000, 0}, "the mercenary, whose id another player has");
	Check(Drink("rvl", ForPlayer, {100, 5000, 100, 5000}) == Gain {2000, 2000}, "the player, when the two ids differ");
	Check(Drink("rvl", OnItem, {100, 5000, 100, 5000}) == Gain {2000, 2000}, "a command that targets an item: the player drinks");
	Check(Drink("hp5", ForPlayer, {100, 5000, 100, 5000}) == Gain {3250, 3250}, "no other item is touched");
	g_refuse = true;
	g_runs = 0;
	uint8_t bytes[rejuvenation::UseItemSize] {D2RL::ClientCommands::UseItemOpcode, 0, 1, 0, 0, 0, 0, 0, 0, 0, PotionId};
	g_code = D2RL::Items::MakeItemCode("rvl");
	net::ClientCommandRequest request {};
	request.player = 1, request.bytes = bytes, request.size = sizeof bytes, request.callNext = Handler;
	Check(OnUsePotion(nullptr, &request, nullptr) == net::ClientCommandOutcome::Rejected, "a potion the loader did not run is not run again");
	return g_failures == 0 ? 0 : 1;
}
