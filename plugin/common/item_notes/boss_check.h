// core-ui: item notes (BRODIABLO/Diablo#1540): the stats advised for the boss an entry item opens, at the tier the item is
// set to. The numbers are Erazure-Main.filter's, used with permission (NOTICE.md). The filter advises none for Uber
// Tristram (ubtm) or the Uber Ancients (uba), so they have no list.
#pragma once

#include <algorithm>
#include <string>
#include <string_view>
#include <vector>

namespace pd2rx::item_notes {

// Top to bottom; empty for any other item
inline auto BossChecklist(std::string_view code, int tier) -> std::vector<std::string> {
	const int t = std::clamp(tier, 0, 2);
	const auto percent = [](int value) { return std::to_string(value) + "%"; };
	if (code == "rtma") {
		constexpr int Above[] = {34, 38, 42}, Max[] = {80, 85, 90};
		return {"Advised for Rathma:", "Resistances: " + percent(Above[t]) + " above the cap", "Poison length reduction: 175%",
		        "Maximum resistances: " + percent(Max[t]) + " fire, " + percent(Max[t]) + " cold, 90% poison"};
	}
	if (code == "dcma") {
		constexpr int Fire[] = {85, 90, 90}, Reduction[] = {30, 50, 50};
		return {"Advised for Diablo Clone:", "Maximum fire resistance: " + percent(Fire[t]),
		        "Physical damage reduction: " + percent(Reduction[t])};
	}
	if (code == "luca") {
		constexpr const char* Absorb[] = {"0-5%", "0-5%", "5-10%"};
		constexpr int Reduction[] = {30, 50, 50}, Max[] = {85, 90, 90};
		return {"Advised for Lucion:", std::string("Lightning absorb: ") + Absorb[t], "Physical damage reduction: " + percent(Reduction[t]),
		        "Maximum lightning resistance: " + percent(Max[t])};
	}
	return {};
}

}  // namespace pd2rx::item_notes
