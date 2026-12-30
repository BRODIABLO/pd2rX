// The landing stomps of Leap and Leap Attack (BRODIABLO/Diablo#1984). The game often skips the landing animation, so an
// animation event misses most landings; the sound row barbarian_leap_land starts on every one of them. This part listens
// for it through the SDK's SoundService and starts Enhanced Effects' stomp at the same unit (leap_stomp.h beside this file picks
// which). Client only, SDK only. It covers every player this client sees land, not monsters. Vanilla's sound plays as
// before. PD2RX_LEAP_STOMP_TRACE=1 logs each stomp (a check tool); `core-events` prints the counts.
#include "part_registry.h"

#include "leap_stomp.h"
#include "log.h"

#include <D2RLPlugin/api.h>
#include <D2RLPlugin/sounds.h>
#include <D2RLPlugin/threads.h>
#include <D2RLPlugin/units.h>

#include <windows.h>

#include <atomic>
#include <cstdint>
#include <cstdio>

namespace {

namespace stomp = pd2::leap_stomp;

const D2RL::PluginContext* g_context = nullptr;
const D2RL::SoundService* g_sounds = nullptr;
const D2RL::ThreadService* g_threads = nullptr;
const D2RL::UnitService* g_units = nullptr;
stomp::Landings g_landings;  // UI thread
bool g_trace = false;
std::atomic<uint32_t> g_leaps {0}, g_leapAttacks {0}, g_refused {0};

// UI thread, where getUnitInfo and playSound work.
auto IsPlayer(D2RL::UnitHandle unit) noexcept -> bool {
	D2RL::Units::UnitInfo info {};
	info.structSize = D2RL::Units::UnitInfoSize;
	return g_units->getUnitInfo(g_context, unit, &info) == D2RL::Units::Result::Success &&
	       info.identity.type == D2RL::Lifecycle::UnitType::Player;
}

void __cdecl Takeoff(const D2RL::PluginContext*, void* unit) noexcept {
	const auto source = reinterpret_cast<D2RL::UnitHandle>(unit);
	if (IsPlayer(source)) {
		g_landings.Takeoff(source, GetTickCount64());
	}
}

void __cdecl Land(const D2RL::PluginContext*, void* unit) noexcept {
	const auto source = reinterpret_cast<D2RL::UnitHandle>(unit);
	if (!IsPlayer(source)) {
		return;
	}
	const D2RL::Sounds::SoundRequest request {.structSize = D2RL::Sounds::SoundRequestSize,
		.kind = D2RL::Sounds::SoundKind::Name, .name = g_landings.Land(source, GetTickCount64()), .source = source,
		.volume = 1.0f};
	const auto result = g_sounds->playSound(g_context, &request, nullptr);
	const bool leap = request.name[0] == 'l';
	if (result == D2RL::Sounds::Result::Success) {
		++(leap ? g_leaps : g_leapAttacks);
	} else if (g_refused++ == 0) {
		plog::Warn("landing stomp %s refused, result %u", request.name, static_cast<unsigned>(result));
	}
	if (g_trace) {
		plog::Info("STOMP %s unit=%llx result=%u", request.name, static_cast<unsigned long long>(source),
		           static_cast<unsigned>(result));
	}
}

// Runs on the thread that starts the sound: only queues, in order, so a landing comes before the next takeoff.
void __cdecl OnSound(const D2RL::PluginContext* context, D2RL::Sounds::SoundEvent* event, void*) noexcept {
	if ((event->soundId == stomp::LeapTakeoffRow || event->soundId == stomp::LandingRow) &&
	    event->source != D2RL::InvalidUnitHandle) {
		(void)g_threads->runOnUiThread(context, event->soundId == stomp::LandingRow ? Land : Takeoff,
		                               reinterpret_cast<void*>(event->source));
	}
}

void InstallLeapStomps(const D2RL::PluginContext* context, char* report, size_t size) noexcept {
	g_context = context;
	if (context->QueryService(&g_sounds) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasSoundServiceField(g_sounds, D2RL::SoundServiceRegisterSoundListenerFieldEnd) ||
	    context->QueryService(&g_threads) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasThreadServiceField(g_threads, D2RL::ThreadServiceRequiredSize) ||
	    context->QueryService(&g_units) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasUnitServiceField(g_units, D2RL::UnitServiceRequiredSize)) {
		std::snprintf(report, size, "off: a PluginSDK service is missing");
		return;
	}
	wchar_t trace[2] {};
	g_trace = GetEnvironmentVariableW(L"PD2RX_LEAP_STOMP_TRACE", trace, 2) == 1 && trace[0] == L'1';
	const D2RL::Sounds::SoundListener listener {.structSize = D2RL::Sounds::SoundListenerSize, .priority = -1000,
	                                            .callback = OnSound};
	D2RL::Sounds::ListenerHandle handle = D2RL::Sounds::InvalidHandle;
	const auto result = g_sounds->registerSoundListener(context, &listener, &handle);
	if (result != D2RL::Sounds::Result::Success) {
		std::snprintf(report, size, "off: sound listener refused (%u)", static_cast<unsigned>(result));
		return;
	}
	std::snprintf(report, size, "on%s", g_trace ? ", traced" : "");
}

void LeapStompCounters(char* out, size_t size) noexcept {
	std::snprintf(out, size, "stomps: leap %u, leap attack %u, refused %u", g_leaps.load(), g_leapAttacks.load(),
	              g_refused.load());
}

parts::PartReg r400(400, "stomps", /*engine=*/false, InstallLeapStomps);
parts::CountersReg c400(400, LeapStompCounters);

}  // namespace
