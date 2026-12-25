// The Maps tab grid's order, pages and cells (plugin/common/map_grid.h, BRODIABLO/Diablo#1709).
#include "map_grid.h"

#include <cstdio>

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
	return failures != 0;
}
