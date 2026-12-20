// Quick Golden Bird Reward (BRODIABLO/Diablo#855, decided in #834): the Act 3 Golden Bird reward arrives with the hand-in.
//
// D2R: the Golden Bird quest's scroll event callback (0x5efec0, installed at the quest's +0x2c8 by 0x5eaa21) takes
// (quest, event): event game +0x00, NPC +0x10, player +0x18, NPC class +0x28, message +0x30. Alkor (class 0xfe) with
// message 0x216 hands the Bird in: it removes the Bird, sets the reward pending (quest 0x14, flag 1) and updates the party.
// Message 0x21a pays: it needs the pending flag, marks it granted (flag 0) and gives the Potion of Life (xyz) with the
// ground fallback when the backpack is full. Stock needs a second click on Alkor for the 0x21a step.
//
// The hook runs the native hand-in first. When it made the reward pending for the interacting player, it calls the native
// callback again with a copy of the event whose message is 0x21a, so the engine pays, places the item (full-inventory
// fallback included) and runs the follow-on quest steps. A reward that was already pending before the hand-in stays
// claimable through the dialogue as before. The callback runs on the host (server).
//
// Golden Bird straight to Alkor: the quest's NPC-interact chooser (0x5ef790, installed at the quest's +0x270 by 0x5eaa1a)
// takes (quest, event): event game +0x00, NPC +0x10, player +0x18; +0x28 is a pointer here, not the NPC class. It picks the
// line an NPC offers from what the player carries, and Alkor offers the hand-in (0x216) only for the Golden Bird, never for
// the Jade Figurine. So a second hook on the chooser runs Meshif's native trade (class 0x108, message 0x211: needs the
// figurine, removes it, gives the Bird; no quest-record flag changes, but it sets Meshif's notify state on the quest object:
// +0x280, +0x30, a 0x517ab0 status call and +0x2b, so Meshif may say his Bird line once later) through the original scroll
// callback before Alkor's chooser, on a scroll event built field by field, while flags 0 and 1 are clear. The chooser then
// offers the hand-in and the hook above pays in that click. Without the figurine Meshif's branch does nothing.
// No SDK service covers quest dialogue.
// Source: plugin-dev/golden-bird-turn-in and plugin-dev/reimagined-core-rules/src/golden_bird_reward.cpp in BRODIABLO/Diablo.
#include "golden_bird.h"
#include "registry.h"

#include "pd2_engine.h"

#include "log.h"
#include "sig_hook.h"

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace {

namespace gb = pd2::goldenbird;

// The event the callback reads, down to the fields above.
struct ScrollEvent {
	const void* game;
	std::byte reserved08[8];
	void* npc;
	const void* player;
	std::byte reserved20[8];
	uint16_t npcClass;
	std::byte reserved2a[6];
	uint16_t message;
};
static_assert(offsetof(ScrollEvent, game) == 0x00);
static_assert(offsetof(ScrollEvent, npc) == 0x10);
static_assert(offsetof(ScrollEvent, player) == 0x18);
static_assert(offsetof(ScrollEvent, npcClass) == 0x28);
static_assert(offsetof(ScrollEvent, message) == 0x30);

using ScrollFn = void (*)(void* quest, const void* event) noexcept;
ScrollFn g_scroll = nullptr;

// Scroll callback entry: mov [rsp+10h],rbx / mov [rsp+18h],rbp / push rsi / push rdi / push r14 / sub rsp,30h /
// movzx r14d,[rdx+28h] / mov rsi,rcx / mov rcx,[rdx+18h] / mov rdi,rdx / movzx ebp,[rdx+30h] / mov rbx,[rdx] / call
// (player data) / movzx r8d,[rbx+104h] / mov rbx,[rax+r8*8+40h] / xor r8d,r8d / mov rcx,rbx / lea edx,[r8+14h] / call
// (quest flag); the two call displacements are masked.
constexpr const char* ScrollPattern =
    "48 89 5c 24 10 48 89 6c 24 18 56 57 41 56 48 83 ec 30 44 0f b7 72 28 48 8b f1 48 8b 4a 18 48 8b fa 0f b7 6a 30 "
    "48 8b 1a e8 ?? ?? ?? ?? 44 0f b6 83 04 01 00 00 4a 8b 5c c0 40 45 33 c0 48 8b cb 41 8d 50 14 e8 ?? ?? ?? ??";
constexpr uint8_t ScrollEntry[] = {0x48, 0x89, 0x5c, 0x24, 0x10, 0x48, 0x89, 0x6c, 0x24, 0x18, 0x56, 0x57, 0x41, 0x56};

// The chooser event, down to the fields the hook reads.
struct ChooserEvent {
	const void* game;
	std::byte reserved08[8];
	void* npc;
	const void* player;
};
static_assert(offsetof(ChooserEvent, game) == 0x00);
static_assert(offsetof(ChooserEvent, npc) == 0x10);
static_assert(offsetof(ChooserEvent, player) == 0x18);

using ChooserFn = uint64_t (*)(void* quest, const void* event) noexcept;
ChooserFn g_chooser = nullptr;

// Chooser entry: mov [rsp+8],rbx / mov [rsp+10h],rbp / mov [rsp+18h],rsi / mov [rsp+20h],rdi / push r14 / sub rsp,20h /
// mov rbx,[rdx] / mov rbp,rcx / mov rcx,[rdx+18h] / mov rsi,rdx / call (player data) / movzx r8d,[rbx+104h] /
// mov r14,[rax+r8*8+40h] / xor r8d,r8d / mov rcx,r14 / lea edx,[r8+14h] / call (quest flag); the two call displacements
// are masked. One match in the captured game image, at 0x5ef790 (re:native bytes, 2026-12-20).
constexpr const char* ChooserPattern =
    "48 89 5c 24 08 48 89 6c 24 10 48 89 74 24 18 48 89 7c 24 20 41 56 48 83 ec 20 48 8b 1a 48 8b e9 48 8b 4a 18 48 8b f2 "
    "e8 ?? ?? ?? ?? 44 0f b6 83 04 01 00 00 4e 8b 74 c0 40 45 33 c0 49 8b ce 41 8d 50 14 e8 ?? ?? ?? ??";
constexpr uint8_t ChooserEntry[] = {0x48, 0x89, 0x5c, 0x24, 0x08, 0x48, 0x89, 0x6c, 0x24, 0x10,
                                    0x48, 0x89, 0x74, 0x24, 0x18, 0x48, 0x89, 0x7c, 0x24, 0x20};

template <class T>
auto Read(const void* object, size_t offset) noexcept -> T {
	T value;
	std::memcpy(&value, static_cast<const std::byte*>(object) + offset, sizeof(value));
	return value;
}

auto QuestRecordFor(const void* game, const void* player) noexcept -> const void* {
	if (game == nullptr || player == nullptr) {
		return nullptr;
	}
	const auto difficulty = Read<uint8_t>(game, d2r::rva::GameDifficulty);
	if (difficulty >= gb::DifficultyCount) {
		return nullptr;
	}
	const auto* data = d2r::Engine<const uint8_t* (*)(const void*) noexcept>(d2r::sig::UnitPlayerData)(player);
	return data == nullptr ? nullptr : Read<const void*>(data, d2r::rva::PlayerQuests + difficulty * sizeof(void*));
}

auto HasFlag(const void* record, uint32_t flag) noexcept -> bool {
	return d2r::Engine<int32_t (*)(const void*, uint32_t, uint32_t) noexcept>(d2r::sig::QuestFlag)(record, gb::QuestIndex, flag) != 0;
}

void OnScroll(void* quest, const void* event) noexcept {
	if (quest == nullptr || event == nullptr ||
	    !gb::IsHandIn(Read<uint16_t>(event, offsetof(ScrollEvent, npcClass)), Read<uint16_t>(event, offsetof(ScrollEvent, message)))) {
		g_scroll(quest, event);
		return;
	}
	const ScrollEvent claim{
	    .game = Read<const void*>(event, offsetof(ScrollEvent, game)),
	    .npc = Read<void*>(event, offsetof(ScrollEvent, npc)),
	    .player = Read<const void*>(event, offsetof(ScrollEvent, player)),
	    .npcClass = gb::AlkorClass,
	    .message = gb::ClaimMessage,
	};
	const void* record = QuestRecordFor(claim.game, claim.player);
	const bool fresh = record != nullptr && gb::CanTurnIn(HasFlag(record, gb::FlagPending), HasFlag(record, gb::FlagGranted));
	g_scroll(quest, event);  // the native hand-in, party update included
	const bool claimed = fresh && gb::ShouldClaim(fresh, HasFlag(record, gb::FlagPending), HasFlag(record, gb::FlagGranted));
	if (claimed) {
		g_scroll(quest, &claim);  // the native payout on a copy; the incoming event stays intact
	}
}

auto GoldenBirdChooser(void* quest, const void* event) noexcept -> uint64_t {
	if (quest != nullptr && event != nullptr && g_scroll != nullptr) {
		const ScrollEvent trade{
		    .game = Read<const void*>(event, offsetof(ChooserEvent, game)),
		    .npc = Read<void*>(event, offsetof(ChooserEvent, npc)),
		    .player = Read<const void*>(event, offsetof(ChooserEvent, player)),
		    .npcClass = gb::MeshifClass,
		    .message = gb::TradeMessage,
		};
		const auto npcClass =
		    trade.npc == nullptr ? uint16_t{0} : static_cast<uint16_t>(Read<int32_t>(trade.npc, d2r::rva::UnitClassId));
		// Only Alkor can swap: skip the record and flag reads for every other NPC.
		const void* record = npcClass == gb::AlkorClass ? QuestRecordFor(trade.game, trade.player) : nullptr;
		if (record != nullptr &&
		    gb::ShouldSwapAtAlkor(npcClass, HasFlag(record, gb::FlagPending), HasFlag(record, gb::FlagGranted))) {
			g_scroll(quest, &trade);  // Meshif's native trade: the figurine for the Bird, a no-op without the figurine
		}
	}
	return g_chooser(quest, event);
}

}  // namespace

auto InstallGoldenBird(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> int {
	const bool ready = d2r::sig::QuestFlag.state == sigscan::State::Ok && d2r::sig::UnitPlayerData.state == sigscan::State::Ok;
	const bool scroll = ready && sigscan::HookBySignature(context, "GoldenBirdScroll", ScrollPattern, 0, ScrollEntry,
	                                                      sizeof(ScrollEntry), OnScroll, &g_scroll);
	// The chooser hook needs the scroll hook's original: it runs Meshif's trade through it.
	const bool chooser = scroll && sigscan::HookBySignature(context, "GoldenBirdChooser", ChooserPattern, 0, ChooserEntry,
	                                                           sizeof(ChooserEntry), GoldenBirdChooser, &g_chooser);
	plog::Info("golden-bird: quick reward %s, straight to Alkor %s",
	           scroll ? "on" : "FAILED (QuestFlag, UnitPlayerData or scroll signature)",
	           chooser ? "on" : "FAILED (chooser signature or scroll hook)");
	std::snprintf(report, reportSize, "golden bird quick reward%s, straight to Alkor%s",
	              scroll ? "" : " FAILED (QuestFlag, UnitPlayerData or scroll signature)",
	              chooser ? "" : " FAILED (chooser signature or scroll hook)");
	return (scroll ? 1 : 0) + (chooser ? 1 : 0);
}

PD2R_RULE_N(InstallGoldenBird, 10050, 2)
