// Chests in a terrorized Hell zone roll "Act 5 (H) Chest C" with that class's own Picks; every other roll is left alone.
#include "../core-rules/skill/terror_zone_chests.cpp"

namespace {

constexpr D2RL::UnitHandle Chest = 1, NoLevel = 2;
constexpr uint32_t FirstHell = 40, LastHell = 54, LucionClass = 60;  // HellChests[i] is row 40 + i

int g_failures = 0;
bool g_terror = true, g_haveRow = true, g_haveUnit = true;
int32_t g_asked = 0;
uint8_t g_row[TcRowSize] {}, g_native[8] {};
D2RL::UnitService g_unitService {.serviceSize = D2RL::UnitServiceSize, .serviceVersion = D2RL::UnitService::AbiVersion};
D2RL::DataTableService g_tableService {.serviceSize = sizeof(D2RL::DataTableService), .serviceVersion = D2RL::DataTableService::AbiVersion};
const D2RL::PluginApi Api {.apiSize = D2RL::PluginApiSize};
const D2RL::PluginContext Context {.contextSize = D2RL::PluginContextSize, .api = &Api};

void Check(bool ok, const char* what) {
	std::printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
	g_failures += ok ? 0 : 1;
}

auto InTerror(D2RL::Native::Game*, int32_t level) noexcept -> bool {
	g_asked = level;
	return g_terror;
}
auto Info(const D2RL::PluginContext*, D2RL::UnitHandle unit, D2RL::Units::UnitInfo* info) noexcept -> D2RL::Units::Result {
	info->identity.type = D2RL::Lifecycle::UnitType::Object;
	info->levelId = unit == NoLevel ? 0 : 5;  // Dark Wood
	info->bank = dt::Bank::Rotw;
	return D2RL::Units::Result::Success;
}
auto WithUnit(const D2RL::PluginContext* context, D2RL::UnitHandle, D2RL::Units::NativeUnitCallback callback, void* user) noexcept
	-> D2RL::Units::Result {
	if (!g_haveUnit) {
		return D2RL::Units::Result::NotFound;
	}
	callback(context, reinterpret_cast<D2RL::Native::Game*>(g_native), reinterpret_cast<D2RL::Native::Unit*>(g_native), user);
	return D2RL::Units::Result::Success;
}
auto ByName(const D2RL::PluginContext*, dt::Bank bank, dt::TableId table, const char* name, dt::RowView* view) noexcept -> dt::Result {
	if (bank != dt::Bank::Rotw || table != dt::TableId::TreasureClasses || (!g_haveRow && std::strcmp(name, TerrorChest) == 0)) {
		return dt::Result::NotFound;
	}
	for (uint32_t i = 0; i < std::size(HellChests); ++i) {
		if (std::strcmp(name, HellChests[i]) == 0) {
			view->row = g_row;
			view->rowSize = TcRowSize;
			view->rowIndex = FirstHell + i;
			return dt::Result::Success;
		}
	}
	return dt::Result::NotFound;
}

auto Roll(uint32_t treasureClass, World::TreasureSource source = World::TreasureSource::Chest, D2RL::UnitHandle unit = Chest,
          World::TreasureRollAction action = World::TreasureRollAction::Native) -> World::TreasureRollDecision {
	const World::TreasureRollEvent event {.structSize = World::TreasureRollEventSize, .source = source, .unit = unit,
	                                      .treasureClass = treasureClass, .itemLevel = 96, .picks = 4, .itemLimit = 6};
	World::TreasureRollDecision decision {.structSize = World::TreasureRollDecisionSize, .action = action,
	                                      .treasureClass = treasureClass, .picks = 4, .itemLimit = 6};
	(void)OnChestRoll(&Context, &event, &decision, nullptr);
	return decision;
}
auto Is(const World::TreasureRollDecision& decision, uint32_t treasureClass, int32_t picks) -> bool {
	return decision.treasureClass == treasureClass && decision.picks == picks && decision.itemLimit == 6;
}

}  // namespace

auto main() -> int {
	plog::Init(&Context, "core-rules");
	const int32_t picks = 5;  // not the chest's own 4, so the check sees which row the Picks came from
	std::memcpy(g_row + TcPicks, &picks, sizeof(picks));
	g_unitService.getUnitInfo = Info;
	g_unitService.withNativeUnit = WithUnit;
	g_tableService.findRowByName = ByName;
	g_units = &g_unitService;
	g_tables = &g_tableService;
	d2r::sig::InTerrorZone.address = reinterpret_cast<uint64_t>(&InTerror);
	d2r::sig::InTerrorZone.state = sigscan::State::Ok;

	bool all = true;
	for (uint32_t row = FirstHell; row < LastHell; ++row) {
		all = all && Is(Roll(row), LastHell, 5);
	}
	Check(all, "terrorized: all 14 lower Hell chest classes roll Act 5 (H) Chest C with its own Picks");
	Check(g_asked == 5, "the test asks about the chest's own level");
	Check(Is(Roll(LastHell), LastHell, 4), "Act 5 (H) Chest C itself is left alone");
	Check(Is(Roll(LucionClass), LucionClass, 4), "a class outside the Hell act chests is left alone");
	Check(Is(Roll(FirstHell, World::TreasureSource::Quest), FirstHell, 4), "a quest roll is left alone");
	Check(Is(Roll(FirstHell, World::TreasureSource::Monster), FirstHell, 4), "a monster's roll is left alone");
	Check(Is(Roll(FirstHell, World::TreasureSource::Plugin), FirstHell, 4), "a plugin's roll is left alone");
	Check(Is(Roll(FirstHell, World::TreasureSource::Chest, NoLevel), FirstHell, 4), "a chest with no level is left alone");
	const auto skipped = Roll(FirstHell, World::TreasureSource::Chest, Chest, World::TreasureRollAction::Skip);
	Check(Is(skipped, FirstHell, 4) && skipped.action == World::TreasureRollAction::Skip, "a roll another listener skips stays skipped");
	g_haveUnit = false;
	Check(Is(Roll(FirstHell), FirstHell, 4), "a chest that cannot be read is left alone");
	g_haveUnit = true;
	g_haveRow = false;
	Check(Is(Roll(FirstHell), FirstHell, 4), "a table without the class keeps the chest's own");
	g_haveRow = true;
	g_terror = false;
	Check(Is(Roll(FirstHell), FirstHell, 4), "a zone that is not terrorized is left alone");
	std::printf("%d failure(s)\n", g_failures);
	return g_failures == 0 ? 0 : 1;
}
