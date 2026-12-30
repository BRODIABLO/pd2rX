// Crushing blow, open wounds and deep wounds (IR3): PD2's hit events in place of D2R's.
// Moved verbatim from item_rules.cpp (#2198).
#include "shared.h"
#include "blow_life.h"
#include "dps_credit_v1.h"
#include "kill_owner.h"
#include "boss_sets.h"
#include "../sdk_functions/item_effects.h"
#include "../skill/common.h"

namespace itemrules {

// --- Crushing blow (IR3): PD2's blow (event 16, 0x103469a0) in place of D2R's CrushingBlowApply ---
constexpr uint32_t StatDamageResist = 36;
constexpr uint32_t StatPlayerCount = 100;   // monster_playercount
constexpr uint32_t StatCbEfficiency = 394;  // item_crushingblow_efficiency (PD2's 268)

std::atomic<uint32_t> g_blows {0};
bool g_blowListener = false;            // BlowListener is registered
thread_local HitBlow t_hitBlow {};      // set while HitCrushingBlow runs

// --- PD2's damage meter (#3386): credits go to the DPS Counter companion's service ---
// Leased on first use: the companion may load after core-rules, or not at all.
const D2RL::PluginContext* g_dpsContext = nullptr;
D2RL::PluginCommunication::ServiceLease<pd2r::dps::CreditServiceV1> g_dpsLease;
uint32_t g_dpsMisses = 0;  // server thread only

auto DpsCredit() noexcept -> const pd2r::dps::CreditServiceV1* {
	// shortcut: without the companion it asks again every 64th credit, not on each; fine at proc rates
	if (!g_dpsLease && g_dpsContext != nullptr && g_dpsMisses++ % 64 == 0) {
		const D2RL::PluginCommunicationService* communication = nullptr;
		if (g_dpsContext->QueryService(&communication) == D2RL::ServiceQueryResult::Success &&
		    D2RL::HasPluginCommunicationServiceField(communication, D2RL::PluginCommunicationServiceRequiredSize)) {
			D2RL::PluginCommunication::Acquire(g_dpsContext, communication, pd2r::dps::CreditProvider, pd2r::dps::CreditName,
			                                   pd2r::dps::CreditVersion, sizeof(pd2r::dps::CreditServiceV1), &g_dpsLease);
		}
	}
	return g_dpsLease.Get();
}

// Credits `life` to player unit `player`'s meter; the companion keeps only its own machine's player.
auto CreditPlayer(Unit* player, int32_t life) noexcept -> void {
	const pd2r::dps::CreditServiceV1* service = life > 0 ? DpsCredit() : nullptr;
	if (service != nullptr && service->credit != nullptr) {
		const auto id = d2r::Engine<int32_t (*)(Unit*, const char*, int32_t) noexcept>(d2r::sig::UnitId)(player, __FILE__, __LINE__);
		service->credit(static_cast<uint32_t>(id), life);
	}
}

// PD2 credits a blow from event 16 itself (0x10346d59): to the player the attacker resolves to through its owner walk
// (0x10374a60, here pd2::lan::PlayerOwner), so a hireling's or a summon's blow counts for its player. Monster targets
// only, as the counter's own hits.
auto CreditBlow(Game* game, Unit* unit, Unit* target, double blow, int32_t lifeAfter) noexcept -> void {
	using namespace d2r::rva;
	const int32_t credit = pd2r::dps::CrushingBlowCredit(blow, lifeAfter);
	if (credit <= 0 || At<int32_t>(target, UnitType) != 1) {
		return;
	}
	const auto id = d2r::Engine<int32_t (*)(Unit*, const char*, int32_t) noexcept>(d2r::sig::UnitId)(unit, __FILE__, __LINE__);
	const D2RL::Lifecycle::UnitIdentity attacker {static_cast<D2RL::Lifecycle::UnitType>(At<int32_t>(unit, UnitType)),
	                                              static_cast<uint32_t>(id), 0, 0};
	if (Unit* player = pd2::lan::PlayerOwner(game, attacker)) {
		CreditPlayer(player, credit);
	}
}

// PD2's divisor: 10 on a player or hireling; on a prime evil (monstats flag) 30 when it is a map boss (installed
// 0x10371300, PD2.gpr 0x10371290: common/boss_sets.h), else 70 + 10 per missing life percent
// (1.13c's D2Common #11027 is the life percent); 8 on others; a monster then adds its player count's life bonus / 50.
auto BlowDivisor(Game* game, Unit* target) noexcept -> double {
	using namespace d2r::rva;
	const int32_t type = At<int32_t>(target, UnitType);
	if (type == 0) {
		return 10.0;
	}
	if (type != 1) {
		return 8.0;
	}
	const int32_t classId = At<int32_t>(target, UnitClassId);
	for (int32_t hireling : HirelingClasses) {
		if (classId == hireling) {
			return 10.0;
		}
	}
	double divisor = 8.0;
	const auto* record = d2r::Engine<const uint8_t* (*)(uint32_t, int32_t) noexcept>(d2r::sig::MonStatsRecord)(d2r::DataFlag(game), classId);
	if (record != nullptr && (At<uint32_t>(record, MonFlags) & MonPrimeEvil) != 0) {
		const int32_t maxLife = Stat(target, StatMaxLife) >> 8;
		const int32_t lifePercent = maxLife != 0 ? (Stat(target, StatLife) >> 8) * 100 / maxLife : 0;
		divisor = native_area::PrimeEvilBlowDivisor(classId, lifePercent);
	}
	const int32_t players = std::max(Stat(target, StatPlayerCount), 1);
	const int32_t bonus = players < 9 ? (players > 1 ? (players - 1) * 70 : 0) : (players - 2) * 50;  // D2Game 0xaf5f0 as PD2 patches it (#2025)
	return divisor + bonus / 50.0;
}


// PD2's effectiveness: 1, plus Smite's calc4 / 100 while the unit's current skill is Smite, at the unit skill's hard
// points (1.13c's skill +0x28)
auto BlowEffectiveness(Game* game, Unit* unit) noexcept -> double {
	using namespace d2r::rva;
	void* current = d2r::Engine<void* (*)(Unit*) noexcept>(d2r::sig::CurrentSkill)(unit);
	if (current == nullptr ||
	    d2r::Engine<int32_t (*)(const void*, const char*, int32_t) noexcept>(d2r::sig::UnitSkillId)(current, __FILE__, __LINE__) !=
	        SkillSmite) {
		return 1.0;
	}
	const uint8_t* record = d2r::api.getSkillRecord(d2r::DataFlag(game), SkillSmite);
	const int32_t level = d2r::Engine<int32_t (*)(Unit*, void*, int32_t) noexcept>(d2r::sig::UnitSkillLevel)(unit, current, 0);
	return record != nullptr ? 1.0 + d2r::EvalCalc(game, unit, record, SkCalc4, SkillSmite, level) / 100.0 : 1.0;
}

// PD2's blow: life / (divisor / (efficiency / 100 + effectiveness)) (divisor x1.5 for a missile), efficiency =
// item_crushingblow_efficiency + its per-hand sum (Two Hand Mastery's 2han layer), less the target's damageresist
// percent, nothing at 100 or more.
auto BlowAmount(Game* game, Unit* unit, Unit* target, bool missile, double life) noexcept -> double {
	const int32_t resist = Stat(target, StatDamageResist);
	const double divisor = BlowDivisor(game, target) * (missile ? 1.5 : 1.0);
	const int32_t efficiency = Stat(unit, StatCbEfficiency) + HandStatSum(unit, StatCbEfficiency);
	const double blow = life / (divisor / (efficiency / 100.0 + BlowEffectiveness(game, unit)));
	return blow - static_cast<int32_t>(static_cast<int64_t>(static_cast<int32_t>(blow)) * resist / 100);  // 0x1037c4c0
}

// The loader's crushing blow event (CombatService, #2695): the loader keeps the life write, the kill flag and
// the overlay; the amount is PD2's. core-rules rolls the chance itself: Smite's in skill/holy_sword_parry.cpp, a hit's in
// OnBlowHit below.
void BlowListener(const D2RL::PluginContext*, D2RL::Combat::CrushingBlowEvent* event, void*) noexcept {
	auto* game = reinterpret_cast<Game*>(event->game);
	auto* unit = reinterpret_cast<Unit*>(event->attackerUnit);
	auto* target = reinterpret_cast<Unit*>(event->targetUnit);
	if (game == nullptr || unit == nullptr || target == nullptr) {
		return;
	}
	const double life = event->life;
	const double blow = Stat(target, StatDamageResist) >= 100 ? 0.0 : BlowAmount(game, unit, target, event->ranged != 0, life);
	if (t_hitBlow.active) {
		event->damage = BlowLifeTaken(event->life, blow);
		t_hitBlow = {true, event->damage, blow};
	} else {
		event->damage = static_cast<int32_t>(std::clamp(blow, 0.0, life));
	}
	++g_blows;
}

// The SDK writes life after the listener chain. Observe the requested amount
// at the lowest priority rather than crediting BlowListener's own proposal.
void ObserveBlowCredit(const D2RL::PluginContext*, D2RL::Combat::CrushingBlowEvent* event, void*) noexcept {
	if (!event || event->structSize < D2RL::Combat::CrushingBlowEventSize || !event->game ||
	    !event->attackerUnit || !event->targetUnit || event->damage <= 0 || event->life <= event->damage) return;
	CreditBlow(reinterpret_cast<Game*>(event->game), reinterpret_cast<Unit*>(event->attackerUnit),
	           reinterpret_cast<Unit*>(event->targetUnit), BlowToCredit(t_hitBlow, event->damage), event->life - event->damage);
}

auto InstallCrushingBlowListener(const D2RL::PluginContext* context) noexcept -> bool {
	const D2RL::CombatService* combat = nullptr;
	D2RL::Combat::ListenerHandle handle = D2RL::Combat::InvalidHandle;
	const D2RL::Combat::CrushingBlowListener listener {.structSize = D2RL::Combat::CrushingBlowListenerSize, .callback = BlowListener};
	const D2RL::Combat::CrushingBlowListener credit {
		.structSize = D2RL::Combat::CrushingBlowListenerSize, .priority = INT32_MIN, .callback = ObserveBlowCredit};
	if (context->QueryService(&combat) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasCombatServiceField(combat, D2RL::CombatServiceRequiredSize) ||
	    combat->registerCrushingBlowListener(context, &listener, &handle) != D2RL::Combat::Result::Success) return false;
	g_blowListener = true;
	return combat->registerCrushingBlowListener(context, &credit, &handle) == D2RL::Combat::Result::Success;
}

// A hit's blow, through D2R's own function as Smite's: the loader raises its crushing blow event there, so other plugins
// see the blow (Floating Damage's number, BRODIABLO/Diablo#1555). It rolls nothing; the listeners above set PD2's amount
// and credit it, and the loader writes the life, the kill flag and the overlay.
void HitCrushingBlow(Game* game, Unit* unit, Unit* target, void* damage, bool missile) noexcept {
	// Without the listener the loader would take D2R's quarter of the life
	if (!g_blowListener || Stat(target, StatDamageResist) >= 100) {
		return;
	}
	d2r::CrushingBlowArgs args {damage, {4, 10, 10}, static_cast<uint8_t>(missile ? 1 : 0)};
	const HitBlow outer = t_hitBlow;
	t_hitBlow = {true, 0, 0.0};
	d2r::Engine<int32_t (*)(Game*, Unit*, Unit*, d2r::CrushingBlowArgs*) noexcept>(d2r::sig::CrushingBlowApply)(
		game, unit, target, &args);
	t_hitBlow = outer;
}

// PD2's event 16 roll on a hit: item_crushingblow plus its per-hand sum, % 100 on the unit's seed.
// pd2rX: the roll, PD2's open wounds and the outer missiles' filter run on the SDK's item effect listener, which the loader
// calls before D2R's item event functions 15 and 16 (BRODIABLO/Diablo#1591).
// Smite rolls its own (skill_functions.cpp, srvdo 150) with calc3 added, so a Smite hit gets no second roll. The hits of
// its splash do not come from srvdo 150: SmiteSplashBlow rolls them with Smite's chance, as PD2's event 16 does on every
// splash hit. It is no listener rule, as Smite's own chance needs no crushing blow item and so has no event node.
constexpr uint32_t StatCrushingBlow = 136;
constexpr int32_t EventMeleeDamage = 5, EventMissileDamage = 6;

std::atomic<uint32_t> g_blowRolls {0};

constexpr uint32_t StatOpenWounds = 135;     // item_openwounds
constexpr uint32_t StatMapOpenWounds = 460;  // map_mon_openwounds (PD2 407), the same event
auto OpenWounds(Game* game, Unit* unit, Unit* target, uint32_t stat) noexcept -> void;
constexpr uint32_t NoMissileProcs = 0x80;
thread_local void* t_filteredMissileDamage = nullptr;

using MissileHitEventsFn = void (*)(Game*, Unit*, Unit*, int32_t, void*) noexcept;
uint64_t g_missileHitEventsAddress = 0;

auto OuterMissileHitEvents(Game* game, Unit* attacker, Unit* target, int32_t isMissile, void* damage) noexcept -> void {
	using namespace d2r::rva;
	auto original = reinterpret_cast<MissileHitEventsFn>(g_missileHitEventsAddress);
	if (isMissile == 0 || damage == nullptr || (At<uint32_t>(damage, 0) & NoMissileProcs) == 0 ||
	    !OuterMissileHit(attacker, target)) {
		original(game, attacker, target, isMissile, damage);
		return;
	}
	void* const outer = t_filteredMissileDamage;
	t_filteredMissileDamage = damage;
	auto& flags = *static_cast<uint32_t*>(damage);
	bool effects = false;
	d2r::ForEachEventNode(attacker, [&](uint8_t* node) noexcept {
		effects = At<uint16_t>(node, EventNodeEvent) == EventMissileDamage;
		return !effects;
	});
	if (effects) {
		flags &= ~NoMissileProcs;  // the attacker's event 6 runs; its first call restores the flag (FilterOuterMissile)
	}
	original(game, attacker, target, isMissile, damage);
	flags |= NoMissileProcs;  // misses can skip the attacker branch
	t_filteredMissileDamage = outer;
}

// PD2's event 6 permits only event functions 9 (Blind), 15, 16 and 19 (Slow) for an outer missile of Multiple Shot or Split
// Throw.
auto FilterOuterMissile(const item_effects::Call& call) noexcept -> bool {
	if (t_filteredMissileDamage == nullptr || call.damage != t_filteredMissileDamage || call.event != EventMissileDamage) {
		return false;
	}
	*static_cast<uint32_t*>(call.damage) |= NoMissileProcs;
	return call.handler != 9 && call.handler != 15 && call.handler != 16 && call.handler != 19;
}

auto LandedHit(const item_effects::Call& call) noexcept -> bool {
	return (call.event == EventMeleeDamage || call.event == EventMissileDamage) && call.game != nullptr &&
	       call.unit != nullptr && call.target != nullptr && call.damage != nullptr;
}

// Event function 15: one roll per node, as PD2's dispatcher runs each. A Blood Golem has the skill's own event (the stat
// where a skill id goes) beside the stat's node; the node's call is the one that rolls.
auto OnWoundHit(const item_effects::Call& call) noexcept -> bool {
	const bool own = call.Stat() == 0 && call.Skill() == static_cast<int32_t>(StatOpenWounds);
	const uint32_t stat = own ? StatOpenWounds : static_cast<uint32_t>(call.Stat());
	if ((stat != StatOpenWounds && stat != StatMapOpenWounds) || !LandedHit(call)) {
		return false;
	}
	if (own && item_effects::FirstLayer(call.unit, call.event, StatOpenWounds) >= 0) {
		return true;
	}
	if (d2r::Engine<int32_t (*)(Unit*) noexcept>(d2r::sig::UnitDead)(call.target) == 0) {
		OpenWounds(call.game, call.unit, call.target, stat);
	}
	return true;
}

// The unit's current skill when it is Smite, else null
auto CurrentSmite(Unit* unit) noexcept -> void* {
	void* current = d2r::Engine<void* (*)(Unit*) noexcept>(d2r::sig::CurrentSkill)(unit);
	return current != nullptr && d2r::Engine<int32_t (*)(const void*, const char*, int32_t) noexcept>(d2r::sig::UnitSkillId)(
	                                 current, __FILE__, __LINE__) == SkillSmite
	           ? current
	           : nullptr;
}

void RollBlow(Game* game, Unit* unit, Unit* target, void* damage, int32_t chance, bool missile) noexcept {
	const auto roll = static_cast<int32_t>(
		d2r::RandomBelow(d2r::Engine<uint32_t* (*)(Unit*) noexcept>(d2r::sig::UnitSeed)(unit), 100));
	++g_blowRolls;
	if (roll < chance) {
		HitCrushingBlow(game, unit, target, damage, missile);
	}
}

// Event function 16 for item_crushingblow; the other rows' events (map monsters, Smite, the Goatman) stay D2R's
auto OnBlowHit(const item_effects::Call& call) noexcept -> bool {
	using namespace d2r::rva;
	if (call.Stat() != static_cast<int32_t>(StatCrushingBlow) || !LandedHit(call)) {
		return false;
	}
	if (item_effects::FirstLayer(call.unit, call.event, StatCrushingBlow) != call.Layer()) {
		return true;  // one roll per hit: the chance is the unit's total
	}
	const int32_t chance = Stat(call.unit, StatCrushingBlow) + HandStatSum(call.unit, StatCrushingBlow);
	if (chance <= 0 || d2r::Engine<int32_t (*)(Unit*) noexcept>(d2r::sig::UnitDead)(call.target) != 0) {
		return true;
	}
	if (CurrentSmite(call.unit) != nullptr) {
		return true;  // srvdo 150 or SmiteSplashBlow rolls this hit
	}
	RollBlow(call.game, call.unit, call.target, call.damage, chance, call.event == EventMissileDamage);
	return true;
}

auto SmiteSplashBlow(Game* game, Unit* unit, Unit* target, void* damage) noexcept -> void {
	void* smite = CurrentSmite(unit);
	if (smite == nullptr || d2r::Engine<int32_t (*)(Unit*) noexcept>(d2r::sig::UnitDead)(target) != 0) {
		return;
	}
	const int32_t level = d2r::Engine<int32_t (*)(Unit*, void*, int32_t) noexcept>(d2r::sig::UnitSkillLevel)(unit, smite, 1);
	if (const int32_t chance = pd2r::skills::SmiteBlowChance(game, unit, level); chance > 0) {
		RollBlow(game, unit, target, damage, chance, false);
	}
}

// A page within +-2 GB of the image, so a rel32 call reaches a 14-byte `jmp [rip+0]` in it (patches.cpp, charms.cpp and others).
auto AllocateRelay(uint64_t image) noexcept -> uint8_t* {
	// From the far ends of the window, so the near range stays free for other plugins' relays (Cast Triggers'
	// allocation failed intermittently when this took a block next to the image).
	SYSTEM_INFO info;
	GetSystemInfo(&info);
	const uint64_t step = info.dwAllocationGranularity;
	const uint64_t reach = 0x70000000ull;
	const uint64_t low = image > reach ? image - reach : step;
	for (uint64_t at = (low + step - 1) & ~(step - 1); at < image; at += step) {
		if (void* p = VirtualAlloc(reinterpret_cast<void*>(at), 0x1000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE)) {
			return static_cast<uint8_t*>(p);
		}
	}
	for (uint64_t at = (image + reach) & ~(step - 1); at > image; at -= step) {
		if (void* p = VirtualAlloc(reinterpret_cast<void*>(at), 0x1000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE)) {
			return static_cast<uint8_t*>(p);
		}
	}
	return nullptr;
}

// --- Open wounds (IR3): PD2's event 15 (0x103463f0) in place of D2R's ----------------------------------------------
constexpr uint32_t StatLevel = 12;
constexpr uint32_t StatHpRegen = 74;
constexpr uint32_t StatOpenWoundsStack = 373;  // openwounds_stack (PD2 189)
constexpr uint32_t StatDeepWounds = 554;       // deep_wounds (PD2 501)
constexpr uint32_t StatPhysPierce = 366;       // passive_dmg_pierce, the stat D2R's hits read (PD2 425; #3610)
constexpr int32_t StateOpenWounds = 62;
constexpr int32_t StateDeepWounds = 271;  // the Barbarian's Deep Wounds passive (PD2 225)
constexpr int32_t BloodGolem = 290;
constexpr int32_t OpenWoundsFrames = 125;  // D2R's 200
constexpr int32_t MaxWoundStacks = 3;
constexpr int32_t PlayerWoundPercent[] = {8, 6, 4};  // on a player, by difficulty (doubles 0x1044fbc0 / b8 / a8)

std::atomic<uint32_t> g_wounds {0};
// `core-rules wounds trace on`: one log line per open wounds hit and list end (a test aid, off by default, #3366)
std::atomic<bool> g_woundsTrace {false};
constexpr int32_t StateResistAll = 8;

// PD2's 0x1037c4c0 with 100: value * percent / 100 in doubles, truncated, saturated at INT32_MAX
auto Percent(int32_t value, double percent) noexcept -> int32_t {
	const double v = static_cast<double>(value) * percent / 100.0;
	return v > 2147483647.0 ? 2147483647 : static_cast<int32_t>(v);
}

// 1.13c D2Game 0xac940 with PD2's slopes {9, 18, 27, 36, 45}, plus 40: D2R's own level table (0x584170) is the same
auto WoundsByLevel(int32_t level) noexcept -> int32_t {
	constexpr int32_t s[] = {9, 18, 27, 36, 45};
	int32_t v = 0;
	if (level >= 2) {
		if (level > 60) {
			v = (s[1] + s[2] + s[3]) * 15 + (level - 60) * s[4] + s[0] * 14;
		} else if (level > 45) {
			v = (s[1] + s[2]) * 15 + (level - 45) * s[3] + s[0] * 14;
		} else if (level > 30) {
			v = (level - 30) * s[2] + s[1] * 15 + s[0] * 14;
		} else if (level < 16) {
			v = (level - 1) * s[0];
		} else {
			v = (level - 15) * s[1] + s[0] * 14;
		}
	}
	return v + 40;
}

// --- Open wounds per attacker (#3366) ---
// PD2 finds the target's open wounds list from this attacker (0x102fc880 (target, 62, attacker)), so each attacker has
// its own list, stacks and timer, and the lists' hpregen adds up. D2R's NewStateList keeps one list per state: it
// refreshes or replaces the first list UnitStateList finds. A list keeps its owner (NewStatList's unit type and id, list
// +0x8 / +0xc), so the other attackers' lists are hidden from that search for the one call (their state field set to 0,
// as curses.cpp hides curse flags), and NewStateList then sees only this attacker's list. Each list keeps its own
// expiry event (type 12 at its frame).
constexpr int ListOwnerType = 0x8, ListOwnerId = 0xc, ListState = 0x20, ListExpire = 0x24;  // expire: float frame
constexpr int ListOwnerSecond = 0x98;  // UnitStateList's second chain (D2R 0x2f5940 walks +0x90, then +0x98)
constexpr int MaxWoundLists = 64;      // other attackers' lists hidden at once, far above any real attacker count
constexpr int MaxUnitLists = 4096;     // a bound on the walk over all of a unit's stat lists

// D2R's default expiry callback of NewStateList (0x436240): ends the state (bit and clients). The free calls it as
// (dataFlag, unit, state, list) after the list is off the unit, so `list` is only compared, never read.
sigscan::Entry WoundsEndDefault {"StateListExpiredDefault", "crushing_blow", sigscan::Kind::Code, 0, 0,
                                 "48 89 5c 24 08 57 48 83 ec 20 48 8b ca 41 8b f8 48 8b da e8 ?? ?? ?? ?? 48 8b c8 44 8b cf 41 "
                                 "b8 01 00 00 00 48 8b d3 e8 ?? ?? ?? ?? 48 8b cb e8 ?? ?? ?? ?? 85 c0 74 0e 8b d7 48 8b cb e8 "
                                 "?? ?? ?? ?? 85 c0 75 4b"};

// Calls fn(list) for each of the unit's stat lists of the state; fn returns false to stop
template <typename Fn>
void ForEachStateList(Unit* unit, int32_t state, Fn&& fn) noexcept {
	using namespace d2r::rva;
	const uint8_t* owner = At<const uint8_t*>(unit, UnitListOwner);
	if (owner == nullptr || At<int32_t>(owner, ListOwnerMark) >= 0) {
		return;
	}
	int guard = 0;
	for (const int chain : {ListOwnerFirst, ListOwnerSecond}) {
		for (uint8_t* list = At<uint8_t*>(owner, chain); list != nullptr && guard < MaxUnitLists;
		     list = At<uint8_t*>(list, ListNext), ++guard) {
			if (At<int32_t>(list, ListState) == state && !fn(list)) {
				return;
			}
		}
	}
}

auto ApplyOwnWounds(Game* game, Unit* unit, Unit* target, int32_t damage, int32_t* stacks, uint32_t* refreshLeft) noexcept
	-> void*;

// One attacker's open wounds list ended: the state stays while another attacker's list is still on the unit
void WoundsEnded(uintptr_t dataFlag, Unit* unit, int32_t state, void* list) noexcept {
	bool other = false;
	ForEachStateList(unit, state, [&](uint8_t* l) {
		other = l != list;
		return !other;
	});
	if (g_woundsTrace.load(std::memory_order_relaxed)) {
		plog::Info("wounds trace: a list ended on unit id %d, state %s",
		           d2r::Engine<int32_t (*)(Unit*, const char*, int32_t) noexcept>(d2r::sig::UnitId)(unit, __FILE__, __LINE__),
		           other ? "kept (another attacker's list runs)" : "ended");
	}
	if (!other) {
		d2r::Engine<void (*)(uintptr_t, Unit*, int32_t, void*) noexcept>(WoundsEndDefault)(dataFlag, unit, state, list);
	}
}

// PD2's list step (event 15, step 7) on one unit: below 3 stacks the hit adds to the old list's damage and a stack; at 3
// it only refreshes the time. `damage` is the hit's (the list holds it negative); returns the list, `stacks` the count,
// `refreshLeft` the frames a list already at 3 stacks had left (NoRefresh when the hit stacked or made a new list).
// Only this attacker's list counts: the others are hidden for the call (above).
constexpr uint32_t NoRefresh = UINT32_MAX;
auto ApplyWounds(Game* game, Unit* unit, Unit* target, int32_t damage, int32_t* stacks, uint32_t* refreshLeft) noexcept
	-> void* {
	using namespace d2r::rva;
	const int32_t type = At<int32_t>(unit, UnitType);
	const int32_t id = d2r::Engine<int32_t (*)(Unit*, const char*, int32_t) noexcept>(d2r::sig::UnitId)(unit, __FILE__, __LINE__);
	uint8_t* hidden[MaxWoundLists];
	int hiddenCount = 0;
	ForEachStateList(target, StateOpenWounds, [&](uint8_t* list) {
		if (At<int32_t>(list, ListOwnerType) != type || At<int32_t>(list, ListOwnerId) != id) {
			hidden[hiddenCount++] = list;
		}
		return hiddenCount < MaxWoundLists;
	});
	for (int i = 0; i < hiddenCount; ++i) {
		*reinterpret_cast<int32_t*>(hidden[i] + ListState) = 0;
	}
	void* list = ApplyOwnWounds(game, unit, target, damage, stacks, refreshLeft);
	for (int i = 0; i < hiddenCount; ++i) {
		*reinterpret_cast<int32_t*>(hidden[i] + ListState) = StateOpenWounds;
	}
	if (g_woundsTrace.load(std::memory_order_relaxed)) {
		const uint32_t dataFlag = d2r::DataFlag(game);
		const auto listStat = d2r::Engine<int32_t (*)(uint32_t, void*, int32_t, int32_t) noexcept>(d2r::sig::ListStatValue);
		int32_t lists = 0, total = 0;
		ForEachStateList(target, StateOpenWounds, [&](uint8_t* l) {
			++lists;
			total -= listStat(dataFlag, l, StatHpRegen, 0);
			return true;
		});
		const int32_t targetId =
			d2r::Engine<int32_t (*)(Unit*, const char*, int32_t) noexcept>(d2r::sig::UnitId)(target, __FILE__, __LINE__);
		plog::Info("wounds trace: frame %d, unit type %d id %d on unit id %d: stack %d, own %d/256 per frame, ends frame %d; "
		           "target: %d lists, %d/256 per frame",
		           At<int32_t>(game, GameFrame), type, id, targetId, *stacks,
		           list != nullptr ? -listStat(dataFlag, list, StatHpRegen, 0) : 0,
		           list != nullptr ? static_cast<int32_t>(At<float>(static_cast<uint8_t*>(list), ListExpire)) : 0, lists, total);
	}
	return list;
}

auto ApplyOwnWounds(Game* game, Unit* unit, Unit* target, int32_t damage, int32_t* stacks, uint32_t* refreshLeft) noexcept
	-> void* {
	using namespace d2r::rva;
	const uint32_t dataFlag = d2r::DataFlag(game);
	const auto listStat = d2r::Engine<int32_t (*)(uint32_t, void*, int32_t, int32_t) noexcept>(d2r::sig::ListStatValue);
	const auto setStat = d2r::Engine<void (*)(uint32_t, void*, int32_t, int32_t, int32_t) noexcept>(d2r::sig::SetListStat);
	void* old = d2r::Engine<void* (*)(Unit*, int32_t) noexcept>(d2r::sig::UnitStateList)(target, StateOpenWounds);
	*stacks = 1;
	*refreshLeft = NoRefresh;
	if (old != nullptr) {
		*stacks = listStat(dataFlag, old, StatOpenWoundsStack, 0);
		if (*stacks >= MaxWoundStacks) {  // PD2 reads the end before the refresh, unsigned (an ended list: huge)
			*refreshLeft = static_cast<uint32_t>(static_cast<int32_t>(At<float>(static_cast<uint8_t*>(old), ListExpire)) -
			                                     At<int32_t>(game, GameFrame));
		} else {
			++*stacks;
			damage -= listStat(dataFlag, old, StatHpRegen, 0);  // the older damage, negative
			setStat(dataFlag, old, StatHpRegen, -damage, 0);
		}
	}
	d2r::StateListRequest request {unit, target, 0, 1, OpenWoundsFrames, static_cast<int32_t>(StatHpRegen), -damage,
	                               StateOpenWounds,
	                               WoundsEndDefault.state == sigscan::State::Ok ? reinterpret_cast<void (*)()>(&WoundsEnded)
	                                                                            : nullptr};
	void* list = d2r::Engine<void* (*)(d2r::StateListRequest*) noexcept>(d2r::sig::NewStateList)(&request);
	if (list != nullptr) {
		setStat(dataFlag, list, StatOpenWoundsStack, *stacks, 0);
	}
	return list;
}

// PD2 credits its meter from event 15 itself (0x1034681b: the attacker must be a player, no owner walk). The counter
// shows damage to monsters only, so a hostile player target credits nothing here either.
auto CreditWounds(Unit* unit, Unit* target, int32_t damage, uint32_t refreshLeft) noexcept -> void {
	using namespace d2r::rva;
	if (At<int32_t>(unit, UnitType) != 0 || At<int32_t>(target, UnitType) != 1) {
		return;
	}
	CreditPlayer(unit, pd2r::dps::OpenWoundsCredit(damage, refreshLeft != NoRefresh, refreshLeft, Stat(target, StatLife)));
}

// PD2's open wounds on a hit, one roll per event node of the stat (PD2's dispatcher runs each node):
// - chance: the node's stat on the attacker, % 100 on its seed;
// - damage per frame (1/256 life): the level table + 5 x deep_wounds. On a player, the level part times 8 / 6 / 4%
//   by difficulty; deep_wounds the same (half again from a Blood Golem), the Deep Wounds passive's part a third of
//   that;
// - less the target's damageresist after the attacker's passive_dmg_pierce (a negative result counts half; 100 or
//   more ignores the pierce): a player loses at most 50%. A monster a player owns takes a quarter;
// - on one of Rathma's clones with both boss slots set, the damage is halved and the other clone,
//   unless it is dying or dead or has resistall (state 8), gets the same half on its own list (#645; the lookup is common/rathma_pair.h,
//   shared with core-events' rathma_life.cpp);
// - hpregen on the target's open wounds list (125 frames). Below 3 stacks the hit adds to the list's damage and a
//   stack; at 3 it only refreshes the time (NewStateList keeps an older list of the same skill and level).
// - one list per attacker (PD2's 0x102fc880, #3366): each attacker's stacks and timer are its own, and the lists add up.
// - PD2's damage meter (#3386): a player attacker's hit credits its own meter once (the DPS Counter companion's
//   service), PD2's amount (dps_credit_v1.h); a pet's or hireling's open wounds credit nothing, as in PD2.
// Not ported: no damage to a player inside PD2's PvP maps, cut (not in the merged data).
auto OpenWounds(Game* game, Unit* unit, Unit* target, uint32_t stat) noexcept -> void {
	using namespace d2r::rva;
	const int32_t chance = Stat(unit, stat);
	if (chance <= 0) {
		return;
	}
	const int32_t roll = static_cast<int32_t>(d2r::RandomBelow(d2r::Engine<uint32_t* (*)(Unit*) noexcept>(d2r::sig::UnitSeed)(unit), 100));
	if (roll >= chance) {
		return;
	}
	const uint32_t dataFlag = d2r::DataFlag(game);
	const auto listStat = d2r::Engine<int32_t (*)(uint32_t, void*, int32_t, int32_t) noexcept>(d2r::sig::ListStatValue);
	const auto stateList = d2r::Engine<void* (*)(Unit*, int32_t) noexcept>(d2r::sig::UnitStateList);
	const bool player = At<int32_t>(target, UnitType) == 0;
	int32_t base = WoundsByLevel(std::max(Stat(unit, StatLevel), 1));
	int32_t deep = Stat(unit, StatDeepWounds);
	if (player) {
		const uint8_t difficulty = std::min<uint8_t>(At<uint8_t>(game, GameDifficulty), 2);
		const double percent = PlayerWoundPercent[difficulty];
		base = Percent(base, percent);
		const double deepPercent =
			At<int32_t>(unit, UnitType) == 1 && At<int32_t>(unit, UnitClassId) == BloodGolem ? percent * 0.5 : percent;
		void* passive = stateList(unit, StateDeepWounds);
		const int32_t fromPassive = passive != nullptr ? listStat(dataFlag, passive, StatDeepWounds, 0) : 0;
		deep = passive != nullptr ? Percent(deep - fromPassive, deepPercent) + Percent(fromPassive, deepPercent / 3.0)
		                          : Percent(deep, deepPercent);
	}
	int32_t damage = base + deep * 5;
	const int32_t resist = Stat(target, StatDamageResist);
	int32_t r = resist < 100 ? resist - Stat(unit, StatPhysPierce) : 100;
	if (r < 0) {
		r /= 2;
	}
	damage = player && r > 50 ? Percent(damage, 50.0) : Percent(damage, 100.0 - r);
	if (!player && pd2::lan::OwnedByPlayer(game, target)) {
		damage /= 4;
	}
	Unit* other = pd2::rathma::Other(game, target);
	if (other != nullptr) {
		damage = pd2::rathma::Half(damage);
	}
	int32_t stacks = 0;
	uint32_t refreshLeft = NoRefresh;
	ApplyWounds(game, unit, target, damage, &stacks, &refreshLeft);
	CreditWounds(unit, target, damage, refreshLeft);
	if (other != nullptr) {
		const int32_t mode = At<int32_t>(other, UnitMode);
		const bool otherList = mode != 0 && mode != 12 &&
			d2r::Engine<int32_t (*)(Unit*, int32_t) noexcept>(d2r::sig::UnitHasState)(other, StateResistAll) == 0;
		int32_t otherStacks = 0;
		uint32_t otherLeft = NoRefresh;
		if (otherList) {
			ApplyWounds(game, unit, other, damage, &otherStacks, &otherLeft);  // PD2 credits only the first clone
		}
	}
	++g_wounds;
}

}  // namespace itemrules

void SetWoundsTrace(bool on) noexcept {
	itemrules::g_woundsTrace.store(on, std::memory_order_relaxed);
}

// Item rules (item/registry.h): the order numbers keep InstallItemRules' earlier call order.
static void InstallItemCrushingBlowRoll(const D2RL::PluginContext* context, pd2r::ItemReport& rule) noexcept {
	itemrules::g_dpsContext = context;
	const bool blowRoll = item_effects::Add(context, 16, itemrules::OnBlowHit) &&
	                      item_effects::Add(context, 15, itemrules::OnWoundHit) &&
	                      item_effects::SetFilter(context, itemrules::FilterOuterMissile);
	// Only the direct missile damage path passes this call. Leave the global HitEvents gate intact.
	const bool multiShot = blowRoll && RedirectCall(context,
		"f6 43 04 01 74 ?? 41 b9 01 00 00 00 48 89 5c 24 20 4d 8b c7 48 8b d6 49 8b ce e8 ?? ?? ?? ?? 4c 8b cb",
		26, reinterpret_cast<uint64_t>(&OuterMissileHitEvents), &g_missileHitEventsAddress);
	rule(multiShot, "outer missile effects", " FAILED (missile hit signature or listener)");
	// Without it the lists end with NewStateList's own callback: the state bit may end before another attacker's list
	sigscan::Entry* const woundsEnd[] = {&itemrules::WoundsEndDefault};
	sigscan::Resolve(woundsEnd, std::size(woundsEnd), context->exeBase, nullptr, 0);
	plog::Info("open wounds: state kept while another attacker's list runs %s",
	           itemrules::WoundsEndDefault.state == sigscan::State::Ok ? "on" : "FAILED (signature)");
	rule(blowRoll, "crushing blow roll", " FAILED (combat service)");
}
PD2R_ITEM_RULE(InstallItemCrushingBlowRoll, 40)

static void InstallItemCrushingBlowRow(const D2RL::PluginContext* context, pd2r::ItemReport& rule) noexcept {
	rule(InstallCrushingBlowListener(context), "crushing blow row", " FAILED (combat service)");
}
PD2R_ITEM_RULE(InstallItemCrushingBlowRow, 60)
