// The identify shortcut (Ctrl + right click, BRODIABLO/Diablo#1564): what it spends, its tooltip line and the move of an older
// shortcut file to it. These rules have no engine calls, so plugin/tests/identify_check.cpp runs them on the host.
#pragma once

#include <D2RLPlugin/api.h>
#include <D2RLPlugin/item.h>

#include <cstdint>
#include <string>
#include <string_view>

namespace hotkeys::identify {
namespace items = D2RL::Items;
using C = items::ItemContainer;

constexpr auto Almanac = items::MakeItemCode("rid");
constexpr auto Tome = items::MakeItemCode("ibk");
constexpr auto Scroll = items::MakeItemCode("isc");

// Where a target can lie: the player's own grids
constexpr uint32_t Targets = items::ContainerBit(C::Inventory) | items::ContainerBit(C::Cube) | items::ContainerBit(C::PersonalStash) |
                             items::ContainerBit(C::SharedStash) | items::ContainerBit(C::CustomPage);
constexpr uint32_t Sources = items::ContainerBit(C::Inventory) | items::ContainerBit(C::Belt);

constexpr bool Target(const items::ItemInfo& item) noexcept {
	return (items::ContainerBit(item.container) & Targets) != 0 && (item.stateFlags & items::ItemStateIdentified) == 0;
}

// The highest is used first, 0 is no source: the free Almanac, a scroll in the inventory, a scroll in the belt, then a tome
// with a charge left.
constexpr int Rank(const items::ItemInfo& item) noexcept {
	const bool pack = item.container == C::Inventory;
	if (pack && item.code == Almanac) return 4;
	if (pack && item.code == Scroll) return 3;
	// a client reads a stack tab's item as Belt too, with an inventory page (binds/item_moves.h InTab)
	if (item.container == C::Belt && item.inventoryPage < 0 && item.code == Scroll) return 2;
	return pack && item.code == Tome && item.quantity >= 1 ? 1 : 0;
}

// The order of one identify. The source is spent first, so none that cannot be spent identifies for free; an identify that
// changes nothing gives it back.
template <class SpendFn, class IdentifyFn, class RefundFn>
bool Pay(SpendFn&& spend, IdentifyFn&& identify, RefundFn&& refund) {
	if (!spend()) return false;
	if (identify()) return true;
	refund();
	return false;
}

// ---- the tooltip ----
// U+E07E and a code character is the tooltip's colour marker: 9 is yellow.
inline auto Hint(std::string_view chord) -> std::string {
	return "\xEE\x81\xBE" "9" + std::string(chord) + " to Identify";
}

// The text without its colour markers (U+E07E or U+00FF 'c', then one character) and outer blanks
inline auto Plain(std::string_view text) -> std::string {
	std::string out;
	for (size_t at = 0; at < text.size();) {
		const std::string_view rest = text.substr(at);
		if (rest.starts_with("\xEE\x81\xBE")) at += 4;
		else if (rest.starts_with("\xC3\xBF" "c")) at += 4;
		else out += text[at++];
	}
	const size_t from = out.find_first_not_of(" \t\r");
	return from == std::string::npos ? std::string {} : out.substr(from, out.find_last_not_of(" \t\r") - from + 1);
}

// The footer without the lines that read as `line`. The other lines keep their bytes.
inline auto Without(std::string_view footer, std::string_view line) -> std::string {
	const std::string wanted = Plain(line);
	std::string out;
	bool first = true;
	for (size_t at = 0; at <= footer.size();) {
		size_t end = footer.find('\n', at);
		if (end == std::string_view::npos) end = footer.size();
		const std::string_view each = footer.substr(at, end - at);
		if (wanted.empty() || Plain(each) != wanted) {
			if (!first) out += '\n';
			out += each;
			first = false;
		}
		at = end + 1;
	}
	return out;
}

// ---- core-ui-hotkeys.toml ----
inline constexpr std::string_view Layout = "# pd2rX layout 2";

// A file from before layout 2 has PD2R's drop and identify shortcuts written out as its defaults. Those two change; every other
// line stays. A file with the layout line is the player's own choice and is left alone.
inline auto Migrate(const std::string& text) -> std::string {
	if (text.find(Layout) != std::string::npos) return text;
	std::string out = std::string(Layout) + "\n";
	for (size_t at = 0; at < text.size();) {
		size_t end = text.find('\n', at);
		end = end == std::string::npos ? text.size() : end + 1;
		const std::string line = text.substr(at, end - at);
		std::string bare;
		for (const char c : line.substr(0, line.find('#'))) {
			if (c != ' ' && c != '\t' && c != '\r' && c != '\n' && c != '"' && c != '\'') bare += c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c;
		}
		if (bare == "drop=ctrl+right" || bare == "drop=control+right") out += "drop = \"off\"\n";
		else if (bare == "identify=shift+left") out += "identify = \"ctrl+right\"\n";
		else out += line;
		at = end;
	}
	return out;
}

// ---- identify.cpp ----
bool Install(const D2RL::PluginContext* context) noexcept;
// Either thread. The player carries something that identifies.
bool HasSource(D2RL::PlayerHandle player) noexcept;
// Host game thread. Spends one source and identifies the item, with the Almanac also the rest of the inventory and Cube.
bool Run(D2RL::PlayerHandle player, uint32_t id, uint32_t code) noexcept;
// The tooltip: `chord` is the shortcut as text ("Ctrl + Right Click"). D2R's own drop line goes when `hideDrop`.
bool ShowHint(const D2RL::PluginContext* context, std::string chord, bool hideDrop) noexcept;
}  // namespace hotkeys::identify
