// core-ui: pd2rX Bulk Skill Point Allocation (BRODIABLO/Diablo#859), ported from RuffnecKk's plugin: Ctrl + click on a skill spends
// the configured number of skill points in one packet. The amount is `SkillPointsPerCtrlClick` in core-ui's
// data/global/excel/d2rloader/core-ui/skillpoints.txt (1 to 1000, 5 when the file or the value is missing or out of range).
// Shift + click keeps D2R's own "all points" packet (extra 0xffff); a plain click is untouched.
// This header is the pure rule, host-checked by tests/bulk_skill_points_check.cpp.
#pragma once

#include <cstddef>
#include <cstdint>

namespace D2RL {
struct PluginContext;
}

namespace bulk_skill_points {

constexpr uint32_t DefaultPerCtrlClick = 5;
constexpr uint32_t MaximumPerCtrlClick = 1000;
constexpr uint16_t AssignAllExtra = 0xffff;  // what D2R's own Shift + click sends

// The configured amount: a value outside 1..1000 (0 included) falls back to the default
constexpr auto ClampPerClick(int64_t configured) noexcept -> uint32_t {
	return configured >= 1 && configured <= static_cast<int64_t>(MaximumPerCtrlClick) ? static_cast<uint32_t>(configured)
	                                                                                    : DefaultPerCtrlClick;
}

// The packet's extra for a skill click: `extra` is what D2R built (0xffff: Shift held). Ctrl wins over Shift, as the
// plugin did; the extra counts the points after the first, so 1 point sends 0.
constexpr auto ExtraFor(bool ctrlHeld, uint16_t extra, uint32_t perCtrlClick) noexcept -> uint16_t {
	if (!ctrlHeld) {
		return extra;
	}
	const uint32_t more = perCtrlClick > 1 ? perCtrlClick - 1 : 0;
	return static_cast<uint16_t>(more < 0xfffe ? more : 0xfffe);
}

// Hooks D2R's five-byte packet sender (opcode 0x3b: allocate a skill point) and registers the amount's table. Returns the
// report for the log.
void Install(const D2RL::PluginContext* context, char* report, size_t size) noexcept;

// The hook's counters, for the status command.
void Counters(char* out, size_t size) noexcept;

}  // namespace bulk_skill_points
