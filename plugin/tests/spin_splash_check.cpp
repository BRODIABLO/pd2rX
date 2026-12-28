// Splash on Whirlwind hits. pd2rX: the loader walks the event nodes and calls OnSpinHit once per node, so no cast here can leave
// the walk on a freed node (PD2R#3836); each node rolls once, and the splash's own hits do not splash in turn.
#include "../core-rules/skill/spin_splash.cpp"

#include <array>
#include <cstdlib>
#include <vector>

namespace {
using namespace d2r::rva;
std::array<uint8_t, 0x1500> tables {};
std::array<uint8_t, 0x400> gameBytes {}, unitBytes {}, targetBytes {};
Unit* unit = reinterpret_cast<Unit*>(unitBytes.data());
Unit* target = reinterpret_cast<Unit*>(targetBytes.data());
uint32_t seed[2] = {1, 0};
std::vector<int32_t> casts;  // the levels Splash got, in order

template <class T> void Put(void* p, int offset, T value) { std::memcpy(static_cast<uint8_t*>(p) + offset, &value, sizeof(value)); }
template <typename Fn> void Bind(sigscan::Entry& e, Fn fn) { e.address = reinterpret_cast<uint64_t>(fn); e.state = sigscan::State::Ok; }
void Check(bool ok, const char* name) {
	std::printf("%s %s\n", ok ? "PASS" : "FAIL", name);
	if (!ok) {
		std::exit(1);
	}
}
auto Tables(uint32_t) noexcept -> const uint8_t* { return tables.data(); }
bool g_spinning = true;
auto Spin(Unit*, int32_t state) noexcept -> int32_t { return g_spinning && state == Uninterruptable ? 1 : 0; }
auto Chance(Unit*, int32_t, int32_t) noexcept -> int32_t { return 100; }
auto Seed(Unit*) noexcept -> uint32_t* { return seed; }

auto Node(int32_t level, int32_t event = 5) noexcept -> bool {
	item_effects::Call call {};
	call.game = reinterpret_cast<Game*>(gameBytes.data());
	call.unit = unit;
	call.target = target;
	call.event = event;
	call.handler = 20;
	call.argument = uint64_t {StatSplashOnHit} << 32 | static_cast<uint32_t>(ProcSplashDamage << 6 | level);
	return OnSpinHit(call);
}
}  // namespace

// The install, which no case here runs
auto item_effects::Add(const D2RL::PluginContext*, uint32_t, Rule) noexcept -> bool { return false; }

namespace pd2r::skills {
auto Splash(Game*, Unit*, Unit* struck, int32_t skillId, int32_t level) noexcept -> int64_t {
	Check(struck == target && skillId == ProcSplashDamage, "the splash is on the struck unit");
	casts.push_back(level);
	Check(!Node(9), "the splash's own hit is left alone");
	return 1;
}
}

int main() {
	Bind(d2r::sig::DataTables, Tables);
	Bind(d2r::sig::UnitHasState, Spin);
	Bind(d2r::sig::UnitStat, Chance);
	Bind(d2r::sig::UnitSeed, Seed);
	Put(tables.data(), TablesSkillLayerShift, uint32_t {6});
	Put(tables.data(), TablesSkillLayerMask, uint32_t {63});

	Check(Node(1) && Node(2) && casts == std::vector<int32_t> {1, 2}, "each splash item rolls once");
	Check(!Node(1, 0) && casts.size() == 2, "another event is left to D2R");
	g_spinning = false;
	Check(!Node(1) && casts.size() == 2, "without a spin D2R casts it");
}
