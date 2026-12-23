// Host self-check of the cube refusals in common/cube_refusals.h (BRODIABLO/Diablo#1489).
//   cmake -S plugin -B plugin/build -A x64 && cmake --build plugin/build --config Release --target cube_refusals_check
#include "cube_refusals.h"

#include <cstdio>
#include <initializer_list>
#include <vector>

namespace {

using pd2::cuberefuse::Code;
using pd2::cuberefuse::Item;
using pd2::cuberefuse::Refusal;

int fail = 0;

void check(const char* name, bool ok) {
	std::printf("%s %s\n", ok ? "ok  " : "FAIL", name);
	fail += ok ? 0 : 1;
}

auto Of(std::initializer_list<Item> items) -> Refusal {
	const std::vector<Item> cube(items);
	return pd2::cuberefuse::Check(cube.data(), cube.size());
}

constexpr auto Material(const char (&code)[5]) -> Item {
	return {.code = Code(code)};
}

}  // namespace

int main() {
	constexpr uint32_t Sword = Code("lsd "), Map = Code("t11 ");
	const Item plain {.code = Sword, .quality = 2};
	const Item unique {.code = Sword, .quality = 7}, set {.code = Sword, .quality = 5}, rare {.code = Sword, .quality = 6};
	const Item corrupted {.code = Sword, .quality = 7, .corrupted = true};
	const Item potion {.code = Code("gpl "), .quality = 2, .throwingPotion = true};

	check("codes read as ItemCode returns them", Code("wss ") == 0x20737377 && Code("cwss") == 0x73737763);
	check("an empty cube is not refused", Of({}) == Refusal::None);

	check("a mirrored item refuses any recipe", Of({{.code = Sword, .mirrored = true}, Material("r01 ")}) == Refusal::Mirrored);

	check("Puzzlepiece refuses a unique", Of({unique, Material("lpp ")}) == Refusal::PuzzlepieceQuality);
	check("Puzzlepiece refuses a set item", Of({Material("lpp "), set}) == Refusal::PuzzlepieceQuality);
	check("Puzzlepiece takes normal and rare items",
	      Of({plain, Material("lpp ")}) == Refusal::None && Of({rare, Material("lpp ")}) == Refusal::None);
	check("Puzzlebox and Malus take a unique",
	      Of({unique, Material("lbox")}) == Refusal::None && Of({unique, Material("lmal")}) == Refusal::None);
	check("Larzuk's items take a corrupted item", Of({{.code = Sword, .quality = 6, .corrupted = true}, Material("lpp ")}) == Refusal::None);
	check("Larzuk's items refuse a throwing potion",
	      Of({potion, Material("lbox")}) == Refusal::LarzukThrowingPotion && Of({potion, Material("lmal")}) == Refusal::LarzukThrowingPotion &&
	          Of({potion, Material("lpp ")}) == Refusal::LarzukThrowingPotion);
	check("a throwing potion alone is not refused", Of({potion, Material("r01 ")}) == Refusal::None);

	check("Fortification refuses a fortified map", Of({{.code = Map, .fortified = true}, Material("fort")}) == Refusal::AlreadyFortified);
	check("Fortification takes a map with an event", Of({{.code = Map, .forcedEvent = true}, Material("fort")}) == Refusal::None);
	check("Catalyst refuses a map with an event", Of({{.code = Map, .forcedEvent = true}, Material("iwss")}) == Refusal::AlreadyHasEvent);
	check("Catalyst takes a fortified map", Of({{.code = Map, .fortified = true}, Material("iwss")}) == Refusal::None);
	check("both take a corrupted map", Of({{.code = Map, .corrupted = true}, Material("fort")}) == Refusal::None &&
	                                       Of({{.code = Map, .corrupted = true}, Material("iwss")}) == Refusal::None);

	check("Demonic Cube refuses a corrupted unique", Of({corrupted, Material("imrn")}) == Refusal::RerollCorrupted);
	check("Demonic Cube takes a unique", Of({unique, Material("imrn")}) == Refusal::None);

	check("the Vial refuses a bow", Of({{.code = Sword, .bow = true}, Material("lsvl")}) == Refusal::CannotBeEthereal);
	check("the Vial refuses a throwing potion", Of({potion, Material("lsvl")}) == Refusal::CannotBeEthereal);
	check("the Vial refuses a Phase Blade", Of({Material("7cr "), Material("lsvl")}) == Refusal::CannotBeEthereal);
	check("the Vial refuses an indestructible item", Of({{.code = Sword, .indestructible = true}, Material("lsvl")}) == Refusal::CannotBeEthereal);
	check("the Vial takes a sword", Of({plain, Material("lsvl")}) == Refusal::None);

	check("a shard refuses a corrupted item",
	      Of({corrupted, Material("wss ")}) == Refusal::ShardCorrupted && Of({corrupted, Material("cwss")}) == Refusal::ShardCorrupted);
	check("a shard takes a unique", Of({unique, Material("wss ")}) == Refusal::None);
	check("a corrupted item with no such material is not refused", Of({corrupted, Material("r01 ")}) == Refusal::None);
	const Item circlet {.code = Code("ci0 "), .quality = 4, .circlet = true}, helm {.code = Code("cap "), .quality = 4};
	const auto craft = [](std::initializer_list<Item> items) {
		const std::vector<Item> cube(items);
		return pd2::cuberefuse::Check(cube.data(), cube.size(), true);
	};
	check("a craft refuses a circlet", craft({circlet, Material("crfb")}) == Refusal::CircletCraft);
	check("a craft takes a helm", craft({helm, Material("crfb")}) == Refusal::None);
	check("a craft takes a corrupted helm", craft({{.code = Code("cap "), .quality = 6, .corrupted = true}, Material("crfb")}) == Refusal::None);
	check("a mirrored circlet reads as mirrored", craft({{.code = Code("ci0 "), .mirrored = true, .circlet = true}, Material("crfb")}) == Refusal::Mirrored);
	check("other recipes take a circlet", Of({circlet, Material("lbox")}) == Refusal::None && Of({circlet, Material("wss ")}) == Refusal::None);
	return fail;
}
