// The Amazon Soul trace (BRODIABLO/Diablo#917): friendly units show no stats in game, so the proof of her Penetrate passive is
// a log line written when she is summoned. PD2RX_SOUL_TRACE=1 turns it on (a check tool); without it nothing is registered.
// SDK only but for the owner: a host frame callback looks for Souls and reads each new one from the live unit. It does not
// wait for the SDK's monster spawned notice, which misses spawns in pd2rX (BRODIABLO/Diablo#1428), so with the
// trace on, no line means no Soul. UnitInfo::owner does not lead to a summon's player either (#1428); PlayerOwner does.
#include "part_registry.h"

#include "kill_owner.h"
#include "log.h"
#include "soul_trace.h"

#include <D2RLPlugin/api.h>
#include <D2RLPlugin/skills.h>
#include <D2RLPlugin/stats.h>
#include <D2RLPlugin/threads.h>
#include <D2RLPlugin/units.h>

#include <windows.h>

#include <cstdint>
#include <cstdio>
#include <optional>

namespace {

namespace trace = pd2rx::soul_trace;
namespace skills = D2RL::Skills;
namespace stats = D2RL::Stats;
namespace threads = D2RL::Threads;
namespace units = D2RL::Units;

constexpr uint32_t ScanFrames = 5;  // five scans a second

const D2RL::SkillService* g_skills = nullptr;
const D2RL::StatService* g_stats = nullptr;
const D2RL::UnitService* g_units = nullptr;
trace::Reported g_reported;  // host game thread

auto Level(const D2RL::PluginContext* context, D2RL::UnitHandle unit, skills::LevelKind kind) noexcept -> std::optional<int32_t> {
	int32_t level = 0;
	return g_skills->getSkillLevel(context, unit, trace::Penetrate, D2RL::InvalidUnitHandle, kind, &level) == units::Result::Success
	           ? std::optional {level} : std::nullopt;
}

void OwnerOf(const D2RL::PluginContext* context, D2RL::Native::Game* game, D2RL::Native::Unit* unit, void* user) noexcept {
	const D2RL::Lifecycle::UnitIdentity soul {D2RL::Lifecycle::UnitType::Monster,
	                                          d2r::At<uint32_t>(unit, d2r::rva::UnitIdField), 0, 0};
	const d2r::Unit* player = pd2::lan::PlayerOwner(reinterpret_cast<d2r::Game*>(game), soul);
	if (player != nullptr) {
		(void)g_units->handleFromNative(context, reinterpret_cast<const D2RL::Native::Unit*>(player),
		                                static_cast<D2RL::UnitHandle*>(user));
	}
}

auto Visit(const D2RL::PluginContext* context, const units::UnitInfo* info, void*) noexcept -> units::Visit {
	if (trace::TierOf(info->identity.classId) == 0) {
		return units::Visit::Continue;
	}
	D2RL::UnitHandle soul = D2RL::InvalidUnitHandle;
	if (g_units->handleFromIdentity(context, &info->identity, &soul) != units::Result::Success) {
		return units::Visit::Continue;
	}
	trace::Reading reading {.classId = info->identity.classId, .unit = info->identity.id};
	D2RL::UnitHandle owner = D2RL::InvalidUnitHandle;
	(void)g_units->withNativeUnit(context, soul, OwnerOf, &owner);
	units::PlayerInfo player {.structSize = units::PlayerInfoSize};
	if (owner != D2RL::InvalidUnitHandle && g_units->getPlayerInfo(context, owner, &player) == units::Result::Success) {
		reading.owner = player.name;
	}
	reading.level = Level(context, soul, skills::LevelKind::Effective);
	reading.baseLevel = Level(context, soul, skills::LevelKind::Base);
	int32_t value = 0;
	if (g_stats->readStateStat(context, soul, trace::PenetrateState, trace::AttackRatingPercent, 0, &value) == stats::Result::Success) {
		reading.passive = value;
	}
	if (g_stats->readStat(context, soul, trace::AttackRatingPercent, 0, stats::ValueKind::Effective, &value) == stats::Result::Success) {
		reading.total = value;
	}
	if (g_reported.Due(soul, reading.Complete())) {
		char line[320];
		trace::Format(reading, line, sizeof(line));
		plog::Info("%s", line);
	}
	return units::Visit::Continue;
}

void HostFrame(const D2RL::PluginContext* context, const threads::HostFrameEvent*, void*) noexcept {
	const units::UnitQuery monsters {.structSize = units::UnitQuerySize, .kindMask = units::KindMonster,
	                                 .classId = D2RL::Lifecycle::InvalidUnitId, .owner = D2RL::InvalidUnitHandle,
	                                 .center = D2RL::InvalidUnitHandle};
	g_reported.BeginScan();
	(void)g_units->forEachUnit(context, &monsters, Visit, nullptr, nullptr);
	g_reported.EndScan();
}

void InstallSoulTrace(const D2RL::PluginContext* context, char* report, size_t size) noexcept {
	wchar_t value[3] {};
	const DWORD length = GetEnvironmentVariableW(L"PD2RX_SOUL_TRACE", value, 3);
	if (length != 1 || !trace::Enabled(value)) {
		std::snprintf(report, size, "off (PD2RX_SOUL_TRACE=1 turns it on)");
		return;
	}
	const D2RL::ThreadService* frames = nullptr;
	if (context->QueryService(&g_units) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasUnitServiceField(g_units, D2RL::UnitServiceWithNativeUnitFieldEnd) ||
	    context->QueryService(&g_skills) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasSkillServiceField(g_skills, D2RL::SkillServiceGetSkillLevelFieldEnd) ||
	    context->QueryService(&g_stats) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasStatServiceField(g_stats, D2RL::StatServiceReadStateStatFieldEnd) ||
	    context->QueryService(&frames) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasThreadServiceField(frames, D2RL::ThreadServiceRequiredSize)) {
		std::snprintf(report, size, "off: a PluginSDK service is missing");
		return;
	}
	const threads::HostFrameCallbackRegistration frame {
		.structSize = threads::HostFrameCallbackRegistrationSize, .everyFrames = ScanFrames, .callback = HostFrame};
	threads::CallbackHandle handle = threads::InvalidCallbackHandle;
	const auto result = frames->registerHostFrameCallback(context, &frame, &handle);
	if (result != threads::Result::Success) {
		std::snprintf(report, size, "off: host frame callback refused (%u)", static_cast<unsigned>(result));
		return;
	}
	std::snprintf(report, size, "on: a line for each Amazon Soul summoned");
}

parts::PartReg r410(410, "soultrace", InstallSoulTrace);

}  // namespace
