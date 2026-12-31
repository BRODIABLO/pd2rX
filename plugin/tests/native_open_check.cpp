// Host self-check of core-events/maps/native_open.h (#2360): the entry rules in PD2's order, the tier table and the
// use-consume patch.
//   cmake -S plugin -B plugin/build -A x64 && cmake --build plugin/build --config Release --target native_open_check
#include "maps/native_open.h"

#include <cstdio>

using namespace native_open;

int main() {
	int fail = 0;
	const auto check = [&](const char* name, bool ok) { std::printf("%s  %s\n", ok ? "PASS" : "FAIL", name); fail += ok ? 0 : 1; };

	const Facts ok {.tier = 2, .difficulty = Hell, .charLevel = 99, .riteDone = true, .where = Harrogath, .openings = 0};
	check("all gates pass", RefusalOf(ok) == Refusal::None);
	Facts f = ok;
	f.charLevel = 80;
	check("level 80 passes", RefusalOf(f) == Refusal::None);
	f = ok, f.tier = 0;
	check("no map level", RefusalOf(f) == Refusal::NoMap);
	f = ok, f.difficulty = 1;
	check("Nightmare", RefusalOf(f) == Refusal::NotHell);
	f = ok, f.charLevel = 79;
	check("level 79", RefusalOf(f) == Refusal::CharLevel);
	f = ok, f.riteDone = false;
	check("no Rite of Passage", RefusalOf(f) == Refusal::NoRite);
	f = ok, f.where = 1;
	check("not Harrogath", RefusalOf(f) == Refusal::NotHarrogath);
	f = ok, f.openings = 1;
	check("second map", RefusalOf(f) == Refusal::AlreadyOpen);
	// PD2's order: the first failing gate names the refusal
	const Facts all {.tier = 2, .difficulty = 0, .charLevel = 1, .riteDone = false, .where = 1, .openings = 1};
	check("Hell is checked first", RefusalOf(all) == Refusal::NotHell);
	f = all, f.difficulty = Hell;
	check("then character level", RefusalOf(f) == Refusal::CharLevel);
	f.charLevel = 90;
	check("then the Rite", RefusalOf(f) == Refusal::NoRite);
	f.riteDone = true;
	check("then the town", RefusalOf(f) == Refusal::NotHarrogath);
	f.where = Harrogath;
	check("then one map per game", RefusalOf(f) == Refusal::AlreadyOpen);
	f.ds1Installed = false;
	check("one map per game before the DS1", RefusalOf(f) == Refusal::AlreadyOpen);
	f = ok, f.ds1Installed = false;
	check("missing DS1: refused", RefusalOf(f) == Refusal::NoDs1);

	const char* lvlprest = "Name\tDef\tLevelId\tFiles\tFile1\tFile2\r\n"
	                       "Stock\t1\t2\t2\tact1/a.ds1\tact1/b.ds1\r\n"
	                       "Cistern\t1096\t171\t1\tpd2r25d/ruinedcistern.ds1\t0\r\n"
	                       "Short\t9\t172\r\n";
	const auto cistern = Ds1Files(lvlprest, 171);
	check("DS1 of 171", cistern.size() == 1 && cistern[0] == "pd2r25d/ruinedcistern.ds1");
	check("Files counts the names", Ds1Files(lvlprest, 2).size() == 2);
	check("no row, short row: none", Ds1Files(lvlprest, 173).empty() && Ds1Files(lvlprest, 172).empty());
	check("no LevelId column: none", Ds1Files("Name\tFiles\tFile1\nx\t1\ty.ds1\n", 1).empty());

	check("53 native levels", TierLevels == 53);
	check("171 Ruined Cistern is T2", TierOf(171) == 2);
	check("172 Siege is T3", TierOf(172) == 3);
	check("189 Realm of Terror is T4", TierOf(189) == 4);
	check("201 Outer Void is T5", TierOf(201) == 5);
	check("220 Tomb Event opens from no item", TierOf(220) == 0);
	check("outside the block", TierOf(170) == 0 && TierOf(224) == 0 && TierOf(-1) == 0);
	// the 16 levels on PD2's map level types (#2370): tiered, gated on core-ui's hook through LevelBuilt (NoDs1 when off)
	bool mapTypes = true;
	for (const int32_t level : MapTypeLevels) {
		f = ok, f.tier = TierOf(level);
		mapTypes = mapTypes && OnMapType(level) && RefusalOf(f) == Refusal::None;
		f.ds1Installed = false;
		mapTypes = mapTypes && RefusalOf(f) == Refusal::NoDs1;
	}
	check("map-type levels open, and stay closed unbuilt", mapTypes && !OnMapType(171) && !OnMapType(220));

	// Horazon's portal (#2362): T1 -> T1 or T2, T2 -> T2 or T3, T3 -> T3; never the current level, never a reserved row
	constexpr auto anyLevel = [](int32_t) noexcept { return true; };
	constexpr auto only182 = [](int32_t level) noexcept { return level == 182; };
	bool horazon = true;
	for (int32_t tier = 1; tier <= 3; ++tier) {
		for (uint32_t roll = 0; roll < 64; ++roll) {
			const int32_t level = HorazonLevel(171, tier, roll, anyLevel);
			horazon = horazon && level != 171 && TierOf(level) >= tier && TierOf(level) <= std::min(tier + 1, 3);
		}
	}
	check("Horazon picks its tier or the next, never the current", horazon);
	check("Horazon spreads over the pool", HorazonLevel(171, 2, 0, anyLevel) != HorazonLevel(171, 2, 1, anyLevel));
	check("Horazon picks only built levels", HorazonLevel(171, 2, 5, only182) == 182 && HorazonLevel(182, 2, 5, only182) == 0);
	check("Horazon off a tiered map: none", HorazonLevel(171, 0, 3, anyLevel) == 0 && HorazonLevel(189, 4, 3, anyLevel) == 0);

	// The map portal and the waypoint (BRODIABLO/Diablo#1986): every portal place of the game check, in Harrogath
	constexpr Spot waypoint {5114, 5069};
	check("on the pad: the waypoint takes the click", OnWaypoint({5112, 5070}, waypoint) && OnWaypoint({5121, 5076}, waypoint));
	check("beside it: the portal takes the click",
	      !OnWaypoint({5109, 5074}, waypoint) && !OnWaypoint({5121, 5065}, waypoint) && !OnWaypoint({5120, 5078}, waypoint) &&
	          !OnWaypoint({5109, 5066}, waypoint));
	check("a portal opened away is off the pad", !OnWaypoint({5102, 5036}, waypoint));
	const auto free = [](Spot wanted, Spot* found) { return *found = wanted, true; };
	check("from the pad to the clean spot on the left", PortalSpot({5112, 5070}, waypoint, free) == Spot {5109, 5074});
	check("right of the middle: to the right", PortalSpot({5116, 5068}, waypoint, free) == Spot {5119, 5064});
	bool stays = true, moved = true;
	for (int32_t x = waypoint.x - 40; x <= waypoint.x + 40; ++x) {
		for (int32_t y = waypoint.y - 40; y <= waypoint.y + 40; ++y) {
			const Spot stock {x, y}, put = PortalSpot(stock, waypoint, free);
			stays = stays && (OnWaypoint(stock, waypoint) || put == stock);
			moved = moved && !OnWaypoint(put, waypoint);
		}
	}
	check("a portal off the pad never moves", stays);
	check("a portal on the pad always leaves it", moved);
	int searches = 0;
	const auto leftBlocked = [&](Spot wanted, Spot* found) { return *found = wanted, ++searches == 2; };
	check("no free spot on the nearer side: the other side",
	      PortalSpot({5112, 5070}, waypoint, leftBlocked) == Spot {5119, 5064} && searches == 2);
	const auto leftDrifts = [&](Spot wanted, Spot* found) {
		return *found = wanted.x < waypoint.x ? Spot {5113, 5070} : wanted, true;
	};
	check("a free spot back on the pad: the other side", PortalSpot({5112, 5070}, waypoint, leftDrifts) == Spot {5119, 5064});
	const auto none = [](Spot, Spot*) { return false; };
	check("no free spot at all: D2R's own", PortalSpot({5112, 5070}, waypoint, none) == Spot {5112, 5070});

	const uint8_t live[] = {0x48, 0x8B, 0x44, 0x24, 0x78, 0x44, 0x88, 0x65, 0xA0, 0x44,
	                        0x38, 0x60, 0x01, 0x0F, 0x84, 0x10, 0x01, 0x00, 0x00};
	const uint8_t want[] = {0x44, 0x88, 0x65, 0xA0, 0x48, 0x8B, 0x4C, 0x24, 0x78, 0x22,
	                        0x41, 0x01, 0x0F, 0x84, 0x11, 0x01, 0x00, 0x00, 0x90};
	static_assert(sizeof(live) == UseConsumePatchSize && sizeof(want) == UseConsumePatchSize);
	uint8_t out[UseConsumePatchSize] = {};
	bool same = MakeUseConsumePatch(live, out);
	for (size_t i = 0; i < UseConsumePatchSize; ++i) {
		same = same && out[i] == want[i];
	}
	check("patch keeps the je target (rel + 1)", same);
	uint8_t other[UseConsumePatchSize] = {};
	for (size_t i = 0; i < UseConsumePatchSize; ++i) {
		other[i] = live[i];
	}
	other[3] = 0x25;
	check("other bytes: no patch", !MakeUseConsumePatch(other, out));
	other[3] = 0x24, other[18] = 0x80;
	check("backward je: no patch", !MakeUseConsumePatch(other, out));
	return fail == 0 ? 0 : 1;
}
