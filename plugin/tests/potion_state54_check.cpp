#include "potion_state54.h"

#include "sig.h"

#include <cstdio>
#include <cstdlib>

using namespace pd2r::potion54;

namespace {

// D2RCore's host gate, from the unit load before UnitHasState's call to the command compare: 1.4.0 (beta intake
// D2RCore.dll, file offset 0x939162) and 1.4.1 (public intake D2RCore.dll, file offset 0x95b03d, Core +0xa55c3d).
constexpr uint8_t Gate140[] = {0x48, 0x8b, 0x4d, 0x70, 0xba, 0x36, 0x00, 0x00, 0x00, 0xff, 0x15, 0x27, 0x1e, 0xec, 0xff,
                               0x90, 0x85, 0xc0, 0x74, 0x1c, 0x40, 0xb6, 0x01, 0x41, 0x80, 0xfd, 0x26};
constexpr uint8_t Gate141[] = {0x48, 0x89, 0xd9, 0xba, 0x36, 0x00, 0x00, 0x00, 0xff, 0x15, 0x05, 0xc1, 0xe9, 0xff,
                               0x90, 0x85, 0xc0, 0x74, 0x1c, 0x41, 0xb6, 0x01, 0x41, 0x80, 0xfd, 0x26};

int g_failures = 0;

void Check(bool ok, const char* what) {
	if (!ok) {
		std::printf("FAIL: %s\n", what);
		++g_failures;
	}
}

// The signature matches at `at` and its call and return offsets land on `call [slot]` and the nop after it.
void CheckGate(const uint8_t* code, size_t size, size_t at, const char* name) {
	uint8_t bytes[sigscan::MaxPattern] {};
	bool fixed[sigscan::MaxPattern] {};
	const int length = sigscan::Parse(GatePattern, bytes, fixed);
	Check(length > 0 && at + static_cast<size_t>(length) <= size, name);
	bool match = length > 0;
	for (int i = 0; match && i < length && at + i < size; ++i) {
		match = !fixed[i] || code[at + i] == bytes[i];
	}
	Check(match, name);
	Check(code[at + GateCallAt] == 0xff && code[at + GateCallAt + 1] == 0x15, name);
	Check(code[at + GateReturnAt] == 0x90, name);
}

}  // namespace

static_assert(GateSkips(CmdUseItem) && GateSkips(CmdUseBeltItem));
static_assert(!GateSkips(0x0c) && !GateSkips(0x21) && !GateSkips(0x3c) && !GateSkips(0x1f) && !GateSkips(0x126));

static_assert(!BeltBlocked(false, true, 1));     // alive and uninterruptable: the potion is used
static_assert(!BeltBlocked(false, false, 0));
static_assert(BeltBlocked(false, true, 0));      // uninterruptable with no life: blocked, as in 1.13c
static_assert(BeltBlocked(false, true, -256));
static_assert(BeltBlocked(true, false, 1 << 8));  // a pending item stays blocked
static_assert(BeltBlocked(true, true, 1 << 8));

int main() {
	CheckGate(Gate140, sizeof(Gate140), 4, "gate signature matches D2RCore 1.4.0");
	CheckGate(Gate141, sizeof(Gate141), 3, "gate signature matches D2RCore 1.4.1");
	std::printf("%s\n", g_failures == 0 ? "potion_state54_check: ok" : "potion_state54_check: FAILED");
	return g_failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
