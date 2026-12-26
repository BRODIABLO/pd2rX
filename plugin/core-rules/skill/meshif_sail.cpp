// Meshif sails without Jerhyn (BRODIABLO/Diablo#1379): after Duriel, a click on Meshif offers the trip east, with no walk to the
// palace first.
//
// D2R: The Seven Tombs (quest record 0xe) keeps the end of Act 2 in the player's own record. Tyrael's portal home sets flags 13
// (goal done) and 3 (talk to Jerhyn). Jerhyn's line 442 moves flag 3 to flag 4 (talk to Meshif), and Meshif's line 450 needs
// flag 4: it sets flag 0 (complete), syncs the record and lets him sail. Three of the quest's callbacks, all on the host, set
// up by 0x59f9f0:
//   NPC activate (0x5a5d40, quest +0x270; event: game +0x00, NPC +0x10, player +0x18) picks the lines an NPC offers;
//   NPC message (0x5a66b0, quest +0x2c8; same event, NPC class +0x28, message +0x30) runs what a line does;
//   the active filter (0x59e840: quest, NPC class, player, quest record, NPC) says who hails the player with the "!".
//
// When the player's next step is Jerhyn, the activate hook runs Jerhyn's native line through the message callback, then lets the
// stock chooser run: it finds flag 4 and offers Meshif's line 450 in that click. The filter hook makes Meshif hail the player in
// that same state. Only the clicking player's record changes, so everyone else in the game keeps their own step, and Jerhyn
// still has his line for a player who goes to him first.
//
// Jerhyn's native line also rebuilds the open NPC's menu (0x518d00, message 0x27), so Meshif's menu is sent twice, and it leaves
// the quest's "Jerhyn closing" byte (+0x2a) set until someone next closes a talk with Jerhyn. That close then refreshes the
// quest log from each player's record, as it does in a stock game with two players.
// No SDK service covers quest dialogue or writes a quest record (SDK 0.6.0; Lifecycle only reports a completed quest).
#include "meshif_sail.h"
#include "registry.h"

#include "log.h"
#include "pd2_engine.h"
#include "sig.h"

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace {

namespace ms = pd2::meshifsail;
using d2r::At;

// The quest event, down to the fields the callbacks read.
struct QuestEvent {
	const void* game;
	std::byte reserved08[8];
	void* npc;
	const void* player;
	std::byte reserved20[8];
	uint16_t npcClass;  // the message callback's; the activate callback has its text list here
	std::byte reserved2a[6];
	uint16_t message;
};
static_assert(offsetof(QuestEvent, game) == 0x00);
static_assert(offsetof(QuestEvent, npc) == 0x10);
static_assert(offsetof(QuestEvent, player) == 0x18);
static_assert(offsetof(QuestEvent, npcClass) == 0x28);
static_assert(offsetof(QuestEvent, message) == 0x30);

using QuestEventFn = void (*)(void* quest, const void* event) noexcept;
using ActiveFilterFn = bool (*)(void* quest, uint16_t npcClass, void* player, const void* record, void* npc) noexcept;
QuestEventFn g_activate = nullptr;
QuestEventFn g_message = nullptr;
ActiveFilterFn g_activeFilter = nullptr;

// Each pattern has one match in the captured game image (re:native bytes, 2026-12-26); calls and rip offsets are masked.
// Activate: the entry, the player's record as in the message callback, then mov r8d,0fbh (Tyrael) / mov ebp,eax /
// cmp ax,r8w / jne / cmp dword [rdi+38h],2.
constexpr const char* ActivatePattern =
    "48 89 5c 24 10 48 89 6c 24 18 56 57 41 56 48 83 ec 20 48 8b 1a 48 8b f9 48 8b 4a 18 48 8b f2 e8 ?? ?? ?? ?? "
    "44 0f b6 83 04 01 00 00 48 8d 15 ?? ?? ?? ?? 48 8b 4e 10 4e 8b 74 c0 40 41 b8 75 00 00 00 e8 ?? ?? ?? ?? "
    "41 b8 fb 00 00 00 8b e8 66 41 3b c0 75 ?? 83 7f 38 02";
constexpr uint8_t ActivateEntry[] = {0x48, 0x89, 0x5c, 0x24, 0x10, 0x48, 0x89, 0x6c, 0x24, 0x18, 0x56, 0x57, 0x41, 0x56};
// Message: the entry, mov rbx,[rdx] / mov rsi,rcx / mov rcx,[rdx+18h] / mov rdi,rdx / call (player data) /
// movzx r8d,[rbx+104h] / mov edx,0fbh / movzx ecx,[rdi+28h] / mov rbx,[rax+r8*8+40h] / movzx eax,[rdi+30h] / cmp cx,dx.
constexpr const char* MessagePattern =
    "48 89 5c 24 18 48 89 74 24 20 57 48 83 ec 50 48 8b 1a 48 8b f1 48 8b 4a 18 48 8b fa e8 ?? ?? ?? ?? "
    "44 0f b6 83 04 01 00 00 ba fb 00 00 00 0f b7 4f 28 4a 8b 5c c0 40 0f b7 47 30 66 3b ca";
// Active filter: the entry, mov eax,0c9h (Jerhyn) / mov rdi,r9 / movzx ebx,dx / mov rsi,rcx / cmp dx,ax / jne / xor r8d,r8d /
// mov rcx,r9 / lea edx,[r8+0eh] / call (quest flag) / cmp eax,1.
constexpr const char* ActiveFilterPattern =
    "48 89 5c 24 08 48 89 74 24 10 57 48 83 ec 20 b8 c9 00 00 00 49 8b f9 0f b7 da 48 8b f1 66 3b d0 75 ?? "
    "45 33 c0 49 8b c9 41 8d 50 0e e8 ?? ?? ?? ?? 83 f8 01";
constexpr uint8_t ActiveFilterEntry[] = {0x48, 0x89, 0x5c, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x57, 0x48, 0x83, 0xec, 0x20};

auto QuestRecordFor(const void* game, const void* player) noexcept -> const void* {
	if (game == nullptr || player == nullptr) {
		return nullptr;
	}
	const auto difficulty = At<uint8_t>(game, d2r::rva::GameDifficulty);
	const auto* data = d2r::Engine<const uint8_t* (*)(const void*) noexcept>(d2r::sig::UnitPlayerData)(player);
	return data == nullptr || difficulty >= ms::DifficultyCount
	           ? nullptr
	           : At<const void*>(data, d2r::rva::PlayerQuests + difficulty * static_cast<int>(sizeof(void*)));
}

auto HasFlag(const void* record, uint32_t flag) noexcept -> bool {
	return d2r::Engine<int32_t (*)(const void*, uint32_t, uint32_t) noexcept>(d2r::sig::QuestFlag)(record, ms::QuestIndex, flag) != 0;
}

// Only Meshif can take the step: no flag is read for any other NPC.
auto TakesJerhynsStep(uint16_t npcClass, const void* record) noexcept -> bool {
	return npcClass == ms::MeshifClass && record != nullptr &&
	       ms::TakesJerhynsStep(npcClass, HasFlag(record, ms::FlagGranted), HasFlag(record, ms::FlagTalkToJerhyn));
}

void OnActivate(void* quest, const void* event) noexcept {
	if (quest != nullptr && event != nullptr) {
		const QuestEvent jerhyn {
		    .game = At<const void*>(event, offsetof(QuestEvent, game)),
		    .npc = At<void*>(event, offsetof(QuestEvent, npc)),
		    .player = At<const void*>(event, offsetof(QuestEvent, player)),
		    .npcClass = ms::JerhynClass,
		    .message = ms::JerhynLine,
		};
		const auto npcClass = jerhyn.npc == nullptr ? uint16_t {0} : static_cast<uint16_t>(At<int32_t>(jerhyn.npc, d2r::rva::UnitClassId));
		if (npcClass == ms::MeshifClass && TakesJerhynsStep(npcClass, QuestRecordFor(jerhyn.game, jerhyn.player))) {
			// Jerhyn's native line. It raises this event again for Meshif's menu, by then with the step done.
			g_message(quest, &jerhyn);
			plog::Info("meshif-sail: Meshif took Jerhyn's step, difficulty %u", At<uint8_t>(jerhyn.game, d2r::rva::GameDifficulty));
		}
	}
	g_activate(quest, event);
}

auto ActiveFilter(void* quest, uint16_t npcClass, void* player, const void* record, void* npc) noexcept -> bool {
	return TakesJerhynsStep(npcClass, record) || g_activeFilter(quest, npcClass, player, record, npc);
}

}  // namespace

auto InstallMeshifSail(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> bool {
	uint64_t activate = 0, message = 0, filter = 0;
	const bool found = d2r::sig::QuestFlag.state == sigscan::State::Ok && d2r::sig::UnitPlayerData.state == sigscan::State::Ok &&
	                   sigscan::ScanUnique(context->exeBase, ActivatePattern, 0, &activate) == 1 &&
	                   sigscan::ScanUnique(context->exeBase, MessagePattern, 0, &message) == 1 &&
	                   sigscan::ScanUnique(context->exeBase, ActiveFilterPattern, 0, &filter) == 1;
	if (found) {
		g_message = reinterpret_cast<QuestEventFn>(context->exeBase + message);
	}
	// Without the activate hook Meshif still sends the player to Jerhyn, so he must not hail.
	const bool sails = found && context->InstallInlineHook(activate, ActivateEntry, sizeof(ActivateEntry), OnActivate, &g_activate);
	const bool hails = sails && context->InstallInlineHook(filter, ActiveFilterEntry, sizeof(ActiveFilterEntry), ActiveFilter,
	                                                       &g_activeFilter);
	const char* state = hails   ? "on"
	                    : sails ? "on, but Meshif does not hail: FAILED (active filter hook)"
	                    : found ? "FAILED (activate hook), Jerhyn is needed"
	                            : "FAILED (signature), Jerhyn is needed";
	plog::Info("meshif-sail: sail without Jerhyn %s", state);
	const size_t used = std::strlen(report);
	if (used < reportSize) {
		std::snprintf(report + used, reportSize - used, "; meshif-sail: sail without Jerhyn %s", state);
	}
	return hails;
}

PD2R_RULE(InstallMeshifSail, 10150)
