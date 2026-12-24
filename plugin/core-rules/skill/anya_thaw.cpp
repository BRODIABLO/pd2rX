// Anya thaws on touch (BRODIABLO/Diablo#1378): one click on the frozen Anya frees her, with no trip to Malah for the potion.
//
// D2R: the ice prison's operate (0x547d40, object 558, OperateFn 67) takes (operate: game +0x00, prison +0x08, player
// +0x10) and runs on the host. It stops when the prison is not neutral or its thaw timer (quest +0x120) runs, then asks
// 0x441980 (game, player, 'ice ') whether the player has the potion. Without it, Anya says line 20131 ("my only hope lies
// with Malah"), the one thing that makes Malah offer the potion. With it, and with the quest neither granted nor pending
// for the player, it takes one from the count of potions in the game (quest +0xf8), deletes the potion, sets the quest
// flags and the party's, and starts the thaw timer.
//
// Only the potion question is redirected. A player who has the potion gets the native answer. One who has none and still
// needs the quest gets "yes", with the count raised by the one the native code is about to take; its delete (0x518720)
// looks through the player's inventory and corpses and removes nothing when there is no potion. No item is made, so a full
// backpack cannot stop the thaw. A player whose quest is already granted or pending gets "yes" too: the native code then
// returns without a word, as it does when such a player holds a potion, so nobody is sent to Malah.
// Malah's Scroll of Resistance and Anya's item hang on the flags the native thaw sets, and stay in town.
// No SDK service changes the potion question: the World service's operate decision can only replace the whole operate.
#include "anya_thaw.h"
#include "registry.h"

#include "../item_rules.h"
#include "log.h"
#include "pd2_engine.h"
#include "sig.h"

#include <cstdint>
#include <cstdio>
#include <cstring>

namespace {

namespace at = pd2::anyathaw;
using d2r::At;

constexpr int QuestPotions = 0xf8;     // int32: potions in the game
constexpr int QuestRecordIndex = 0x2f0;  // uint32: the quest's place in a player's quest record

// mov rcx,[rdi] / lea edx,[rax+21h] / call (quest data) / mov rsi,rax / cmp byte [rax+120h],0 / jne / mov rdx,[rdi+10h] /
// mov r8d,'ice ' / mov rcx,[rdi] / call (find quest item) / test rax,rax / jne. One match in the captured game image, at
// 0x547d63 (re:native bytes, 2026-12-23).
constexpr const char* TouchPattern =
    "48 8b 0f 8d 50 21 e8 ?? ?? ?? ?? 48 8b f0 80 b8 20 01 00 00 00 0f 85 ?? ?? ?? ?? 48 8b 57 10 41 b8 69 63 65 20 48 8b 0f "
    "e8 ?? ?? ?? ?? 48 85 c0 75 50";
constexpr uint32_t QuestCallAt = 6;
constexpr uint32_t PotionCallAt = 40;
// dec dword [rsi+0f8h] / lea r9,[rsp+40h] / mov rdx,[rdi+10h] / mov r8d,'ice ' / mov rcx,[rdi] / mov [rsp+41h],al / call
// (delete quest item): the count this file raises is the one the thaw takes. One match, at 0x547e30.
constexpr const char* TakePattern =
    "ff 8e f8 00 00 00 4c 8d 4c 24 40 48 8b 57 10 41 b8 69 63 65 20 48 8b 0f 88 44 24 41 e8";
constexpr uint64_t TakeAfterTouch = 0xcd;

using QuestDataFn = std::byte* (*)(void* game, int32_t quest) noexcept;
using FindPotionFn = void* (*)(void* game, void* player, uint32_t code) noexcept;
QuestDataFn g_questData = nullptr;
FindPotionFn g_findPotion = nullptr;

auto QuestRecordFor(const void* game, const void* player) noexcept -> const void* {
	if (game == nullptr || player == nullptr) {
		return nullptr;
	}
	const auto difficulty = At<uint8_t>(game, d2r::rva::GameDifficulty);
	const auto* data = d2r::Engine<const uint8_t* (*)(const void*) noexcept>(d2r::sig::UnitPlayerData)(player);
	return data == nullptr || difficulty >= at::DifficultyCount
	           ? nullptr
	           : At<const void*>(data, d2r::rva::PlayerQuests + difficulty * static_cast<int>(sizeof(void*)));
}

// The caller only tests the answer against null.
auto FindPotion(void* game, void* player, uint32_t code) noexcept -> void* {
	void* potion = g_findPotion(game, player, code);
	if (potion != nullptr) {
		plog::Info("anya-thaw: touched with the potion, native answer");
		return potion;
	}
	const void* record = QuestRecordFor(game, player);
	std::byte* quest = record == nullptr ? nullptr : g_questData(game, at::PrisonOfIce);
	const bool known = quest != nullptr;
	const auto hasFlag = [&](uint32_t flag) noexcept {
		return known && d2r::Engine<int32_t (*)(const void*, uint32_t, uint32_t) noexcept>(d2r::sig::QuestFlag)(
		                    record, At<uint32_t>(quest, QuestRecordIndex), flag) != 0;
	};
	switch (at::OnTouch(false, known, hasFlag(at::FlagGranted), hasFlag(at::FlagPending))) {
	case at::Touch::Thaw: {
		const int32_t potions = At<int32_t>(quest, QuestPotions) + 1;
		std::memcpy(quest + QuestPotions, &potions, sizeof(potions));
		plog::Info("anya-thaw: touched without the potion, thawed");
		return quest;
	}
	case at::Touch::Nothing:
		plog::Info("anya-thaw: touched by a player who already freed her, nothing to do");
		return quest;
	case at::Touch::Stock:
		break;
	}
	plog::Warn("anya-thaw: no quest record, native answer");
	return nullptr;
}

auto CallTarget(uint64_t call) noexcept -> uint64_t {
	int32_t rel = 0;
	std::memcpy(&rel, reinterpret_cast<const void*>(call + 1), sizeof(rel));
	return call + 5 + static_cast<int64_t>(rel);
}

}  // namespace

auto InstallAnyaThaw(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> bool {
	uint64_t touch = 0, take = 0;
	const bool found = d2r::sig::QuestFlag.state == sigscan::State::Ok && d2r::sig::UnitPlayerData.state == sigscan::State::Ok &&
	                   sigscan::ScanUnique(context->exeBase, TouchPattern, 0, &touch) == 1 &&
	                   sigscan::ScanUnique(context->exeBase, TakePattern, 0, &take) == 1 && take == touch + TakeAfterTouch;
	if (found) {
		g_questData = reinterpret_cast<QuestDataFn>(CallTarget(context->exeBase + touch + QuestCallAt));
	}
	const bool on = found && RedirectCall(context, TouchPattern, PotionCallAt, reinterpret_cast<uint64_t>(&FindPotion),
	                                      reinterpret_cast<uint64_t*>(&g_findPotion));
	const char* state = on ? "on" : found ? "FAILED (call redirect)" : "FAILED (signature), Anya needs Malah's potion";
	plog::Info("anya-thaw: thaw on touch %s", state);
	const size_t used = std::strlen(report);
	if (used < reportSize) {
		std::snprintf(report + used, reportSize - used, "; anya-thaw: thaw on touch %s", state);
	}
	return on;
}

PD2R_RULE(InstallAnyaThaw, 10110)
