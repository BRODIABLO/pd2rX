// core-ui: pd2rX Weapon Swap Queue (BRODIABLO/Diablo#860, decided in #834), ported from CelestialRayOne's plugin
// (d2rloader_plugins, plugins/weapon-swap-queue, v1.1.0 @ 924072545985e0d1bef58c3362c1c1572531aa2e), under its MIT license:
//
// MIT License
//
// Copyright (c) 2026 Bogdan Bulai
//
// Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated
// documentation files (the "Software"), to deal in the Software without restriction, including without limitation the
// rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit
// persons to whom the Software is furnished to do so, subject to the following conditions:
//
// The above copyright notice and this permission notice shall be included in all copies or substantial portions of the
// Software.
//
// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE
// WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR
// COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR
// OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
//
// What it does: stock D2R throws away a Swap Weapons press made while the character is busy (attacking, casting, ...).
// The queue remembers one such press and performs the swap through the game's own Swap Weapons action on the first frame
// the stock rules allow it, and keeps a held attack button from starting the next attack before that (attack, swap,
// attack instead of attack, attack, attack, swap). pd2rX has no move-only DLL: its Move Only is the data-only `Force Move`
// skill, so the upstream compat shim is not ported.
//
// How the stock game decides (the addresses are RVAs of the captured game image; D2RLoader 1.3.1 and 1.4.x agree):
//   Swap Weapons action 0x11BF00: needs world (or inventory) input focus, asks the gate below, and on yes reads the active
//     weapon set from the UI model and tail-jumps into the request sender 0x1E33A0.
//   Swap gate 0x14B380 (inputManager, localDataContext) -> bool: refuses while the player mode is A1, A2, SC, TH, KK, S1-S4
//     or SQ (jump table 0x14B4F8), while a controller hold binding is active (input record +0x196C != -1), or while
//     PlayerData+0x1C8 is set.
//   Held mouse buttons: every client frame (0x8B3C0) the held left button calls the mouse action dispatcher 0x0FE3B0 with
//     kind 1 (call 0x8BA1A) and the held right button with kind 4 (call 0x8BAA7). The left path re-issues the left skill
//     even while the current attack animation is still playing, so a held button chains the next attack straight after
//     the current one and the gate never sees the character idle.
//   Server reply 0x12E1E0: the only writer of the UI weapon-set value. A changed value therefore means the swap happened.
// The request sent to the server carries the weapon set it starts from, and the server refuses a stale one, so repeating the
// same request can never swap twice; the queue resends when the server turned the first request down because its own copy
// of the animation had not finished yet.
//
// The plugin uses none of these addresses as such: it finds the Swap Weapons action and the held mouse button calls by unique
// byte signatures and reads every other address from the calls and operands in that code (Derive). Every resolved range is
// then checked against the exact bytes below before anything is installed: a signature that is not found exactly once, or
// any byte mismatch, turns the feature off and logs why. This header is the pure part (the signatures, the bytes, the
// derivation, the busy modes and the queue's timing rules), host-checked by tests/weapon_swap_queue_check.cpp.
#pragma once

#include <cstddef>
#include <cstdint>

namespace weapon_swap_queue {

// ---------------------------------------------------------------------------
// Signatures (toolkit plugin-common sig.h format, `??` = any byte). Two anchors are found by a unique byte signature;
// every other address is read from the calls and operands inside the resolved code. Each pattern is the pinned range
// below with its call targets and rip-relative operands masked. Both match exactly once in the executable sections of the
// captured 1.4.0 and 1.4.1 Loader game images (Swap Weapons action at 0x11BF00, held button pattern at 0x8B9C2).
// ---------------------------------------------------------------------------

// The whole Swap Weapons action (no arguments); the match is its entry. The weapon-set key makes it unique.
inline constexpr const char* SwapActionPattern =
	"48 83 ec 28 e8 ?? ?? ?? ?? 48 8b c8 e8 ?? ?? ?? ?? 84 c0 75 0e b9 01 00 00 00 e8 ?? ?? ?? ?? 84 c0 74 48 48 89 5c 24 20 "
	"e8 ?? ?? ?? ?? 48 8b d8 e8 ?? ?? ?? ?? 8b d0 48 8b cb e8 ?? ?? ?? ?? 48 8b 5c 24 20 84 c0 74 23 e8 ?? ?? ?? ?? 48 ba 12 82 "
	"c0 9c 8e cf d7 f2 48 8b c8 e8 ?? ?? ?? ?? 0f b6 c8 48 83 c4 28 e9 ?? ?? ?? ?? 48 83 c4 28 c3";
// Calls inside the action, as offsets from its entry.
constexpr uint32_t InputManagerCallAt = 0x28;     // -> input manager getter, passed to the gate
constexpr uint32_t LocalContextCallAt = 0x30;     // -> CLIENT_GetLocalDataContext
constexpr uint32_t SwapGateCallAt = 0x3A;         // -> client swap gate; its return address is the gate hook's filter
constexpr uint32_t UiModelCallAt = 0x48;          // -> UI model root
constexpr uint32_t ReadUiModelBoolCallAt = 0x5A;  // -> (model, key) -> byte, lookup only

// Inside the swap gate, as offsets from its entry.
constexpr uint32_t LocalPlayerCallAt = 0x17;  // -> CLIENT_GetLocalPlayer(context)
constexpr uint32_t UnitModeCallAt = 0xBD;     // -> UNITS_GetUnitMode(unit)
constexpr uint32_t ModeTableDispAt = 0xD4;    // disp32 of `mov ecx, [rdx + rax*4 + table]`: the jump table's RVA

// The held left and right mouse button calls into the mouse action dispatcher, from the client frame. The pattern starts
// HeldButtonsPatternAt bytes into the pinned held-button block (scanned at offset 0 and stepped back by hand: sig.h takes a
// negative offset only onto a function start); the call offsets are from the block's start.
inline constexpr const char* HeldButtonsPattern =
	"e8 ?? ?? ?? ?? 48 8b f8 e8 ?? ?? ?? ?? 48 8b cf 0f b7 d8 e8 ?? ?? ?? ?? 85 c0 75 41 e8 ?? ?? ?? ?? 89 44 24 50 e8 ?? ?? ?? ?? "
	"48 8d 54 24 4c 89 44 24 4c 48 8d 4c 24 50 e8 ?? ?? ?? ?? 84 c0 74 1c 44 8b 4c 24 4c ba 01 00 00 00 44 8b 44 24 50 48 8b cf "
	"66 89 5c 24 20 e8 ?? ?? ?? ?? 83 3d ?? ?? ?? ?? 00 0f 84 ?? ?? ?? ?? 83 3d ?? ?? ?? ?? 00 c7 05 ?? ?? ?? ?? 08 00 00 00 74 6d "
	"8b 0d ?? ?? ?? ?? c7 05 ?? ?? ?? ?? 01 00 00 00 e8 ?? ?? ?? ?? 48 8b f8 e8 ?? ?? ?? ?? 48 8b cf 0f b7 d8 e8 ?? ?? ?? ?? 85 c0 "
	"75 41 e8 ?? ?? ?? ?? 89 44 24 58 e8 ?? ?? ?? ?? 48 8d 54 24 54 89 44 24 54 48 8d 4c 24 58 e8 ?? ?? ?? ?? 84 c0 74 1c 44 8b "
	"4c 24 54 ba 04 00 00 00 44 8b 44 24 58 48 8b cf 66 89 5c 24 20 e8 ?? ?? ?? ??";
constexpr int32_t HeldButtonsPatternAt = 0x32;
constexpr uint32_t HeldLeftCallAt = 0x8A;    // the held left button call (kind 1)
constexpr uint32_t HeldRightCallAt = 0x117;  // the held right button call (kind 4)

// UI model key of the active weapon set (0 or 1).
constexpr uint64_t WeaponSetKey = 0xF2D7CF8E9CC08212ULL;

// Input manager: one 0xB8-byte record per local data context; the held controller binding id sits at +0x196C from the
// manager base (-1 = none).
constexpr uintptr_t InputRecordStride = 0xB8;
constexpr uintptr_t HeldInputOffset = 0x196C;
constexpr uint32_t MaxLocalContexts = 8;  // the gate asserts context < 8
constexpr int32_t NoHeldInput = -1;
constexpr int32_t HeldInputUnknown = INT32_MIN;

// Player modes (plrmode.txt order).
constexpr int32_t ModeDeath = 0;  // DT
constexpr int32_t ModeDead = 17;  // DD

constexpr auto IsBusyMode(int32_t mode) noexcept -> bool {
	switch (mode) {
		case 7:   // A1
		case 8:   // A2
		case 10:  // SC
		case 11:  // TH
		case 12:  // KK
		case 13:  // S1
		case 14:  // S2
		case 15:  // S3
		case 16:  // S4
		case 18:  // SQ
			return true;
		default:
			return false;
	}
}

constexpr auto ModeName(int32_t mode) noexcept -> const char* {
	constexpr const char* names[] = {"DT", "NU", "WL", "RN", "GH", "TN", "TW", "A1", "A2", "BL",
	                                 "SC", "TH", "KK", "S1", "S2", "S3", "S4", "DD", "SQ", "KB"};
	return (mode >= 0 && mode < 20) ? names[mode] : "??";
}

// ---------------------------------------------------------------------------
// Queue timing. Internal design constants, not settings.
// ---------------------------------------------------------------------------

constexpr uint64_t QueueLifetimeMs = 3000;  // an unsent swap must become sendable within this
constexpr uint64_t IdleGiveUpMs = 300;      // idle but still refused by the game: give up
constexpr uint64_t ResendIntervalMs = 80;   // resend while unconfirmed (two server frames)
constexpr uint64_t ConfirmWindowMs = 1500;  // stop resending after this

struct QueuedSwap {
	bool pending = false;
	void* player = nullptr;  // local player unit at the press
	uint8_t weaponSet = 0;   // weapon set at the press
	uint64_t queuedAt = 0;
	uint64_t idleSince = 0;  // first moment seen idle while still unsent
	uint64_t firstSendAt = 0;
	uint64_t lastSendAt = 0;
	uint32_t sends = 0;
	bool heldLogged = false;
};

enum class Advance { Keep, DropLifetime, DropIdle, DropUnconfirmed };

// One look at a pending swap that is still on its starting weapon set: whether it stays, and why it is dropped. Before the
// first send the swap lives 3 seconds and gives up after 0.3 seconds standing idle while the game still refuses it; after
// the first send it is followed for 1.5 seconds. Updates the idle clock.
constexpr auto Judge(QueuedSwap& q, uint64_t now, int32_t mode) noexcept -> Advance {
	if (q.sends == 0) {
		if (now - q.queuedAt > QueueLifetimeMs) {
			return Advance::DropLifetime;
		}
		if (IsBusyMode(mode)) {
			q.idleSince = 0;
		} else if (q.idleSince == 0) {
			q.idleSince = now;
		} else if (now - q.idleSince > IdleGiveUpMs) {
			return Advance::DropIdle;
		}
	} else if (now - q.firstSendAt > ConfirmWindowMs) {
		return Advance::DropUnconfirmed;
	}
	return Advance::Keep;
}

// Whether the stock action runs now: the first send, or a resend every 80 ms until the server confirms.
constexpr auto SendDue(const QueuedSwap& q, uint64_t now) noexcept -> bool {
	return q.sends == 0 || now - q.lastSendAt >= ResendIntervalMs;
}

// ---------------------------------------------------------------------------
// Exact bytes of the captured game image, one range per surface this feature uses.
// ---------------------------------------------------------------------------

// Whole Swap Weapons action 0x11BF00..0x11BF6F. Pins the gate call site and every callee this feature also calls (input
// manager, local context, gate, UI model root, weapon-set reader) plus the weapon-set key.
inline constexpr uint8_t SwapActionBytes[] = {
	0x48, 0x83, 0xEC, 0x28, 0xE8, 0x87, 0x0F, 0x02, 0x00, 0x48, 0x8B, 0xC8, 0xE8, 0x4F, 0x1F, 0x02, 0x00, 0x84, 0xC0, 0x75,
	0x0E, 0xB9, 0x01, 0x00, 0x00, 0x00, 0xE8, 0xE1, 0x25, 0xFB, 0xFF, 0x84, 0xC0, 0x74, 0x48, 0x48, 0x89, 0x5C, 0x24, 0x20,
	0xE8, 0x13, 0x87, 0x02, 0x00, 0x48, 0x8B, 0xD8, 0xE8, 0x9B, 0xF3, 0xF6, 0xFF, 0x8B, 0xD0, 0x48, 0x8B, 0xCB, 0xE8, 0x41,
	0xF4, 0x02, 0x00, 0x48, 0x8B, 0x5C, 0x24, 0x20, 0x84, 0xC0, 0x74, 0x23, 0xE8, 0x73, 0xA2, 0x72, 0x00, 0x48, 0xBA, 0x12,
	0x82, 0xC0, 0x9C, 0x8E, 0xCF, 0xD7, 0xF2, 0x48, 0x8B, 0xC8, 0xE8, 0x01, 0x09, 0x00, 0x00, 0x0F, 0xB6, 0xC8, 0x48, 0x83,
	0xC4, 0x28, 0xE9, 0x35, 0x74, 0x0C, 0x00, 0x48, 0x83, 0xC4, 0x28, 0xC3,
};

// Swap gate 0x14B380..0x14B4EF. Pins the held-input offset 0x196C, the PlayerData+0x1C8 read, the local-player and
// unit-mode callees and the jump table base. The first 16 bytes (register saves and stack setup, no relative operands) are
// where the hook goes.
inline constexpr uint8_t SwapGateBytes[] = {
	0x48, 0x89, 0x5C, 0x24, 0x20, 0x55, 0x56, 0x57, 0x41, 0x56, 0x41, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0xF1, 0x8B,
	0xDA, 0x8B, 0xCA, 0xE8, 0xE4, 0xF0, 0xF4, 0xFF, 0x48, 0x89, 0x5C, 0x24, 0x50, 0x48, 0x8B, 0xF8, 0x48, 0x83, 0xFB, 0x08,
	0x72, 0x19, 0x48, 0x8D, 0x44, 0x24, 0x50, 0x48, 0x8D, 0x4C, 0x24, 0x60, 0x48, 0x89, 0x44, 0x24, 0x60, 0xE8, 0x32, 0x7B,
	0xFF, 0xFF, 0x84, 0xC0, 0x74, 0x01, 0xCC, 0x48, 0x69, 0x6C, 0x24, 0x50, 0xB8, 0x00, 0x00, 0x00, 0x44, 0x8B, 0xBC, 0x2E,
	0x6C, 0x19, 0x00, 0x00, 0x48, 0x85, 0xFF, 0x74, 0x0C, 0x48, 0x8B, 0xCF, 0xE8, 0xEF, 0x05, 0x20, 0x00, 0x85, 0xC0, 0x74,
	0x19, 0x48, 0x8D, 0x4C, 0x24, 0x58, 0xC6, 0x44, 0x24, 0x58, 0x00, 0xE8, 0x6C, 0xE1, 0xFA, 0xFF, 0x84, 0xC0, 0x74, 0x01,
	0xCC, 0x48, 0x85, 0xFF, 0x74, 0x37, 0x48, 0x8B, 0xCF, 0xE8, 0xCA, 0x05, 0x20, 0x00, 0x85, 0xC0, 0x75, 0x2B, 0x48, 0x83,
	0x7F, 0x10, 0x00, 0x75, 0x13, 0x48, 0x8D, 0x4C, 0x24, 0x58, 0x88, 0x44, 0x24, 0x58, 0xE8, 0x71, 0xDE, 0xFA, 0xFF, 0x84,
	0xC0, 0x74, 0x01, 0xCC, 0x48, 0x8B, 0x47, 0x10, 0x48, 0x85, 0xC0, 0x74, 0x08, 0x8B, 0x98, 0xC8, 0x01, 0x00, 0x00, 0xEB,
	0x02, 0x33, 0xDB, 0x48, 0x8B, 0xCF, 0x45, 0x32, 0xF6, 0xE8, 0x1E, 0xF7, 0x1F, 0x00, 0x83, 0xC0, 0xF9, 0x83, 0xF8, 0x0B,
	0x77, 0x16, 0x48, 0x8D, 0x15, 0xAF, 0x4B, 0xEB, 0xFF, 0x8B, 0x8C, 0x82, 0xF8, 0xB4, 0x14, 0x00, 0x48, 0x03, 0xCA, 0xFF,
	0xE1, 0x41, 0xB6, 0x01, 0x41, 0x83, 0xFF, 0xFF, 0x75, 0x10, 0x85, 0xDB, 0x75, 0x0C, 0x45, 0x84, 0xF6, 0x75, 0x07, 0xB3,
	0x01, 0x0F, 0xB6, 0xFB, 0xEB, 0x28, 0x32, 0xD2, 0x40, 0x32, 0xFF, 0x41, 0x83, 0xFF, 0xFF, 0x74, 0x17, 0x8B, 0x8C, 0x2E,
	0x6C, 0x19, 0x00, 0x00, 0xE8, 0x53, 0xC9, 0xFC, 0xFF, 0x84, 0xC0, 0x0F, 0x94, 0xC2, 0x84, 0xC0, 0x40, 0x0F, 0x95, 0xC7,
	0x32, 0xDB, 0x84, 0xD2, 0x74, 0x1F, 0x4C, 0x8D, 0x85, 0x8C, 0x19, 0x00, 0x00, 0x41, 0xB1, 0x01, 0x48, 0x8D, 0x95, 0x7C,
	0x19, 0x00, 0x00, 0x4C, 0x03, 0xC6, 0x48, 0x03, 0xD6, 0x48, 0x8B, 0xCE, 0xE8, 0xF3, 0xEC, 0xFF, 0xFF, 0x40, 0x84, 0xFF,
	0x74, 0x1F, 0x4C, 0x8D, 0x85, 0x90, 0x19, 0x00, 0x00, 0x45, 0x33, 0xC9, 0x48, 0x8D, 0x95, 0x84, 0x19, 0x00, 0x00, 0x4C,
	0x03, 0xC6, 0x48, 0x03, 0xD6, 0x48, 0x8B, 0xCE, 0xE8, 0xCF, 0xEC, 0xFF, 0xFF, 0x0F, 0xB6, 0xC3, 0x48, 0x8B, 0x5C, 0x24,
	0x68, 0x48, 0x83, 0xC4, 0x20, 0x41, 0x5F, 0x41,
};
constexpr uint32_t SwapGateHookBytes = 16;

// Gate jump table for modes 7..18: 0x14B45D = refuse, 0x14B460 = allow.
// Refuse: 7 A1, 8 A2, 10 SC, 11 TH, 12 KK, 13 S1, 14 S2, 15 S3, 16 S4, 18 SQ. Allow: 9 BL, 17 DD.
inline constexpr uint8_t SwapGateModeTable[] = {
	0x5D, 0xB4, 0x14, 0x00, 0x5D, 0xB4, 0x14, 0x00, 0x60, 0xB4, 0x14, 0x00, 0x5D, 0xB4, 0x14, 0x00,
	0x5D, 0xB4, 0x14, 0x00, 0x5D, 0xB4, 0x14, 0x00, 0x5D, 0xB4, 0x14, 0x00, 0x5D, 0xB4, 0x14, 0x00,
	0x5D, 0xB4, 0x14, 0x00, 0x5D, 0xB4, 0x14, 0x00, 0x60, 0xB4, 0x14, 0x00, 0x5D, 0xB4, 0x14, 0x00,
};
constexpr int32_t SwapGateModeTableFirst = 7;  // the table's first mode

// Weapon-set reader 0x11C860..0x11C8EF: hash lookup, no insertion.
inline constexpr uint8_t ReadUiModelBoolBytes[] = {
	0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x4C, 0x8B, 0x49, 0x08, 0x4C, 0x8B, 0xC2, 0x4D, 0x85, 0xC9, 0x0F, 0x84, 0x98, 0x00,
	0x00, 0x00, 0x48, 0x8B, 0xC2, 0x48, 0xC1, 0xE8, 0x21, 0x48, 0x33, 0xC2, 0x48, 0xBA, 0xCD, 0x8C, 0x55, 0xED, 0xD7, 0xAF,
	0x51, 0xFF, 0x48, 0x0F, 0xAF, 0xC2, 0x48, 0x8B, 0xD0, 0x48, 0xC1, 0xEA, 0x21, 0x48, 0x33, 0xD0, 0x48, 0xB8, 0x53, 0xEC,
	0x85, 0x1A, 0xFE, 0xB9, 0xCE, 0xC4, 0x48, 0x0F, 0xAF, 0xD0, 0x48, 0x8B, 0xC2, 0x48, 0xC1, 0xE8, 0x21, 0x48, 0x33, 0xD0,
	0x48, 0x8B, 0x01, 0x48, 0xFF, 0xC8, 0x48, 0x23, 0xC2, 0x49, 0x8D, 0x0C, 0xC1, 0x49, 0x8B, 0x04, 0xC1, 0x48, 0x85, 0xC0,
	0x74, 0x11, 0x4C, 0x3B, 0x40, 0x08, 0x74, 0x0B, 0x48, 0x8B, 0xC8, 0x48, 0x8B, 0x00, 0x48, 0x85, 0xC0, 0x75, 0xEF, 0x48,
	0x8B, 0x19, 0x48, 0x85, 0xDB, 0x74, 0x2F, 0x48, 0x83, 0x7B, 0x10, 0x00, 0x75, 0x14, 0x48, 0x8D, 0x4C, 0x24, 0x30, 0xC6,
	0x44, 0x24, 0x30, 0x00,
};

// Mouse action dispatcher entry 0x0FE3B0..0x0FE3EF. The first 16 bytes (register saves, no relative operands) are where
// the hook goes.
inline constexpr uint8_t MouseActionBytes[] = {
	0x48, 0x89, 0x5C, 0x24, 0x10, 0x55, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57, 0x48, 0x8D, 0xAC, 0x24,
	0xC0, 0xFB, 0xFF, 0xFF, 0x48, 0x81, 0xEC, 0x40, 0x05, 0x00, 0x00, 0x48, 0x8B, 0x05, 0xF2, 0xCE, 0x8C, 0x02, 0x48, 0x33,
	0xC4, 0x48, 0x89, 0x85, 0x30, 0x04, 0x00, 0x00, 0x41, 0x8B, 0xD9, 0x4C, 0x63, 0xF2, 0x89, 0x5D, 0x90, 0x45, 0x8B, 0xE8,
	0x4C, 0x8B, 0xE1, 0xE8,
};
constexpr uint32_t MouseActionHookBytes = 16;

// Held mouse button block of the client frame 0x8B990..0x8BAAF: pins the two calls into the dispatcher (0x8BA1A kind 1,
// 0x8BAA7 kind 4) and therefore the two return addresses the hook filters on.
inline constexpr uint8_t HeldButtonsBytes[] = {
	0x0F, 0x84, 0x89, 0x00, 0x00, 0x00, 0x83, 0x3D, 0x27, 0x7A, 0x99, 0x02, 0x00, 0xC7, 0x05, 0xA1, 0x77, 0x20, 0x02, 0x08,
	0x00, 0x00, 0x00, 0x74, 0x76, 0x83, 0x3D, 0xCC, 0x7A, 0x99, 0x02, 0x00, 0x75, 0x6D, 0x8B, 0x0D, 0x4C, 0x7D, 0x99, 0x02,
	0xC7, 0x05, 0xBE, 0x7A, 0x99, 0x02, 0x01, 0x00, 0x00, 0x00, 0xE8, 0xB9, 0xEA, 0x00, 0x00, 0x48, 0x8B, 0xF8, 0xE8, 0x01,
	0xF6, 0xFF, 0xFF, 0x48, 0x8B, 0xCF, 0x0F, 0xB7, 0xD8, 0xE8, 0xF6, 0xFF, 0x2B, 0x00, 0x85, 0xC0, 0x75, 0x41, 0xE8, 0x0D,
	0x38, 0x0C, 0x00, 0x89, 0x44, 0x24, 0x50, 0xE8, 0x14, 0x38, 0x0C, 0x00, 0x48, 0x8D, 0x54, 0x24, 0x4C, 0x89, 0x44, 0x24,
	0x4C, 0x48, 0x8D, 0x4C, 0x24, 0x50, 0xE8, 0xD1, 0x39, 0x00, 0x00, 0x84, 0xC0, 0x74, 0x1C, 0x44, 0x8B, 0x4C, 0x24, 0x4C,
	0xBA, 0x01, 0x00, 0x00, 0x00, 0x44, 0x8B, 0x44, 0x24, 0x50, 0x48, 0x8B, 0xCF, 0x66, 0x89, 0x5C, 0x24, 0x20, 0xE8, 0x91,
	0x29, 0x07, 0x00, 0x83, 0x3D, 0x52, 0x7A, 0x99, 0x02, 0x00, 0x0F, 0x84, 0x80, 0x00, 0x00, 0x00, 0x83, 0x3D, 0x91, 0x79,
	0x99, 0x02, 0x00, 0xC7, 0x05, 0x57, 0x7A, 0x20, 0x02, 0x08, 0x00, 0x00, 0x00, 0x74, 0x6D, 0x8B, 0x0D, 0xBF, 0x7C, 0x99,
	0x02, 0xC7, 0x05, 0x35, 0x7A, 0x99, 0x02, 0x01, 0x00, 0x00, 0x00, 0xE8, 0x2C, 0xEA, 0x00, 0x00, 0x48, 0x8B, 0xF8, 0xE8,
	0x74, 0xF5, 0xFF, 0xFF, 0x48, 0x8B, 0xCF, 0x0F, 0xB7, 0xD8, 0xE8, 0x69, 0xFF, 0x2B, 0x00, 0x85, 0xC0, 0x75, 0x41, 0xE8,
	0x80, 0x37, 0x0C, 0x00, 0x89, 0x44, 0x24, 0x58, 0xE8, 0x87, 0x37, 0x0C, 0x00, 0x48, 0x8D, 0x54, 0x24, 0x54, 0x89, 0x44,
	0x24, 0x54, 0x48, 0x8D, 0x4C, 0x24, 0x58, 0xE8, 0x44, 0x39, 0x00, 0x00, 0x84, 0xC0, 0x74, 0x1C, 0x44, 0x8B, 0x4C, 0x24,
	0x54, 0xBA, 0x04, 0x00, 0x00, 0x00, 0x44, 0x8B, 0x44, 0x24, 0x58, 0x48, 0x8B, 0xCF, 0x66, 0x89, 0x5C, 0x24, 0x20, 0xE8,
	0x04, 0x29, 0x07, 0x00, 0xBA, 0x01, 0x00, 0x00,
};

// The byte ranges the feature verifies, at the addresses the signatures resolved, before it hooks anything.
enum RangeId { RangeSwapAction, RangeSwapGate, RangeModeTable, RangeReadUiModelBool, RangeMouseAction, RangeHeldButtons, RangeCount };
struct Range {
	const uint8_t* bytes;
	uint32_t size;
	const char* name;
};
inline constexpr Range Ranges[RangeCount] = {
	{SwapActionBytes, sizeof(SwapActionBytes), "Swap Weapons action"},
	{SwapGateBytes, sizeof(SwapGateBytes), "swap gate"},
	{SwapGateModeTable, sizeof(SwapGateModeTable), "swap gate mode table"},
	{ReadUiModelBoolBytes, sizeof(ReadUiModelBoolBytes), "weapon-set reader"},
	{MouseActionBytes, sizeof(MouseActionBytes), "mouse action dispatcher"},
	{HeldButtonsBytes, sizeof(HeldButtonsBytes), "held mouse button block"},
};

// The relative call at `callRva` inside code that starts at `base`: where it lands, or 0 when the byte there is not a call
// (0xE8). The plugin reads the live code with it; a host check reads the pinned bytes with it to prove the derivation.
constexpr auto CallTarget(const uint8_t* bytes, uint64_t base, uint64_t callRva) noexcept -> uint64_t {
	const uint64_t at = callRva - base;
	if (bytes[at] != 0xE8) {
		return 0;
	}
	const int32_t rel = static_cast<int32_t>(static_cast<uint32_t>(bytes[at + 1]) | static_cast<uint32_t>(bytes[at + 2]) << 8 |
	                                         static_cast<uint32_t>(bytes[at + 3]) << 16 | static_cast<uint32_t>(bytes[at + 4]) << 24);
	return callRva + 5 + static_cast<int64_t>(rel);
}

// The little-endian uint32 at `at` (the mode table's disp32).
constexpr auto Word(const uint8_t* bytes, uint64_t at) noexcept -> uint32_t {
	return static_cast<uint32_t>(bytes[at]) | static_cast<uint32_t>(bytes[at + 1]) << 8 | static_cast<uint32_t>(bytes[at + 2]) << 16 |
	       static_cast<uint32_t>(bytes[at + 3]) << 24;
}

// Every address the feature uses, as RVAs, read from the two signature matches.
struct Sites {
	uint64_t swapAction = 0, gateCall = 0, gate = 0, modeTable = 0, readUiModelBool = 0;
	uint64_t inputManager = 0, localContext = 0, uiModel = 0, localPlayer = 0, unitMode = 0;
	uint64_t heldButtons = 0, heldLeftCall = 0, heldRightCall = 0, mouseAction = 0;
};

// Fills `s` from the action's RVA, the held block's RVA and the image mapped at `image` (RVA 0). False when a call that
// should be there is not a call or the two held buttons call different functions.
constexpr auto Derive(const uint8_t* image, uint64_t swapAction, uint64_t heldButtons, Sites& s) noexcept -> bool {
	s.swapAction = swapAction;
	s.inputManager = CallTarget(image, 0, swapAction + InputManagerCallAt);
	s.localContext = CallTarget(image, 0, swapAction + LocalContextCallAt);
	s.gateCall = swapAction + SwapGateCallAt;
	s.gate = CallTarget(image, 0, s.gateCall);
	s.uiModel = CallTarget(image, 0, swapAction + UiModelCallAt);
	s.readUiModelBool = CallTarget(image, 0, swapAction + ReadUiModelBoolCallAt);
	if (s.inputManager == 0 || s.localContext == 0 || s.gate == 0 || s.uiModel == 0 || s.readUiModelBool == 0) {
		return false;
	}
	s.localPlayer = CallTarget(image, 0, s.gate + LocalPlayerCallAt);
	s.unitMode = CallTarget(image, 0, s.gate + UnitModeCallAt);
	s.modeTable = Word(image, s.gate + ModeTableDispAt);
	s.heldButtons = heldButtons;
	s.heldLeftCall = heldButtons + HeldLeftCallAt;
	s.heldRightCall = heldButtons + HeldRightCallAt;
	s.mouseAction = CallTarget(image, 0, s.heldLeftCall);
	return s.localPlayer != 0 && s.unitMode != 0 && s.modeTable != 0 && s.mouseAction != 0 &&
	       CallTarget(image, 0, s.heldRightCall) == s.mouseAction;
}

// The RVA where range `id` is checked.
constexpr auto RangeRva(const Sites& s, RangeId id) noexcept -> uint64_t {
	switch (id) {
		case RangeSwapAction: return s.swapAction;
		case RangeSwapGate: return s.gate;
		case RangeModeTable: return s.modeTable;
		case RangeReadUiModelBool: return s.readUiModelBool;
		case RangeMouseAction: return s.mouseAction;
		case RangeHeldButtons: return s.heldButtons;
		default: return 0;
	}
}

}  // namespace weapon_swap_queue
