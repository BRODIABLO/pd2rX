// PD2's potion use in state 54 (`uninterruptable`, #3380): the two decisions potion_state54.cpp makes and its D2RCore
// gate signature, kept here for tests/potion_state54_check.cpp.
#pragma once

#include <cstdint>

namespace pd2r::potion54 {

constexpr int32_t StateUninterruptable = 54;
constexpr int32_t StatHitpoints = 6;
constexpr int32_t ModeBelt = 2;  // native item mode: stored is 0, belt is 2
constexpr uint64_t CmdUseItem = 0x20, CmdUseBeltItem = 0x26;  // client commands: use an item, use a belt item

// The host's state 54 refusal skips the item-use commands: PD2 turns 1.13c D2Game's jne at +0xcc5ae (the 0x20/0x26
// case of the client command gate +0xcc550) into two NOPs. The dead check after it stays.
constexpr auto GateSkips(uint64_t command) noexcept -> bool {
	return command == CmdUseItem || command == CmdUseBeltItem;
}

// D2RCore's host gate: mov edx,36h / call [UnitHasState slot] / nop / test eax,eax / je run / mov <flag>,1 /
// cmp r13b,26h (the command byte is r13). The return address is the nop, +11. The unit load before it and the flag
// register are left out: 1.4.0 loads rcx from [rbp+70h] and sets sil, 1.4.1 (Core +0xa55c40) loads it from rbx and
// sets r14b, and the 1.4.0 signature found nothing on 1.4.1 (BRODIABLO/Diablo#1232). r13 holds the command in both.
constexpr const char* GatePattern = "ba 36 00 00 00 ff 15 ?? ?? ?? ?? 90 85 c0 74 ?? ?? b6 01 41 80 fd 26";
constexpr int GateCallAt = 5, GateReturnAt = 11;

// ProjectDiablo.dll 0x102f3e70, PD2's stand-in for the client's "item blocked" test in belt use (1.13c D2Client
// +0x29a31): blocked while the item is pending (stat list flag 2), or while the player is uninterruptable with no life
// (stat 6 below 1).
constexpr auto BeltBlocked(bool pending, bool uninterruptable, int32_t life) noexcept -> bool {
	return pending || (uninterruptable && life < 1);
}

}  // namespace pd2r::potion54
