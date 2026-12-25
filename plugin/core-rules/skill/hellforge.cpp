// Hellforge breaks on click (BRODIABLO/Diablo#1380): once Hephasto is dead, one click on the Hellforge breaks it.
//
// D2R: the forge's operate (0x5e5210, object 376, OperateFn 49) takes (operate: game +0x00, forge +0x08, player +0x10) and
// runs on the host. It refuses a player whose quest is granted or pending, and a quest not yet open (quest +0x11). On an
// empty forge (mode 0) it asks 0x441980 (game, player, 'mss ') for the soulstone, lays it and goes to mode 2. In mode 2 it
// asks for the hammer ('hfh '), wants it to be the weapon in hand (0x387690 on the player's inventory), counts strikes in
// quest +0x2c and on the third breaks the forge: mode 3, both items deleted, the player's and the party's quest flags, the
// quest log and the timer that drops the reward.
//
// So a click that may break the forge puts it in mode 2 with two strikes counted, and the two item questions get the same
// "yes". Everything after them is the native code: the gems and runes, the flags, and one reward per forge, since a broken
// forge (mode 3) takes no click. No item is made, so a full backpack cannot stop it, and the native delete removes a
// soulstone or hammer the player does carry.
//
// With Hephasto alive the forge answers "I can't", also to a player who carries the soulstone. Laid by stock, it would lock
// the shortcut: the game client sends no click on a forge in mode 2 to a player without the hammer (seen 2026-12-24).
//
// Cain's line 679 asks 0x517530 to put a soulstone in the player's inventory and only tests the answer. It now gets "yes"
// with no item made: he says his line once, and the quest moves on as it did.
//
// Hephasto's deaths are counted in the game's own counters, which end with the game. The game key cannot tell two games apart:
// it belongs to a table slot, and the next game takes the same one.
//
// SDK: the GameFunction service wraps the operate (object_functions) and the Lifecycle service reports Hephasto's death. No
// service answers a question inside an operate or a quest's dialogue (World, Item and Inventory services checked in SDK
// 0.6.0), and World's operate decision can only replace the whole operate, so those three calls are redirected.
#include "hellforge.h"
#include "registry.h"

#include "../item_rules.h"
#include "../sdk_functions/object_functions.h"
#include "log.h"
#include "log_once.h"
#include "pd2_engine.h"
#include "sig.h"

#include <D2RLPlugin/lifecycle.h>

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace {

namespace hf = pd2::hellforge;
using d2r::At;

constexpr int QuestOpen = 0x11;     // uint8: the quest takes part in this game
constexpr int QuestStrikes = 0x2c;  // int32: hammer strikes on the forge

// mov rcx,[rbp+67h] / lea edx,[rax+18h] / mov rcx,[rcx] / call (quest object) / mov rsi,rax / cmp byte [rax+11h],0 / je. One
// match in the captured 1.4.2 image, at 0x5e52c8, as for each pattern here (byte search, 2026-12-24).
constexpr const char* QuestPattern = "48 8b 4d 67 8d 50 18 48 8b 09 e8 ?? ?? ?? ?? 48 8b f0 80 78 11 00 0f 84";
constexpr uint32_t QuestCallAt = 10;
// mov rcx,[rbp+67h] / test eax,eax (the forge's mode) / mov r8d,'hfh ' / mov r12d,'mss ' / cmove r8d,r12d / mov rdx,[rcx+10h] /
// mov rcx,[rcx] / call (find quest item) / mov rdi,rax / test rax,rax / je. At 0x5e5327.
constexpr const char* ItemPattern =
    "48 8b 4d 67 85 c0 41 b8 68 66 68 20 41 bc 6d 73 73 20 45 0f 44 c4 48 8b 51 10 48 8b 09 e8 ?? ?? ?? ?? 48 8b f8 48 85 c0 "
    "0f 84";
constexpr uint32_t ItemCallAt = 29;
constexpr uint64_t ItemAfterQuest = 0x5f;
// mov rcx,rax / call (weapon in hand) / cmp rax,rdi / je / xor edi,edi / jmp / inc dword [rsi+2ch] / xor r14b,r14b /
// cmp dword [rsi+2ch],2. At 0x5e5475.
constexpr const char* WeaponPattern =
    "48 8b c8 e8 ?? ?? ?? ?? 48 3b c7 74 07 33 ff e9 ?? ?? ?? ?? ff 46 2c 45 32 f6 83 7e 2c 02";
constexpr uint32_t WeaponCallAt = 3;
constexpr uint64_t WeaponAfterQuest = 0x1ad;
// mov r8d,'mss ' / mov dword [rsp+28h],0 / mov dword [rsp+20h],2 / call (create quest item) / test rax,rax / je. At 0x5e8488.
constexpr const char* CainPattern =
    "41 b8 6d 73 73 20 c7 44 24 28 00 00 00 00 c7 44 24 20 02 00 00 00 e8 ?? ?? ?? ?? 48 85 c0 0f 84";
constexpr uint32_t CainCallAt = 22;

using QuestDataFn = std::byte* (*)(void* game, int32_t quest) noexcept;
using FindItemFn = void* (*)(void* game, void* player, uint32_t code) noexcept;
using WeaponFn = void* (*)(void* inventory) noexcept;
using CreateItemFn = void* (*)(void* game, void* player, uint32_t code, int32_t level, int32_t quality, int32_t flag) noexcept;
QuestDataFn g_questData = nullptr;
FindItemFn g_findItem = nullptr;
WeaponFn g_weapon = nullptr;
CreateItemFn g_createItem = nullptr;

// The click under way, from BeforeOperate to AfterOperate (the host's game thread).
struct Click {
	bool breaks = false;
	bool refusesStone = false;
	int32_t strikes = 0;  // the forge's own, for a stock refusal
};
Click g_click;

// The "yes" to both questions. Stock reads its class (+0x04) and, as items.txt row 0 (the Hand Axe) is no quest item, skips
// the difficulty check; then it only compares the two answers.
alignas(16) std::byte g_item[0x200];

constexpr uint32_t DeathsKey = 0x48464f52;  // 'HFOR': Hephasto's deaths in this game

// The counter of one game, made at 0 when missing.
auto HephastoDeaths(void* game) noexcept -> int32_t* {
	uint32_t key = DeathsKey;
	return d2r::Engine<int32_t* (*)(uint8_t*, uint32_t*) noexcept>(d2r::sig::GameCounter)(
	    static_cast<uint8_t*>(game) + d2r::rva::GameCounters, &key);
}

auto QuestRecordFor(const void* game, const void* player) noexcept -> const void* {
	const auto difficulty = At<uint8_t>(game, d2r::rva::GameDifficulty);
	const auto* data = d2r::Engine<const uint8_t* (*)(const void*) noexcept>(d2r::sig::UnitPlayerData)(player);
	return data == nullptr || difficulty >= hf::DifficultyCount
	           ? nullptr
	           : At<const void*>(data, d2r::rva::PlayerQuests + difficulty * static_cast<int>(sizeof(void*)));
}

void SetMode(void* forge, int32_t mode) noexcept {
	d2r::Engine<void (*)(void*, int32_t) noexcept>(d2r::sig::SetObjectMode)(forge, mode);
}

auto BeforeOperate(ObjectOperate* operation) noexcept -> int32_t {
	g_click = {};
	std::byte* quest = g_questData(operation->game, hf::Quest);
	const void* record = quest == nullptr ? nullptr : QuestRecordFor(operation->game, operation->player);
	if (record == nullptr) {
		return 0;
	}
	const auto hasFlag = [&](uint32_t flag) noexcept {
		return d2r::Engine<int32_t (*)(const void*, uint32_t, uint32_t) noexcept>(d2r::sig::QuestFlag)(record, hf::QuestRecord, flag) != 0;
	};
	const int32_t mode = At<int32_t>(operation->object, d2r::rva::UnitMode);
	const int32_t* counter = HephastoDeaths(operation->game);
	const int32_t deaths = counter == nullptr ? 0 : *counter;
	if (!hf::BreaksOnClick(At<uint8_t>(quest, QuestOpen) != 0, hasFlag(hf::FlagGranted), hasFlag(hf::FlagPending), deaths,
	                       mode)) {
		g_click.refusesStone = hf::RefusesSoulstone(deaths, mode);
		return 0;
	}
	g_click = {.breaks = true, .strikes = At<int32_t>(quest, QuestStrikes)};
	SetMode(operation->object, hf::ModeStone);
	std::memcpy(quest + QuestStrikes, &hf::StrikesBeforeLast, sizeof(hf::StrikesBeforeLast));
	return 0;
}

void AfterOperate(ObjectOperate* operation, int32_t) noexcept {
	const Click click = g_click;
	g_click = {};
	if (!click.breaks) {
		return;
	}
	const bool broken = At<int32_t>(operation->object, d2r::rva::UnitMode) == hf::ModeBroken;
	if (!broken) {  // stock refused: the forge goes back to what it was
		SetMode(operation->object, hf::ModeEmpty);
		if (std::byte* quest = g_questData(operation->game, hf::Quest); quest != nullptr) {
			std::memcpy(quest + QuestStrikes, &click.strikes, sizeof(click.strikes));
		}
	}
	const auto difficulty = At<uint8_t>(operation->game, d2r::rva::GameDifficulty);
	static pd2::LogOnce once;  // one line per difficulty and outcome in a session
	if (once.First(1 + difficulty * 2ULL + (broken ? 1 : 0))) {
		if (broken) {
			plog::Info("hellforge: broken on click, difficulty %u", difficulty);
		} else {
			plog::Error("hellforge: stock refused the click, difficulty %u", difficulty);
		}
	}
}

auto FindForgeItem(void* game, void* player, uint32_t code) noexcept -> void* {
	if (g_click.refusesStone) {
		return nullptr;
	}
	return g_click.breaks ? g_item : g_findItem(game, player, code);
}

auto WeaponInHand(void* inventory) noexcept -> void* {
	return g_click.breaks ? g_item : g_weapon(inventory);
}

// Cain's callback only tests the answer against null.
auto CainSoulstone(void*, void* player, uint32_t, int32_t, int32_t, int32_t) noexcept -> void* {
	return player;
}

void __cdecl OnMonsterDeath(const D2RL::PluginContext*, const D2RL::Lifecycle::MonsterDeathEvent* event, void*) noexcept {
	if (event->monster.type != D2RL::Lifecycle::UnitType::Monster || event->monster.classId != hf::Hephasto ||
	    event->gameId > 0xffff) {
		return;
	}
	const auto id = static_cast<uint16_t>(event->gameId);
	const uint64_t key = d2r::Engine<uint64_t (*)(uint16_t) noexcept>(d2r::sig::GameKey)(id);
	void* game = key == 0 ? nullptr : d2r::Engine<void* (*)(uint64_t) noexcept>(d2r::sig::GameById)(key);
	if (game == nullptr || At<uint16_t>(game, d2r::rva::GameIdField) != id) {
		return;
	}
	if (int32_t* deaths = HephastoDeaths(game); deaths != nullptr) {
		++*deaths;
	}
}

auto ListenForDeaths(const D2RL::PluginContext* context) noexcept -> bool {
	const D2RL::LifecycleService* lifecycle = nullptr;
	const D2RL::Lifecycle::MonsterDeathListener listener {.structSize = D2RL::Lifecycle::MonsterDeathListenerSize,
	                                                      .callback = OnMonsterDeath};
	D2RL::Lifecycle::ListenerHandle handle = D2RL::Lifecycle::InvalidHandle;
	return context->QueryService(&lifecycle) == D2RL::ServiceQueryResult::Success &&
	       D2RL::HasLifecycleServiceField(lifecycle, D2RL::LifecycleServiceRequiredSize) &&
	       lifecycle->registerMonsterDeathListener(context, &listener, &handle) == D2RL::Lifecycle::Result::Success;
}

auto CallTarget(uint64_t call) noexcept -> uint64_t {
	int32_t rel = 0;
	std::memcpy(&rel, reinterpret_cast<const void*>(call + 1), sizeof(rel));
	return call + 5 + static_cast<int64_t>(rel);
}

// Null when the forge breaks on click, else what failed; stock's forge stays then. The operate is wrapped last: until then the
// redirected calls pass every question on.
auto SetUpForge(const D2RL::PluginContext* context) noexcept -> const char* {
	for (const auto* entry : {&d2r::sig::QuestFlag, &d2r::sig::UnitPlayerData, &d2r::sig::SetObjectMode,
	                          &d2r::sig::GameKey, &d2r::sig::GameById, &d2r::sig::GameCounter}) {
		if (entry->state != sigscan::State::Ok) {
			return entry->name;
		}
	}
	uint64_t quest = 0, item = 0, weapon = 0;
	if (sigscan::ScanUnique(context->exeBase, QuestPattern, 0, &quest) != 1 ||
	    sigscan::ScanUnique(context->exeBase, ItemPattern, 0, &item) != 1 ||
	    sigscan::ScanUnique(context->exeBase, WeaponPattern, 0, &weapon) != 1 || item != quest + ItemAfterQuest ||
	    weapon != quest + WeaponAfterQuest) {
		return "operate signature";
	}
	g_questData = reinterpret_cast<QuestDataFn>(CallTarget(context->exeBase + quest + QuestCallAt));
	if (!RedirectCall(context, ItemPattern, ItemCallAt, reinterpret_cast<uint64_t>(&FindForgeItem),
	                  reinterpret_cast<uint64_t*>(&g_findItem)) ||
	    !RedirectCall(context, WeaponPattern, WeaponCallAt, reinterpret_cast<uint64_t>(&WeaponInHand),
	                  reinterpret_cast<uint64_t*>(&g_weapon))) {
		return "call redirect";
	}
	if (!ListenForDeaths(context)) {
		return "monster-death listener";
	}
	return object_functions::Wrap(context, "hellforge", hf::OperateFn, BeforeOperate, AfterOperate)
	           ? nullptr
	           : "operate function, see the objects lines";
}

}  // namespace

auto InstallHellforge(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> int {
	const char* why = SetUpForge(context);
	const bool forge = why == nullptr;
	// Cain keeps his soulstone only when the forge no longer needs it.
	const bool cain = forge && RedirectCall(context, CainPattern, CainCallAt, reinterpret_cast<uint64_t>(&CainSoulstone),
	                                        reinterpret_cast<uint64_t*>(&g_createItem));
	const char* cainState = cain ? "gives no soulstone" : forge ? "still gives the soulstone, FAILED (call redirect)" : "unchanged";
	plog::Info("hellforge: break on click %s%s%s, Cain %s", forge ? "on" : "FAILED (", forge ? "" : why, forge ? "" : ")", cainState);
	const size_t used = std::strlen(report);
	if (used < reportSize) {
		std::snprintf(report + used, reportSize - used, "; hellforge: break on click %s%s%s, Cain %s", forge ? "on" : "FAILED (",
		              forge ? "" : why, forge ? "" : ")", cainState);
	}
	return (forge ? 1 : 0) + (cain ? 1 : 0);
}

PD2R_RULE_N(InstallHellforge, 10120, 2)
