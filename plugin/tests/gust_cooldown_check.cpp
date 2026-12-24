// Twister and Tornado shorten Gust's cooldown (BRODIABLO/Diablo#1421): one successful cast takes Param6 frames off once, at
// least one frame stays, and no cooldown is made or lengthened.
#include "../core-rules/skill/gust_cooldown.cpp"

#include <string>
#include <string_view>

namespace {

constexpr D2RL::UnitHandle Druid = 1, Monster = 2;

static_assert(gust::Shorten(100, 13) == 87);
static_assert(gust::Shorten(14, 13) == 1);
static_assert(gust::Shorten(10, 13) == 1);  // at least the next frame, as PD2
static_assert(gust::Shorten(1, 13) == 1);
static_assert(gust::Shorten(0, 13) == 0);  // no cooldown: never create one
static_assert(gust::Shorten(100, 0) == 100);
static_assert(gust::Shorten(100, -1) == 100);
static_assert(gust::Shorten(gust::Shorten(100, 13), 13) == 74);

int g_failures = 0;
int32_t g_left = 0, g_param6 = 13;
int g_sets = 0;
bool g_busy = false;
std::string g_log;
combat::SkillResultListener g_listener {};
D2RL::CombatService g_combatService {.serviceSize = D2RL::CombatServiceSize, .serviceVersion = D2RL::CombatService::AbiVersion};
D2RL::DataTableService g_tableService {.serviceSize = sizeof(D2RL::DataTableService), .serviceVersion = D2RL::DataTableService::AbiVersion};

void Check(bool ok, const char* what) {
	std::printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
	g_failures += ok ? 0 : 1;
}

void Log(const D2RL::PluginContext*, const char* line) noexcept { (g_log += line) += '\n'; }

auto Query(const D2RL::PluginContext*, D2RL::ServiceId id, uint32_t, const void** service) noexcept -> D2RL::ServiceQueryResult {
	*service = id == D2RL::ServiceId::Combat ? static_cast<const void*>(&g_combatService) : &g_tableService;
	return D2RL::ServiceQueryResult::Success;
}

const D2RL::PluginApi Api {.apiSize = D2RL::PluginApiSize, .logInfo = Log, .logWarn = Log, .logError = Log, .queryService = Query};
const D2RL::PluginContext Context {.contextSize = D2RL::PluginContextSize, .api = &Api};

auto Register(const D2RL::PluginContext*, const combat::SkillResultListener* listener, combat::ListenerHandle*) noexcept
    -> combat::Result {
	g_listener = *listener;
	return combat::Result::Success;
}
auto Get(const D2RL::PluginContext*, D2RL::UnitHandle unit, uint32_t skillId, int32_t* frames) noexcept -> combat::Result {
	if (unit != Druid || skillId != gust::Gust) {
		return combat::Result::InvalidArgument;
	}
	*frames = g_left;
	return combat::Result::Success;
}
auto Set(const D2RL::PluginContext*, D2RL::UnitHandle unit, uint32_t skillId, int32_t frames) noexcept -> combat::Result {
	++g_sets;
	if (g_busy || unit != Druid || skillId != gust::Gust) {
		return combat::Result::Busy;
	}
	g_left = frames;
	return combat::Result::Success;
}
auto UnitBank(const D2RL::PluginContext*, D2RL::UnitHandle, dt::Bank* bank) noexcept -> dt::Result {
	*bank = dt::Bank::Rotw;
	return dt::Result::Success;
}
auto FindRow(const D2RL::PluginContext*, dt::Bank bank, dt::TableId table, uint32_t id, dt::RowView*) noexcept -> dt::Result {
	return bank == dt::Bank::Rotw && table == dt::TableId::Skills && gust::Shortens(id) ? dt::Result::Success : dt::Result::NotFound;
}
auto Column(const D2RL::PluginContext*, dt::TableId, const char* name, dt::ColumnInfo*) noexcept -> dt::Result {
	return std::string_view(name) == "Param6" ? dt::Result::Success : dt::Result::NotFound;
}
auto Read(const D2RL::PluginContext*, const dt::RowView*, const dt::ColumnInfo*, dt::ColumnValue* value) noexcept -> dt::Result {
	value->integer = g_param6;
	return dt::Result::Success;
}

// Gust's frames left after the cast
auto Cast(int32_t left, uint32_t skillId, combat::SkillCastOutcome outcome = combat::SkillCastOutcome::Done,
          D2RL::UnitHandle caster = Druid) -> int32_t {
	g_left = left;
	g_sets = 0;
	const combat::SkillResultEvent event {
	    .structSize = combat::SkillResultEventSize, .cast = {.caster = caster, .skillId = skillId, .level = 20}, .outcome = outcome};
	g_listener.callback(&Context, &event, g_listener.userData);
	return g_left;
}

}  // namespace

auto main() -> int {
	plog::Init(&Context, "core-rules");
	g_combatService.registerSkillResultListener = Register;
	g_combatService.getSkillCooldown = Get;
	g_combatService.setSkillCooldown = Set;
	g_tableService.getUnitBank = UnitBank;
	g_tableService.findRowById = FindRow;
	g_tableService.getColumnInfo = Column;
	g_tableService.readColumn = Read;

	char report[128] = "core-rules";
	Check(InstallGustCooldown(&Context, report, sizeof(report)) && g_listener.callback != nullptr, "the listener is registered");
	Check(std::string_view(report) == "core-rules; gust-cooldown: on", "the load report names the rule");

	Check(Cast(100, gust::Twister) == 87 && g_sets == 1, "a Twister takes 13 frames off, once");
	Check(Cast(100, gust::Tornado) == 87 && g_sets == 1, "a Tornado takes 13 frames off, once");
	Check(Cast(100, gust::Twister, combat::SkillCastOutcome::Handled) == 87, "a cast whose effect another plugin replaced counts");
	Check(Cast(5, gust::Twister) == 1, "at least one frame stays");
	Check(Cast(1, gust::Twister) == 1 && g_sets == 0, "the last frame is left alone");
	Check(Cast(0, gust::Tornado) == 0 && g_sets == 0, "no cooldown is made");
	Check(Cast(100, gust::Gust) == 100 && g_sets == 0, "Gust itself changes nothing");
	for (const auto outcome : {combat::SkillCastOutcome::Failed, combat::SkillCastOutcome::Skipped, combat::SkillCastOutcome::Interrupted}) {
		Check(Cast(100, gust::Twister, outcome) == 100 && g_sets == 0, "a cast without its effect changes nothing");
	}
	Check(Cast(100, gust::Twister, combat::SkillCastOutcome::Done, Monster) == 100 && g_sets == 0, "a monster's cast changes nothing");
	g_param6 = 20;
	Check(Cast(100, gust::Tornado) == 80, "the amount is the row's Param6");
	g_param6 = 0;
	Check(Cast(100, gust::Tornado) == 100 && g_sets == 0, "Param6 0 changes nothing");
	g_param6 = 13;
	g_busy = true;
	Check(Cast(100, gust::Twister) == 100, "a refused change leaves the cooldown");
	g_busy = false;
	Check(g_log.find("gust-cooldown: skill 240: Gust 100 -> 87 frames") != std::string::npos, "a cast is logged");
	for (int i = 0; i < LogLimit; ++i) {
		(void)Cast(100, gust::Twister);
	}
	g_log.clear();
	Check(Cast(100, gust::Twister) == 87 && g_log.empty(), "past the cap a cast still counts and logs nothing");
	std::printf("%d failure(s)\n", g_failures);
	return g_failures == 0 ? 0 : 1;
}
