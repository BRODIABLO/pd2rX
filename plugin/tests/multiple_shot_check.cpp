// The outer missiles of Multiple Shot (BRODIABLO/Diablo#1573) and Split Throw (PD2R#3777): a hit is one only when the last impact was such a skill's,
// with the same owner and target, and each impact answers for one hit.
#include "../core-rules/skill/sacrifice_missile.cpp"

#include <cstdlib>
#include <string>

namespace {

namespace combat = D2RL::Combat;

int g_failures = 0;
std::string g_log;
D2RL::CombatService g_combatService {};
D2RL::UnitService g_unitService {};
combat::MissileCollisionListener g_listener {};
D2RL::UnitHandle g_unreadable = 0;

enum : D2RL::UnitHandle { None, Archer, OtherPlayer, ZombieA, ZombieB, PlayerWithZombieId, Arrow, GuidedArrow, UnitCount };

// Only the type, the id and a missile's skill are read. The zeros behind the units are real memory: a read at a game
// function's address instead of a field's offset gives equal values there, not a crash, and the checks below fail.
struct FakeUnit {
	int32_t type, classId;
	uint32_t id;
	int32_t skill;
};
constexpr size_t FakeMemory = 0x400000;
alignas(16) uint8_t g_memory[FakeMemory] {};

auto Fake(D2RL::UnitHandle unit) -> FakeUnit* { return reinterpret_cast<FakeUnit*>(g_memory) + unit; }
auto Native(D2RL::UnitHandle unit) -> Unit* { return reinterpret_cast<Unit*>(Fake(unit)); }
auto FakeMissileSkill(Unit* missile) noexcept -> int32_t { return reinterpret_cast<FakeUnit*>(missile)->skill; }

void Check(bool ok, const char* what) {
	std::printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
	g_failures += ok ? 0 : 1;
}

void Log(const D2RL::PluginContext*, const char* line) noexcept {
	g_log += line;
	g_log += '\n';
}

auto Query(const D2RL::PluginContext*, D2RL::ServiceId id, uint32_t, const void** service) noexcept -> D2RL::ServiceQueryResult {
	*service = id == D2RL::ServiceId::Combat ? static_cast<const void*>(&g_combatService) : &g_unitService;
	return D2RL::ServiceQueryResult::Success;
}

const D2RL::PluginApi Api {.apiSize = D2RL::PluginApiSize, .logInfo = Log, .logWarn = Log, .logError = Log, .queryService = Query};
const D2RL::PluginContext Context {.contextSize = D2RL::PluginContextSize, .api = &Api};

void Collide(D2RL::UnitHandle missile, D2RL::UnitHandle owner, D2RL::UnitHandle target) {
	combat::MissileCollisionEvent event {.structSize = combat::MissileCollisionEventSize};
	event.missile = missile;
	event.owner = owner;
	event.targetUnit = target;
	g_listener.callback(&Context, &event, g_listener.userData);
}

// One hit, and what the trace says of it
auto Hit(D2RL::UnitHandle attacker, D2RL::UnitHandle target, const char* trace) -> bool {
	g_log.clear();
	const bool arrow = OuterMissileHit(Native(attacker), Native(target));
	const std::string line = "hit on unit " + std::to_string(Fake(target)->id) + " by missile row ";
	Check(g_log.find(line) != std::string::npos && g_log.find(std::string(": ") + trace + "\n") != std::string::npos, trace);
	return arrow;
}

}  // namespace

int main() {
	std::setvbuf(stdout, nullptr, _IONBF, 0);  // a crash keeps the lines before it
	*Fake(Archer) = {0, 0, 1, 0};
	*Fake(OtherPlayer) = {0, 0, 2, 0};
	*Fake(ZombieA) = {1, 5, 24, 0};
	*Fake(ZombieB) = {1, 5, 27, 0};
	*Fake(PlayerWithZombieId) = {0, 0, 24, 0};
	*Fake(Arrow) = {3, 1, 90, 12};
	*Fake(GuidedArrow) = {3, 2, 91, 22};

	plog::Init(&Context, "core-rules");
	d2r::sig::MissileSkill.address = reinterpret_cast<uint64_t>(&FakeMissileSkill);
	d2r::sig::MissileSkill.state = sigscan::State::Ok;
	g_combatService.serviceSize = D2RL::CombatServiceSize;
	g_combatService.serviceVersion = D2RL::CombatService::AbiVersion;
	g_combatService.registerMissileCollisionListener = [](const D2RL::PluginContext*, const combat::MissileCollisionListener* listener, combat::ListenerHandle* handle) noexcept {
		g_listener = *listener;
		*handle = 1;
		return combat::Result::Success;
	};
	g_unitService.serviceSize = D2RL::UnitServiceSize;
	g_unitService.serviceVersion = D2RL::UnitService::AbiVersion;
	g_unitService.withNativeUnit = [](const D2RL::PluginContext* context, D2RL::UnitHandle unit, D2RL::Units::NativeUnitCallback callback, void* userData) noexcept {
		if (unit == None || unit == g_unreadable) {
			return D2RL::Units::Result::NotFound;
		}
		callback(context, reinterpret_cast<D2RL::Native::Game*>(g_memory), reinterpret_cast<D2RL::Native::Unit*>(Fake(unit)), userData);
		return D2RL::Units::Result::Success;
	};

	Check(!OuterMissileHit(Native(Archer), Native(ZombieA)), "without the listener no hit is an outer missile's");
	char report[256] = "";
	Check(InstallMultipleShotMissile(&Context, report, sizeof(report)) && std::strcmp(report, "; multiple shot missile") == 0, "the rule is on");
	Check(g_listener.structSize == combat::MissileCollisionListenerSize && g_listener.priority == INT32_MIN, "the listener runs last");
	g_trace = true;

	constexpr const char* Mine = "an outer missile";
	constexpr const char* Another = "an outer missile from another impact";
	Collide(Arrow, Archer, ZombieA);
	Check(Hit(Archer, ZombieA, Mine), "the arrow's own hit counts");
	Check(!Hit(Archer, ZombieA, "no missile known"), "an impact answers for one hit");
	Collide(Arrow, Archer, ZombieB);
	Check(!Hit(Archer, ZombieA, Another), "another target of the same type does not count");
	Collide(Arrow, OtherPlayer, ZombieA);
	Check(!Hit(Archer, ZombieA, Another), "another shooter does not count");
	Collide(Arrow, Archer, ZombieA);
	Check(!Hit(Archer, PlayerWithZombieId, Another), "a target with the same id and another type does not count");
	Check(!Hit(Archer, ZombieA, "no missile known"), "a refused hit uses up the impact too");
	Collide(GuidedArrow, Archer, ZombieA);
	Check(!Hit(Archer, ZombieA, "another missile"), "another skill's missile does not count");
	Collide(Arrow, Archer, ZombieA);  // missed: no hit follows
	Collide(GuidedArrow, Archer, ZombieA);
	Check(!Hit(Archer, ZombieA, "another missile"), "a missed arrow's record does not pass to the next missile");
	Collide(Arrow, Archer, ZombieA);
	Collide(Arrow, Archer, ZombieB);
	Check(Hit(Archer, ZombieB, Mine), "a pierced second target counts");

	for (const int32_t skill : {447, 675}) {  // Split Throw, Multiple Shot Proc
		Fake(Arrow)->skill = skill;
		Collide(Arrow, Archer, ZombieA);
		Check(Hit(Archer, ZombieA, Mine), "Split Throw's axes and the item's Multiple Shot count too");
	}
	Fake(Arrow)->skill = 12;

	g_unreadable = Archer;
	Collide(Arrow, Archer, ZombieA);
	Check(!Hit(Archer, ZombieA, "an outer missile, owner read FAILED"), "an owner that cannot be read does not count");
	g_unreadable = ZombieA;
	Collide(Arrow, Archer, ZombieA);
	Check(!Hit(Archer, ZombieA, "an outer missile, target read FAILED"), "a target that cannot be read does not count");

	std::printf("%s\n", g_failures == 0 ? "multiple_shot_check: ok" : "multiple_shot_check: FAILED");
	return g_failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
