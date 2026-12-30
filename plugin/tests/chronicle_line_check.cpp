// The game's Chronicle command still runs, and only chat lines pushed inside it are hidden.
#include "cosmetics/chronicle_line.h"

#include <cstdio>

namespace {

int g_failures = 0;

void Check(bool ok, const char* what) {
	std::printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
	g_failures += ok ? 0 : 1;
}

}  // namespace

int main() {
	pd2::chat::ChronicleLine line;
	Check(!line.Hidden(), "a line outside the command shows");
	int runs = 0;
	bool inside = false, nested = false, afterNested = false;
	line.Dispatch([&] {
		++runs;
		inside = line.Hidden();
		line.Dispatch([&] { nested = line.Hidden(); });
		afterNested = line.Hidden();
	});
	Check(runs == 1, "the command runs once, so the find is recorded");
	Check(inside && nested && afterNested, "a line pushed inside it is hidden");
	Check(!line.Hidden(), "the next line shows");
	std::printf("%d failure(s)\n", g_failures);
	return g_failures == 0 ? 0 : 1;
}
