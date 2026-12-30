// settings-host's rows without engine types (#2237): the layout widget names a row shows itself through, and the
// dropdowns' option tables. tests/settings_rows_check.cpp checks them.
#pragma once

#include <cstdint>
#include <iterator>
#include <string>
#include <vector>

namespace settings_rows {

// A toggle row's click sends PanelManager:OpenPanel:<ClickPrefix><plugin>/<key> (the core-ui padlock's route).
inline constexpr char ClickPrefix[] = "aa-settings-host/";

inline auto RowName(const std::string& plugin, const std::string& key) -> std::string {
	return plugin + "/" + key;
}

// The panel a row's widgets live in: the filter's in the host's own panel, opened from Esc > Loot Filter
// (aa-settings-host/lootfilterhd.json, #2243), the rest in Options > Gameplay.
inline constexpr char OptionsPanel[] = "GameplayOptionsPanel";
inline constexpr char LootFilterPanelId[] = "LootFilter";
inline constexpr char LootFilterPanel[] = "aa-settings-host/LootFilter";
inline auto PanelOf(const std::string& row) -> const char* {
	return row.starts_with("loot-filter/") ? LootFilterPanel : OptionsPanel;
}

// The Classic/Expansion pause layout carries RotW's Loot Filter button (#3100), but D2R opens its own filter screen for
// RotW characters only: while the filter's panel cannot open, the host hides the button there (and its divider in the
// keyboard/mouse layout). RotW's PauseLayoutGarden keeps D2R's own button.
inline constexpr char PausePanel[] = "PauseLayout";
inline constexpr const char* PauseLootFilterWidgets[] = {"LootFilter", "LootChron Separator"};
// Either pause layout opens the filter's panel and gets the pad's focus back when it closes
inline constexpr const char* PausePanels[] = {"PauseLayoutGarden", PausePanel};

// A toggle row's button is "<row>:off" (the unticked box, always shown); "<row>:on", the ticked art over it, shows the value.
inline auto ToggleWidget(const std::string& row, bool on) -> std::string {
	return row + (on ? ":on" : ":off");
}

// D2R hides, when Options > Gameplay opens, each table row that holds no widget named after one of its own settings. So a
// row's label has an empty Widget child with such a name ("AutoPartyInvite"); tools/tests/test_settings_host_rows.py checks it.
// The host logs what became of each registered row, so a hidden one shows in the log.
enum class Sight : uint8_t { Unknown, Shown, Hidden, Missing };
inline auto LayoutRow(const std::string& row) -> std::string {
	return "Row " + row;
}
inline auto SightText(const std::string& row, Sight sight) -> std::string {
	switch (sight) {
	case Sight::Shown: return "row " + row + ": shown";
	case Sight::Hidden: return "row " + row + ": NOT shown, D2R hid it (probably its layout row holds no widget named after a D2R setting)";
	case Sight::Missing: return "row " + row + ": NOT shown, the panel's layout has no such row";
	default: return "row " + row + ": not read";
	}
}

// A dropdown row is D2R's own DropdownListWidget named `widget`: the row name with ":" for "/", as D2R's child find
// reads a "/" as a path step. The host has a pick sent as <DropdownTarget>:<row>, so the layout holds no
// onUpdateMessage: a pick carries the state's index, which stops the game in a D2R command that reads a text
// (BRODIABLO/Diablo#1801). Its states are static layout text, so the layout and this table list the same options in the same order: state i stands for the owner's label labels[i].
// the filter names a filter by its "name", and adds " (<file stem>)" when two share one (a player's own filter.json named
// "PD2R Starter" lists as "PD2R Starter (Legacy)"), so a state matches either form.
// An option with no layout state (a player's own filter) gets an extra state the plugin adds at runtime (ExtraOptions).
inline constexpr char DropdownTarget[] = "aa-settings-host";
struct Dropdown {
	const char* row;
	const char* widget;
	const char* const* labels;
	const char* const* stems;  // nullptr, or one per label
	uint32_t count;
};

inline constexpr const char* LootFilterLabels[] = {"None (Off)",       "PD2R Starter",     "PD2R Regular",
                                                   "PD2R Semi strict", "PD2R Strict",      "PD2R Very strict",
                                                   "PD2R Ultra strict", "PD2R Endgame"};
inline constexpr const char* LootFilterStems[] = {"",
                                                  "pd2r-starter",     "pd2r-regular",     "pd2r-semi-strict",
                                                  "pd2r-strict",      "pd2r-very-strict", "pd2r-ultra-strict",
                                                  "pd2r-endgame"};
// core-ui's Item Notes (BRODIABLO/Diablo#1535): the states are item_notes::Mode in order.
inline constexpr const char* ItemNotesLabels[] = {"Off", "Hold key", "Always"};
inline constexpr Dropdown Dropdowns[] = {
	{"loot-filter/loot-filter_selected_filter", "loot-filter:loot-filter_selected_filter", LootFilterLabels,
	 LootFilterStems, static_cast<uint32_t>(std::size(LootFilterLabels))},
	{"core-ui/item_notes", "core-ui:item_notes", ItemNotesLabels, nullptr,
	 static_cast<uint32_t>(std::size(ItemNotesLabels))},
};

// pd2rX: the slider rows (Merc Belt). A slider's widget is named like a dropdown's, with ":" for "/".
inline constexpr const char* Sliders[] = {"ruffneckk-merc-belt/healing", "ruffneckk-merc-belt/rejuvenation"};
inline auto IsSlider(const std::string& row) -> bool {
	for (const char* s : Sliders) {
		if (row == s) {
			return true;
		}
	}
	return false;
}
inline auto SliderWidget(std::string row) -> std::string {
	if (const size_t at = row.find('/'); at != std::string::npos) {
		row[at] = ':';
	}
	return row;
}

inline auto FindDropdown(const std::string& row) -> const Dropdown* {
	for (const Dropdown& d : Dropdowns) {
		if (row == d.row) {
			return &d;
		}
	}
	return nullptr;
}

// The state that shows an owner's option label, or -1 when the layout has none.
inline auto StateOf(const Dropdown& d, const std::string& label) -> int32_t {
	for (uint32_t i = 0; i < d.count; ++i) {
		if (label == d.labels[i] ||
		    (d.stems != nullptr && d.stems[i][0] != 0 && label == std::string(d.labels[i]) + " (" + d.stems[i] + ")")) {
			return static_cast<int32_t>(i);
		}
	}
	return -1;
}

// D2R's dropdown holds at most this many states.
inline constexpr uint32_t MaxStates = 250;

// The options the layout has no state for (a player's own filter): the plugin adds them after the layout's states,
// in the owner's order, so the extra k is state d.count + k.
inline auto ExtraOptions(const Dropdown& d, const std::vector<std::string>& options) -> std::vector<std::string> {
	std::vector<std::string> extra;
	for (const std::string& option : options) {
		if (StateOf(d, option) < 0 && d.count + extra.size() < MaxStates) {
			extra.push_back(option);
		}
	}
	return extra;
}

// The state that shows the owner's option i: the layout's, else its extra state, else -1.
inline auto StateFor(const Dropdown& d, const std::vector<std::string>& options, size_t i) -> int32_t {
	if (i >= options.size()) {
		return -1;
	}
	if (const int32_t state = StateOf(d, options[i]); state >= 0) {
		return state;
	}
	uint32_t state = d.count;
	for (size_t j = 0; j < i; ++j) {
		state += StateOf(d, options[j]) < 0 ? 1 : 0;
	}
	return state < MaxStates ? static_cast<int32_t>(state) : -1;
}

// The owner's option a picked state stands for: the first one it matches, or -1.
inline auto OptionOf(const Dropdown& d, int32_t state, const std::vector<std::string>& options) -> int32_t {
	for (size_t i = 0; i < options.size(); ++i) {
		if (state >= 0 && StateFor(d, options, i) == state) {
			return static_cast<int32_t>(i);
		}
	}
	return -1;
}

}  // namespace settings_rows
