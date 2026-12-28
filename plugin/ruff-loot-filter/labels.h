#pragma once
// The label's own colors, drawn by two hooks: 0x1FA8E0 paints a label's box and 0x658510 its letters. No PluginSDK
// service takes an RGB color. Name, count and hiding go through SharedEventService. From Pyre Loot Filter (see LICENSE).

#include <windows.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace RuffLootFilter::Reader {

[[nodiscard]] inline bool CopyReadable(const void* src, void* dst, std::size_t bytes) noexcept {
    if (!src || !dst || !bytes) return false;
    const auto addr = reinterpret_cast<std::uintptr_t>(src);
    if (addr < 0x10000U || addr > 0x7FFFFFFFFFFFULL - bytes) return false;
    __try {
        std::memcpy(dst, src, bytes);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

} // namespace RuffLootFilter::Reader

namespace RuffLootFilter::Labels {

namespace Rva {
inline constexpr std::uintptr_t SharedLabelPaint = 0x1FA8E0;
inline constexpr std::uintptr_t KeyboardPaintReturn = 0x1517AF6;
inline constexpr std::uintptr_t ControllerPaintReturn = 0x1519E46;
inline constexpr std::uintptr_t SharedPaintIsHdCall = 0x1FA919;
inline constexpr std::uintptr_t SharedPaintLegacyCoordCall = 0x1FA949;
inline constexpr std::uintptr_t SharedPaintRectCall = 0x1FA9AD;
inline constexpr std::uintptr_t IsHdMode = 0x846210;
inline constexpr std::uintptr_t LegacyCoordToScreen = 0x65B030;
inline constexpr std::uintptr_t DrawUiFilledRect = 0x657B90;
inline constexpr std::uintptr_t CorrectedGlyphB = 0x658510;
inline constexpr std::uintptr_t CorrectedGlyphBCaller = 0x90857B;
inline constexpr std::uintptr_t GroundRecordIdOffset = 0x10U;
inline constexpr std::uintptr_t GroundColorOffset = 0x14U;
inline constexpr std::uintptr_t GroundTextOffset = 0x24U;
} // namespace Rva

namespace Witnesses {
inline constexpr std::array<std::uint8_t, 17> SharedLabelPaintEntry{{
    0x48, 0x89, 0x5C, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18,
    0x57, 0x48, 0x83, 0xEC, 0x40, 0x49, 0x8B,
}};
inline constexpr std::array<std::uint8_t, 5> KeyboardPaintCallBytes{{
    0xE8, 0xEA, 0x2D, 0xCE, 0xFE,
}};
inline constexpr std::array<std::uint8_t, 5> ControllerPaintCallBytes{{
    0xE8, 0x9A, 0x0A, 0xCE, 0xFE,
}};
inline constexpr std::array<std::uint8_t, 16> CorrectedGlyphBEntry{{
    0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x18, 0x48,
    0x89, 0x78, 0x20, 0x55, 0x48, 0x8D, 0x68, 0xA8,
}};
inline constexpr std::array<std::uint8_t, 5> CorrectedGlyphBCallBytes{{
    0xE8, 0x90, 0xFF, 0xD4, 0xFF,
}};
inline constexpr std::array<std::uint8_t, 5> SharedPaintIsHdCallBytes{{
    0xE8, 0xF2, 0xB8, 0x64, 0x00,
}};
inline constexpr std::array<std::uint8_t, 5> SharedPaintLegacyCoordCallBytes{{
    0xE8, 0xE2, 0x06, 0x46, 0x00,
}};
inline constexpr std::array<std::uint8_t, 5> SharedPaintRectCallBytes{{
    0xE8, 0xDE, 0xD1, 0x45, 0x00,
}};
inline constexpr std::array<std::uint8_t, 16> DrawUiFilledRectEntry{{
    0x44, 0x3B, 0xC1, 0x0F, 0x8C, 0xD3, 0x02, 0x00,
    0x00, 0x4C, 0x8B, 0xDC, 0x55, 0x41, 0x54, 0x41,
}};
} // namespace Witnesses

// Accepts any valid native black-label opacity (0 < alpha <= 1).
[[nodiscard]] inline bool IsKnownNativeBlackBackground(const std::array<float, 4>& rgba) noexcept {
    constexpr float kChannelEpsilon = 0.001f;
    for (float c : rgba) {
        if (!std::isfinite(c)) return false;
    }
    return std::fabs(rgba[0]) <= kChannelEpsilon &&
           std::fabs(rgba[1]) <= kChannelEpsilon &&
           std::fabs(rgba[2]) <= kChannelEpsilon &&
           rgba[3] > 0.0f && rgba[3] <= 1.001f;
}

using SharedLabelPaintFn = void(__fastcall*)(void*, void*, void*) noexcept;
using CorrectedGlyphBFn = std::uint64_t(__fastcall*)(
    void*, float, float, const float*) noexcept;
using IsHdModeFn = bool(__fastcall*)() noexcept;
using LegacyCoordToScreenFn = std::uint64_t(__fastcall*)(std::uint64_t) noexcept;
using DrawUiFilledRectFn = void(__fastcall*)(
    std::int32_t, std::int32_t, std::int32_t, std::int32_t, const float*, std::int32_t) noexcept;

// Draws a 2px border around a ground label rectangle using D2R's native UI quad batcher
// (0x657B90, the same primitive SharedLabelPaint 0x1FA8E0 calls at 0x1FA9AD).
inline void DrawLabelBorder(
    const void* rect, const std::array<float, 4>& borderRgba,
    IsHdModeFn isHdMode, LegacyCoordToScreenFn legacyCoordToScreen,
    DrawUiFilledRectFn drawUiFilledRect) noexcept {
    if (!rect || !isHdMode || !legacyCoordToScreen || !drawUiFilledRect) return;
    if (!std::isfinite(borderRgba[3]) || borderRgba[3] <= 0.001f) return;

    std::int32_t rawRect[4]{};
    if (!Reader::CopyReadable(rect, rawRect, sizeof(rawRect))) return;

    std::int32_t left = rawRect[0];
    std::int32_t top = rawRect[1];
    const std::int32_t width = rawRect[2];
    const std::int32_t height = rawRect[3];
    if (width <= 2 || height <= 2) return;

    if (!isHdMode()) {
        const auto centerX = static_cast<std::uint32_t>(left + (width / 2));
        const auto centerY = static_cast<std::uint32_t>(top + (height / 2));
        const std::uint64_t packedCenter =
            (static_cast<std::uint64_t>(centerY) << 32U) | static_cast<std::uint64_t>(centerX);
        const std::uint64_t screenCenter = legacyCoordToScreen(packedCenter);
        const auto screenX = static_cast<std::int32_t>(screenCenter & 0xFFFFFFFFULL);
        const auto screenY = static_cast<std::int32_t>(screenCenter >> 32U);
        left = screenX - (width / 2);
        top = screenY - (height / 2);
    }

    const std::int32_t right = left + width;
    const std::int32_t bottom = top + height;

    // 2px border straddling the label perimeter (1px outset, 1px inset) so glyphs inside
    // the box are untouched and adjacent stacked labels (3px vertical gap in 0x1516A90)
    // still maintain a 1px separation.
    const std::int32_t outerL = left - 1;
    const std::int32_t outerT = top - 1;
    const std::int32_t outerR = right + 1;
    const std::int32_t outerB = bottom + 1;
    const std::int32_t innerL = left + 1;
    const std::int32_t innerT = top + 1;
    const std::int32_t innerR = right - 1;
    const std::int32_t innerB = bottom - 1;

    drawUiFilledRect(outerL, outerT, outerR, innerT, borderRgba.data(), 1);
    drawUiFilledRect(outerL, innerB, outerR, outerB, borderRgba.data(), 1);
    if (innerB > innerT) {
        drawUiFilledRect(outerL, innerT, innerL, innerB, borderRgba.data(), 1);
        drawUiFilledRect(innerR, innerT, outerR, innerB, borderRgba.data(), 1);
    }
}

} // namespace RuffLootFilter::Labels
