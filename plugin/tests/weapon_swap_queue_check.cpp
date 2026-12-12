// Host self-check of plugin/common/weapon_swap_queue.h (BRODIABLO/Diablo#860): the upstream byte checks are kept (the pinned
// bytes pin every address the hooks use, so the feature turns off on another game image), the busy modes follow the game's own
// gate table, and the queue's timing rules hold.
#include "weapon_swap_queue.h"

#include <cstdio>
#include <cstring>
#include <iterator>

using namespace weapon_swap_queue;

static int g_pass = 0, g_fail = 0;
#define CHECK(name, cond) do { if (cond) { ++g_pass; std::printf("PASS  %s\n", name); } else { ++g_fail; std::printf("FAIL  %s\n", name); } } while (0)

namespace {

const Range* Find(uint64_t rva) {
	for (const Range& range : Ranges) {
		if (range.rva == rva) {
			return &range;
		}
	}
	return nullptr;
}

uint32_t Word(const uint8_t* p) {
	return static_cast<uint32_t>(p[0]) | static_cast<uint32_t>(p[1]) << 8 | static_cast<uint32_t>(p[2]) << 16 | static_cast<uint32_t>(p[3]) << 24;
}

}  // namespace

int main() {
	// Byte checks kept: six ranges, each with its pinned length and every hook site inside its range.
	CHECK("six byte ranges are verified before anything is hooked", std::size(Ranges) == 6);
	CHECK("the swap action range is 0x70 bytes", sizeof(SwapActionBytes) == 0x70);
	CHECK("the swap gate range is 0x170 bytes and its hook takes the first 16", sizeof(SwapGateBytes) == 0x170 && SwapGateHookBytes == 16);
	CHECK("the mouse dispatcher range is 0x40 bytes and its hook takes the first 16", sizeof(MouseActionBytes) == 0x40 && MouseActionHookBytes == 16);
	CHECK("the held button block is 0x120 bytes", sizeof(HeldButtonsBytes) == 0x120);
	CHECK("the weapon-set reader is 0x90 bytes", sizeof(ReadUiModelBoolBytes) == 0x90);
	CHECK("no range is empty and every one has a name", [] {
		for (const Range& range : Ranges) {
			if (range.size == 0 || range.bytes == nullptr || range.name == nullptr) {
				return false;
			}
		}
		return true;
	}());
	CHECK("the gate's hook bytes (register saves) hold no call or jump",
	      SwapGateBytes[0] == 0x48 && SwapGateBytes[1] == 0x89 && SwapGateBytes[5] == 0x55 && SwapGateBytes[12] == 0x48 && SwapGateBytes[15] == 0x20);
	CHECK("the dispatcher's hook bytes (register saves) hold no call or jump",
	      MouseActionBytes[0] == 0x48 && MouseActionBytes[5] == 0x55 && MouseActionBytes[15] == 0x57);

	// The call sites the hooks filter on, read from the pinned bytes
	const Range* action = Find(SwapActionRva);
	const Range* held = Find(HeldButtonsRva);
	CHECK("both ranges are found by their address", action != nullptr && held != nullptr);
	if (action != nullptr && held != nullptr) {
		CHECK("the Swap Weapons action calls the swap gate at 0x11BF3A, returning to 0x11BF3F",
		      CallTarget(action->bytes, SwapActionRva, SwapGateCallRva) == SwapGateRva && SwapGateCallRva + 5 == SwapGateReturnRva);
		CHECK("the held left button calls the mouse dispatcher at 0x8BA1A, returning to 0x8BA1F",
		      CallTarget(held->bytes, HeldButtonsRva, HeldLeftCallRva) == MouseActionRva && HeldLeftCallRva + 5 == HeldLeftReturnRva);
		CHECK("the held right button calls the mouse dispatcher at 0x8BAA7, returning to 0x8BAAC",
		      CallTarget(held->bytes, HeldButtonsRva, HeldRightCallRva) == MouseActionRva && HeldRightCallRva + 5 == HeldRightReturnRva);
		CHECK("the held left call passes kind 1 and the held right call kind 4",
		      held->bytes[HeldLeftCallRva - HeldButtonsRva - 0x12] == 0xBA && held->bytes[HeldLeftCallRva - HeldButtonsRva - 0x11] == 1 &&
		          held->bytes[HeldRightCallRva - HeldButtonsRva - 0x12] == 0xBA && held->bytes[HeldRightCallRva - HeldButtonsRva - 0x11] == 4);
		CHECK("a byte that is not a call is no call target", CallTarget(action->bytes, SwapActionRva, SwapActionRva) == 0);
	}

	// The gate's own mode table: the busy modes are exactly the ones it refuses
	CHECK("the mode table lists modes 7 to 18", sizeof(SwapGateModeTable) == 12 * 4 && SwapGateModeTableFirst == 7);
	bool tableMatches = true;
	for (int32_t mode = SwapGateModeTableFirst; mode < SwapGateModeTableFirst + 12; ++mode) {
		const uint32_t entry = Word(SwapGateModeTable + (mode - SwapGateModeTableFirst) * 4);
		const bool refuses = entry == 0x14B45D;
		const bool allows = entry == 0x14B460;
		if (!(refuses || allows) || refuses != IsBusyMode(mode)) {
			tableMatches = false;
		}
	}
	CHECK("the busy modes are the modes the gate's jump table refuses (7 to 18)", tableMatches);
	CHECK("a busy mode is an attack, cast, throw, kick, skill or sequence", IsBusyMode(7) && IsBusyMode(8) && IsBusyMode(10) && IsBusyMode(11) &&
	                                                                            IsBusyMode(12) && IsBusyMode(13) && IsBusyMode(16) && IsBusyMode(18));
	CHECK("neutral, walk, run, block and dead are not busy", !IsBusyMode(1) && !IsBusyMode(2) && !IsBusyMode(3) && !IsBusyMode(9) && !IsBusyMode(17));
	CHECK("mode names", std::strcmp(ModeName(7), "A1") == 0 && std::strcmp(ModeName(18), "SQ") == 0 && std::strcmp(ModeName(99), "??") == 0);

	// Timing: a swap queued during an attack stays while busy, a swap with no send gives up after 3 s or 0.3 s idle
	QueuedSwap q;
	q.pending = true;
	q.queuedAt = 1000;
	CHECK("a swap queued during an attack stays while the attack plays", Judge(q, 1100, 7) == Advance::Keep && q.idleSince == 0);
	CHECK("it is due right away and every 80 ms once sent", SendDue(q, 1100));
	CHECK("an idle character that the game still refuses gives up after 300 ms",
	      Judge(q, 2000, 1) == Advance::Keep && q.idleSince == 2000 && Judge(q, 2300, 1) == Advance::Keep && Judge(q, 2301, 1) == Advance::DropIdle);
	q = QueuedSwap {};
	q.pending = true;
	q.queuedAt = 1000;
	CHECK("busy again resets the idle clock", Judge(q, 1500, 1) == Advance::Keep && q.idleSince == 1500 && Judge(q, 1600, 8) == Advance::Keep && q.idleSince == 0);
	CHECK("an unsent swap is dropped 3 seconds after the press", Judge(q, 4000, 7) == Advance::Keep && Judge(q, 4001, 7) == Advance::DropLifetime);
	q = QueuedSwap {};
	q.pending = true;
	q.queuedAt = 1000;
	q.firstSendAt = 5000;
	q.lastSendAt = 5000;
	q.sends = 1;
	CHECK("a sent swap is not due again before 80 ms", !SendDue(q, 5079) && SendDue(q, 5080));
	CHECK("a sent swap is followed 1.5 seconds and then dropped", Judge(q, 6500, 1) == Advance::Keep && Judge(q, 6501, 1) == Advance::DropUnconfirmed);
	CHECK("a sent swap ignores the idle rule", Judge(q, 5500, 1) == Advance::Keep && Judge(q, 6000, 1) == Advance::Keep);

	std::printf("%d passed, %d failed\n", g_pass, g_fail);
	return g_fail == 0 ? 0 : 1;
}
