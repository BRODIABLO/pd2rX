// BRODIABLO/Diablo#2055: the Horadric Cube's mouse shortcuts. Shift + right click on the Cube empties it into the backpack, and
// the Cube bind (Ctrl + Shift + left click by default) sends an item there. The rules below have no engine calls, so
// plugin/tests/cube_clicks_check.cpp runs them on the host. Emptying is ours, written after the idea in Skorbis' suite (MIT).
#pragma once

#include "identify.h"
#include "item_moves.h"
#include "../../merc-belt/policy.hpp"

#include <D2RLPlugin/api.h>
#include <D2RLPlugin/inventory.h>
#include <D2RLPlugin/item.h>
#include <D2RLPlugin/item_interactions.h>

#include <cstdint>
#include <string>
#include <string_view>

namespace hotkeys::cube_clicks {
namespace items = D2RL::Items;
using C = items::ItemContainer;
using D2RL::ItemInteractions::Modifier;
using D2RL::ItemInteractions::ModifierBit;

constexpr auto Box = items::MakeItemCode('b', 'o', 'x', ' ');
constexpr uint32_t Grids = items::ContainerBit(C::Inventory) | items::ContainerBit(C::Cube) | items::ContainerBit(C::PersonalStash) |
                           items::ContainerBit(C::SharedStash) | items::ContainerBit(C::CustomPage);

// A Cube that can be emptied: where a right click opens it
constexpr bool IsCube(const items::ItemInfo& item) noexcept {
	return item.code == Box && (item.container == C::Inventory || item.container == C::PersonalStash);
}

// The fixed click that empties it
constexpr bool IsEmptyClick(uint32_t mods, bool right) noexcept { return right && mods == ModifierBit(Modifier::Shift); }

// Merc Belt's fixed click, which is D2R's own to the Cube too. Its listener and core-ui's share one priority, so neither may rely on running first.
constexpr bool IsBeltClick(uint32_t mods, bool right) noexcept {
	return !right && mods == (ModifierBit(Modifier::Control) | ModifierBit(Modifier::Shift));
}

// A potion that click leaves to Merc Belt (beltLoaded: its plugin runs), in the belt's own page too, where it takes the potion
// back out. Merc Belt never looks into the Cube, so a potion there is ours.
constexpr bool BeltTakes(const items::ItemInfo& item, uint32_t mods, bool right, bool beltLoaded) noexcept {
	return beltLoaded && IsBeltClick(mods, right) && item.container != C::Cube && merc_belt::Find(item.code) != nullptr;
}

// An item the Cube bind could send into the Cube. A Gems, Materials or Runes tab's stack is no grid item.
constexpr bool CanGoIn(const items::ItemInfo& item) noexcept {
	return item.code != Box && item.container != C::Cube && (items::ContainerBit(item.container) & Grids) != 0 && !item_moves::InTab(item);
}

// U+E07E and a code character is the tooltip's colour marker: 9 is yellow.
inline auto Line(std::string_view chord, std::string_view what) -> std::string {
	return "\xEE\x81\xBE" "9" + std::string(chord) + " to " + std::string(what);
}

// D2R's own line to the Cube, by its string ("%s to Move to Cube"): that text around any click
inline auto IsCubeLine(std::string_view line, std::string_view format) -> bool {
	const std::string text = identify::Plain(line), own = identify::Plain(format);
	const size_t click = own.find("%s");
	if (click == std::string::npos || own.size() == 2) return false;
	const std::string_view before = std::string_view(own).substr(0, click), after = std::string_view(own).substr(click + 2);
	return text.starts_with(before) && text.find(after, before.size()) != std::string::npos;
}

// The footer with one line to the Cube at most: ours when it is there, else the first. keep false: with none. The other lines
// keep their bytes.
inline auto OneCubeLine(std::string_view footer, std::string_view format, std::string_view ours, bool keep) -> std::string {
	const bool added = !ours.empty() && footer.find(ours) != std::string_view::npos;
	std::string out;
	bool first = true;
	for (size_t at = 0; at <= footer.size();) {
		const size_t end = footer.find('\n', at) == std::string_view::npos ? footer.size() : footer.find('\n', at);
		const std::string_view line = footer.substr(at, end - at);
		at = end + 1;
		const bool mine = added && line.find(ours) != std::string_view::npos;
		if (mine || IsCubeLine(line, format)) {
			if (!keep || (added && !mine)) continue;
			keep = false;
		}
		if (!first) out += '\n';
		out += line;
		first = false;
	}
	return out;
}

// ---- cube_clicks.cpp ----
struct Bind {
	uint32_t mods;
	bool right, on;
	std::string chord;  // as the tooltip writes it: "Ctrl + Shift + Left Click"
};
// Needs item_moves::Install. False: no tooltip lines; the clicks work.
bool Install(const D2RL::PluginContext* context, const D2RL::InventoryService* inventory, const D2RL::ItemService* items, const Bind& bind) noexcept;
// Either thread. True when Merc Belt's plugin is loaded.
bool BeltLoaded() noexcept;
// Either thread. Something in the player's Cube fits the backpack now.
bool CanEmpty(D2RL::PlayerHandle player) noexcept;
// Host game thread. Moves each item of that player's Cube to the backpack, one transaction each: what does not fit stays inside.
// Returns how many moved; 0 also when the Cube with this id is not in from.
int Empty(D2RL::PlayerHandle player, uint32_t cubeId, C from) noexcept;
}  // namespace hotkeys::cube_clicks
