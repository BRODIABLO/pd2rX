// A quest drop stops for everyone once the quest is done in the game (#2023).
//
// PD2: the monster TC drop (1.13c D2Game +0x75680) tests the killer's quest record before it drops the quest TC:
// D2Common #10174 (record, monstats Quest, flag) for flags 15, 1 and the monster's QuestFlag (monstats +0x9e Quest,
// +0x9f QuestFlag); any set skips the quest TC. PD2 sends the first call (+0x75850, flag 15) through its thunk
// 0x103a44d0 (installed) to 0x10373fe0 (PD2.gpr 0x10373f70) with the game and the monstats row: 1 when the killer's
// record has flag 15, or the game's quest record (game +0x10f4 -> +0xc) has flag 15, flag 1 or the QuestFlag. With no
// game record it falls back to the killer's flag 15. So the farm of a quest drop by players who have not done the
// quest stops once anyone in the game has.
//
// D2R: MonsterTcDrop (93847 0x447b80) picks the monster's normal TC (0x447070), then the quest TC when the killer's
// record has none of flags 15, 1, 0 and QuestFlag. A PluginSDK treasure roll listener runs after that choice
// (BRODIABLO/Diablo#1593): when the game's own record has flag 15, 1 or QuestFlag, it puts the normal TC back, with what
// D2R derives from a TC before the roll: the row of its group for the monster's level (0x397290; the terrorized TCs
// have groups) and that row's Picks. A Skip would drop nothing. Find Item's roll makes the same choice.
// The SDK gives neither the game's quest record nor the normal TC: both stay native reads. The record is the game's
// quest control (+0x21d8) +0x10, as D2R's own game-flag test 0x514fd0 reads it.
// Drops run on the host (server), so TCP/IP clients get the same rule. core-events' quantity_drops listens last
// (INT32_MIN), so its extra rolls use the TC chosen here.
#include "common.h"
#include "registry.h"

#include "kick_base.h"

#include <D2RLPlugin/data_tables.h>
#include <D2RLPlugin/stats.h>
#include <D2RLPlugin/units.h>
#include <D2RLPlugin/world.h>

#include <cstdio>
#include <cstring>

namespace {

namespace dt = D2RL::DataTables;
namespace World = D2RL::World;

// MonsterTcDrop's normal TC: Difficulty(out, game, monster) / TC level / IsDesecrated(monster) /
// NormalClass(game, monster, difficulty, desecrated)
constexpr const char* NormalClassPattern =
    "4c 8b c5 48 8d 4c 24 60 49 8b d6 e8 ?? ?? ?? ?? 8b d7 48 8b cd f2 0f 10 00 f2 0f 11 44 24 50 0f b6 5c 24 50 e8 ?? ?? "
    "?? ?? 48 8b cd 89 84 24 b8 00 00 00 e8 ?? ?? ?? ?? 44 0f b6 c8 44 8b c3 48 8b d5 49 8b ce e8 ?? ?? ?? ??";
constexpr uint32_t DifficultyCallAt = 11, DesecratedCallAt = 51, NormalClassCallAt = 69;
// ... and its killer quest test: movzx ecx,[r14+0x104] (difficulty) / mov rbx,[rax+rcx*8+0x40] (the record) /
// test / je / then QuestFlag(rbx, monstats [rsi+0xf0], 15 | 1 | 0 | monstats [rsi+0xf1]), each followed by cmp eax,1 / je
constexpr const char* QuestTestPattern =
    "41 0f b6 8e 04 01 00 00 48 8b 5c c8 40 48 85 db 74 ?? 0f b6 96 f0 00 00 00 41 b8 0f 00 00 00 48 8b cb e8 ?? ?? ?? ?? "
    "83 f8 01 74 ?? 0f b6 96 f0 00 00 00 41 b8 01 00 00 00 48 8b cb e8 ?? ?? ?? ?? 83 f8 01 74 ?? 0f b6 96 f0 00 00 00 "
    "45 33 c0 48 8b cb e8 ?? ?? ?? ?? 83 f8 01 74 ?? 44 0f b6 86 f1 00 00 00 48 8b cb 0f b6 96 f0 00 00 00 e8 ?? ?? ?? ?? "
    "83 f8 01";
constexpr uint32_t QuestFlagCallAt = 34;
constexpr uint32_t MonQuest = 0xf0, MonQuestFlag = 0xf1;  // monstats TCQuestId, TCQuestCP, as the pattern reads them
constexpr int GameQuestControl = 0x21d8;  // quest control (1.13c game +0x10f4)
constexpr int QuestControlRecord = 0x10;  // the game's quest record (1.13c +0xc)
// Compiled treasure class row (0x397290, 0x4404f0)
constexpr uint32_t TcRowSize = 0x150, TcGroup = 0, TcLevel = 2, TcPicks = 0x18;
constexpr uint32_t StatLevel = 12;

using NativeGame = D2RL::Native::Game;
using NativeUnit = D2RL::Native::Unit;
int32_t (*g_questFlag)(void* record, int32_t quest, int32_t flag) noexcept = nullptr;
const uint8_t* (*g_difficulty)(uint8_t* out, NativeGame*, NativeUnit*) noexcept = nullptr;
uint8_t (*g_desecrated)(NativeUnit*) noexcept = nullptr;
uint16_t (*g_normalClass)(NativeGame*, NativeUnit*, int32_t difficulty, uint8_t desecrated) noexcept = nullptr;

const D2RL::DataTableService* g_tables = nullptr;
const D2RL::StatService* g_stats = nullptr;
const D2RL::UnitService* g_units = nullptr;
bool g_swapLogged = false, g_failLogged = false;  // host game thread only

template <typename T>
auto Read(const void* base, uint32_t offset) noexcept -> T {
	T value;
	std::memcpy(&value, static_cast<const uint8_t*>(base) + offset, sizeof(value));
	return value;
}

auto GameRecord(const NativeGame* game) noexcept -> void* {
	const auto* control = Read<const uint8_t*>(game, GameQuestControl);
	return control != nullptr ? Read<void*>(control, QuestControlRecord) : nullptr;
}

struct QuestMonster {
	uint8_t quest, flag;  // monstats, in
	uint32_t normalClass;  // out: 0 while the quest is open in this game
};

void ReadNormalClass(const D2RL::PluginContext*, NativeGame* game, NativeUnit* unit, void* user) noexcept {
	auto& monster = *static_cast<QuestMonster*>(user);
	void* const record = game != nullptr ? GameRecord(game) : nullptr;
	if (record == nullptr || (g_questFlag(record, monster.quest, 15) == 0 && g_questFlag(record, monster.quest, 1) == 0 &&
	                          g_questFlag(record, monster.quest, monster.flag) == 0)) {
		return;
	}
	uint8_t difficulty[16] {};
	monster.normalClass = g_normalClass(game, unit, g_difficulty(difficulty, game, unit)[0], g_desecrated(unit));
}

auto ClassRow(const D2RL::PluginContext* context, dt::Bank bank, uint32_t index, dt::RowView* view) noexcept -> bool {
	*view = {.structSize = dt::RowViewSize};
	return g_tables->getRow(context, bank, dt::TableId::TreasureClasses, index, view) == dt::Result::Success &&
	       view->row != nullptr && view->rowSize == TcRowSize;
}

// The row D2R rolls for `index` at the monster's level: the last one of its group that the level reaches
auto ResolveClass(const D2RL::PluginContext* context, dt::Bank bank, uint32_t index, int32_t level, dt::RowView* view) noexcept -> bool {
	if (!ClassRow(context, bank, index, view)) {
		return false;
	}
	const auto group = Read<uint16_t>(view->row, TcGroup);
	dt::RowView next {};
	while (group != 0 && level > 0 && ClassRow(context, bank, view->rowIndex + 1, &next) &&
	       Read<uint16_t>(next.row, TcGroup) == group && Read<int16_t>(next.row, TcLevel) <= level) {
		*view = next;
	}
	return true;
}

auto __cdecl OnTreasureRoll(const D2RL::PluginContext* context, const World::TreasureRollEvent* event,
                            World::TreasureRollDecision* decision, void*) noexcept -> World::Result {
	if (event == nullptr || decision == nullptr ||
	    (event->source != World::TreasureSource::Quest && event->source != World::TreasureSource::FindItem)) {
		return World::Result::Success;
	}
	D2RL::Units::UnitInfo info {.structSize = D2RL::Units::UnitInfoSize};
	dt::RowView row {.structSize = dt::RowViewSize};
	if (g_units->getUnitInfo(context, event->unit, &info) != D2RL::Units::Result::Success ||
	    info.identity.type != D2RL::Lifecycle::UnitType::Monster ||
	    g_tables->getRow(context, info.bank, dt::TableId::MonStats, info.identity.classId, &row) != dt::Result::Success ||
	    row.row == nullptr || row.rowSize <= MonQuestFlag) {
		return World::Result::Success;  // an object's quest roll, or no monster row
	}
	QuestMonster monster {.quest = Read<uint8_t>(row.row, MonQuest), .flag = Read<uint8_t>(row.row, MonQuestFlag)};
	if (monster.quest == 0) {
		return World::Result::Success;
	}
	const bool read = g_units->withNativeUnit(context, event->unit, ReadNormalClass, &monster) == D2RL::Units::Result::Success;
	if (read && monster.normalClass == 0) {
		return World::Result::Success;  // nobody in the game has done the quest
	}
	int32_t level = 0;
	if (!read ||
	    g_stats->readStat(context, event->unit, StatLevel, 0, D2RL::Stats::ValueKind::Effective, &level) != D2RL::Stats::Result::Success ||
	    !ResolveClass(context, info.bank, monster.normalClass, level, &row)) {
		if (!g_failLogged) {
			g_failLogged = true;
			plog::Warn("quest-drop: monster %u keeps its quest drop: its normal TC %u was not read; logged once",
			           info.identity.classId, monster.normalClass);
		}
		return World::Result::Success;
	}
	if (row.rowIndex == event->treasureClass) {
		return World::Result::Success;
	}
	decision->treasureClass = row.rowIndex;
	decision->picks = Read<int32_t>(row.row, TcPicks);
	if (!g_swapLogged) {
		g_swapLogged = true;
		plog::Info("quest-drop: monster %u, quest %u done in this game: TC %u (picks %d) -> %u (picks %d); logged once",
		           info.identity.classId, monster.quest, event->treasureClass, event->picks, decision->treasureClass, decision->picks);
	}
	return World::Result::Success;
}

template <typename Service>
auto Query(const D2RL::PluginContext* context, const Service*& service, bool (*has)(const Service*, uint32_t) noexcept,
           uint32_t fieldEnd) noexcept -> bool {
	return context->QueryService(&service) == D2RL::ServiceQueryResult::Success && has(service, fieldEnd);
}

template <typename Fn>
auto Target(const D2RL::PluginContext* context, Fn& fn, const char* pattern, uint32_t callAt) noexcept -> bool {
	fn = reinterpret_cast<Fn>(kick_base::CallTarget(context->exeBase, pattern, callAt));
	return fn != nullptr;
}

auto Listen(const D2RL::PluginContext* context) noexcept -> bool {
	const World::TreasureRollListenerRegistration listener {.structSize = World::TreasureRollListenerRegistrationSize,
	                                                        .callback = OnTreasureRoll};
	const D2RL::WorldService* world = nullptr;
	World::ListenerHandle handle {};
	return Query(context, world, D2RL::HasWorldServiceField, D2RL::WorldServiceRegisterTreasureRollListenerFieldEnd) &&
	       Query(context, g_units, D2RL::HasUnitServiceField, D2RL::UnitServiceWithNativeUnitFieldEnd) &&
	       Query(context, g_tables, D2RL::HasDataTableServiceField, D2RL::DataTableServiceRequiredSize) &&
	       Query(context, g_stats, D2RL::HasStatServiceField, D2RL::StatServiceReadStatFieldEnd) &&
	       Target(context, g_questFlag, QuestTestPattern, QuestFlagCallAt) &&
	       Target(context, g_difficulty, NormalClassPattern, DifficultyCallAt) &&
	       Target(context, g_desecrated, NormalClassPattern, DesecratedCallAt) &&
	       Target(context, g_normalClass, NormalClassPattern, NormalClassCallAt) &&
	       world->registerTreasureRollListener(context, &listener, &handle) == World::Result::Success;
}

}  // namespace

auto InstallQuestDropGame(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> bool {
	const bool on = Listen(context);
	plog::Info("quest-drop: game quest record check %s", on ? "on (treasure roll listener)" : "FAILED (service or signature)");
	const size_t used = std::strlen(report);
	if (used < reportSize) {
		std::snprintf(report + used, reportSize - used, "; quest-drop game check%s", on ? "" : " FAILED");
	}
	return on;
}

PD2R_RULE(InstallQuestDropGame, 190)
