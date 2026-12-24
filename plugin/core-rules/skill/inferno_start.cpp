// Inferno and Arctic Blast fire their PD2 line again when the channel goes on (#2024).
//
// 1.13c srvst 11 (D2Game +0x443f0) creates the inferno state (12) on the first start and returns; on a start with the
// state already on (the held channel's next loop) it refreshes the state and calls the flame step +0x441c0, one flame.
// PD2 points that call (+0x44537) at ProjectDiablo.dll 0x103b5090 (PD2.gpr 0x103b5020): a skill whose srvdofunc is 182
// (Inferno 41, Arctic Blast 230, the only srvst 11 rows) runs PD2's srvdo 182 (0x103b4eb0) with (game, unit, skill,
// level) there; any other skill keeps the flame.
// D2R's srvst 11 (93847 0x555300) creates state 12, or refreshes it with the frame events re-timed from frame 8, and
// makes no missile at all. So the whole start is replaced (BRODIABLO/Diablo#1574): it runs D2R's, then, when the state
// was already on and the skill's srvdofunc is 182, srvdo slot 182 (W21's SrvDoChannel, inferno.cpp, read from the table
// so a failed W21 install leaves D2R's start alone). The start keeps D2R's result: 1.13c returns 1 after the call
// (+0x4453e), so PD2 drops srvdo 182's.
// The SDK registers the start and binds it to srvstfunc 11's rows (sdk_functions.cpp), and tells whether the state is on.
// Server only: clients draw the flames from cltdo 111, and PD2 leaves cltst 15 as 1.13c has it.
#include "common.h"
#include "../sdk_functions/sdk_functions.h"
#include "registry.h"

#include "log.h"

#include <D2RLPlugin/stats.h>
#include <D2RLPlugin/units.h>

#include <cstdio>
#include <cstring>

namespace {

using d2r::Game;
using d2r::Unit;

constexpr int InfernoStartSlot = 11;
constexpr int32_t SrvDoChannelSlot = 182;
constexpr uint32_t StateInferno = 12;

const D2RL::PluginContext* g_context = nullptr;
const D2RL::UnitService* g_units = nullptr;
const D2RL::StatService* g_stats = nullptr;
SrvDoFn g_start = nullptr;
int g_logged = 0;            // host game thread only
constexpr int LogLimit = 4;  // a line costs a disk flush on the game thread

auto Channelling(Unit* unit) noexcept -> bool {
	D2RL::UnitHandle handle {};
	bool on = false;
	return g_units->handleFromNative(g_context, reinterpret_cast<const D2RL::Native::Unit*>(unit), &handle) ==
	           D2RL::Units::Result::Success &&
	       g_stats->hasState(g_context, handle, StateInferno, &on) == D2RL::Stats::Result::Success && on;
}

auto SrvStInferno(Game* game, Unit* unit, int32_t skillId, int32_t level) noexcept -> int64_t {
	const bool going = game != nullptr && unit != nullptr && Channelling(unit);
	const int64_t stock = g_start(game, unit, skillId, level);
	const uint8_t* skill = going ? d2r::api.getSkillRecord(d2r::DataFlag(game), skillId) : nullptr;
	if (skill == nullptr || sdk_functions::SkillsTxtNumber(d2r::At<uint16_t>(skill, d2r::rva::SkSrvDoFunc)) != SrvDoChannelSlot) {
		return stock;
	}
	const auto channel = pd2r::skills::VanillaSlot<SrvDoFn>(d2r::sig::SrvDoTable.rva, SrvDoChannelSlot);
	if (channel == nullptr) {
		return stock;
	}
	const int64_t ran = channel(game, unit, skillId, level);
	if (g_logged < LogLimit) {
		++g_logged;
		plog::Info("inferno-start: skill %d level %d goes on, line fired (start %d, line %d)", skillId, level,
		           static_cast<int>(stock), static_cast<int>(ran));
	}
	return stock;
}

// Null when srvst 11 is ours, else why not
auto Install(const D2RL::PluginContext* context) noexcept -> const char* {
	g_context = context;
	if (context->QueryService(&g_units) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasUnitServiceField(g_units, D2RL::UnitServiceHandleFromNativeFieldEnd)) {
		return "no unit service";
	}
	if (context->QueryService(&g_stats) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasStatServiceField(g_stats, D2RL::StatServiceHasStateFieldEnd)) {
		return "no state service";
	}
	if (d2r::api.getSkillRecord == nullptr || d2r::sig::SrvStTable.state != sigscan::State::Ok ||
	    d2r::sig::SrvDoTable.state != sigscan::State::Ok) {
		return "no skill record or function tables";
	}
	g_start = pd2r::skills::VanillaSlot<SrvDoFn>(d2r::sig::SrvStTable.rva, InfernoStartSlot);
	if (g_start == nullptr) {
		return "srvst 11 is empty";
	}
	return pd2r::skills::SwapSlot(context, d2r::sig::SrvStTable.rva + InfernoStartSlot * sizeof(g_start),
	                              reinterpret_cast<uint64_t>(g_start), reinterpret_cast<const void*>(&SrvStInferno))
	           ? nullptr
	           : "srvst 11 refused";
}

}  // namespace

auto InstallInfernoStart(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> bool {
	const char* why = Install(context);
	if (why == nullptr) {
		plog::Info("inferno-start: srvdo 182 at the channel's next start on");
	} else {
		plog::Error("inferno-start: srvdo 182 at the channel's next start FAILED (%s)", why);
	}
	const size_t used = std::strlen(report);
	if (used < reportSize) {
		std::snprintf(report + used, reportSize - used, "; inferno-start: srvdo 182 at start %s", why == nullptr ? "on" : "FAILED");
	}
	return why == nullptr;
}

PD2R_RULE(InstallInfernoStart, 140)
