// Host self-check of the identify shortcut's rules (core-ui/binds/identify.h, BRODIABLO/Diablo#1564).
#include "binds/identify.h"
#include "native_identify.h"

#include <cstdio>

using namespace hotkeys::identify;

static int g_fail = 0;
#define CHECK(name, cond) do { if (!(cond)) { ++g_fail; std::printf("FAIL  %s\n", name); } } while (0)

static auto Item(C container, uint32_t code, int32_t quantity = 1, int32_t page = 0, uint32_t flags = 0) -> items::ItemInfo {
	items::ItemInfo item {.structSize = items::ItemInfoSize};
	item.container = container;
	item.code = code;
	item.quantity = quantity;
	item.inventoryPage = page;
	item.stateFlags = flags;
	return item;
}

int main() {
	const int almanac = Rank(Item(C::Inventory, Almanac)), scroll = Rank(Item(C::Inventory, Scroll)), belt = Rank(Item(C::Belt, Scroll, 1, -1)),
	          tome = Rank(Item(C::Inventory, Tome, 1));
	CHECK("Almanac, scroll, belt scroll, tome in this order", almanac > scroll && scroll > belt && belt > tome && tome > 0);
	CHECK("a tome's last charge counts, an empty tome does not", Rank(Item(C::Inventory, Tome, 0)) == 0);
	CHECK("nothing in the stash or Cube is a source", Rank(Item(C::PersonalStash, Scroll)) == 0 && Rank(Item(C::Cube, Tome, 20)) == 0);
	CHECK("a stack tab's item that reads as Belt is not a source", Rank(Item(C::Belt, Scroll, 1, 7)) == 0);
	CHECK("another item is not a source", Rank(Item(C::Inventory, items::MakeItemCode("tbk"), 20)) == 0);

	for (const C where : {C::Inventory, C::Cube, C::PersonalStash, C::SharedStash, C::CustomPage}) {
		CHECK("an unidentified item in a grid is a target", Target(Item(where, 1)));
		CHECK("an identified one is not", !Target(Item(where, 1, 1, 0, items::ItemStateIdentified)));
	}
	CHECK("worn, belt and vendor items are no targets", !Target(Item(C::Equipment, 1)) && !Target(Item(C::Belt, 1)) && !Target(Item(C::Vendor, 1)));

	const auto pay = [](bool spent, bool identified) {
		std::string steps;
		const bool ok = Pay([&] { steps += 's'; return spent; }, [&] { steps += 'i'; return identified; }, [&] { steps += 'r'; });
		return steps + (ok ? "+" : "-");
	};
	CHECK("a source that cannot be spent identifies nothing", pay(false, true) == "s-");
	CHECK("the source is spent, then the item identified", pay(true, true) == "si+");
	CHECK("a failed identify gives the source back", pay(true, false) == "sir-");

	// The unit D2R's item update names. The wrong one asserts on the client.
	static int player = 0, page = 0;
	constexpr D2RL::UnitHandle PlayerUnit = 1, PageUnit = 2;
	D2RL::UnitService units {};
	units.withNativeUnit = [](const D2RL::PluginContext* context, D2RL::UnitHandle unit, D2RL::Units::NativeUnitCallback callback, void* user) noexcept {
		int* const found = unit == PlayerUnit ? &player : unit == PageUnit ? &page : nullptr;
		if (found == nullptr) return D2RL::Units::Result::NotFound;
		callback(context, nullptr, reinterpret_cast<D2RL::Native::Unit*>(found), user);
		return D2RL::Units::Result::Success;
	};
	native_identify::Batch batch {.units = &units, .items = nullptr, .targets = nullptr, .player = reinterpret_cast<d2r::Unit*>(&player)};
	const auto holder = [&](C container, D2RL::UnitHandle owner) {
		items::ItemInfo item = Item(container, 1);
		item.owner = owner;
		return static_cast<void*>(native_identify::Holder(nullptr, batch, item));
	};
	CHECK("a shared page item names the page's unit", holder(C::SharedStash, PageUnit) == &page);
	CHECK("a shared page item never names the player or nobody", holder(C::SharedStash, PlayerUnit) == nullptr && holder(C::SharedStash, 9) == nullptr);
	for (const C where : {C::Inventory, C::Cube, C::PersonalStash, C::CustomPage}) CHECK("every other item names the player", holder(where, PageUnit) == &player);

	CHECK("the line is yellow", Hint("Ctrl + Right Click") == "\xEE\x81\xBE" "9Ctrl + Right Click to Identify");
	const std::string drop = "Ctrl + Right Click to Drop", move = "\xEE\x81\xBE" "0Ctrl + Left Click to Move";
	CHECK("the drop line goes, first or last", Without(drop + "\n" + move, drop) == move && Without(move + "\n" + drop, drop) == move);
	CHECK("a coloured drop line goes too", Without(move + "\n\xC3\xBF" "c5" + drop + "\nx", drop) == move + "\nx");
	CHECK("only the drop line: nothing is left", Without(drop, drop).empty());
	CHECK("other text keeps its bytes", Without(move + "\n\nx", drop) == move + "\n\nx" && Without(move, "") == move);

	const std::string old = "# PD2 inventory hotkeys\ndrop = \"ctrl+right\"\nstash = \"shift+right\"\r\nidentify = \"shift+left\"\n";
	const std::string now = "# pd2rX layout 3\n# PD2 inventory hotkeys\ndrop = \"off\"\nstash = \"shift+right\"\r\nidentify = \"ctrl+right\"\n";
	CHECK("an older file gets the new drop and identify, the rest stays", Migrate(old) == now);
	CHECK("a moved file is left alone", Migrate(now) == now);
	const std::string own = "drop = \"off\"\nidentify = \"alt+left\"";
	CHECK("the player's own binds stay", Migrate(own) == "# pd2rX layout 3\n" + own);
	const std::string choice = "ctrl+right\"\nidentify = \"shift+left\"\n";
	CHECK("a choice made after layout 2 stays", Migrate("# pd2rX layout 2\ndrop = \"" + choice) == "# pd2rX layout 3\ndrop = \"" + choice);

	// BRODIABLO/Diablo#2055: the Cube's default click moves to the left button, once
	const auto cube = [](const std::string& head, const std::string& chord, const std::string& rest = "") { return head + "stash = \"shift+right\"\r\ncube = " + chord + "\n" + rest; };
	const std::string second = "# pd2rX layout 2\r\n", third = "# pd2rX layout 3\r\n";
	Moved moved;
	CHECK("the default Cube line of layout 2 moves", Migrate(cube(second, "\"ctrl+shift+right\""), &moved) == cube(third, "\"ctrl+shift+left\"") && moved.cube && !moved.cubeKept && !moved.identify);
	CHECK("so does the one of an older file", Migrate(cube("", "'Control + Shift + Right'  # old"), &moved) == "# pd2rX layout 3\n" + cube("", "\"ctrl+shift+left\"") && moved.cube && moved.identify);
	for (const std::string chord : {"\"alt+right\"", "\"off\"", "\"ctrl+shift+alt+right\"", "\"ctrl+right\"", "\"shift+right\""}) {
		CHECK("a Cube bind of the player's own stays", Migrate(cube(second, chord), &moved) == cube(third, chord) && !moved.cube && !moved.cubeKept);
	}
	const std::string again = cube(third, "\"ctrl+shift+right\"");
	CHECK("the old click chosen after the move stays", Migrate(again) == again);
	for (const std::string other : {"identify = \"ctrl+shift+left\"\n", "stash = 'Shift + Control + Left'\n"}) {
		const std::string file = cube(second, "\"ctrl+shift+right\"", other), kept = cube(third, "\"ctrl+shift+right\"", other);
		CHECK("another action has the new click: the Cube line stays", Migrate(file, &moved) == kept && moved.cubeKept && !moved.cube);
	}
	CHECK("only the last line of a key counts", Migrate(cube(second, "\"ctrl+shift+right\"", "identify = \"ctrl+shift+left\"\nidentify = \"off\"\n"), &moved).find("cube = \"ctrl+shift+left\"") != std::string::npos && moved.cube);
	std::printf("identify: %d failure(s)\n", g_fail);
	return g_fail != 0;
}
