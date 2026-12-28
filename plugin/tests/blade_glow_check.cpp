// Host self-check of plugin/core-rules/cosmetics/blade_glow.h (BRODIABLO/Diablo#1868): when Holy Sword's blade glow shows.
//   cmake -S plugin -B plugin/build-checks -A x64 && cmake --build plugin/build-checks --config Release --target blade_glow_check
#include "cosmetics/blade_glow.h"

#include <cstdio>

namespace glow = pd2::glow;

static int g_pass = 0, g_fail = 0;
#define CHECK(name, cond) do { if (cond) { ++g_pass; std::printf("PASS  %s\n", name); } else { ++g_fail; std::printf("FAIL  %s\n", name); } } while (0)

int main() {
	CHECK("the state with a two-handed sword glows", glow::Wanted(true, false, 5));
	CHECK("no state, no glow", !glow::Wanted(false, false, 5));
	CHECK("a dead or dying player does not glow", !glow::Wanted(true, true, 5));
	bool other = false;
	for (int weaponClass = -1; weaponClass <= 13; ++weaponClass) other = other || (weaponClass != 5 && glow::Wanted(true, false, weaponClass));
	CHECK("empty hands and every other weapon class do not glow", !other);
	CHECK("a swap away takes it off, a swap back puts it on",
	      glow::Next(false, true) == glow::Step::Remove && glow::Next(true, false) == glow::Step::Add);
	CHECK("a glow that is right already stays as it is",
	      glow::Next(true, true) == glow::Step::None && glow::Next(false, false) == glow::Step::None);
	std::printf("%d passed, %d failed\n", g_pass, g_fail);
	return g_fail == 0 ? 0 : 1;
}
