// PD2's shrine rules in D2R (#1143, docs/research/w37-server-rules.md "Gem shrine"). D2R does none of them:
// - Shared boosters: shrine codes 6-15 run D2R's own effect on the user, then on every other player within a squared
//   distance of 450 of the user (PD2 0x1037d840).
// - Resist shrines (codes 8-11) add +10 to the matching max resist on the shrine's state list, as PD2 does.
// - Stamina shrine (code 14) adds +35% velocity to the same timed state that grants unlimited stamina.
// - Gem shrine (code 18): a stack of gems loses one gem and one upgraded gem is made; D2R's upgrade function replaces
//   the whole stack with the one upgraded gem. The no-gem path (a random chipped gem) is D2R's own. The Perfect Gem
//   Shrine announcement is cut (owner).
//
// How: the boosters are a WorldService object operate listener (BRODIABLO/Diablo#1592). It runs before the stock effect and
// there is no notice after it, so it leaves the operation to D2R and queues the rules for the next game update; they run
// only when the shrine was used up. WorldService applies the stock effect to the other players, CombatService adds the
// bonus stat to the state list the effect made. The host runs all of it, for its own player and TCP/IP guests alike.
// The gem fix has no SDK event: D2R's shrine function table (16-byte rows: function, stat, state; called as fn(dataFlag,
// ctx, data) with data[0] = the code and ctx = {game, shrine object, user, ...}) takes our wrapper in the slot of code 18,
// written with the SDK's PatchWriteU64, and one inline hook sits on the upgrade function (game, player, new gem index, old
// gem unit -> 1 on success), because the loop that picks the gem and the code it upgrades to is inside D2R's gem shrine.
// The hook acts only while the wrapper of code 18 runs, so no other caller of that function changes.
// Engine addresses are signatures: the two below are ours, the others are d2r::sig entries (resolved by d2r::Bind).
// The 93847 addresses in the comments are for reference only.
#include "shrine_rules.h"
#include "part_registry.h"

#include "log.h"
#include "log_once.h"
#include "pd2_engine.h"
#include "shrine_math.h"

#include <D2RLPlugin/combat.h>
#include <D2RLPlugin/stats.h>
#include <D2RLPlugin/threads.h>
#include <D2RLPlugin/units.h>
#include <D2RLPlugin/world.h>

#include <atomic>
#include <cstdio>
#include <cstring>
#include <iterator>

namespace {

using d2r::Game;
using d2r::Unit;
namespace sh = pd2::shrines;
namespace units = D2RL::Units;
namespace world = D2RL::World;

// 93847: 0x1d3f1d0, D2R's shrine function table (rows of 16: function, stat int at +8, state int at +0xc)
sigscan::Entry ShrineTable {"ShrineTable", "shrines", sigscan::Kind::Rip, 3, 7,
                            "4c 8d 0d ?? ?? ?? ?? 4d 8b 0c c1 4d 85 c9 74 15"};
// 93847: 0x594b60, (game, player, new gem index, old gem unit or null) -> 1 when it made the gem; with an old gem it
// removes that item first
sigscan::Entry UpgradeGem {"UpgradeGem", "shrines", sigscan::Kind::Code, 0, 0,
                           "40 55 53 56 57 41 54 41 55 41 56 41 57 48 8d 6c 24 98 48 81 ec 68 01 00 00 48 8b 05 ?? ?? ?? ?? 48 33 c4 48 89 45 50 48 8b fa"};
constexpr uint8_t UpgradeGemEntry[] = {0x40, 0x55, 0x53, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55,
                                       0x41, 0x56, 0x41, 0x57, 0x48, 0x8d, 0x6c, 0x24, 0x98};

sigscan::Entry* const Own[] = {&ShrineTable, &UpgradeGem};
sigscan::Entry* const Used[] = {&d2r::sig::UnitStat, &d2r::sig::SetUnitStat, &d2r::sig::SendUnitStat, &d2r::sig::PlayerClient};

constexpr int RowSize = 16, RowState = 12;

using ShrineFn = void (*)(uint32_t dataFlag, void** ctx, const uint8_t* data) noexcept;
using UpgradeFn = uint32_t (*)(Game* game, Unit* player, int32_t gem, Unit* old) noexcept;

const D2RL::WorldService* g_world = nullptr;
const D2RL::UnitService* g_units = nullptr;
const D2RL::StatService* g_stats = nullptr;
const D2RL::CombatService* g_combat = nullptr;
const D2RL::ThreadService* g_threads = nullptr;
ShrineFn g_gemOriginal = nullptr;
UpgradeFn g_upgradeOriginal = nullptr;
thread_local bool g_inGemShrine = false;  // the game thread runs a shrine start to end
std::atomic<uint32_t> g_shared {0}, g_reached {0}, g_failed {0}, g_stacks {0};

auto TableRow(int code) noexcept -> const uint8_t* {
	return reinterpret_cast<const uint8_t*>(ShrineTable.address) + code * RowSize;
}

auto __cdecl KeepList(const D2RL::PluginContext*, const D2RL::Stats::StatListInfo* info, D2RL::Stats::StatListRef, void* user) noexcept
	-> units::Visit {
	*static_cast<uint64_t*>(user) = info->listId;
	return units::Visit::Stop;
}

// Uses the list the booster just made, so the extra stat shares the shrine's lifetime
void ApplyBoosterBonus(const D2RL::PluginContext* context, D2RL::UnitHandle player, int code) noexcept {
	const bool stamina = code == sh::StaminaShrine;
	const int32_t stat = stamina ? d2r::rva::StatVelocityPercent : sh::MaxResistStat(code);
	if (stat == 0) {
		return;
	}
	uint32_t state = 0;
	std::memcpy(&state, TableRow(code) + RowState, sizeof(state));
	uint64_t list = 0;
	g_stats->forEachStatList(context, player, state, KeepList, &list, nullptr);
	if (list == 0 || g_combat->setTimedStateStat(context, player, list, static_cast<uint32_t>(stat), 0,
	                                             stamina ? sh::StaminaVelocityBonus : sh::MaxResistBonus) != D2RL::Combat::Result::Success) {
		++g_failed;
	}
}

// One use of a booster, from the operation to the next game update
struct BoosterUse {
	D2RL::UnitHandle shrine;
	D2RL::UnitHandle player;
	uint32_t type;  // the shrines.txt row, which is the shrine code
};
BoosterUse g_uses[16];  // game thread; more uses in one update than players in a game
uint32_t g_nextUse = 0;

struct Reach {
	const BoosterUse* use;
	uint32_t x, y;
	int reached;
};

auto __cdecl ReachPlayer(const D2RL::PluginContext* context, const units::PlayerInfo* player, void* user) noexcept -> units::Visit {
	auto& r = *static_cast<Reach*>(user);
	units::UnitInfo info {.structSize = units::UnitInfoSize};
	if ((player->flags & units::PlayerHasUnit) == 0 || player->unit == r.use->player ||
	    g_units->getUnitInfo(context, player->unit, &info) != units::Result::Success ||
	    !sh::InShareRange(static_cast<int32_t>(r.x), static_cast<int32_t>(r.y), static_cast<int32_t>(info.x), static_cast<int32_t>(info.y))) {
		return units::Visit::Continue;
	}
	if (g_world->applyShrineEffect(context, player->unit, r.use->type, r.use->shrine) == world::Result::Success) {
		ApplyBoosterBonus(context, player->unit, static_cast<int>(r.use->type));
		++r.reached;
	} else if ((info.flags & units::UnitDeadOrDying) == 0) {
		++g_failed;
	}
	return units::Visit::Continue;
}

void __cdecl ShareBooster(const D2RL::PluginContext* context, void* user) noexcept {
	const BoosterUse use = *static_cast<const BoosterUse*>(user);
	world::ObjectInfo shrine {.structSize = world::ObjectInfoSize};
	units::UnitInfo player {.structSize = units::UnitInfoSize};
	if (g_world->getObjectInfo(context, use.shrine, &shrine) != world::Result::Success || !shrine.used ||
	    g_units->getUnitInfo(context, use.player, &player) != units::Result::Success) {
		return;  // D2R refused the use, or its player left
	}
	const int code = static_cast<int>(use.type);
	ApplyBoosterBonus(context, use.player, code);
	Reach r {&use, player.x, player.y, 0};
	g_units->forEachPlayer(context, ReachPlayer, &r, nullptr);
	++g_shared;
	g_reached += static_cast<uint32_t>(r.reached);
	static pd2::LogCapped logged;  // one line per shrine code and object class in a session; the counters carry the rest
	if (logged.First(pd2::Key(shrine.classId, use.type)) == pd2::LogCapped::Say::Line) {
		plog::Info("shrines: code %d ran for class %d, %d other players reached", code, static_cast<int>(shrine.classId), r.reached);
	}
}

auto __cdecl OnOperate(const D2RL::PluginContext* context, const world::ObjectOperateEvent* event, world::OperationEdit* decision,
                       void*) noexcept -> world::Result {
	world::ObjectInfo shrine {.structSize = world::ObjectInfoSize};
	if (decision->action != world::OperationDecision::Native ||
	    g_world->getObjectInfo(context, event->object, &shrine) != world::Result::Success || shrine.used ||
	    !sh::IsBooster(static_cast<int>(shrine.shrineType))) {
		return world::Result::Success;
	}
	BoosterUse& use = g_uses[g_nextUse++ % std::size(g_uses)];
	use = {event->object, event->player, shrine.shrineType};
	if (g_threads->runOnGameThread(context, ShareBooster, &use) != D2RL::Threads::Result::Success) {
		++g_failed;
	}
	return world::Result::Success;
}

void GemShrine(uint32_t flag, void** ctx, const uint8_t* data) noexcept {
	auto* shrine = static_cast<Unit*>(ctx[1]);
	const int32_t classId = shrine != nullptr ? d2r::At<int32_t>(shrine, d2r::rva::UnitClassId) : -1;
	g_inGemShrine = true;
	g_gemOriginal(flag, ctx, data);
	g_inGemShrine = false;
	static pd2::LogOnce once;
	if (once.First(pd2::Key(static_cast<uint32_t>(classId), static_cast<uint32_t>(sh::GemShrine)))) {
		plog::Info("shrines: code %d ran for class %d", sh::GemShrine, classId);
	}
}

// With an old gem that is a stack of more than one, D2R's upgrade would remove the whole stack: make the upgraded gem
// alone, then take one off the stack and tell the owner's client.
auto UpgradeHook(Game* game, Unit* player, int32_t gem, Unit* old) noexcept -> uint32_t {
	if (!g_inGemShrine || old == nullptr) {
		return g_upgradeOriginal(game, player, gem, old);
	}
	const int32_t quantity = d2r::Engine<int32_t (*)(Unit*, int32_t, int32_t) noexcept>(d2r::sig::UnitStat)(
		old, d2r::rva::StatQuantity, 0);
	if (quantity <= 1) {
		return g_upgradeOriginal(game, player, gem, old);
	}
	const uint32_t made = g_upgradeOriginal(game, player, gem, nullptr);
	if (made == 0) {
		plog::Warn("shrines: gem shrine could not make the upgraded gem, the stack of %d stays", quantity);
		return 0;
	}
	d2r::Engine<void (*)(Unit*, int32_t, int32_t, int32_t) noexcept>(d2r::sig::SetUnitStat)(
		old, d2r::rva::StatQuantity, quantity - 1, 0);
	if (void* client = d2r::Engine<void* (*)(Unit*) noexcept>(d2r::sig::PlayerClient)(player)) {
		d2r::Engine<void (*)(void*, Unit*, int32_t, uint32_t, int32_t, uint32_t) noexcept>(d2r::sig::SendUnitStat)(
			client, old, 1, static_cast<uint32_t>(d2r::rva::StatQuantity), quantity - 1, 0);
	}
	++g_stacks;
	return made;
}

auto Unresolved(char* report, size_t size) noexcept -> bool {
	for (sigscan::Entry* e : Own) {
		if (e->state != sigscan::State::Ok) {
			std::snprintf(report, size, "off: signature %s %s", e->name, sigscan::StateText(e->state));
			return true;
		}
	}
	for (sigscan::Entry* e : Used) {
		if (e->state != sigscan::State::Ok) {
			std::snprintf(report, size, "off: signature %s %s", e->name, sigscan::StateText(e->state));
			return true;
		}
	}
	return false;
}

auto ShareBoosters(const D2RL::PluginContext* context) noexcept -> bool {
	constexpr auto Ok = D2RL::ServiceQueryResult::Success;
	if (context->QueryService(&g_world) != Ok || !D2RL::HasWorldServiceField(g_world, D2RL::WorldServiceApplyShrineEffectFieldEnd) ||
	    context->QueryService(&g_units) != Ok || !D2RL::HasUnitServiceField(g_units, D2RL::UnitServiceForEachPlayerFieldEnd) ||
	    context->QueryService(&g_stats) != Ok || !D2RL::HasStatServiceField(g_stats, D2RL::StatServiceForEachStatListFieldEnd) ||
	    context->QueryService(&g_combat) != Ok || !D2RL::HasCombatServiceField(g_combat, D2RL::CombatServiceSetTimedStateStatFieldEnd) ||
	    context->QueryService(&g_threads) != Ok || !D2RL::HasThreadServiceField(g_threads, D2RL::ThreadServiceRequiredSize)) {
		return false;
	}
	const world::ObjectOperateListenerRegistration listener {.structSize = world::ObjectOperateListenerRegistrationSize,
	                                                         .priority = INT32_MIN,  // last: another listener may refuse the use
	                                                         .callback = OnOperate};
	world::ListenerHandle handle {};
	return g_world->registerObjectOperateListener(context, &listener, &handle) == world::Result::Success;
}

auto KeepGemStacks(const D2RL::PluginContext* context) noexcept -> bool {
	uint64_t original = 0;
	std::memcpy(&original, TableRow(sh::GemShrine), sizeof(original));
	if (original == 0 ||
	    !context->InstallInlineHook(UpgradeGem.rva, UpgradeGemEntry, sizeof(UpgradeGemEntry), UpgradeHook, &g_upgradeOriginal)) {
		return false;
	}
	g_gemOriginal = reinterpret_cast<ShrineFn>(original);
	return context->PatchWriteU64(ShrineTable.rva + sh::GemShrine * RowSize, &original, sizeof(original), reinterpret_cast<uint64_t>(&GemShrine));
}

}  // namespace

auto InstallShrines(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> int {
	sigscan::Resolve(Own, std::size(Own), context->exeBase, nullptr, 0);
	if (Unresolved(report, reportSize)) {
		return 0;
	}
	const bool boosters = ShareBoosters(context), gems = KeepGemStacks(context);
	std::snprintf(report, reportSize, "shrines: shared 6-15, +10 max resist 8-11, +35 velocity 14%s; gem stack 18%s",
	              boosters ? "" : " FAILED (no operate listener)", gems ? "" : " FAILED (slot or hook)");
	return boosters && gems ? 1 : 0;
}

auto ShrineCounters(char* out, size_t size) noexcept -> void {
	std::snprintf(out, size, "shrines shared %u, players reached %u, effects failed %u, gems off a stack %u", g_shared.load(),
	              g_reached.load(), g_failed.load(), g_stacks.load());
}

namespace {

parts::PartReg g_part(100, "shrines", parts::Counted<InstallShrines, 1, 300>);
parts::CountersReg g_counters(100, ShrineCounters);

}  // namespace
