// Exercise the actual event handler and its SDK item effect listener with engine calls replaced by host probes.
#include "../core-rules/skill/thorns.cpp"
#include "../core-rules/sdk_functions/item_effects.cpp"
#include <array>
#include <cstdlib>

namespace {
std::array<uint8_t, 0x200> wearer{}, enemy{}, missile{}, player{}, gameBytes{}, missileRow{};
Unit* owner = nullptr;
Unit* petOwner = nullptr;
int hits = 0, wounds = 0, physical = 0, lightning = 0, hitClass = 0, stateKey = 7, auraChance = 0;
uint32_t seed[2] = {1, 0};
uint8_t aura[8]{};
Unit* AsUnit(std::array<uint8_t, 0x200>& bytes) { return reinterpret_cast<Unit*>(bytes.data()); }
template<class T> void Put(void* p, int offset, T value) { std::memcpy(static_cast<uint8_t*>(p) + offset, &value, sizeof(value)); }
void Check(bool ok, const char* name) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", name);
    if (!ok) { std::exit(1); }
}
int32_t GetStat(Unit*, int32_t stat, int32_t) noexcept { return stat == Physical ? 100 : stat == Lightning ? 200 : 0; }
const uint8_t* GetMissile(uint32_t, int32_t) noexcept { return missileRow.data(); }
Unit* GetOwner(Game*, Unit*) noexcept { return owner; }
Unit* GetPetOwner(Unit*) noexcept { return petOwner; }
int32_t GetKey(Unit*) noexcept { return stateKey; }
void SetKey(Unit*, int32_t key) noexcept { stateKey = key; }
// Safe arrival must know these hits as the wearer's thorns (BRODIABLO/Diablo#2057)
bool Marked(Unit* unit) noexcept {
    return pd2rx::arrival::ThornsDealt::By(At<uint32_t>(unit, UnitType), At<uint32_t>(unit, UnitIdField));
}
void Hit(Game*, Unit* unit, Unit*, int32_t, void*) noexcept { Check(Marked(unit), "the hit is marked as the wearer's thorns"); }
void Deal(Game*, Unit* unit, Unit* target, void* damage) noexcept {
    Check(Marked(unit), "the deal is marked as the wearer's thorns");
    Check(target == AsUnit(enemy), "damage goes to the attacker or missile owner");
    Check(stateKey == 2 && At<uint32_t>(damage, DamageResult) == 0x4021, "bank and reflected-hit flags");
    ++hits;
    physical = At<int32_t>(damage, DmgPhys);
    lightning = At<int32_t>(damage, DmgLight);
    hitClass = At<int32_t>(damage, DmgHitClass);
}
void* StateList(Unit*, int32_t) noexcept { return auraChance > 0 ? aura : nullptr; }
int32_t ListStat(uint32_t, void*, int32_t, int32_t) noexcept { return auraChance; }
uint32_t* Seed(Unit*) noexcept { return seed; }

// The loader's side: one listener, called for every event function before D2R's own
D2RL::Combat::ItemEffectListener g_listener {};
int registered = 0;
D2RL::CombatService combatService {.serviceSize = D2RL::CombatServiceSize, .serviceVersion = D2RL::CombatService::AbiVersion};
auto Query(const D2RL::PluginContext*, D2RL::ServiceId, uint32_t, const void** service) noexcept -> D2RL::ServiceQueryResult {
    *service = &combatService;
    return D2RL::ServiceQueryResult::Success;
}
void Quiet(const D2RL::PluginContext*, const char*) noexcept {}
const D2RL::PluginApi Api {.apiSize = D2RL::PluginApiSize, .logInfo = Quiet, .logWarn = Quiet, .logError = Quiet, .queryService = Query};
const D2RL::PluginContext Context {.contextSize = D2RL::PluginContextSize, .api = &Api};
// True when the listener skips D2R's function
auto Raise(Game* game, uint32_t handler, uint32_t event, Unit* unit, Unit* target, void* damage, uint64_t argument) -> bool {
    D2RL::Combat::ItemEffectEvent call {.structSize = D2RL::Combat::ItemEffectEventSize, .handler = handler, .eventType = event};
    call.game = reinterpret_cast<D2RL::Native::Game*>(game);
    call.ownerUnit = reinterpret_cast<D2RL::Native::Unit*>(unit);
    call.targetUnit = reinterpret_cast<D2RL::Native::Unit*>(target);
    call.damage = static_cast<const D2RL::Native::DamageData*>(damage);
    call.argument = argument;
    g_listener.callback(&Context, &call, g_listener.userData);
    return call.action == D2RL::Combat::ItemEffectAction::Skip;
}
}

namespace itemrules {
auto OpenWounds(Game*, Unit*, Unit*, uint32_t stat) noexcept -> void {
    Check(stat == Wounds, "open wounds uses stat 135");
    Check(!Marked(AsUnit(wearer)), "the mark ends with the hit");
    ++wounds;
}
}

int main() {
    d2r::sig::UnitStat.address = reinterpret_cast<uint64_t>(&GetStat); d2r::sig::UnitStat.state = sigscan::State::Ok;
    d2r::sig::MissileRecord.address = reinterpret_cast<uint64_t>(&GetMissile); d2r::sig::MissileRecord.state = sigscan::State::Ok;
    d2r::sig::MissileOwner.address = reinterpret_cast<uint64_t>(&GetOwner); d2r::sig::MissileOwner.state = sigscan::State::Ok;
    PetOwner.address = reinterpret_cast<uint64_t>(&GetPetOwner); PetOwner.state = sigscan::State::Ok;
    d2r::sig::UnitStateKey.address = reinterpret_cast<uint64_t>(&GetKey); d2r::sig::UnitStateKey.state = sigscan::State::Ok;
    d2r::sig::SetUnitStateKey.address = reinterpret_cast<uint64_t>(&SetKey); d2r::sig::SetUnitStateKey.state = sigscan::State::Ok;
    d2r::sig::HitEvents.address = reinterpret_cast<uint64_t>(&Hit); d2r::sig::HitEvents.state = sigscan::State::Ok;
    d2r::sig::DealDamage.address = reinterpret_cast<uint64_t>(&Deal); d2r::sig::DealDamage.state = sigscan::State::Ok;
    d2r::sig::UnitStateList.address = reinterpret_cast<uint64_t>(&StateList); d2r::sig::UnitStateList.state = sigscan::State::Ok;
    d2r::sig::ListStatValue.address = reinterpret_cast<uint64_t>(&ListStat); d2r::sig::ListStatValue.state = sigscan::State::Ok;
    d2r::sig::UnitSeed.address = reinterpret_cast<uint64_t>(&Seed); d2r::sig::UnitSeed.state = sigscan::State::Ok;
    auto* game = reinterpret_cast<Game*>(gameBytes.data());
    auto* unit = AsUnit(wearer);
    auto* target = AsUnit(enemy);
    Put(game, GameDataFlag, uint8_t{2});
    Put(target, UnitType, int32_t{1});
    Put(unit, UnitType, int32_t{1});
    Put(unit, UnitIdField, uint32_t{402});
    Put(target, UnitMainFlags, uint32_t{4});
    Put(AsUnit(player), UnitMainFlags, uint32_t{4});
    auto run = [&](int stat, Unit* attacker) { return Thorns(game, unit, attacker, stat); };
    Check(run(Physical, target) == 1 && physical == 25600 && lightning == 0 && hitClass == 0x8d && wounds == 1,
        "physical thorns and one open-wounds attempt");
    Check(stateKey == 7, "restore wearer's bank");
    Check(run(Lightning, target) == 1 && physical == 0 && lightning == 51200 && hitClass == 0x4d && wounds == 1,
        "lightning thorns has no open-wounds roll");
    auraChance = 100;
    Check(run(Physical, target) == 1 && wounds == 3, "Thorns aura adds a second open-wounds attempt");
    auraChance = 0;
    Put(AsUnit(missile), UnitType, int32_t{3});
    owner = target;
    Put(missileRow.data(), MissileDamageRate, int32_t{256});
    Check(run(Physical, AsUnit(missile)) == 1 && physical == 6400, "missile owner gets DamageRate / 1024 reflection");
    Put(missileRow.data(), MissileDamageRate, int32_t{1});
    Check(run(Lightning, AsUnit(missile)) == 1 && lightning == 256, "positive missile reflection has a one-point minimum");
    Put(missileRow.data(), MissileDamageRate, int32_t{0});
    Check(run(Lightning, AsUnit(missile)) == 1 && lightning == 51200, "zero DamageRate keeps full reflection as in PD2");
    Check(run(Physical, AsUnit(missile)) == 1 && physical == 25600, "a missile with no DamageRate reflects physical thorns in full");
    owner = nullptr;
    Check(run(Physical, AsUnit(missile)) == 0, "missing missile owner is ignored");
    Put(target, UnitMainFlags, uint32_t{0});
    Check(run(Physical, target) == 0, "non-attackable target is ignored");
    Put(target, UnitMainFlags, uint32_t{0x80000004});
    petOwner = AsUnit(player);
    Check(run(Physical, target) == 0 && run(Physical, AsUnit(player)) == 0, "players and player-owned pets are ignored");
    petOwner = nullptr;
    Put(target, UnitMainFlags, uint32_t{4});
    Check(run(Physical, nullptr) == 0, "missing attacker is ignored");
    std::array<uint8_t, 0x40> thorns{}, other{}, thorns2{};  // two lightning nodes on two layers, another stat between
    auto node = [](std::array<uint8_t, 0x40>& n, uint16_t event, int32_t stat, uint16_t layer, uint8_t* next) {
        Put(n.data(), EventNodeEvent, event);
        Put(n.data(), EventNodeStat, stat);
        Put(n.data(), d2r::EventNodeLayer, layer);
        Put(n.data(), EventNodeNext, next);
    };
    auto nodes = [&](uint16_t event) {
        node(thorns, event, Lightning, 0, other.data());
        node(other, event, 198, 0, thorns2.data());
        node(thorns2, event, Lightning, 7, nullptr);
    };
    Put(unit, UnitEventNodes, thorns.data());
    combatService.registerItemEffectListener = [](const D2RL::PluginContext*, const D2RL::Combat::ItemEffectListener* listener,
                                                  D2RL::Combat::ListenerHandle* handle) noexcept {
        g_listener = *listener;
        *handle = 1;
        ++registered;
        return D2RL::Combat::Result::Success;
    };
    Check(item_effects::Add(&Context, 6, OnThorns) && registered == 1 && g_listener.handler == D2RL::Combat::AnyHandler,
        "one listener for every event function");
    Check(!item_effects::Add(&Context, 6, OnThorns), "one rule per event function");
    Check(item_effects::Add(&Context, 1, OnThorns) && registered == 1, "a second rule uses the same listener");
    constexpr uint64_t LightningArg = uint64_t{Lightning} << 32;
    for (const uint16_t event : {uint16_t{3}, uint16_t{0}}) {
        nodes(event);
        void* damage = event == 3 ? aura : nullptr;
        const int before = hits;
        Check(Raise(game, 6, event, unit, target, damage, LightningArg) && hits == before + 1, "thorns stands in for D2R's");
        Check(Raise(game, 6, event, unit, target, damage, LightningArg | 7) && hits == before + 1,
            "a second node of the stat adds no second hit");
    }
    const int before = hits;
    Check(!Raise(game, 6, 5, unit, target, aura, LightningArg) && hits == before, "another event stays D2R's");
    Check(Raise(game, 6, 3, unit, target, aura, 103) && hits == before, "a skill's own event 6 does nothing, as PD2's reads no stat");
    Check(!Raise(game, 9, 3, unit, target, aura, LightningArg) && hits == before, "an event function without a rule stays D2R's");
    Check(Raise(game, 6, 3, unit, nullptr, aura, LightningArg) && hits == before, "a call with no attacker does nothing");
    // RestoreEventNode itself (#2849): the value check, the identity check, and looping chains
    std::array<uint8_t, 0x40> first{}, second{}, stray{};
    Put(unit, UnitEventNodes, first.data());
    Put(first.data(), EventNodeNext, second.data());
    Put(second.data(), EventNodeEvent, uint16_t{0xffff});
    Put(second.data(), EventNodeStat, int32_t{Lightning});
    const auto ref = d2r::RefEventNode(second.data());
    Put(second.data(), EventNodeEvent, uint16_t{0});  // registered again at the same address, for event 0
    d2r::RestoreEventNode(unit, ref, 0xffff, 3);
    Check(At<uint16_t>(second.data(), EventNodeEvent) == 0, "a node no longer holding the set value is not written");
    Put(second.data(), EventNodeEvent, uint16_t{0xffff});
    Put(second.data(), EventNodeStat, int32_t{198});
    d2r::RestoreEventNode(unit, ref, 0xffff, 3);
    Check(At<uint16_t>(second.data(), EventNodeEvent) == 0xffff, "another stat's node at the same address is not written");
    Put(second.data(), EventNodeStat, int32_t{Lightning});
    d2r::RestoreEventNode(unit, ref, 0xffff, 3);
    Check(At<uint16_t>(second.data(), EventNodeEvent) == 3, "the node itself is restored");
    Put(second.data(), EventNodeNext, first.data());
    d2r::RestoreEventNode(unit, d2r::RefEventNode(stray.data()), 0, 3);
    Put(first.data(), EventNodeNext, first.data());
    d2r::RestoreEventNode(unit, d2r::RefEventNode(stray.data()), 0, 3);
    Check(At<uint16_t>(stray.data(), EventNodeEvent) == 0, "a looping chain ends the walk unwritten");
    return 0;
}
