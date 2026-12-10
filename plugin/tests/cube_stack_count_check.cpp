// What a cube item counts as (BRODIABLO/Diablo#851): a stack counts as its quantity, a tome, a throwable or ammo as one.
//   cmake -S plugin -B plugin/build -A x64 && cmake --build plugin/build --config Release --target cube_stack_count_check
#include "cube_stacks.h"

#include <cstdint>
#include <cstdio>

namespace {

using namespace pd2::cubecount;
namespace items = D2RL::Items;

int failures = 0;

void Expect(bool ok, const char* what) {
	if (!ok) {
		std::printf("FAIL: %s\n", what);
		++failures;
	}
}

// A stack of `quantity` of item `code`, whose itemtype tests answer for `type` (0: none of the two)
auto Count(const char (&code)[4], int32_t quantity, int32_t type) -> int32_t {
	return Counted(quantity, CountsAsOne(items::MakeItemCode(code[0], code[1], code[2]), [type](int32_t t) { return t == type; }));
}

}  // namespace

int main() {
	Expect(Count("r01", 5, 0) == 5, "a stack of 5 El runes counts as 5");
	Expect(Count("aqv", 250, TypeMissile) == 1, "a stack of 250 arrows counts as one");
	Expect(Count("cqv", 120, TypeMissile) == 1, "a stack of 120 bolts counts as one");
	Expect(Count("jav", 60, TypeThrown) == 1, "a stack of 60 javelins counts as one");
	Expect(Count("tbk", 12, 0) == 1, "a tome of 12 scrolls counts as one");
	Expect(Count("ibk", 0, 0) == 1, "an empty tome counts as one");
	Expect(Count("r01", 0, 0) == 1, "an item without a quantity counts as one");
	Expect(Count("r01", 1, 0) == 1, "a single rune counts as one");
	if (failures == 0) {
		std::printf("cube_stack_count_check: ok\n");
	}
	return failures == 0 ? 0 : 1;
}
