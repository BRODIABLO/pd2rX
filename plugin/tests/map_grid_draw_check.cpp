// The Maps tab grid's drawing across games (plugin/common/map_grid_ui.inc, BRODIABLO/Diablo#1709), with widget doubles. A new
// game in the same process has new widgets that hold the layout's own pictures, and its items have other runtime IDs.
#include "map_grid.h"
#include "map_slots.h"
#include "../core-ui/stash_affinity.h"

#include <D2RLPlugin/localization.h>
#include <D2RLPlugin/widgets.h>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>

namespace {
namespace aff = pd2::affinity;
using D2RL::Widgets::Result;
using D2RL::Widgets::WidgetHandle;

const D2RL::PluginContext* g_context = nullptr;
const D2RL::WidgetService* g_widgets = nullptr;
int32_t g_tier = 0;
uint32_t g_frames = 0;

struct Named {
	const char* name;
	WidgetHandle handle = D2RL::Widgets::InvalidHandle;
};
// What a game's widgets were given since its layout loaded, by widget name
std::map<std::string, std::string> pictures, texts;
std::map<std::string, bool> usable;
std::map<WidgetHandle, std::string> widgetNames;
auto Find(Named& w) noexcept -> WidgetHandle {
	if (!w.name) return D2RL::Widgets::InvalidHandle;
	if (w.handle == D2RL::Widgets::InvalidHandle) {
		w.handle = static_cast<WidgetHandle>(widgetNames.size() + 1);
		widgetNames[w.handle] = w.name;
	}
	return w.handle;
}
void Show(Named&, bool) noexcept {}
void ShowButton(Named&, bool) noexcept {}

#include "map_grid_ui.inc"

map_grid::List stored;
int failures = 0;
void Check(bool ok, const char* name) {
	std::printf("%s %s\n", ok ? "PASS" : "FAIL", name);
	if (!ok) ++failures;
}
}  // namespace

namespace stash_affinity {
int MapCursorSlot(uint32_t*, uint32_t*) noexcept { return 0; }
bool QueueMapClick(int, uint32_t, bool, bool, uint32_t) noexcept { return true; }
bool ReadStoredMaps(int, map_grid::List& out) noexcept {
	out = stored;
	return true;
}
}  // namespace stash_affinity

int main() {
	static D2RL::WidgetService widgets {};
	widgets.serviceSize = sizeof(D2RL::WidgetService);
	widgets.serviceVersion = D2RL::WidgetService::AbiVersion;
	widgets.setWidgetVisible = [](const D2RL::PluginContext*, WidgetHandle, bool) noexcept { return Result::Success; };
	widgets.setWidgetEnabled = [](const D2RL::PluginContext*, WidgetHandle h, bool on) noexcept {
		usable[widgetNames[h]] = on;
		return Result::Success;
	};
	widgets.getWidgetRect = [](const D2RL::PluginContext*, WidgetHandle, D2RL::Widgets::Rect*) noexcept { return Result::Success; };
	widgets.setWidgetRect = [](const D2RL::PluginContext*, WidgetHandle, const D2RL::Widgets::Rect*) noexcept { return Result::Success; };
	widgets.setImageSprite = [](const D2RL::PluginContext*, WidgetHandle h, const char* file, const D2RL::Widgets::Rect*) noexcept {
		pictures[widgetNames[h]] = file;
		return Result::Success;
	};
	widgets.setText = [](const D2RL::PluginContext*, WidgetHandle h, const char* text) noexcept {
		texts[widgetNames[h]] = text;
		return Result::Success;
	};
	g_widgets = &widgets;
	static D2RL::PluginApi api {.apiSize = D2RL::PluginApiSize};
	api.queryService = [](const D2RL::PluginContext*, D2RL::ServiceId, uint32_t, const void**) noexcept {
		return D2RL::ServiceQueryResult::Unavailable;
	};
	static const D2RL::PluginContext context {.contextSize = D2RL::PluginContextSize, .api = &api};
	g_context = &context;

	stored.add({.item = 41, .units = 7, .place = 1, .kind = map_grid::Kind::Magic});
	const auto draw = [](bool reset) { DrawMapGrid(true, reset, nullptr, {}); };
	draw(true);
	const std::string art = pictures["RXGridArt1"], frame = pictures["RXGridFrame1"];
	Check(!art.empty() && !frame.empty() && texts["RXGridCount1"] == "7", "a cell gets its map's picture, frame and count");
	pictures.clear();
	texts.clear();
	draw(false);
	Check(pictures.empty() && texts.empty(), "a cell already drawn is left alone");

	// A guest's quick take holds the split map for some frames before the host's word that it may go back. A cell disabled then
	// loses D2R's pointer target, and the next right click names no cell.
	Check(usable["RXGridCell1"] && !usable["RXGridCell2"], "an empty hand can take from a filled cell only");
	const auto hold = [](int map, uint32_t accepted) {
		map_slots::acceptedCursor.store(accepted);
		DrawMapGrid(true, false, nullptr, {.held = map, .runtime = 99});
	};
	hold(13, 0);
	Check(usable["RXGridCell1"], "a held map of the grid's own keeps its cells enabled, accepted or not");
	hold(13, 99);
	Check(usable["RXGridCell1"] && usable["RXGridCell2"], "an accepted map can go into any cell");
	hold(-1, 0);
	Check(!usable["RXGridCell1"] && !usable["RXGridCell2"], "another item in hand disables every cell");
	map_slots::acceptedCursor.store(0);
	draw(false);
	Check(usable["RXGridCell1"] && pictures.empty() && texts.empty(), "none of it redraws a picture, frame or count");

	// In controller mode D2R's focus must be able to rest on every cell and arrow (#1710)
	DrawMapGrid(true, false, nullptr, {.pad = true});
	Check(usable["RXGridCell1"] && usable["RXGridCell2"] && usable["RXGridCell45"] && usable["RXGridPrev"] && usable["RXGridNext"],
	      "the pad can reach every cell and page arrow, empty ones too");
	stored.count = 0;
	map_slots::total[13].store(1);
	DrawMapGrid(true, false, nullptr, {.pad = true});
	Check(usable["RXGridCell1"] && usable["RXGridCell45"], "and every cell of an empty grid");
	draw(false);
	Check(!usable["RXGridCell1"] && !usable["RXGridCell2"], "back on the mouse an empty cell is disabled again");
	stored.add({.item = 41, .units = 7, .place = 1, .kind = map_grid::Kind::Magic});
	map_slots::total[13].store(0);
	draw(false);

	// The pad's focused cell is the highlighted one, with no pointer on the grid
	widgets.getWidgetScreenRect = [](const D2RL::PluginContext*, WidgetHandle h, D2RL::Widgets::ScreenRect* out) noexcept {
		const int cell = std::atoi(widgetNames[h].c_str() + 10) - 1;
		*out = {.x = 100.f + 10 * (cell % 15), .y = 200.f + 10 * (cell / 15), .width = 10, .height = 10};
		return Result::Success;
	};
	DrawMapGrid(true, false, nullptr, {.pad = true, .focus = 0});
	const auto* lit = map_grid::view.hovered();
	Check(lit && lit->item == 41 && map_grid::view.x == 100 && map_grid::view.y == 200, "the focused cell names its map and place");
	DrawMapGrid(true, false, nullptr, {.tracking = true, .mouse = {105, 205}, .pad = true, .focus = 16});
	Check(map_grid::view.hover == 16 && !map_grid::view.hovered() && map_grid::view.x == 110 && map_grid::view.y == 210,
	      "a pointer resting on another cell does not take the highlight");
	DrawMapGrid(true, false, nullptr, {.tracking = true, .mouse = {105, 205}, .pad = true});
	Check(map_grid::view.hover == -1, "focus off the grid highlights no cell");

	// the next game: new widgets with the layout's own pictures, the same maps
	ForgetMapGrid();
	draw(true);
	Check(pictures["RXGridArt1"] == art && pictures["RXGridFrame1"] == frame && texts["RXGridCount1"] == "7",
	      "a new game's cell gets the same picture, frame and count again");

	// the last game's item IDs: nothing on show, held or pressed widgetNames one
	map_grid::view.selected[0] = 4;
	draw(false);
	map_grid::pressed.sample(true, true, 0, 41);
	map_grid::view.hover = 0;
	Check(map_grid::view.at(0) != nullptr, "the grid names its map while on show");
	ForgetMapGrid();
	Check(!map_grid::view.at(0) && !map_grid::view.hovered() && map_grid::pressed.take(0, 55) == 55,
	      "a new game keeps no item ID of the last one");
	map_grid::view.open = true;
	Check(!map_grid::view.at(0), "not even when the grid opens again before it is read");
	Check(map_grid::view.selected[0] == 4, "each tier still remembers its map");
	return failures ? 1 : 0;
}
