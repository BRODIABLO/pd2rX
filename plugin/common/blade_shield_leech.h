// core-rules: which hit is Blade Shield's and what it leeches (BRODIABLO/Diablo#2179), without engine types, so a host
// check covers it (plugin/tests/blade_shield_leech_check.cpp). The hooks are in plugin/core-rules/skill/leech.cpp.
#pragma once

#include <cstdint>

namespace pd2::blade_shield {

// PD2 adds the attacker's leech twice, then divides by 4 and by 2, each rounded down. Together: a quarter, rounded down.
constexpr uint32_t LeechDivisor = 4;
constexpr auto Leech(uint32_t leech, bool bladeShield) noexcept -> uint32_t { return bladeShield ? leech / LeechDivisor : leech; }

// Blade Shield's hit apply runs one HitEvents, and that one leeches. HitEvents can run other hits inside it (an effect on
// striking, a reflection) before its leech: those are not Blade Shield's.
class Hits {
public:
	// Around the hit apply; the return value goes back to EndApply
	auto BeginApply() noexcept -> bool { return Swap(next_, true); }
	auto EndApply(bool outer) noexcept -> void { next_ = outer; }
	// Around HitEvents; the return value goes back to EndEvents
	auto BeginEvents() noexcept -> bool { return Swap(current_, Swap(next_, false)); }
	auto EndEvents(bool outer) noexcept -> void { current_ = outer; }
	// Whether the innermost HitEvents is Blade Shield's
	auto Current() const noexcept -> bool { return current_; }

private:
	static auto Swap(bool& value, bool with) noexcept -> bool {
		const bool old = value;
		value = with;
		return old;
	}
	bool next_ = false, current_ = false;
};

}  // namespace pd2::blade_shield
