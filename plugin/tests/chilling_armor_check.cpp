// Chilling Armor's bolt on the SDK's createMissile (BRODIABLO/Diablo#1855): made at the attacker for the wearer, sent by the
// SDK, with the armor's cast id, and none when D2R's own checks refuse it.
#include "../core-rules/skill/chilling_armor.cpp"
#include "../core-rules/sdk_functions/item_effects.cpp"

#include <array>

namespace {

namespace combat = D2RL::Combat;
constexpr D2RL::UnitHandle WearerHandle = 11, BoltHandle = 12;
constexpr int32_t Skill = 60, BoltRow = 264, CastId = 7, X = 5063, Y = 4931;

using Bytes = std::array<uint8_t, 0x400>;
Bytes g_wearer {}, g_attacker {}, g_arrow {}, g_bolt {}, g_path {}, g_game {}, g_arrowRow {}, g_skill {};
Unit* g_owner = nullptr;
int32_t g_canHurt = 1, g_castId = 0;
int g_made = 0, g_failures = 0;
combat::MissileRequest g_request {};
combat::Result g_result = combat::Result::Success;

auto AsUnit(Bytes& bytes) -> Unit* { return reinterpret_cast<Unit*>(bytes.data()); }
template <typename T>
void Put(Bytes& bytes, int offset, T value) { std::memcpy(bytes.data() + offset, &value, sizeof(value)); }
void Check(bool ok, const char* what) {
	std::printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
	g_failures += ok ? 0 : 1;
}

auto OwnerOf(Game*, Unit*) noexcept -> Unit* { return g_owner; }
auto Hurts(Game*, Unit*, Unit*) noexcept -> int32_t { return g_canHurt; }
auto MissileRow(uint32_t, int32_t) noexcept -> const uint8_t* { return g_arrowRow.data(); }
auto SkillRow(uint32_t, int32_t skill) noexcept -> uint8_t* { return skill == Skill ? g_skill.data() : nullptr; }
auto Missiles(uint32_t) noexcept -> int32_t { return 1000; }
void SetKey(Unit* unit, int32_t key) noexcept { g_castId = unit == AsUnit(g_bolt) ? key : -1; }

template <typename Fn>
void Fake(sigscan::Entry& entry, Fn* fake) {
	entry.address = reinterpret_cast<uint64_t>(fake);
	entry.state = sigscan::State::Ok;
}

auto Hit() -> int {
	g_made = 0;
	g_castId = 0;
	g_request = {};
	item_effects::Call call {};
	call.game = reinterpret_cast<Game*>(g_game.data());
	call.unit = AsUnit(g_wearer);
	call.target = AsUnit(g_arrow);
	call.argument = Skill;
	call.arg1 = 20;
	call.arg2 = CastId;
	OnHitByMissile(call);
	return g_made;
}

}  // namespace

int main() {
	D2RL::CombatService combatService {.serviceSize = D2RL::CombatServiceSize, .serviceVersion = D2RL::CombatService::AbiVersion};
	combatService.createMissile = [](const D2RL::PluginContext*, const combat::MissileRequest* request, D2RL::UnitHandle* made) noexcept {
		++g_made;
		g_request = *request;
		*made = g_result == combat::Result::Success ? BoltHandle : D2RL::InvalidUnitHandle;
		return g_result;
	};
	D2RL::UnitService unitService {.serviceSize = D2RL::UnitServiceSize, .serviceVersion = D2RL::UnitService::AbiVersion};
	unitService.handleFromNative = [](const D2RL::PluginContext*, const D2RL::Native::Unit* unit, D2RL::UnitHandle* handle) noexcept {
		*handle = WearerHandle;
		return reinterpret_cast<const uint8_t*>(unit) == g_wearer.data() ? D2RL::Units::Result::Success : D2RL::Units::Result::NotFound;
	};
	unitService.withNativeUnit = [](const D2RL::PluginContext* context, D2RL::UnitHandle unit, D2RL::Units::NativeUnitCallback callback, void* data) noexcept {
		callback(context, nullptr, unit == BoltHandle ? reinterpret_cast<D2RL::Native::Unit*>(g_bolt.data()) : nullptr, data);
		return D2RL::Units::Result::Success;
	};
	g_combat = &combatService;
	g_units = &unitService;
	Fake(d2r::sig::MissileOwner, OwnerOf);
	Fake(d2r::sig::MissileRecord, MissileRow);
	Fake(d2r::sig::SetUnitStateKey, SetKey);
	Fake(CanHurt, Hurts);
	d2r::api.getSkillRecord = SkillRow;
	d2r::api.missileCount = Missiles;
	Put(g_skill, d2r::rva::SkSrvMissileA, static_cast<int16_t>(BoltRow));
	Put(g_arrowRow, MissileFlags25, SetsOffArmor);
	Put(g_attacker, d2r::rva::UnitType, int32_t {1});
	Put(g_attacker, d2r::rva::UnitPath, g_path.data());
	Put(g_path, 2, static_cast<uint16_t>(X));
	Put(g_path, 6, static_cast<uint16_t>(Y));
	g_owner = AsUnit(g_attacker);

	Check(Hit() == 1 && g_request.structSize == combat::MissileRequestSize && g_request.flags == 0 &&
	          g_request.owner == WearerHandle && g_request.targetUnit == D2RL::InvalidUnitHandle && g_request.missileId == BoltRow &&
	          g_request.skillId == Skill && g_request.level == 20,
	      "the wearer owns the armor's bolt, at the armor's level");
	Check(g_request.x == X && g_request.y == Y && g_request.targetX == X && g_request.targetY == Y, "it starts and lands at the attacker");
	Check(g_castId == CastId, "it has the armor's cast id");
	g_result = combat::Result::Refused;
	Check(Hit() == 1 && g_castId == 0, "a refused bolt sets no cast id");
	g_result = combat::Result::Success;
	g_canHurt = 0;
	Check(Hit() == 0, "no bolt for an attacker the wearer may not hurt");
	g_canHurt = 1;
	Put(g_arrowRow, MissileFlags25, uint8_t {0});
	Check(Hit() == 0, "no bolt for a missile that does not set the armor off");
	Put(g_arrowRow, MissileFlags25, SetsOffArmor);
	Put(g_attacker, d2r::rva::UnitPath, static_cast<uint8_t*>(nullptr));
	Check(Hit() == 0, "no bolt on the wearer when the attacker has no place");
	g_owner = nullptr;
	Check(Hit() == 0, "no bolt without an attacker");
	return g_failures == 0 ? 0 : 1;
}
