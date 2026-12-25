// Host self-check of item_quantity.h's CellLine: a tab cell's Quantity line shows the cell's count and limit
// (BRODIABLO/Diablo#1596).
#include "item_quantity.h"

#include <cstdio>
#include <string>

static int g_fail = 0;
#define CHECK(name, cond) do { const bool ok = (cond); g_fail += !ok; std::printf("%s  %s\n", ok ? "PASS" : "FAIL", name); } while (0)

static auto Line(const std::string& line, int32_t was, int32_t wasMax, uint32_t count, uint32_t limit, uint32_t size = 128) -> std::string {
	char out[128] = {};
	const uint32_t length = item_quantity::CellLine(line, was, wasMax, count, limit, out, size);
	return length == 0 ? "" : std::string(out, length);
}

static auto Added(const std::string& body, const std::string& format, uint32_t size = 128) -> std::string {
	char out[128] = {};
	const uint32_t length = item_quantity::AddCountLine(body, format, 2, 255, out, size);
	return length == 0 ? "" : std::string(out, length);
}

static auto Code(const char* text) -> uint32_t {
	uint32_t code = 0;
	std::memcpy(&code, text, 4);
	return code;
}

#define C "\xEE\x81\xBE"
int main() {
	// Both texts as main and this listener gave them in game
	CHECK("a potion cell gets the line below its text", Added(C "0Heals 35% Life and Mana\n" C "035%", "Quantity: %d of %d") ==
	                                                        C "0Quantity: 2 of 255\nHeals 35% Life and Mana\n" C "035%");
	CHECK("a name with its own colour", Added(C "0" C "LTalic's Anguish", "Quantity: %d of %d") == C "0Quantity: 2 of 255\n" C "LTalic's Anguish");
	CHECK("a body without a colour", Added("Text", "Quantity: %d of %d") == C "0Quantity: 2 of 255\nText");
	CHECK("a format without two numbers adds nothing", Added("Text", "Quantity: %d").empty() && Added("Text", "").empty());
	CHECK("no room: no line", Added("Text", "Quantity: %d of %d", 27).empty());
	CHECK("the cells that need the line", item_quantity::IsUnstackedCell(Code("rvs ")) && item_quantity::IsUnstackedCell(Code("ua5 ")));
	CHECK("cells with a line of their own or none on purpose", !item_quantity::IsUnstackedCell(Code("pk1 ")) &&
	                                                               !item_quantity::IsUnstackedCell(Code("rvl ")) &&
	                                                               !item_quantity::IsUnstackedCell(Code("toa ")));
	CHECK("both numbers change", Line("Quantity: 20 of 20", 20, 20, 132, 255) == "Quantity: 132 of 255");
	CHECK("a number inside the limit is not the quantity", Line("Quantity: 5 of 50", 5, 50, 32, 99) == "Quantity: 32 of 99");
	CHECK("a colour code's digit stays", Line("\xEE\x81\xBE" "1Quantity: 1 of 50\n", 1, 50, 7, 50) == "\xEE\x81\xBE" "1Quantity: 7 of 50\n");
	CHECK("a line without the numbers is left alone", Line("Quantity: many", 20, 50, 32, 50).empty());
	CHECK("no room: left alone", Line("Quantity: 20 of 50", 20, 50, 32, 50, 18).empty());
	uint32_t ist = 0, scroll = 0;
	std::memcpy(&ist, "r24 ", 4);
	std::memcpy(&scroll, "rtp5", 4);
	CHECK("the cell of the item", item_quantity::IsCellOf("advancedstash_runes/r24", ist));
	CHECK("a four-letter code", item_quantity::IsCellOf("advancedstash_materials/rtp5", scroll));
	CHECK("another item's cell", !item_quantity::IsCellOf("advancedstash_runes/r25", ist));
	CHECK("not a tab cell", !item_quantity::IsCellOf("grid/r24", ist) && !item_quantity::IsCellOf("", ist));
	CHECK("no code in the name", !item_quantity::IsCellOf("advancedstash_runes", ist) && !item_quantity::IsCellOf("advancedstash_runes/", ist));
	return g_fail != 0;
}
