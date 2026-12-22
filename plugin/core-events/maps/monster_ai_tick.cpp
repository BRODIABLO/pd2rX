// pd2rX (BRODIABLO/Diablo#1417): hands core-events' monster AI the tick block on D2RLoader 1.4.2 and later
// (core-rules/sdk_functions/monster_ai.h). D2R's AI dispatcher calls one function with (game, unit, tick) right before
// the think, after it filled the target; it is the only caller. core-rules uses pet_leash.cpp's hook on an earlier call
// of the same dispatcher, so the two plugins never patch the same bytes.
#include "../../core-rules/sdk_functions/monster_ai.h"

#include <D2RLPlugin/api.h>

#include "log.h"
#include "part_registry.h"
#include "sig.h"

#include <cstdio>
#include <cstring>

namespace {

// 93847: 0x4a2cf1, lea r8,[rbp-0x51] (the tick) / mov rdx,r14 / mov rcx,r15 / call 0x4a37f0; E8 at +10
constexpr const char* ReadyCall = "4C 8D 45 AF 49 8B D6 49 8B CF E8 ?? ?? ?? ?? 85 C0 0F 85 ?? ?? ?? ?? 4C 89 AC 24";
constexpr int ReadyCallAt = 10;
// mov [rsp+0x20],rbx / push rbp / push rsi / push rdi / sub rsp,0xb0
constexpr uint8_t ReadyEntry[] = {0x48, 0x89, 0x5c, 0x24, 0x20, 0x55, 0x56, 0x57, 0x48, 0x81, 0xec, 0xb0, 0x00, 0x00, 0x00};

using ReadyFn = int32_t (*)(d2r::Game*, d2r::Unit*, uint8_t* tick) noexcept;
ReadyFn g_ready = nullptr;

auto Ready(d2r::Game* game, d2r::Unit* unit, uint8_t* tick) noexcept -> int32_t {
	const int32_t skip = g_ready(game, unit, tick);
	monster_ai::NoteTick(game, unit, tick);
	return skip;
}

void Install(const D2RL::PluginContext* context, char* report, size_t size) noexcept {
	if (!monster_ai::Active()) {
		std::snprintf(report, size, "off: not needed");
		return;
	}
	uint64_t call = 0;
	bool on = sigscan::ScanUnique(context->exeBase, ReadyCall, ReadyCallAt, &call) == 1;
	if (on) {
		int32_t rel = 0;
		std::memcpy(&rel, reinterpret_cast<const void*>(context->exeBase + call + 1), sizeof(rel));
		const uint64_t ready = call + 5 + static_cast<int64_t>(rel);
		on = context->InstallInlineHook(ready, ReadyEntry, sizeof(ReadyEntry), &Ready, &g_ready);
	}
	std::snprintf(report, size, "tick block %s", on ? "on" : "FAILED: custom monster AI does not run");
	if (!on) {
		plog::Error("aitick %s", report);
	}
}

parts::PartReg g_part(3, "aitick", Install);

}  // namespace
