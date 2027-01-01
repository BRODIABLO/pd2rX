// BRODIABLO/Diablo#2055: Shift + right click on a Runes, Gems or Materials tab stack makes one Horadric Cube upgrade of it. The
// costs are read from the loaded cubemain rows: a recipe that takes some of one rune, gem, skull or rejuvenation potion and gives
// one of another. A recipe with a second ingredient (the classic gem or key ones) is never used. The rules here have no engine
// calls: plugin/tests/stash_upgrade_check.cpp runs them on the committed cubemain.txt. The place of two cubemain fields and the
// two-part stash change follow Skorbis' suite (MIT, stash_upgrade.cpp); the code is ours.
#pragma once

#include "pd2_engine.h"

#include <D2RLPlugin/api.h>
#include <D2RLPlugin/inventory.h>
#include <D2RLPlugin/item.h>

#include <cstdint>
#include <string>
#include <string_view>

namespace hotkeys::stash_upgrade {
namespace inv = D2RL::Inventory;

struct Upgrade {
	uint32_t from, to;  // item classes
	uint32_t cost;      // how many of from make one of to
	bool operator==(const Upgrade&) const = default;
};

// Of a cubemain record, beside rvas_93847/items.h
inline constexpr int CubeMinDiff = 0x1, CubeClass = 0x2, CubeVersion = 0xe, CubeFirstSeason = 0x10, CubeLastSeason = 0x12;
inline constexpr int CubeOutputs = 0x5e, CubeOutputSize = 0x5b;
inline constexpr uint8_t AnyClass = 0xff, MakesItem = 0xfc;
inline constexpr uint16_t ByCode = 1, Expansion = 100;

// True when this row, switched on for everybody, takes some of one item and gives one plain piece of another. Which items those
// may be is SameFamily's.
inline auto ReadRow(const uint8_t* row, bool classic, Upgrade* out) noexcept -> bool {
	using namespace d2r::rva;
	using d2r::At;
	const auto season = [row](int at) noexcept { return At<uint16_t>(row, at) != 0 && At<uint16_t>(row, at) != 0xffff; };
	if (row[CubeEnabled] == 0 || row[CubeMinDiff] != 0 || row[CubeClass] != AnyClass || row[CubeOp] != 0 || season(CubeFirstSeason) ||
	    season(CubeLastSeason) || (classic && At<uint16_t>(row, CubeVersion) >= Expansion)) return false;
	const uint8_t* input = row + CubeInputs;
	const uint32_t cost = input[CubeInputQty];
	if (At<uint16_t>(input, 0) != ByCode || input[6] != 0 || cost < 2 || row[CubeNumInputs] != cost) return false;
	for (int i = 1; i < 7; ++i) {
		if ((At<uint16_t>(input + i * CubeInputSize, 0) & 3) != 0) return false;
	}
	const uint8_t* made = row + CubeOutputs;
	if (row[CubeOutType] != MakesItem || made[7] > 1 || made[CubeOutputSize + 9] != 0 || made[2 * CubeOutputSize + 9] != 0) return false;
	for (int m = 0; m < 5; ++m) {
		if (At<int32_t>(row + CubeOutMods + m * CubeModSize, 0) != -1) return false;
	}
	const int32_t from = At<int32_t>(input, 2), to = At<int32_t>(made, 2);
	if (from < 0 || to < 0 || from == to) return false;
	*out = {static_cast<uint32_t>(from), static_cast<uint32_t>(to), cost};
	return true;
}

enum class State : uint8_t { Ready, Short, Full, Closed, First };  // First: ready, but the target needs a made item

// from, to: the tab's entries, null when there is none. A target that was never stored has no entry, and the loader then
// refuses to add to its count (Skorbis' finding on 1.4.2): only an item put in the tab makes the entry.
constexpr auto Check(const inv::AdvancedStashEntry* from, const inv::AdvancedStashEntry* to, uint32_t cost) noexcept -> State {
	constexpr uint32_t Old = inv::AdvancedStashRemoveOnly | inv::AdvancedStashPreviousSeason;
	const auto open = [](const inv::AdvancedStashEntry* e) noexcept { return (e->flags & inv::AdvancedStashTabAvailable) != 0 && (e->flags & Old) == 0; };
	if (from == nullptr) return State::Short;
	if (!open(from) || (to != nullptr && !open(to))) return State::Closed;
	if (from->count < cost) return State::Short;
	if (to == nullptr) return State::First;
	return to->count >= to->capacity ? State::Full : State::Ready;
}

// An item's name as the line writes it: no colours, no icons, and "Tal" for "Tal Rune"
inline auto ShortName(std::string_view name) -> std::string {
	std::string out;
	for (size_t i = 0; i < name.size();) {
		const std::string_view rest = name.substr(i);
		if (rest.starts_with("\xEE\x81\xBE") || rest.starts_with("\xC3\xBF" "c")) i += 4;  // U+E07E or "ÿc", and the colour's own letter
		else if (static_cast<uint8_t>(rest[0]) == 0xee || (static_cast<uint8_t>(rest[0]) == 0xef && rest.size() > 1 && static_cast<uint8_t>(rest[1]) < 0xa4)) i += 3;  // an icon
		else if (rest[0] == '\n' || rest[0] == '\r') ++i;
		else out += name[i++];
	}
	while (!out.empty() && out.back() == ' ') out.pop_back();
	out.erase(0, out.find_first_not_of(' ') == std::string::npos ? out.size() : out.find_first_not_of(' '));
	if (out.ends_with(" Rune")) out.resize(out.size() - 5);
	return out;
}

// ---- stash_upgrade.cpp ----
// Needs cuberecipes::Bind. False: no stack has an upgrade, so each keeps its old click.
bool Install(const D2RL::PluginContext* context, const D2RL::InventoryService* inventory, const D2RL::ItemService* items) noexcept;
// UI thread. This class has an upgrade in the local player's cube table, whether its cost is there or not.
bool Has(uint32_t classId) noexcept;
// UI thread. One upgrade: the host queues it, a guest asks for it. False when the click is D2R's (an item on the cursor).
bool Click(uint32_t classId) noexcept;
// Host game thread. Reads recipe and counts itself, and changes both counts or neither.
bool Run(D2RL::PlayerHandle player, uint32_t classId) noexcept;
// UI thread. "Upgrade (3 Tal - 1 Ral)" for this tab stack, or empty when the click would change nothing.
auto What(const D2RL::Items::ItemInfo& stack) -> std::string;
}  // namespace hotkeys::stash_upgrade
