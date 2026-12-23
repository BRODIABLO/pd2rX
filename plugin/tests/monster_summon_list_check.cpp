// A monster's function 49 summon stays out of the players' target lists, a player's still joins one, and a missing call
// site leaves the rule off (BRODIABLO/Diablo#1532).
#include "../core-rules/skill/monster_summon_list.cpp"

#include <algorithm>
#include <cstdio>
#include <string>

using pd2r::monster_summon_list::JoinsList;
static_assert(JoinsList(0) && JoinsList(7) && !JoinsList(8) && !JoinsList(9) && !JoinsList(11));

namespace {

bool g_ok = true;
uint64_t g_entry = 0;
int g_failures = 0, g_joined = 0;
int32_t g_list = -1;

void StockJoin(Game*, Unit*, int32_t, int32_t list) noexcept {
	++g_joined;
	g_list = list;
}

void Check(const char* what, bool ok) {
	std::printf("%s: %s\n", ok ? "ok" : "FAIL", what);
	g_failures += ok ? 0 : 1;
}

}  // namespace

auto RedirectCall(const D2RL::PluginContext*, const char* pattern, uint32_t callAt, uint64_t entry,
                  uint64_t* original) noexcept -> bool {
	Check("the redirect aims at a call", std::string(pattern).substr(callAt * 3, 2) == "e8");
	if (!g_ok) {
		return false;
	}
	g_entry = entry;
	*original = reinterpret_cast<uint64_t>(&StockJoin);
	return true;
}

int main() {
	char report[256] = "start";
	Check("the rule installs", InstallMonsterSummonList(nullptr, report, sizeof(report)) &&
	                               std::string(report) == "start; monster-summon-list on");

	int32_t voidling[4] = {1, 960, 235, 9};  // type, class, id, mode
	int32_t viper[4] = {1, 1182, 236, 9};
	const auto join = reinterpret_cast<JoinFn>(g_entry);
	for (const int32_t list : {0, 1, 7}) {
		g_joined = 0;
		join(nullptr, reinterpret_cast<Unit*>(voidling), 0, list);
		Check("a player's summon joins the player's list", g_joined == 1 && g_list == list);
	}
	g_joined = 0;
	for (const int32_t list : {8, 9, 11, 11}) {
		join(nullptr, reinterpret_cast<Unit*>(voidling), 0, list);
		join(nullptr, reinterpret_cast<Unit*>(viper), 0, list);
	}
	Check("a monster's summon never reaches D2R's assertion", g_joined == 0);
	Check("each summon class is logged once",
	      std::ranges::count_if(g_seen, [](const auto& seen) { return seen.load() != 0; }) == 2);

	g_ok = false;
	std::snprintf(report, sizeof(report), "start");
	Check("a missing call site is reported", !InstallMonsterSummonList(nullptr, report, sizeof(report)) &&
	                                             std::string(report).find("monster-summon-list FAILED") != std::string::npos);
	return g_failures == 0 ? 0 : 1;
}
