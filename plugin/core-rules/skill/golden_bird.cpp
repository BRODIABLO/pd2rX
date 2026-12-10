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
// Source: plugin-dev/golden-bird-turn-in and plugin-dev/reimagined-core-rules/src/golden_bird_reward.cpp in BRODIABLO/Diablo.
#include "golden_bird.h"

#include "../../core-events/part_registry.h"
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
	plog::Info("golden-bird: alkor hand-in fresh=%d claimed=%d granted=%d", fresh ? 1 : 0, claimed ? 1 : 0,
	           record != nullptr && HasFlag(record, gb::FlagGranted) ? 1 : 0);
}

}  // namespace

sigscan::Entry* const GoldenBirdUses[2] = {&d2r::sig::QuestFlag, &d2r::sig::UnitPlayerData};

void InstallGoldenBird(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept {
	const bool ready = d2r::sig::QuestFlag.state == sigscan::State::Ok && d2r::sig::UnitPlayerData.state == sigscan::State::Ok;
	const bool installed = ready && sigscan::HookBySignature(context, "GoldenBirdScroll", ScrollPattern, 0, ScrollEntry,
	                                                         sizeof(ScrollEntry), OnScroll, &g_scroll);
	plog::Info("golden-bird: quick reward %s", installed ? "on" : "OFF");
	std::snprintf(report, reportSize, "golden bird %s", installed ? "on" : "OFF");
}

namespace {

PartReg g_part(180, "goldenbird", InstallGoldenBird, GoldenBirdUses);

}  // namespace
