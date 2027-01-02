// A missile whose owner left the game never reaches D2R's functions that need one (#4063), with the engine calls replaced
// by host probes. Each probe fails the check when it runs without an owner, as the game's assertion does.
#include "../core-rules/missile/missing_owner.cpp"

#include <algorithm>
#include <array>
#include <cstdlib>

namespace {
std::array<uint8_t, 0x400> gameBytes {}, missileBytes {}, ownerBytes {}, hitBytes {};
Game* game = reinterpret_cast<Game*>(gameBytes.data());
Unit* missile = reinterpret_cast<Unit*>(missileBytes.data());
Unit* target = reinterpret_cast<Unit*>(hitBytes.data());
Unit* owner = nullptr;
int calls = 0;

template <typename Fn> void Bind(sigscan::Entry& e, Fn fn) { e.address = reinterpret_cast<uint64_t>(fn); e.state = sigscan::State::Ok; }
void Check(bool ok, const char* name) {
	std::printf("%s %s\n", ok ? "PASS" : "FAIL", name);
	if (!ok) {
		std::exit(1);
	}
}
auto Owner(Game*, Unit*) noexcept -> Unit* { return owner; }
auto StockHit(Game*, Unit*, Unit*) noexcept -> int32_t {
	Check(owner != nullptr, "the srvhit runs only for a missile with an owner");
	++calls;
	return 3;
}
int wrapped[std::size(Hits)] {};
size_t wraps = 0;
}  // namespace

namespace sdk_functions {
auto SlotFunction(const sigscan::Entry&, int) noexcept -> uint64_t { return reinterpret_cast<uint64_t>(&StockHit); }
auto Replace(const sigscan::Entry&, int slot, uint64_t, const void* function) noexcept -> bool {
	if (wraps >= std::size(Hits) || function != reinterpret_cast<const void*>(Guards[wraps])) return false;
	wrapped[wraps++] = slot;
	return true;
}
}  // namespace sdk_functions

int main() {
	Bind(d2r::sig::MissileOwner, Owner);
	d2r::sig::MissileSrvHitTable.state = sigscan::State::Ok;
	char report[128] {};
	Check(InstallMissingOwner(nullptr, report, sizeof(report)) && std::equal(std::begin(Hits), std::end(Hits), wrapped),
	      "each slot goes in through the SDK");

	owner = reinterpret_cast<Unit*>(ownerBytes.data());
	for (const MissileSrvHitFn guard : Guards) {
		Check(guard(game, missile, target) == 3, "with an owner the hit is D2R's");
	}
	Check(calls == static_cast<int>(std::size(Hits)), "every hit ran once");

	owner = nullptr;
	for (const MissileSrvHitFn guard : Guards) {
		Check(guard(game, missile, target) == 1 && guard(game, missile, nullptr) == 1, "without an owner the missile just ends");
	}
	Check(calls == static_cast<int>(std::size(Hits)), "and no stock function ran");
	return 0;
}
