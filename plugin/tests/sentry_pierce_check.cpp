// Sentry pierce (BRODIABLO/Diablo#1422, #3364): a trap's hit gets exactly the resistance of an attacker without pierce, any
// other hit keeps its own, and an answer of the loader that is not this hit's changes nothing.
#include "../core-rules/skill/sentry_pierce.cpp"

#include <cstdlib>
#include <string>

namespace {

namespace combat = D2RL::Combat;

constexpr D2RL::UnitHandle Trap = 1, Player = 2, TrapBolt = 3, PlayerBolt = 4, ChildBolt = 5, OrphanBolt = 6, Target = 9;

int g_failures = 0;
std::string g_log;
D2RL::CombatService g_combatService {};
D2RL::UnitService g_unitService {};
combat::MitigationListener g_listener {};
combat::ResistanceInfo g_answer {};
D2RL::UnitHandle g_askedAttacker = 0;
int g_asked = 0;

// Only the type and the class are read
struct FakeUnit {
	int32_t type, classId;
	uint8_t rest[0x200];
};
FakeUnit g_unitsByHandle[7] = {{}, {1, TrapLightning, {}}, {0, 1, {}}, {3, 50, {}}, {3, 51, {}}, {3, 52, {}}, {3, 53, {}}};

auto Handle(const void* unit) -> D2RL::UnitHandle {
	return static_cast<D2RL::UnitHandle>(static_cast<const FakeUnit*>(unit) - g_unitsByHandle);
}

auto FakeOwner(Game*, Unit* missile) noexcept -> Unit* {
	switch (Handle(missile)) {
		case TrapBolt: return reinterpret_cast<Unit*>(&g_unitsByHandle[Trap]);
		case PlayerBolt: return reinterpret_cast<Unit*>(&g_unitsByHandle[Player]);
		case ChildBolt: return reinterpret_cast<Unit*>(&g_unitsByHandle[TrapBolt]);
		default: return nullptr;
	}
}

void Check(bool ok, const char* what) {
	std::printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
	g_failures += ok ? 0 : 1;
}

void Log(const D2RL::PluginContext*, const char* line) noexcept {
	g_log += line;
	g_log += '\n';
}

auto Logged(const char* text) -> bool { return g_log.find(text) != std::string::npos; }

auto Query(const D2RL::PluginContext*, D2RL::ServiceId id, uint32_t, const void** service) noexcept -> D2RL::ServiceQueryResult {
	*service = id == D2RL::ServiceId::Combat ? static_cast<const void*>(&g_combatService) : &g_unitService;
	return D2RL::ServiceQueryResult::Success;
}

const D2RL::PluginApi Api {.apiSize = D2RL::PluginApiSize, .logInfo = Log, .logWarn = Log, .logError = Log, .queryService = Query};
const D2RL::PluginContext Context {.contextSize = D2RL::PluginContextSize, .api = &Api};

// D2RCore 1.4.2's 0x476860 after immunity break
struct Native {
	int32_t resistance, beforeFloor, pierce;
};
constexpr auto Resist(int32_t base, int32_t pierceStat, int32_t maximum) -> Native {
	const int32_t pierce = base >= 100 ? 0 : pierceStat;
	const int32_t effective = base - pierce;
	return {effective > 0 ? (effective < maximum ? effective : maximum) : (effective > -100 ? effective : -100), effective, pierce};
}

// getEffectiveResistance for a monster (0x476c66): the floor, but no maximum
constexpr auto Answer(const Native& native) -> int32_t { return native.beforeFloor > -100 ? native.beforeFloor : -100; }

uint64_t g_hitId = 0;

auto Mitigate(D2RL::UnitHandle attacker, combat::DamageType type, int32_t base, int32_t pierce, int32_t maximum = 100) -> int32_t {
	const Native native = Resist(base, pierce, maximum);
	g_answer = {.structSize = combat::ResistanceInfoSize, .resistance = Answer(native), .baseResistance = base, .maximum = maximum,
	            .pierce = native.pierce};
	combat::MitigationEvent event {.structSize = combat::MitigationEventSize, .type = type};
	event.hit.hitId = ++g_hitId;
	event.hit.attacker = attacker;
	event.hit.target = Target;
	event.baseDamage = 2560;
	event.resistance = native.resistance;
	event.flatReduction = 1;
	event.absorbPercent = 2;
	event.absorbFlat = 3;
	event.beforeFloor = native.beforeFloor;
	g_listener.callback(&Context, &event, g_listener.userData);
	Check(event.baseDamage == 2560 && event.flatReduction == 1 && event.absorbPercent == 2 && event.absorbFlat == 3 &&
	          event.minimumResistance == -100,
	      "nothing but the resistance changes");
	return event.resistance;
}

}  // namespace

int main() {
	std::setvbuf(stdout, nullptr, _IONBF, 0);  // a crash keeps the lines before it
	bool same = true;
	for (const int32_t maximum : {75, 90, 100}) {
		for (int32_t base = -150; base <= 150; ++base) {
			for (int32_t pierce = 0; pierce <= 250; ++pierce) {
				const Native with = Resist(base, pierce, maximum), without = Resist(base, 0, maximum);
				for (const int32_t answer : {with.resistance, Answer(with)}) {  // a player's, a monster's
					const pd2::sentry::Hit hit {with.resistance, with.beforeFloor, answer, maximum, with.pierce};
					same = same && pd2::sentry::SameResistance(hit) && pd2::sentry::WithoutPierce(hit) == without.resistance;
				}
			}
		}
	}
	Check(same, "each resistance, pierce and maximum gives the resistance of an attacker without the stat");

	plog::Init(&Context, "core-rules");
	g_combatService.serviceVersion = D2RL::CombatService::AbiVersion;
	g_combatService.registerMitigationListener = [](const D2RL::PluginContext*, const combat::MitigationListener* listener, combat::ListenerHandle* handle) noexcept {
		g_listener = *listener;
		*handle = 1;
		return combat::Result::Success;
	};
	g_combatService.getEffectiveResistance = [](const D2RL::PluginContext*, D2RL::UnitHandle attacker, D2RL::UnitHandle, combat::DamageType, combat::ResistanceInfo* out) noexcept {
		g_askedAttacker = attacker;
		++g_asked;
		*out = g_answer;
		return combat::Result::Success;
	};
	g_unitService.serviceSize = D2RL::UnitServiceSize;
	g_unitService.serviceVersion = D2RL::UnitService::AbiVersion;
	g_unitService.handleFromNative = [](const D2RL::PluginContext*, const D2RL::Native::Unit* unit, D2RL::UnitHandle* handle) noexcept {
		*handle = Handle(unit);
		return D2RL::Units::Result::Success;
	};
	g_unitService.withNativeUnit = [](const D2RL::PluginContext* context, D2RL::UnitHandle unit, D2RL::Units::NativeUnitCallback callback, void* userData) noexcept {
		callback(context, reinterpret_cast<D2RL::Native::Game*>(&g_unitsByHandle[0]), reinterpret_cast<D2RL::Native::Unit*>(&g_unitsByHandle[unit]), userData);
		return D2RL::Units::Result::Success;
	};
	d2r::sig::MissileOwner.state = sigscan::State::Ok;
	d2r::sig::MissileOwner.address = reinterpret_cast<uint64_t>(&FakeOwner);

	char report[256] = "";
	g_combatService.serviceSize = D2RL::CombatServiceGetEffectiveResistanceFieldEnd - 8;
	Check(!InstallSentryPierce(&Context, report, sizeof(report)) && g_listener.callback == nullptr, "without the service the rule is off");
	Check(std::strstr(report, "sentry pierce FAILED (no mitigation service)") != nullptr, "the report says why");
	report[0] = '\0';
	g_combatService.serviceSize = D2RL::CombatServiceSize;
	Check(InstallSentryPierce(&Context, report, sizeof(report)) && std::strstr(report, "sentry pierce on") != nullptr, "the rule is on");
	Check(g_listener.structSize == combat::MitigationListenerSize && g_listener.flags == 0 && g_listener.priority == INT32_MAX, "the listener runs first");

	using Type = combat::DamageType;
	Check(Mitigate(Trap, Type::Lightning, 75, 50) == 75 && g_askedAttacker == Trap, "a trap's own hit loses its pierce");
	Check(Mitigate(TrapBolt, Type::Fire, 75, 50) == 75 && g_askedAttacker == Trap, "a trap's missile loses the trap's pierce");
	Check(Mitigate(ChildBolt, Type::Fire, 75, 50) == 75 && g_askedAttacker == TrapBolt, "a child missile is traced to the trap");
	Check(Mitigate(Trap, Type::Fire, -80, 60) == -80, "the floor does not hide the pierce");
	Check(Mitigate(Trap, Type::Fire, 120, 60) == 100, "an immune target stays immune");
	Check(Mitigate(Trap, Type::Physical, 50, 20) == 30 && Mitigate(Trap, Type::Magic, 50, 20) == 30, "physical and magic pierce stay");
	g_asked = 0;
	Check(Mitigate(Player, Type::Lightning, 75, 50) == 25 && Mitigate(PlayerBolt, Type::Lightning, 75, 50) == 25, "the caster's own spell keeps its pierce");
	Check(Mitigate(OrphanBolt, Type::Lightning, 75, 50) == 25, "a missile without an owner keeps its pierce");
	Check(g_asked == 0, "a hit of no trap asks the loader nothing");

	g_trace = true;
	g_log.clear();
	Mitigate(TrapBolt, Type::Lightning, 75, 50);
	Check(Logged("lightning hit from a sentry (unit type 1, class 412): attacker pierce 50 -> 0, target resistance 25 -> 75"), "the trace names the trap");
	Check(Mitigate(PlayerBolt, Type::Lightning, 75, 50) == 25 &&
	          Logged("lightning hit from no sentry (unit type 0, class 1): attacker pierce 50 -> 50, target resistance 25 -> 25"),
	      "the trace shows the caster's pierce kept");

	Check(Mitigate(TrapBolt, Type::Lightning, 130, 50) == 100 && Logged("attacker pierce 0 -> 0, target resistance 100 -> 100 (own 130") &&
	          !Logged("keeps its pierce"),
	      "a resistance above 100 is traced and is no mismatch");

	g_trace = false;
	g_log.clear();
	for (int i = 0; i < 2; ++i) {
		combat::MitigationEvent event {.structSize = combat::MitigationEventSize, .type = Type::Fire};
		event.hit.hitId = ++g_hitId;
		event.hit.attacker = Trap;
		event.resistance = 40;  // the answer still says another resistance
		event.beforeFloor = 40;
		g_listener.callback(&Context, &event, nullptr);
		Check(event.resistance == 40, "an answer for another resistance changes nothing");
	}
	Check(Logged("keeps its pierce") && g_log.find("keeps its pierce") == g_log.rfind("keeps its pierce"), "and is logged once");

	std::printf("%s\n", g_failures == 0 ? "sentry_pierce_check: ok" : "sentry_pierce_check: FAILED");
	return g_failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
