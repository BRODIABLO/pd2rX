// The Maps tab grid's order, pages and cells (plugin/common/map_grid.h, BRODIABLO/Diablo#1709).
#include "map_grid.h"
#include "map_tab_view.h"

#include <cstdio>
#include <cstring>

namespace {
int failures = 0;
void Check(bool ok, const char* name) {
	std::printf("%s %s\n", ok ? "PASS" : "FAIL", name);
	if (!ok) ++failures;
}
}  // namespace

int main() {
	using namespace map_grid;
	Check(kindOf(2, false) == Kind::White && kindOf(4, false) == Kind::Magic && kindOf(6, false) == Kind::Rare &&
	      kindOf(7, false) == Kind::Unique, "each quality has its kind");
	Check(kindOf(4, true) == Kind::Corrupted && kindOf(6, true) == Kind::Corrupted && kindOf(7, true) == Kind::Corrupted,
	      "corrupted wins over the quality");

	List list;
	Check(list.pages() == 1 && !list.at(0, 0) && !list.add({}), "an empty grid has one page and takes no item without an ID");
	list.add({.item = 1, .units = 1, .place = 10, .kind = Kind::Magic});
	list.add({.item = 2, .units = 1, .place = 11, .kind = Kind::Rare});
	list.add({.item = 3, .units = 4, .place = 12, .kind = Kind::White});
	list.add({.item = 4, .units = 1, .place = 9, .kind = Kind::Magic});
	list.add({.item = 5, .units = 1, .place = 13, .kind = Kind::Corrupted});
	list.sort();
	const uint32_t order[] = {3, 5, 2, 4, 1};
	bool same = true;
	for (int i = 0; i < 5; ++i) same = same && list.at(0, i) && list.at(0, i)->item == order[i];
	Check(same && !list.at(0, 5), "white, corrupted, rare, magic, then storage order");

	List many;
	for (uint32_t i = 0; i < 45; ++i) many.add({.item = i + 1, .units = 1, .place = static_cast<int32_t>(i)});
	Check(many.pages() == 1 && !many.at(1, 0), "45 maps fit one page");
	many.add({.item = 46, .units = 1, .place = 45});
	many.sort();
	Check(many.pages() == 2 && many.at(1, 0)->item == 46 && !many.at(1, 1), "the 46th opens page two");
	Check(many.page(1) == 1 && many.page(7) == 1 && many.page(-1) == 0, "the shown page stays in range");
	--many.count;
	Check(many.page(1) == 0, "taking page two's last map shows page one");
	Check(!many.at(0, Cells) && !many.at(0, -1) && !many.at(-1, 0), "no map outside the grid");

	List full;
	int added = 0;
	for (uint32_t i = 0; i < 200; ++i) added += full.add({.item = i + 1, .units = 1, .place = static_cast<int32_t>(i)});
	Check(added == MaxEntries && full.pages() == 3, "a full storage page and Legacy view are all listed");

	Check(act(true, 0, 13, false) == Act::Take && act(false, 0, 13, false) == Act::None, "an empty hand takes from a filled cell only");
	Check(act(true, 13, 13, true) == Act::Put && act(false, 13, 13, true) == Act::Put, "the grid's own map is put from any cell");
	Check(act(true, 6, 13, true) == Act::None && act(true, -1, 13, true) == Act::None && act(false, 13, 13, false) == Act::None,
	      "another item, or a map the stash refuses, does nothing");
	View shown;
	for (int t = 0; t < pd2::affinity::Tiers; ++t)
		Check(pd2::affinity::BaseOf(map_slots::code(shown.selected[t])).tier == t, "each tier starts on a map of its own");

	// The pad on the Maps tab (#1710)
	namespace pad = map_tab_view;
	bool rows = true;
	for (int t = 0; t < pd2::affinity::Tiers; ++t) {
		int listed = 0, homed = 0;
		for (; listed < 10 && pad::Rows[t][listed]; ++listed)
			rows = rows && pd2::affinity::BaseOf(map_slots::code(pad::Rows[t][listed])).tier == t;
		while (pd2::affinity::BaseCode(t, homed)) ++homed;
		rows = rows && listed == homed && pad::Rows[t][0] == shown.selected[t];
	}
	Check(rows, "each tier's row holds its maps and starts on its first selection");
	Check(pad::stepMap(0, 13, 1) == 6 && pad::stepMap(0, 6, -1) == 13, "RB takes the next map of the row, LB the previous one");
	Check(pad::stepMap(0, 13, -1) == 3 && pad::stepMap(0, 3, 1) == 13 && pad::stepMap(3, 32, 1) == 30 && pad::stepMap(2, 18, -1) == 19,
	      "the row goes round from either end, short rows too");
	Check(pad::focusedCell("RXGridCell1") == 0 && pad::focusedCell("RXGridCell45") == 44 && pad::focusedCell("RXGridCell46") == -1 &&
	      pad::focusedCell("RXGridCell") == -1 && pad::focusedCell("RXGridPrev") == -1 && pad::focusedCell("") == -1,
	      "only a grid cell's focus highlights a cell");
	Check(!std::strcmp(pad::leaf("a/b/RXGridCell3"), "RXGridCell3") && !std::strcmp(pad::leaf("grid"), "grid"), "the leaf of a focus path");
	char to[24]{};
	Check(pad::refocus("RXMapSlot13", 1, 8, 1, to) && !std::strcmp(to, "RXMapSlot8"), "a map button of another tier gives way to the selected one");
	Check(!pad::refocus("RXMapSlot6", 0, 13, 1, to) && !pad::refocus("RXMapSlot41", 1, 8, 1, to), "a map or material on show keeps the focus");
	Check(pad::refocus("pd2rTier2", 1, 8, 1, to) && !std::strcmp(to, "pd2rTier2On"), "the tier stepped to shows its lit button");
	Check(pad::refocus("pd2rTier1On", 1, 8, 1, to) && !std::strcmp(to, "pd2rTier1"), "the tier left shows its plain button");
	Check(!pad::refocus("pd2rTier1", 1, 8, 1, to) && !pad::refocus("pd2rTier2On", 1, 8, 1, to), "a shown tier button keeps the focus");
	Check(pad::refocus("RXGridNext", 0, 13, 1, to) && !std::strcmp(to, "RXGridCell1") && !pad::refocus("RXGridPrev", 0, 13, 2, to),
	      "a hidden page arrow gives way to the grid");
	Check(!pad::refocus("RXGridCell45", 0, 13, 1, to) && !pad::refocus("horadriccube_grid", 0, 13, 1, to) && !pad::refocus("", 0, 13, 1, to),
	      "the grid, the Cube and no focus are left alone");

	// The pad's slot buttons (#1834). ubtm, lsvl and llmr are slots of the Materials tab
	for (const char* code : {"ubtm", "lsvl", "llmr"}) {
		const int id = map_slots::index(pd2::affinity::Code(code));
		const auto taken = pad::slotFace(id, 0, id, true, true), put = pad::slotFace(id, 1, 0, true, true),
		           empty = pad::slotFace(id, 0, 0, true, true);
		Check(map_slots::available(id, map_slots::materialsView) && !taken.drop && taken.enabled,
		      "pad, Materials, after a take: the focused button stays");
		Check(!put.drop && put.enabled && !empty.drop && empty.enabled, "pad, Materials, after a put: the focused button stays");
		const auto mouseTaken = pad::slotFace(id, 0, id, true, false), mousePut = pad::slotFace(id, 1, 0, true, false),
		           mouseEmpty = pad::slotFace(id, 0, 0, true, false);
		Check(mouseTaken.drop && !mouseTaken.enabled && !mousePut.drop && mousePut.enabled && !mouseEmpty.drop && !mouseEmpty.enabled,
		      "mouse, Materials: the drop face takes the empty slot's place, as before");
	}
	const int material = 41;  // the first map material: on every tier of the Maps tab
	Check(!pad::slotFace(material, 0, material, true, true).drop && pad::slotFace(material, 0, material, true, true).enabled &&
	      pad::slotFace(13, 0, 0, true, true).enabled, "pad, Maps: the focused button stays");
	Check(pad::slotFace(material, 0, material, true, false).drop && !pad::slotFace(material, 0, 0, true, false).enabled &&
	      pad::slotFace(13, 0, 0, true, false).enabled && !pad::slotFace(13, 0, 13, true, false).enabled,
	      "mouse, Maps: unchanged");
	Check(!pad::slotFace(material, 0, material, false, true).enabled && !pad::slotFace(material, 0, material, false, false).drop,
	      "a slot off show has no button");
	pad::PadPress a;
	Check(a.take() && a.take(), "no A seen by the listener blocks nothing");
	a.down();
	Check(a.take() && !a.take() && !a.take(), "a held or repeated A counts as one press");
	a.down();
	Check(a.take(), "the next press counts again");

	// A click names the map that was drawn when the button went down
	View turning;
	turning.open = true;
	for (uint32_t i = 0; i < 46; ++i) turning.list.add({.item = i + 1, .units = 1, .place = static_cast<int32_t>(i)});
	++turning.turned;
	Check(turning.at(0)->item == 1, "a turned page names the drawn maps until it is drawn");
	turning.settle();
	Check(turning.at(0)->item == 46 && turning.turned == 0, "then its own");
	turning.reset();
	Check(!turning.at(0) && turning.page == 0, "another map's grid names nothing until it is drawn");
	Press press;
	press.sample(true, true, 3, 70);
	press.sample(true, true, 3, 71);  // the grid changed under the held button
	press.sample(false, true, 3, 71);
	Check(press.take(3, 71) == 70 && press.take(3, 71) == 71, "a release names the map pressed, once");
	press.sample(true, true, 4, 0);
	press.sample(false, true, 4, 72);
	press.sample(false, false, 4, 72);
	Check(press.take(5, 73) == 73 && press.take(4, 72) == 0, "a cell empty at the press takes nothing");
	press.sample(true, true, 3, 70);
	press.sample(false, true, 3, 70);
	press.sample(false, true, 3, 71);
	Check(press.take(3, 71) == 71, "an old press is forgotten");

	// The Compendium's contract (map_tab_view.h)
	RXMapHover hover {.size = sizeof(RXMapHover), .item = 99};
	shown.list.add({.item = 7, .units = 4, .place = 1});
	shown.hover = 0;
	Check(!map_tab_view::hover(shown, 0, &hover) && hover.item == 0, "a grid off show has no hovered map");
	shown.open = true;
	shown.x = 10; shown.y = 20; shown.width = shown.height = 49;
	Check(map_tab_view::hover(shown, 0, &hover) && hover.item == 7 && hover.units == 4 && hover.code == map_slots::code(13) &&
	      hover.cell == 0 && hover.x == 10 && hover.y == 20 && hover.width == 49 && hover.height == 49, "the hovered cell's map and rect");
	shown.hover = 1;
	Check(!map_tab_view::hover(shown, 0, &hover) && hover.item == 0, "an empty cell has no map");
	hover.size = 8;
	Check(!map_tab_view::hover(shown, 0, &hover) && !map_tab_view::hover(shown, 0, nullptr), "an older or missing struct is refused");
	Check(map_tab_view::selectId("Map_m13") == 13 && map_tab_view::selectId("Map_m40") == 40 && !map_tab_view::selectId("Map_m41") &&
	      !map_tab_view::selectId("Map_imma") && !map_tab_view::selectId("Map_m1") && !map_tab_view::selectId("Tier1") &&
	      !map_tab_view::selectId(nullptr), "only a map's code selects");
	return failures != 0;
}
