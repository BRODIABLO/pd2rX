// core-rules: PD2's Werewolf and Werebear attack rate (#3615), with no engine types so tests/shapeshift_rate_check.cpp builds
// it on the host. 1.13c D2Common, unchanged by PD2: the rate setter +0x33110, the form's base rate +0x50ce0, its weapon part +0x267f0.
#pragma once

#include <algorithm>
#include <cstdint>
#include <cstring>

namespace pd2::shapeshift {

inline constexpr int32_t RateMin = 15, RateMax = 175;  // +0x334db..+0x334ef
inline constexpr int32_t NoWeaponFrames = 19;          // +0x50d04

// +0x267f0: frames the human's own attack takes with the weapon. `frames`, `speed`: its animdata row; `weaponRate`: the
// weapon's attackrate (minus its base speed) + item_fasterattackrate, so on-weapon IAS counts here in full.
constexpr auto WeaponFrames(int32_t frames, int32_t speed, int32_t weaponRate) noexcept -> int32_t {
	const int32_t rate = (100 + weaponRate) * speed / 100;
	return rate != 0 ? (frames << 8) / rate : 0;
}

// The form's animation rate (256 = one frame a tick). `neutralFrames`: the form's neutral animation; `formSpeed`: its attack's
// animdata speed, the base when the weapon gives none; `rate`: the unit's attackrate (100 at rest) + effective IAS.
constexpr auto AttackRate(int32_t neutralFrames, int32_t weaponFrames, int32_t formSpeed, int32_t rate) noexcept -> int32_t {
	const int32_t base = weaponFrames > 0 ? (neutralFrames << 8) / weaponFrames : 0;
	return (base != 0 ? base : formSpeed) * std::clamp(rate, RateMin, RateMax) / 100;
}

// 1.13c +0x2686a looks the weapon's row up by its wclass alone; D2R's lookup takes 2handedwclass for a sword held in both
// hands. `row`: the 8 byte name an animdata row starts with; `wclass`: the weapon's items record +0xc8. True with `out` the
// name to look up instead. Not for a weapon whose own wclass is 2hs (the 2H Phase Blade).
inline auto OneHandedRow(const uint8_t* row, uint32_t wclass, char (&out)[9]) noexcept -> bool {
	constexpr uint32_t OneHandedSword = 0x20736831;  // "1hs "
	if (wclass != OneHandedSword || std::memcmp(row + 4, "2HS", 3) != 0) {
		return false;
	}
	std::memcpy(out, row, 8);
	out[8] = 0;
	out[4] = '1';
	return true;
}

}  // namespace pd2::shapeshift
