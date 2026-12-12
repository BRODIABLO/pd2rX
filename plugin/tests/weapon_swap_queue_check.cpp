// Host self-check of plugin/common/weapon_swap_queue.h (BRODIABLO/Diablo#860): the two signatures match the pinned bytes and
// every address the hooks use is read from them; the upstream byte checks are kept (the pinned bytes pin every resolved range,
// so the feature turns off on another game image); the busy modes follow the game's own gate table; the queue's timing holds.
#include "weapon_swap_queue.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <string>
#include <vector>

using namespace weapon_swap_queue;

static int g_pass = 0, g_fail = 0;
#define CHECK(name, cond) do { if (cond) { ++g_pass; std::printf("PASS  %s\n", name); } else { ++g_fail; std::printf("FAIL  %s\n", name); } } while (0)

namespace {

// The captured 1.4.0 / 1.4.1 Loader game image's addresses, for this check only: the plugin itself has no fixed RVA.
constexpr uint64_t CapturedSwapAction = 0x11BF00, CapturedGate = 0x14B380, CapturedModeTable = 0x14B4F8, CapturedReadUiModelBool = 0x11C860,
                   CapturedMouseAction = 0x0FE3B0, CapturedHeldButtons = 0x08B990;

uint32_t Word(const uint8_t* p) {
	return static_cast<uint32_t>(p[0]) | static_cast<uint32_t>(p[1]) << 8 | static_cast<uint32_t>(p[2]) << 16 | static_cast<uint32_t>(p[3]) << 24;
}

// Whether `pattern` (sig.h format) matches `bytes` at `at`, every fixed byte equal.
bool PatternMatches(const char* pattern, const uint8_t* bytes, size_t size, size_t at) {
	size_t i = at;
	for (const char* c = pattern; *c != '\0';) {
		if (*c == ' ') {
			++c;
			continue;
		}
		if (i >= size) {
			return false;
		}
		if (c[0] != '?') {
			const unsigned value = static_cast<unsigned>(std::strtoul(std::string(c, 2).c_str(), nullptr, 16));
			if (bytes[i] != value) {
				return false;
			}
		}
		c += 2;
		++i;
	}
	return true;
}

// Every `??` covers a call target or a rip-relative operand: the masked bytes are exactly the ones a relink can move.
size_t Wildcards(const char* pattern) {
	size_t n = 0;
	for (const char* c = pattern; *c != '\0'; ++c) {
		n += *c == '?' ? 1 : 0;
	}
	return n / 2;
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

	// The signatures match the pinned bytes, and the addresses read from the resolved code are the captured image's
	CHECK("the Swap Weapons action signature covers the whole pinned action",
	      PatternMatches(SwapActionPattern, SwapActionBytes, sizeof(SwapActionBytes), 0) && Wildcards(SwapActionPattern) == 9 * 4);
	CHECK("the held button signature matches the pinned block 0x32 bytes in, and masks 20 operands",
	      PatternMatches(HeldButtonsPattern, HeldButtonsBytes, sizeof(HeldButtonsBytes), HeldButtonsPatternAt) && Wildcards(HeldButtonsPattern) == 20 * 4);
	CHECK("a signature does not match one byte off", !PatternMatches(SwapActionPattern, SwapActionBytes, sizeof(SwapActionBytes), 1));

	std::vector<uint8_t> image(0x900000, 0xCC);
	const auto place = [&image](uint64_t rva, const uint8_t* bytes, size_t size) { std::memcpy(image.data() + rva, bytes, size); };
	place(CapturedSwapAction, SwapActionBytes, sizeof(SwapActionBytes));
	place(CapturedGate, SwapGateBytes, sizeof(SwapGateBytes));
	place(CapturedModeTable, SwapGateModeTable, sizeof(SwapGateModeTable));
	place(CapturedReadUiModelBool, ReadUiModelBoolBytes, sizeof(ReadUiModelBoolBytes));
	place(CapturedMouseAction, MouseActionBytes, sizeof(MouseActionBytes));
	place(CapturedHeldButtons, HeldButtonsBytes, sizeof(HeldButtonsBytes));
	Sites s;
	CHECK("every address is read from the two anchors", Derive(image.data(), CapturedSwapAction, CapturedHeldButtons, s));
	CHECK("the action calls the swap gate at +0x3A, so the gate hook filters on the return 0x11BF3F",
	      s.gate == CapturedGate && s.gateCall + 5 == 0x11BF3F);
	CHECK("the action's other callees: input manager, local context, UI model, weapon-set reader",
	      s.inputManager == 0x144640 && s.localContext == 0x08B2D0 && s.uiModel == 0x8461C0 && s.readUiModelBool == CapturedReadUiModelBool);
	CHECK("the gate's callees and jump table: local player, unit mode, mode table",
	      s.localPlayer == 0x09A480 && s.unitMode == 0x34AB60 && s.modeTable == CapturedModeTable);
	CHECK("both held buttons call the mouse dispatcher, returning to 0x8BA1F and 0x8BAAC",
	      s.mouseAction == CapturedMouseAction && s.heldLeftCall + 5 == 0x8BA1F && s.heldRightCall + 5 == 0x8BAAC);
	CHECK("the held left call passes kind 1 and the held right call kind 4",
	      HeldButtonsBytes[HeldLeftCallAt - 0x12] == 0xBA && HeldButtonsBytes[HeldLeftCallAt - 0x11] == 1 &&
	          HeldButtonsBytes[HeldRightCallAt - 0x12] == 0xBA && HeldButtonsBytes[HeldRightCallAt - 0x11] == 4);
	CHECK("each range is checked where the anchors put it", RangeRva(s, RangeSwapGate) == CapturedGate && RangeRva(s, RangeMouseAction) == CapturedMouseAction &&
	                                                         RangeRva(s, RangeHeldButtons) == CapturedHeldButtons);
	CHECK("a byte that is not a call is no call target", CallTarget(SwapActionBytes, 0, 0) == 0);
	image[CapturedHeldButtons + HeldRightCallAt + 1] ^= 1;
	Sites moved;
	CHECK("held buttons calling two different functions turn the feature off", !Derive(image.data(), CapturedSwapAction, CapturedHeldButtons, moved));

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
