// A quest drop ends for the whole game once anyone in it has done the quest (BRODIABLO/Diablo#1593): the listener puts the
// monster's normal treasure class back with that class's own Picks, and never skips the roll.
#include "../core-rules/skill/quest_drop_game.cpp"

namespace {

constexpr D2RL::UnitHandle Andariel = 1, Chest = 2, Zombie = 3;
constexpr uint32_t QuestClass = 20, NormalClass = 10, TerrorClass = 12;  // rows 12-14 are one group, at levels 74, 78, 96

int g_failures = 0;
uint32_t g_gameFlags = 0;  // bit n: the game's record has flag n
uint8_t g_terror = 0;
int32_t g_level = 80;
bool g_haveUnit = true;
uint8_t g_game[0x2200] {}, g_control[0x20] {}, g_record[8] {}, g_monstats[0x100] {}, g_classes[24][TcRowSize] {};
D2RL::UnitService g_unitService {.serviceSize = D2RL::UnitServiceSize, .serviceVersion = D2RL::UnitService::AbiVersion};
D2RL::DataTableService g_tableService {.serviceSize = sizeof(D2RL::DataTableService), .serviceVersion = D2RL::DataTableService::AbiVersion};
D2RL::StatService g_statService {.serviceSize = sizeof(D2RL::StatService), .serviceVersion = D2RL::StatService::AbiVersion};
const D2RL::PluginApi Api {.apiSize = D2RL::PluginApiSize};
const D2RL::PluginContext Context {.contextSize = D2RL::PluginContextSize, .api = &Api};

void Check(bool ok, const char* what) {
	std::printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
	g_failures += ok ? 0 : 1;
}

template <typename T>
void Put(uint8_t* at, T value) {
	std::memcpy(at, &value, sizeof(value));
}

auto Info(const D2RL::PluginContext*, D2RL::UnitHandle unit, D2RL::Units::UnitInfo* info) noexcept -> D2RL::Units::Result {
	info->identity.type = unit == Chest ? D2RL::Lifecycle::UnitType::Object : D2RL::Lifecycle::UnitType::Monster;
	info->identity.classId = unit == Zombie ? 0 : 156;
	info->bank = dt::Bank::Rotw;
	return D2RL::Units::Result::Success;
}
auto WithUnit(const D2RL::PluginContext* context, D2RL::UnitHandle, D2RL::Units::NativeUnitCallback callback, void* user) noexcept
	-> D2RL::Units::Result {
	if (!g_haveUnit) {
		return D2RL::Units::Result::NotFound;
	}
	callback(context, reinterpret_cast<NativeGame*>(g_game), reinterpret_cast<NativeUnit*>(g_record), user);
	return D2RL::Units::Result::Success;
}
auto Row(const D2RL::PluginContext*, dt::Bank bank, dt::TableId table, uint32_t index, dt::RowView* view) noexcept -> dt::Result {
	static const uint8_t noQuest[0x100] {};
	if (bank != dt::Bank::Rotw || (table == dt::TableId::TreasureClasses && index >= std::size(g_classes))) {
		return dt::Result::NotFound;
	}
	const bool monster = table == dt::TableId::MonStats;
	view->row = monster ? (index == 156 ? g_monstats : noQuest) : g_classes[index];
	view->rowSize = monster ? 0x100 : TcRowSize;
	view->rowIndex = index;
	return dt::Result::Success;
}
auto Stat(const D2RL::PluginContext*, D2RL::UnitHandle, uint32_t stat, uint32_t, D2RL::Stats::ValueKind, int32_t* value) noexcept
	-> D2RL::Stats::Result {
	*value = stat == StatLevel ? g_level : 0;
	return D2RL::Stats::Result::Success;
}

auto Flag(void* record, int32_t quest, int32_t flag) noexcept -> int32_t {
	return record == g_record && quest == 6 && (g_gameFlags >> flag & 1) != 0 ? 1 : 0;
}
auto Difficulty(uint8_t* out, NativeGame*, NativeUnit*) noexcept -> const uint8_t* {
	out[0] = 2;
	return out;
}
auto Desecrated(NativeUnit*) noexcept -> uint8_t { return g_terror; }
auto Normal(NativeGame*, NativeUnit*, int32_t difficulty, uint8_t desecrated) noexcept -> uint16_t {
	return static_cast<uint16_t>(difficulty != 2 ? 0 : desecrated != 0 ? TerrorClass : NormalClass);
}

auto Roll(uint32_t gameFlags, World::TreasureSource source = World::TreasureSource::Quest, D2RL::UnitHandle unit = Andariel,
          uint32_t treasureClass = QuestClass) -> World::TreasureRollDecision {
	g_gameFlags = gameFlags;
	const World::TreasureRollEvent event {.structSize = World::TreasureRollEventSize, .source = source, .unit = unit,
	                                      .treasureClass = treasureClass, .picks = 7, .itemLimit = 6};
	World::TreasureRollDecision decision {.structSize = World::TreasureRollDecisionSize, .treasureClass = treasureClass,
	                                      .picks = 7, .itemLimit = 6};
	(void)OnTreasureRoll(&Context, &event, &decision, nullptr);
	return decision;
}
auto Is(const World::TreasureRollDecision& decision, uint32_t treasureClass, int32_t picks) -> bool {
	return decision.action == World::TreasureRollAction::Native && decision.treasureClass == treasureClass &&
	       decision.picks == picks && decision.itemLimit == 6;
}

}  // namespace

auto main() -> int {
	plog::Init(&Context, "core-rules");
	Put<const uint8_t*>(g_game + GameQuestControl, g_control);
	Put<void*>(g_control + QuestControlRecord, g_record);
	g_monstats[MonQuest] = 6;
	g_monstats[MonQuestFlag] = 3;
	Put<int32_t>(g_classes[NormalClass] + TcPicks, 5);
	const int16_t levels[] = {74, 78, 96};
	for (uint32_t i = 0; i < 3; ++i) {
		Put<uint16_t>(g_classes[TerrorClass + i] + TcGroup, 20);
		Put<int16_t>(g_classes[TerrorClass + i] + TcLevel, levels[i]);
		Put<int32_t>(g_classes[TerrorClass + i] + TcPicks, -1);
	}
	g_unitService.getUnitInfo = Info;
	g_unitService.withNativeUnit = WithUnit;
	g_tableService.getRow = Row;
	g_statService.readStat = Stat;
	g_units = &g_unitService;
	g_tables = &g_tableService;
	g_stats = &g_statService;
	g_questFlag = Flag;
	g_difficulty = Difficulty;
	g_desecrated = Desecrated;
	g_normalClass = Normal;

	Check(Is(Roll(0), QuestClass, 7), "nobody has done the quest: the quest drop stays");
	Check(Is(Roll(1U << 1), NormalClass, 5), "flag 1 gives the normal class with its own Picks");
	Check(Is(Roll(1U << 15), NormalClass, 5), "flag 15 does too");
	Check(Is(Roll(1U << 3), NormalClass, 5), "the monster's QuestFlag does too");
	Check(Is(Roll(1U << 0 | 1U << 2), QuestClass, 7), "another flag, and D2R's own flag 0, do not");
	Check(Is(Roll(1U << 1, World::TreasureSource::FindItem), NormalClass, 5), "Find Item on the corpse follows");
	Check(Is(Roll(1U << 1, World::TreasureSource::Monster, Andariel, NormalClass), NormalClass, 7), "a normal roll is left alone");
	Check(Is(Roll(1U << 1, World::TreasureSource::Quest, Chest), QuestClass, 7), "an object's quest roll is left alone");
	Check(Is(Roll(1U << 1, World::TreasureSource::FindItem, Zombie, 4), 4, 7), "a monster without a quest is left alone");
	g_terror = 1;
	Check(Is(Roll(1U << 1), TerrorClass + 1, -1), "terrorized: the class of its group for level 80, Picks -1");
	g_level = 99;
	Check(Is(Roll(1U << 1), TerrorClass + 2, -1), "level 99 takes the last class of the group and no further");
	g_level = 10;
	Check(Is(Roll(1U << 1), TerrorClass, -1), "a level below the group keeps its first class");
	g_haveUnit = false;
	Check(Is(Roll(1U << 1), QuestClass, 7), "a monster that cannot be read keeps its quest drop");
	std::printf("%d failure(s)\n", g_failures);
	return g_failures == 0 ? 0 : 1;
}
