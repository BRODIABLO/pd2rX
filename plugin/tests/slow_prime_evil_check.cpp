// Item slow, Slow Missiles and Decrepify against prime evils (#2004, #2219, BRODIABLO/Diablo#1420, BRODIABLO/Diablo#2186):
// only those three are rejected, only on a monster whose monstats `primeevil` is set, and a service that does not answer
// leaves them on. Life Tap is rejected on PD2's six map bosses alone.
#include "../core-rules/skill/slow_prime_evil.cpp"

#include <cstdlib>
#include <string>

namespace {

using combat::Origin;
using combat::StateAction;
using D2RL::Lifecycle::UnitType;
using pd2::slow::Rule;
using pd2::slow::RuleFor;

constexpr uint32_t Slowed = 24, InnerSight = 17, AmplifyDamage = 9, LifeTap = 58, Decrepify = 60, SlowMissiles = 87;
static_assert(RuleFor(Origin::ItemSlow, Slowed, UnitType::Monster) == Rule::ItemSlow);
static_assert(RuleFor(Origin::Native, SlowMissiles, UnitType::Monster) == Rule::SlowMissiles);
static_assert(RuleFor(Origin::Native, Slowed, UnitType::Monster) == Rule::None);      // a skill's own slow
static_assert(RuleFor(Origin::Native, InnerSight, UnitType::Monster) == Rule::None);
static_assert(RuleFor(Origin::Native, AmplifyDamage, UnitType::Monster) == Rule::None);  // another curse
static_assert(RuleFor(Origin::Native, Decrepify, UnitType::Monster) == Rule::Decrepify);
static_assert(RuleFor(Origin::Native, LifeTap, UnitType::Monster) == Rule::LifeTap);
static_assert(RuleFor(Origin::Native, Decrepify, UnitType::Player) == Rule::None);
static_assert(RuleFor(Origin::Native, LifeTap, UnitType::Player) == Rule::None);
static_assert(RuleFor(Origin::ItemSlow, Slowed, UnitType::Player) == Rule::None);
static_assert(RuleFor(Origin::Native, SlowMissiles, UnitType::Player) == Rule::None);

constexpr uint32_t PrimeClass = 1, PlainClass = 2;
constexpr uint32_t Zombie = 5, Mephisto = 242;
// fingermageboss, siegebeastMapBoss, KanemithBoss, willowispboss, RadamentBoss, SharpToothBoss
constexpr uint32_t LifeTapImmune[] = {764, 1017, 1120, 760, 1121, 1122};
int g_failures = 0, g_reads = 0;
bool g_haveRow = true;
std::string g_log;
D2RL::CombatService g_combatService {};
D2RL::UnitService g_unitService {};
D2RL::DataTableService g_tableService {};
combat::TimedStateListener g_listener {};
constexpr char Rows[3] = {};  // a row's address names its class

void Check(bool ok, const char* what) {
	std::printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
	g_failures += ok ? 0 : 1;
}

void Log(const D2RL::PluginContext*, const char* line) noexcept {
	g_log += line;
	g_log += '\n';
}

auto Count(const std::string& text) -> int {
	int count = 0;
	for (size_t at = g_log.find(text); at != std::string::npos; at = g_log.find(text, at + 1)) {
		++count;
	}
	return count;
}

auto Query(const D2RL::PluginContext*, D2RL::ServiceId id, uint32_t, const void** service) noexcept -> D2RL::ServiceQueryResult {
	*service = id == D2RL::ServiceId::Combat     ? static_cast<const void*>(&g_combatService)
	           : id == D2RL::ServiceId::DataTable  ? static_cast<const void*>(&g_tableService)
	                                               : &g_unitService;
	return D2RL::ServiceQueryResult::Success;
}

const D2RL::PluginApi Api {.apiSize = D2RL::PluginApiSize, .logInfo = Log, .logWarn = Log, .logError = Log, .queryService = Query};
const D2RL::PluginContext Context {.contextSize = D2RL::PluginContextSize, .api = &Api};

auto Apply(Origin origin, uint32_t state, uint32_t classId, UnitType type = UnitType::Monster) -> StateAction {
	combat::TimedStateEvent event {.structSize = combat::TimedStateEventSize, .origin = origin, .stateId = state, .target = {type, 7, classId, 0}};
	event.value = -25;
	event.duration = 100;
	g_listener.callback(&Context, &event, g_listener.userData);
	Check(event.value == -25 && event.duration == 100, "a slow that is applied keeps its value and duration");
	return event.action;
}

}  // namespace

int main() {
	plog::Init(&Context, "core-rules");
	g_combatService.serviceVersion = D2RL::CombatService::AbiVersion;
	g_combatService.registerTimedStateListener = [](const D2RL::PluginContext*, const combat::TimedStateListener* listener, combat::ListenerHandle* handle) noexcept {
		g_listener = *listener;
		*handle = 1;
		return combat::Result::Success;
	};
	g_unitService.serviceSize = D2RL::UnitServiceSize;
	g_unitService.serviceVersion = D2RL::UnitService::AbiVersion;
	g_unitService.handleFromIdentity = [](const D2RL::PluginContext*, const D2RL::Lifecycle::UnitIdentity* identity, D2RL::UnitHandle* handle) noexcept {
		*handle = identity->id;
		return D2RL::Units::Result::Success;
	};
	g_tableService.serviceSize = D2RL::DataTableServiceSize;
	g_tableService.serviceVersion = D2RL::DataTableService::AbiVersion;
	g_tableService.getUnitBank = [](const D2RL::PluginContext*, D2RL::UnitHandle, tables::Bank* bank) noexcept {
		*bank = tables::Bank::Rotw;
		return tables::Result::Success;
	};
	g_tableService.getRow = [](const D2RL::PluginContext*, tables::Bank bank, tables::TableId table, uint32_t index, tables::RowView* view) noexcept {
		if (!g_haveRow || bank != tables::Bank::Rotw || table != tables::TableId::MonStats || index >= std::size(Rows)) {
			return tables::Result::NotFound;
		}
		++g_reads;
		view->row = &Rows[index];
		return tables::Result::Success;
	};
	g_tableService.getColumnInfo = [](const D2RL::PluginContext*, tables::TableId, const char* name, tables::ColumnInfo* info) noexcept {
		info->type = tables::ColumnType::Bit;
		return std::string_view(name) == "primeevil" ? tables::Result::Success : tables::Result::NotFound;
	};
	g_tableService.readColumn = [](const D2RL::PluginContext*, const tables::RowView* row, const tables::ColumnInfo*, tables::ColumnValue* value) noexcept {
		value->integer = row->row == &Rows[PrimeClass] ? 1 : 0;
		return tables::Result::Success;
	};

	char report[256] = "";
	g_combatService.serviceSize = D2RL::CombatServiceRequiredSize - 8;
	Check(!InstallSlowPrimeEvil(&Context, report, sizeof(report)) && g_listener.callback == nullptr, "without the service the rule is off");
	Check(std::strstr(report, "slow: skip prime evils FAILED (no combat service)") != nullptr, "the report says why");
	report[0] = '\0';
	g_combatService.serviceSize = D2RL::CombatServiceSize;
	Check(InstallSlowPrimeEvil(&Context, report, sizeof(report)) && std::strstr(report, "slow: skip prime evils on") != nullptr, "the rule is on");
	Check(g_listener.stateId == combat::AnyState && g_listener.flags == 0, "one listener hears every state");

	g_log.clear();
	Check(Apply(Origin::ItemSlow, Slowed, PrimeClass) == StateAction::Reject, "item slow is kept off a prime evil");
	Check(Apply(Origin::Native, SlowMissiles, PrimeClass) == StateAction::Reject, "Slow Missiles is kept off a prime evil");
	Check(Apply(Origin::Native, Decrepify, PrimeClass) == StateAction::Reject, "Decrepify is kept off a prime evil");
	Check(Apply(Origin::ItemSlow, Slowed, PlainClass) == StateAction::Native, "item slow slows another monster");
	Check(Apply(Origin::Native, Decrepify, PlainClass) == StateAction::Native, "Decrepify curses another monster");
	Check(Apply(Origin::Native, SlowMissiles, PlainClass) == StateAction::Native, "Slow Missiles marks another monster");
	Apply(Origin::ItemSlow, Slowed, PrimeClass);
	Check(Count("item slow kept off prime evil 1") == 1 && Count("Slow Missiles kept off prime evil 1") == 1 &&
	          Count("Decrepify kept off prime evil 1") == 1,
	      "each rule logs its first refusal once");
	Check(Count("slow-trace") == 0, "the trace is off at start");

	g_reads = 0;
	Check(Apply(Origin::Native, InnerSight, PrimeClass) == StateAction::Native, "Inner Sight still marks a prime evil");
	Check(Apply(Origin::Native, AmplifyDamage, PrimeClass) == StateAction::Native, "another curse still lands on a prime evil");
	bool kept = true;
	for (const uint32_t boss : LifeTapImmune) {
		kept = Apply(Origin::Native, LifeTap, boss) == StateAction::Reject && kept;
		kept = Apply(Origin::Native, LifeTap, boss, UnitType::Player) == StateAction::Native && kept;
	}
	Check(kept, "Life Tap is kept off PD2's six map bosses, by class");
	Check(Count("Life Tap kept off map boss 764") == 1 && Count("Life Tap kept off") == 1, "and its first refusal is logged once");
	Check(Apply(Origin::Native, LifeTap, Mephisto) == StateAction::Native && Apply(Origin::Native, LifeTap, Zombie) == StateAction::Native &&
	          Apply(Origin::Native, LifeTap, PrimeClass) == StateAction::Native,
	      "Life Tap still works on a prime evil and on other monsters");
	Check(Apply(Origin::Native, SlowMissiles, PrimeClass, UnitType::Player) == StateAction::Native &&
	          Apply(Origin::ItemSlow, Slowed, PrimeClass, UnitType::Player) == StateAction::Native &&
	          Apply(Origin::Native, Decrepify, PrimeClass, UnitType::Player) == StateAction::Native,
	      "a player is never immune");
	Check(g_reads == 0, "other states read no table");

	g_haveRow = false;
	Check(Apply(Origin::ItemSlow, Slowed, PrimeClass) == StateAction::Native, "a row that is not read leaves the slow on");
	Check(Apply(Origin::Native, Decrepify, PrimeClass) == StateAction::Native, "and leaves Decrepify on");
	Check(Count("monstats row 1 not read") == 1, "and is logged once");
	g_haveRow = true;

	g_trace = true;
	Apply(Origin::ItemSlow, Slowed, PlainClass);
	Apply(Origin::Native, SlowMissiles, PrimeClass);
	Apply(Origin::Native, Decrepify, PrimeClass);
	Apply(Origin::Native, LifeTap, Mephisto);
	Apply(Origin::Native, LifeTap, LifeTapImmune[0]);
	Check(Count("slow-trace: item slow, state 24, origin 4, monster 2 (unit 7), prime evil 0: applied") == 1 &&
	          Count("slow-trace: Slow Missiles, state 87, origin 0, monster 1 (unit 7), prime evil 1: rejected") == 1 &&
	          Count("slow-trace: Decrepify, state 60, origin 0, monster 1 (unit 7), prime evil 1: rejected") == 1 &&
	          Count("slow-trace: Life Tap, state 58, origin 0, monster 242 (unit 7), map boss 0: applied") == 1 &&
	          Count("slow-trace: Life Tap, state 58, origin 0, monster 764 (unit 7), map boss 1: rejected") == 1,
	      "the trace names the state, the monster and the outcome");
	return g_failures == 0 ? 0 : 1;
}
