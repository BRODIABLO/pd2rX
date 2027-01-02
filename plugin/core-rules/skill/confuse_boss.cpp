// Confuse does nothing to a monster whose AI it may not change, bosses above all, as in PD2 (BRODIABLO/Diablo#2400).
//
// 1.13c's area callback of srvdo 61 (D2Game +0x50b70, unchanged in PD2) leaves before the state when the target is no
// hostile monster (+0xe0a60) or when the AI test (+0x9f120, asked with 11) refuses it. D2R's callback (1.4.2 image
// 0x55a240) asks the same two questions, but a refusal only keeps the AI as it is when the skill names a stat: PD2's row
// has one (aurastat1 `attackrate`), so the curse still landed, took another curse off and made the boss attack faster.
//
// The AI test (0x34bd30) refuses: monstats `boss`, no `switchai`, a class that cannot walk, a unique or superunique
// (not a champion or a minion), and states 54 and 143. So do Dim Vision, Terror and Attract, which ask it too.
//
// The timed state listener (SDK 0.6.0) rejects the state before D2R takes another curse off; without a list the callback
// returns before the stats. Both tests are D2R's own functions, read from the callback's calls. Nothing is patched.
#include "common.h"
#include "registry.h"

#include "log.h"
#include "sig.h"

#include <D2RLPlugin/combat.h>
#include <D2RLPlugin/console.h>

#include <cstdio>
#include <cstring>
#include <string_view>

namespace {

namespace combat = D2RL::Combat;

constexpr uint32_t ConfuseState = 59;  // states.txt confuse: only Confuse sets it (Sigil Rancor has its own state)

// The callback's two questions: mov rdx,[rsi+8] / mov r8,rbp / mov rcx,[rsi] / call hostile / test eax,eax / je /
// mov r9b,1 / mov byte [rsp+0x20],1 / movzx r8d,r9b / movzx edx,r9b / mov rcx,rbp / call AI test / test al,al / je / mov r13b,1
constexpr const char* ConfuseTests =
    "48 8b 56 08 4c 8b c5 48 8b 0e e8 ?? ?? ?? ?? 85 c0 74 ?? 41 b1 01 c6 44 24 20 01 45 0f b6 c1 41 0f b6 d1 48 8b cd "
    "e8 ?? ?? ?? ?? 84 c0 74 05 41 b5 01";
constexpr uint32_t HostileCallAt = 10, AiTestCallAt = 38;

using HostileFn = int32_t (*)(d2r::Game*, d2r::Unit* caster, d2r::Unit* target) noexcept;
using AiTestFn = bool (*)(d2r::Unit*, bool state143, bool unique, bool boss, bool switchAi) noexcept;
HostileFn g_hostile = nullptr;
AiTestFn g_aiTest = nullptr;
std::atomic<bool> g_trace {false};  // `confuse-trace on`, a test aid, off at start
std::atomic<bool> g_refusedLogged {false};

void OnConfuse(const D2RL::PluginContext*, combat::TimedStateEvent* event, void*) noexcept {
	if (event == nullptr || event->stateId != ConfuseState || event->targetUnit == nullptr) {
		return;
	}
	auto* target = reinterpret_cast<d2r::Unit*>(event->targetUnit);
	const bool hostile = event->sourceUnit == nullptr || g_hostile(reinterpret_cast<d2r::Game*>(event->game),
	                                                               reinterpret_cast<d2r::Unit*>(event->sourceUnit), target) != 0;
	const bool lands = hostile && g_aiTest(target, true, true, true, true);
	if (!lands) {
		event->action = combat::StateAction::Reject;
		LogFirst(g_refusedLogged, "confuse: kept off monster %u (%s); logged once", event->target.classId,
		         hostile ? "its AI may not change" : "not hostile");
	}
	if (g_trace.load(std::memory_order_relaxed)) {
		plog::Info("confuse-trace: skill %u, level %d, monster %u (unit %u), hostile %d: %s", event->skillId, event->level,
		           event->target.classId, event->target.id, hostile ? 1 : 0, lands ? "applied" : "rejected");
	}
}

auto TraceCommand(D2R::Game::Client*, const D2RL::ConsoleCommandContext* command, void*) noexcept -> D2RL::ConsoleCommandResult {
	if (command == nullptr || command->plugin == nullptr) {
		return D2RL::ConsoleCommandResult::Failed;
	}
	const std::string_view args = command->args != nullptr ? command->args : "";
	if (args != "on" && args != "off") {
		command->plugin->WriteConsoleMessage("confuse-trace: usage `confuse-trace on|off`");
		return D2RL::ConsoleCommandResult::Failed;
	}
	g_trace.store(args == "on", std::memory_order_relaxed);
	command->plugin->WriteConsoleMessage(args == "on" ? "confuse-trace: on" : "confuse-trace: off");
	return D2RL::ConsoleCommandResult::Handled;
}

// The target of the e8 call at `call`
auto CallTarget(uint64_t call) noexcept -> uint64_t {
	int32_t displacement = 0;
	std::memcpy(&displacement, reinterpret_cast<const void*>(call + 1), sizeof(displacement));
	return call + 5 + displacement;
}

auto FindTests(uint64_t exeBase) noexcept -> bool {
	uint64_t at = 0;
	if (sigscan::ScanUnique(exeBase, ConfuseTests, 0, &at) != 1) {
		return false;
	}
	g_hostile = reinterpret_cast<HostileFn>(CallTarget(exeBase + at + HostileCallAt));
	g_aiTest = reinterpret_cast<AiTestFn>(CallTarget(exeBase + at + AiTestCallAt));
	return true;
}

// Null when the listener is in, else why not
auto Listen(const D2RL::PluginContext* context) noexcept -> const char* {
	const D2RL::CombatService* service = nullptr;
	if (context->QueryService(&service) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasCombatServiceField(service, D2RL::CombatServiceRequiredSize)) {
		return "no combat service";
	}
	const combat::TimedStateListener listener {.structSize = combat::TimedStateListenerSize, .stateId = ConfuseState, .callback = OnConfuse};
	combat::ListenerHandle handle = combat::InvalidHandle;
	return service->registerTimedStateListener(context, &listener, &handle) == combat::Result::Success ? nullptr
	                                                                                                   : "timed state listener refused";
}

}  // namespace

auto InstallConfuseBoss(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> bool {
	const char* why = FindTests(context->exeBase) ? Listen(context) : "signature differs";
	if (why == nullptr) {
		plog::Info("confuse: bosses refuse it on (timed state listener)");
		if (!context->RegisterConsoleCommand("confuse-trace", TraceCommand,
		                                     "`confuse-trace on|off` (dev) logs each Confuse on a monster and whether it is kept off.")) {
			plog::Warn("confuse-trace: the console command is not registered");
		}
	} else {
		plog::Error("confuse: bosses refuse it FAILED (%s)", why);
	}
	const size_t used = std::strlen(report);
	if (used < reportSize) {
		std::snprintf(report + used, reportSize - used, "; confuse: bosses refuse it %s%s%s", why == nullptr ? "on" : "FAILED (",
		              why == nullptr ? "" : why, why == nullptr ? "" : ")");
	}
	return why == nullptr;
}

PD2R_RULE(InstallConfuseBoss, 890)
