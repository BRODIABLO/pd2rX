// Host self-check of plugin/common/bulk_skill_points.h (BRODIABLO/Diablo#859): what a skill click sends.
#include "bulk_skill_points.h"

#include <cstdio>

using namespace bulk_skill_points;

static int g_pass = 0, g_fail = 0;
#define CHECK(name, cond) do { if (cond) { ++g_pass; std::printf("PASS  %s\n", name); } else { ++g_fail; std::printf("FAIL  %s\n", name); } } while (0)

int main() {
	CHECK("a plain click is D2R's packet", ExtraFor(false, 0, 5) == 0);
	CHECK("Shift + click keeps D2R's all-points packet", ExtraFor(false, AssignAllExtra, 5) == AssignAllExtra);
	CHECK("Ctrl + click of 5 sends an extra of 4", ExtraFor(true, 0, 5) == 4);
	CHECK("Ctrl + click of 1 sends a plain click", ExtraFor(true, 0, 1) == 0);
	CHECK("Ctrl + click of 20 sends an extra of 19", ExtraFor(true, 0, 20) == 19);
	CHECK("Ctrl wins over Shift", ExtraFor(true, AssignAllExtra, 5) == 4);
	CHECK("the extra never reaches the all-points value", ExtraFor(true, 0, 100000) == 0xfffe);
	CHECK("a configured 1 to 1000 is kept", ClampPerClick(1) == 1 && ClampPerClick(7) == 7 && ClampPerClick(1000) == 1000);
	CHECK("0, a negative or above 1000 falls back to 5", ClampPerClick(0) == 5 && ClampPerClick(-1) == 5 && ClampPerClick(1001) == 5);
	const uint8_t click[CommandSize] = {0x3b, 0x34, 0x12, 0, 0};
	Command sent {};
	CHECK("Ctrl changes only the extra", Rewrite(click, CommandSize, true, 300, &sent) && sent.bytes[0] == 0x3b &&
	      sent.bytes[1] == 0x34 && sent.bytes[2] == 0x12 && sent.bytes[3] == 0x2b && sent.bytes[4] == 0x01);
	const uint8_t all[CommandSize] = {0x3b, 0x34, 0x12, 0xff, 0xff};
	CHECK("without Ctrl the bytes stay D2R's", Rewrite(all, CommandSize, false, 5, &sent) && sent.bytes[3] == 0xff && sent.bytes[4] == 0xff);
	const uint8_t stat[CommandSize] = {0x3a, 0, 0, 0, 0};
	CHECK("another command or size is left alone", !Rewrite(stat, CommandSize, true, 5, &sent) && !Rewrite(click, 4, true, 5, &sent) && !Rewrite(nullptr, CommandSize, true, 5, &sent));
	std::printf("%d passed, %d failed\n", g_pass, g_fail);
	return g_fail == 0 ? 0 : 1;
}
