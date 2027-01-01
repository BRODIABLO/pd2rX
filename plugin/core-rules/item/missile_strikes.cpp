// PD2's critical and deadly strike for missiles (IR3, docs/research/items/ir3-combat-stats.md), and the strike trace.
// D2RLoader 1.4.2 replaced D2R's missile roll (BRODIABLO/Diablo#1408): the old body is int3, so a hook there is refused
// and PD2's roll wraps the loader's function instead. The SDK's HitRollEvent cannot carry PD2's rule: it does not say
// which roll succeeded, does not name the weapon the mastery is read from, and sends no deadly strike event at chance 0.
#include "shared.h"

namespace itemrules {

// Two rolls, as in PD2. The one at creation (PD2's fill 0x102fe730) stores a success as the missile's StatDeadlyStrike.
// The one that counts is at the hit (BRODIABLO/Diablo#2165): PD2 calls 0x103045b0 from D2Game's missile damage builder
// (+0x3a72f) in place of its read of that stat, and NOPs the doubling after it. So a missile with an owner never doubles on
// its creation roll: it rolls on the owner for each hit, with the multiplier stats.
namespace {

std::atomic<bool> g_strikeTrace {false};      // `strike-trace on`, a test aid, off at start
std::atomic<bool> g_traceListening {false};
constexpr uint32_t StatMinDamage = 21, StatMaxDamage = 22, StatDamagePercent = 25;
constexpr uint32_t MissileRollRevision = 1;  // the replacement this wrap was checked against (SDK 1.4.2-beta function list)

// The last missile hit built and its multiplier, for the trace's verdict on that hit
std::atomic<uint32_t> g_builtMissile {0xffffffff};
std::atomic<int32_t> g_builtPercent {100};

auto Tracing() noexcept -> bool {
	return g_strikeTrace.load(std::memory_order_relaxed);
}

void TraceRoll(const char* what, Unit* unit, Unit* weapon, const Strike& s, const char* damage) noexcept {
	static constexpr const char* Kinds[] = {"none", "critical", "deadly"};
	using namespace d2r::rva;
	plog::Info("strike trace: %s roll, unit type %d id %u, weapon id %d class %d: crit %d roll %d, deadly %d (cap %d) roll %d: %s%s",
	           what, At<int32_t>(unit, UnitType), At<uint32_t>(unit, UnitIdField),
	           weapon != nullptr ? At<int32_t>(weapon, UnitIdField) : -1, weapon != nullptr ? At<int32_t>(weapon, UnitClassId) : -1,
	           s.critChance, s.critRoll, s.dsChance, s.dsCap, s.dsRoll, Kinds[s.kind], damage);
}

// A missile's physical part before its strike is rolled in its own minimum to maximum plus its damage percent, so the
// damage built must sit in that range times its strike's multiplier, in percent (100 without a strike).
auto InRange(int64_t built, int64_t low, int64_t high, int32_t percent, int32_t strike) noexcept -> bool {
	const auto raised = [&](int64_t v) { return (v + v * std::max(percent, -90) / 100) * strike / 100; };
	return built >= raised(std::min(low, high)) && built <= raised(std::max(low, high));
}

// One line per hit's physical part, before resistance
void __cdecl TraceHit(const D2RL::PluginContext*, D2RL::Combat::DamageEvent* event, void*) noexcept {
	if (!Tracing() || event == nullptr || event->type != D2RL::Combat::DamageType::Physical || event->attackerUnit == nullptr ||
	    event->targetUnit == nullptr) {
		return;
	}
	using namespace d2r::rva;
	auto* unit = reinterpret_cast<Unit*>(event->attackerUnit);
	const uint32_t target = At<uint32_t>(reinterpret_cast<Unit*>(event->targetUnit), UnitIdField);
	const unsigned long long hit = D2RL::Combat::HasDamageEventField(event, D2RL::Combat::DamageEventHitIdFieldEnd) ? event->hitId : 0;
	if (At<int32_t>(unit, UnitType) != 3) {
		plog::Info("strike trace: hit %llu, unit type %d id %u on unit id %u: physical %d", hit, At<int32_t>(unit, UnitType),
		           At<uint32_t>(unit, UnitIdField), target, event->baseDamage);
		return;
	}
	const int32_t strike = g_builtMissile.load() == At<uint32_t>(unit, UnitIdField) ? g_builtPercent.load() : 100;
	const int32_t low = Stat(unit, StatMinDamage), high = Stat(unit, StatMaxDamage), percent = Stat(unit, StatDamagePercent);
	plog::Info("strike trace: hit %llu, missile class %d id %u on unit id %u: physical %d to %d +%d%%, x%d%% -> %d: %s", hit,
	           At<int32_t>(unit, UnitClassId), At<uint32_t>(unit, UnitIdField), target, low, high, percent, strike, event->baseDamage,
	           InRange(event->baseDamage, low, high, percent, strike) ? "in range" : "OUT OF RANGE");
}

// The listener is only registered once the trace is asked for, so a normal game never runs it.
auto SetStrikeTrace(const D2RL::PluginContext* context, bool on) noexcept -> bool {
	if (on && !g_traceListening.load()) {
		const D2RL::CombatService* combat = nullptr;
		const D2RL::Combat::DamageListener listener {.structSize = D2RL::Combat::DamageListenerSize, .callback = TraceHit};
		D2RL::Combat::ListenerHandle handle {};
		if (context->QueryService(&combat) != D2RL::ServiceQueryResult::Success ||
		    !D2RL::HasCombatServiceField(combat, D2RL::CombatServiceRequiredSize) ||
		    combat->registerDamageListener(context, &listener, &handle) != D2RL::Combat::Result::Success) {
			return false;
		}
		g_traceListening.store(true);
	}
	g_strikeTrace.store(on, std::memory_order_relaxed);
	return true;
}

auto StrikeTraceCommand(D2R::Game::Client*, const D2RL::ConsoleCommandContext* command, void*) noexcept -> D2RL::ConsoleCommandResult {
	if (command == nullptr || command->plugin == nullptr) {
		return D2RL::ConsoleCommandResult::Failed;
	}
	const std::string_view args = command->args != nullptr ? command->args : "";
	if (args != "on" && args != "off") {
		command->plugin->WriteConsoleMessage("strike-trace: usage `strike-trace on|off`");
		return D2RL::ConsoleCommandResult::Failed;
	}
	if (!SetStrikeTrace(command->plugin, args == "on")) {
		command->plugin->WriteConsoleMessage("strike-trace: off (no combat service)");
		return D2RL::ConsoleCommandResult::Failed;
	}
	command->plugin->WriteConsoleMessage(args == "on" ? "strike-trace: on" : "strike-trace: off");
	return D2RL::ConsoleCommandResult::Handled;
}

// --- The roll at the hit ---
// A patch, not the SDK's DamageBuildEvent, for two gaps seen in game (BRODIABLO/Diablo#2165): Tornado's periodic burst comes
// as one event per target that names the player and skill 0, so a listener can neither tell it is Tornado nor roll once for
// the burst; and a listener cannot set result flag 0x2000, the critical mark the client gets with the hit.
constexpr int32_t SkillTwister = 240, SkillShockWave = 243, SkillTornado = 245;
constexpr int UnitSkillList = 0x100, SkillListFirst = 0x00, SkillNodeRecord = 0x00, SkillNodeNext = 0x08, SkillRecordId = 0x00;

enum class HitRule { None, Stamped, Roll };

// PD2's 0x103045b0: without an owner, a creation roll that succeeded doubles. With one, that roll is not read: the hit rolls
// when the owner has the missile's skill and the skill has SrcDam or is one of three without it.
auto MissileHitRule(bool owned, bool stamped, bool learned, int32_t skill, uint8_t srcDam) noexcept -> HitRule {
	if (!owned) {
		return stamped ? HitRule::Stamped : HitRule::None;
	}
	const bool rolls = srcDam != 0 || skill == SkillTwister || skill == SkillShockWave || skill == SkillTornado;
	return learned && rolls ? HitRule::Roll : HitRule::None;
}

// The record of `skill` in the unit's skill list, whichever item gives it, or null (PD2's 0x10380710)
auto ListedSkill(Unit* unit, int32_t skill) noexcept -> const uint8_t* {
	const uint8_t* list = At<const uint8_t*>(unit, UnitSkillList);
	for (const uint8_t* node = list != nullptr ? At<const uint8_t*>(list, SkillListFirst) : nullptr; node != nullptr;
	     node = At<const uint8_t*>(node, SkillNodeNext)) {
		const uint8_t* record = At<const uint8_t*>(node, SkillNodeRecord);
		if (record != nullptr && At<int16_t>(record, SkillRecordId) == skill) {
			return record;
		}
	}
	return nullptr;
}

// D2R's missile damage builder (0x465420): `test eax,eax / je +0x11`, physical doubled, flag 0x2000. The missile is in RSI,
// the damage in RDI; every volatile register is set again after the block.
sigscan::Entry MissileHitBlock {"MissileHitStrikeBlock", "crit", sigscan::Kind::Code, 0, 0,
                                "85 c0 74 11 8b 47 18 03 c0 89 47 18 b8 00 20 00 00 66 09 47 04 45 33 c0 48 8b ce 41 8d 50 67"};
sigscan::Entry* const HitOwn[] = {&MissileHitBlock};
constexpr uint8_t MissileHitStock[21] = {0x85, 0xc0, 0x74, 0x11, 0x8b, 0x47, 0x18, 0x03, 0xc0, 0x89, 0x47,
                                         0x18, 0xb8, 0x00, 0x20, 0x00, 0x00, 0x66, 0x09, 0x47, 0x04};

// mov rcx,rsi / mov rdx,rdi / mov rax,target / call rax / nop
auto MissileHitPatch(uint8_t (&code)[21], uint64_t target) noexcept -> void {
	const uint8_t head[] = {0x48, 0x8b, 0xce, 0x48, 0x8b, 0xd7, 0x48, 0xb8};
	std::memset(code, 0x90, sizeof(code));
	std::memcpy(code, head, sizeof(head));
	std::memcpy(code + 8, &target, 8);
	code[16] = 0xff;
	code[17] = 0xd0;
}

auto PatchMissileHit(const D2RL::PluginContext* context) noexcept -> bool {
	sigscan::Resolve(HitOwn, std::size(HitOwn), context->exeBase, nullptr, 0);
	if (MissileHitBlock.state != sigscan::State::Ok) {
		return false;
	}
	uint8_t code[21];
	MissileHitPatch(code, reinterpret_cast<uint64_t>(&MissileHitStrike));
	const D2RL::Mutations::BytePatchRequest patch {.structSize = D2RL::Mutations::BytePatchRequestSize, .rva = MissileHitBlock.rva,
		.expected = MissileHitStock, .expectedSize = sizeof(MissileHitStock), .bytes = code, .size = sizeof(code)};
	return PatchBytesTogether(context, &patch, 1);
}

// The wrapper never continues to the loader's roll, so D2R's three rolls do not run on top of PD2's. MissileCritRoll is
// the toolkit's address for the one game image the plugins accept (ADR 0004): a replaced function has no bytes to sign.
auto WrapMissileRoll(const D2RL::PluginContext* context, char* why, size_t whySize) noexcept -> bool {
	namespace mut = D2RL::Mutations;
	const D2RL::MutationService* mutations = nullptr;
	if (context->QueryService(&mutations) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasMutationServiceField(mutations, D2RL::MutationServiceStageFunctionWrapFieldEnd)) {
		std::snprintf(why, whySize, " FAILED (no function wrap service)");
		return false;
	}
	const mut::FunctionWrapRequest request {.structSize = mut::FunctionWrapRequestSize,
	                                        .functionRva = d2r::rva::MissileCritRoll,
	                                        .expectedRevision = MissileRollRevision,
	                                        .wrapper = reinterpret_cast<void*>(&MissileStrike)};
	mut::TransactionHandle transaction = 0;
	mut::OperationHandle operation = 0;
	mut::Result result = mutations->beginTransaction(context, &transaction);
	if (result != mut::Result::Success) {
		std::snprintf(why, whySize, " FAILED (transaction result %u)", static_cast<unsigned>(result));
		return false;
	}
	result = mutations->stageFunctionWrap(context, transaction, &request, &operation);
	mut::CommitResult commit {.structSize = mut::CommitResultSize};
	if (result == mut::Result::Success) {
		result = mutations->commit(context, transaction, &commit);
	}
	if (result != mut::Result::Success) {
		mutations->cancelTransaction(context, transaction);
		std::snprintf(why, whySize, " FAILED (wrap result %u, reason %u)", static_cast<unsigned>(result),
		              static_cast<unsigned>(commit.failureReason));
		return false;
	}
	return true;
}

}  // namespace

auto MissileStrike(Unit* unit, Unit* weapon) noexcept -> uint64_t {
	if (unit == nullptr) {
		return 0;
	}
	const Strike s = RollStrike(unit, weapon);
	CountStrike(s);
	if (Tracing()) {
		TraceRoll("missile", unit, weapon, s, "");
	}
	return s.kind != 0 ? 1 : 0;
}

// In the game's missile damage builder, once per build: Tornado's periodic burst is one build for all it hits, so one roll.
auto MissileHitStrike(Unit* missile, uint8_t* damage) noexcept -> void {
	using namespace d2r::rva;
	if (missile == nullptr || damage == nullptr) {
		return;
	}
	Unit* owner = d2r::Engine<Unit* (*)(Game*, Unit*) noexcept>(d2r::sig::MissileOwner)(At<Game*>(missile, UnitGame), missile);
	const int32_t skill = d2r::Engine<int32_t (*)(Unit*) noexcept>(d2r::sig::MissileSkill)(missile);
	const uint8_t* record = owner != nullptr ? ListedSkill(owner, skill) : nullptr;
	const HitRule rule = MissileHitRule(owner != nullptr, Stat(missile, StatDeadlyStrike) != 0, record != nullptr, skill,
	                                    record != nullptr ? At<uint8_t>(record, SkSrcDam) : 0);
	const uint32_t before = At<uint32_t>(damage, 0x18);
	int32_t percent = rule == HitRule::Stamped ? 200 : 100;
	Strike s;
	Unit* weapon = nullptr;
	if (rule == HitRule::Roll) {
		weapon = d2r::Engine<Unit* (*)(Unit*) noexcept>(d2r::sig::UnitWeapon)(owner);
		s = RollStrike(owner, weapon);
		CountStrike(s);
		percent = StrikePercent(owner, s);
	}
	if (rule == HitRule::Stamped || s.kind != 0) {
		ApplyStrike(damage, percent);
	}
	if (Tracing()) {
		g_builtMissile.store(At<uint32_t>(missile, UnitIdField));
		g_builtPercent.store(percent);
		char text[120];
		std::snprintf(text, sizeof(text), ", missile id %u skill %d%s, physical %u -> %u (x%d%%)", At<uint32_t>(missile, UnitIdField),
		              skill, rule == HitRule::Roll ? "" : " does not roll", before, At<uint32_t>(damage, 0x18), percent);
		TraceRoll("missile hit", owner != nullptr ? owner : missile, weapon, s, text);
	}
}

auto TraceWeaponStrike(Unit* attacker, Unit* weapon, const Strike& s, uint32_t before, uint32_t after, int32_t multiplier) noexcept
	-> void {
	if (Tracing()) {
		char damage[80];
		std::snprintf(damage, sizeof(damage), ", physical %u -> %u (x%d%%)", before, after, multiplier);
		TraceRoll("weapon", attacker, weapon, s, damage);
	}
}

}  // namespace itemrules

static void InstallItemMissileStrike(const D2RL::PluginContext* context, pd2r::ItemReport& rule) noexcept {
	static char why[80] = "";
	const bool on = WrapMissileRoll(context, why, sizeof(why));
	if (!on) {
		plog::Error("missile strike:%s: arrows, bolts and thrown weapons keep D2R's critical and deadly strike", why);
	}
	rule(on, "missile strike", why);
	const bool hit = PatchMissileHit(context);
	if (!hit) {
		plog::Error("missile hit strike: FAILED: missiles keep one roll at creation, doubled for either strike");
	}
	rule(hit, "missile hit strike");
	if (!context->RegisterConsoleCommand("strike-trace", StrikeTraceCommand,
	                                     "`strike-trace on|off` (dev) logs each critical and deadly strike roll and each hit's physical damage.")) {
		plog::Warn("strike-trace: the console command is not registered");
	}
}
PD2R_ITEM_RULE(InstallItemMissileStrike, 30)
