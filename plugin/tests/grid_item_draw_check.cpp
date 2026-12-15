// Host self-check of item_quantity.h's grid item draw signature (BRODIABLO/Diablo#990): the pattern matches the pinned
// bytes of the captured game image's draw once, two copies of them are not unique, a different body matches nothing,
// and every callee the hook replays is read from the match.
#include "item_quantity.h"
#include "sig.h"

#include <cstdio>
#include <iterator>
#include <vector>

using namespace item_quantity;

static int g_pass = 0, g_fail = 0;
#define CHECK(name, cond) do { if (cond) { ++g_pass; std::printf("PASS  %s\n", name); } else { ++g_fail; std::printf("FAIL  %s\n", name); } } while (0)

namespace {

// The captured 1.4.0 Loader game image's draw (RVA 0x2a72d0), entry to the end of its item picture call, and the
// addresses it calls: for this check only, the plugin itself has no fixed RVA for them.
constexpr uint64_t CapturedDraw = 0x2a72d0, CapturedWidgetScale = 0x1e6750, CapturedBaseScale = 0x1cba904, CapturedItemCells = 0x371850,
                   CapturedItemPicture = 0x15bb80;
constexpr uint8_t CapturedBytes[] = {
    0x48, 0x85, 0xd2, 0x0f, 0x84, 0xd7, 0x00, 0x00, 0x00, 0x56, 0x57, 0x48, 0x83, 0xec, 0x68, 0x48, 0x8b, 0xf9, 0x48, 0x89,
    0x5c, 0x24, 0x60, 0x48, 0x8b, 0x49, 0x30, 0x48, 0x8b, 0xf2, 0x0f, 0x29, 0x74, 0x24, 0x50, 0xc6, 0x84, 0x24, 0x9c, 0x00,
    0x00, 0x00, 0x00, 0x48, 0x85, 0xc9, 0x74, 0x0a, 0xe8, 0x4b, 0xf4, 0xf3, 0xff, 0x0f, 0x28, 0xf0, 0xeb, 0x08, 0xf3, 0x0f,
    0x10, 0x35, 0xf2, 0x35, 0xa1, 0x01, 0xf3, 0x0f, 0x59, 0xb7, 0x80, 0x00, 0x00, 0x00, 0x4c, 0x8d, 0x0d, 0x8f, 0x60, 0xa2,
    0x01, 0x4c, 0x8d, 0x84, 0x24, 0x88, 0x00, 0x00, 0x00, 0xc7, 0x44, 0x24, 0x20, 0xac, 0x07, 0x00, 0x00, 0x48, 0x8d, 0x94,
    0x24, 0x90, 0x00, 0x00, 0x00, 0x48, 0x8b, 0xce, 0xe8, 0x0f, 0xa5, 0x0c, 0x00, 0x48, 0x8b, 0x1f, 0x48, 0x8d, 0x54, 0x24,
    0x30, 0x4c, 0x8b, 0xc6, 0x48, 0x8b, 0xcf, 0xff, 0x93, 0xc0, 0x00, 0x00, 0x00, 0x0f, 0xb6, 0x8c, 0x24, 0x90, 0x00, 0x00,
    0x00, 0x48, 0x8d, 0x54, 0x24, 0x38, 0x44, 0x0f, 0xb6, 0x84, 0x24, 0x88, 0x00, 0x00, 0x00, 0x49, 0xc1, 0xe0, 0x20, 0x4c,
    0x8b, 0x08, 0x4c, 0x0b, 0xc1, 0x48, 0x8b, 0xcf, 0xff, 0x93, 0xf8, 0x00, 0x00, 0x00, 0x8b, 0x54, 0x24, 0x3c, 0x4c, 0x8d,
    0x8c, 0x24, 0x98, 0x00, 0x00, 0x00, 0x8b, 0x44, 0x24, 0x38, 0x0f, 0x28, 0xd6, 0x48, 0xc1, 0xe2, 0x20, 0x48, 0x8b, 0xce,
    0x48, 0x0b, 0xd0, 0xe8, 0xe0, 0x47, 0xeb, 0xff,
};
static_assert(sizeof(CapturedBytes) == GridItemDrawSize);

auto Matches(const std::vector<uint8_t>& data, size_t* first) -> int {
	return sigscan::Find(data.data(), data.size(), GridItemDrawPattern, first, 64);
}

}  // namespace

int main() {
	uint8_t bytes[sigscan::MaxPattern];
	bool fixed[sigscan::MaxPattern];
	CHECK("the pattern parses to the draw's 0xd0 bytes", sigscan::Parse(GridItemDrawPattern, bytes, fixed) == static_cast<int>(GridItemDrawSize));

	// The draw inside some padding, as in the image's code section
	std::vector<uint8_t> image(0x40, 0xcc);
	image.insert(image.end(), std::begin(CapturedBytes), std::end(CapturedBytes));
	image.insert(image.end(), 0x40, 0xcc);
	size_t first = 0;
	CHECK("one match on the captured bytes", Matches(image, &first) == 1 && first == 0x40);

	const GridCallees callees = CalleesOf(image.data() + first, CapturedDraw);
	CHECK("widget scale read from the match", callees.widgetScale == CapturedWidgetScale);
	CHECK("base scale read from the match", callees.baseScale == CapturedBaseScale);
	CHECK("item cells read from the match", callees.itemCells == CapturedItemCells);
	CHECK("item picture read from the match", callees.itemPicture == CapturedItemPicture);

	// A draw that moved with its callees: rel32s and __LINE__ differ, the match and its read stay right
	std::vector<uint8_t> moved(std::begin(CapturedBytes), std::end(CapturedBytes));
	moved[0x5d] = 0x11;  // __LINE__
	moved[0x31] = 0x4b - 0x10;  // widget scale call 0x10 lower
	size_t movedAt = 0;
	CHECK("a moved draw still matches once", Matches(moved, &movedAt) == 1 && movedAt == 0);
	CHECK("its callee follows the rel32", CalleesOf(moved.data(), CapturedDraw).widgetScale == CapturedWidgetScale - 0x10);

	// Two copies: not unique, so the part stays off
	std::vector<uint8_t> twice = image;
	twice.insert(twice.end(), std::begin(CapturedBytes), std::end(CapturedBytes));
	CHECK("two copies are not unique", Matches(twice, &first) == 2);

	// A different body (another plugin's jmp at the entry, or a changed vtable slot): no match
	std::vector<uint8_t> hooked = image;
	hooked[0x40] = 0xe9;
	CHECK("a hooked entry matches nothing", Matches(hooked, &first) == 0);
	std::vector<uint8_t> slot = image;
	slot[0x40 + 0x81] = 0xc8;  // ff 93 c0 -> ff 93 c8: the item info slot moved
	CHECK("a moved vtable slot matches nothing", Matches(slot, &first) == 0);

	std::printf("%d passed, %d failed\n", g_pass, g_fail);
	return g_fail == 0 ? 0 : 1;
}
