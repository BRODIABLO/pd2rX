#pragma once
// The label's own colors, drawn by two hooks: LabelPaint paints a label's box and GlyphDraw its letters. No PluginSDK
// service takes an RGB color. Name, count and hiding go through SharedEventService. From Pyre Loot Filter (see LICENSE).

#include "sig.h"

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

// D2R's label drawing, found by signature (the RVAs of the captured game image are for reference only).
// The label list's loop, once for mouse and keyboard and once for a controller: paint(record, record + 0x24, record + 0x14).
// 0x1fa8e0, void (rect, text, color): paints one label. Both loops must call the same one.
inline sigscan::Entry LabelPaint {"LabelPaint", "labels", sigscan::Kind::Rip, 12, 16,
                                  "4d 8d 47 14 48 03 0b 48 8d 56 24 e8 ?? ?? ?? ?? 48 8b 43 08 41 ff c6 49 63 fe 48 3b f8"};
inline sigscan::Entry PadLabelPaint {"PadLabelPaint", "labels", sigscan::Kind::Rip, 12, 16,
                                     "4d 8d 47 14 48 03 0b 48 8d 57 24 e8 ?? ?? ?? ?? 48 8b 43 08 41 ff c6 49 63 f6 48 3b f0"};
// 0x1517af6 and 0x1519e46: where those two calls return to
inline sigscan::Entry LabelPaintReturn {"LabelPaintReturn", "labels", sigscan::Kind::Code, 16, 0,
                                        "4d 8d 47 14 48 03 0b 48 8d 56 24 e8 ?? ?? ?? ?? 48 8b 43 08 41 ff c6 49 63 fe 48 3b f8"};
inline sigscan::Entry PadLabelPaintReturn {"PadLabelPaintReturn", "labels", sigscan::Kind::Code, 16, 0,
                                           "4d 8d 47 14 48 03 0b 48 8d 57 24 e8 ?? ?? ?? ?? 48 8b 43 08 41 ff c6 49 63 f6 48 3b f0"};
// 0x658510, uint64_t (glyph, x, y, color): draws one letter; 0x908580: where the text loop's call returns to
inline sigscan::Entry GlyphDraw {"GlyphDraw", "labels", sigscan::Kind::Rip, 14, 18,
                                 "f3 41 0f 5e ca f3 0f 11 4d 24 0f 28 ce e8 ?? ?? ?? ?? eb 05 4c 8b 7c 24 48"};
inline sigscan::Entry GlyphDrawReturn {"GlyphDrawReturn", "labels", sigscan::Kind::Code, 18, 0,
                                       "f3 41 0f 5e ca f3 0f 11 4d 24 0f 28 ce e8 ?? ?? ?? ?? eb 05 4c 8b 7c 24 48"};
inline sigscan::Entry* const PaintSigs[] = {&LabelPaint, &PadLabelPaint, &LabelPaintReturn, &PadLabelPaintReturn,
                                            &GlyphDraw, &GlyphDrawReturn};

// The three calls LabelPaint makes to place and fill its box, which a border needs too.
// 0x846210, bool (): HD graphics are on
inline sigscan::Entry HdMode {"HdMode", "labels", sigscan::Kind::Rip, 9, 13,
                              "0f 10 06 0f 11 44 24 30 e8 ?? ?? ?? ?? 84 c0 75 60 8b 44 24 38 99 2b c2 d1 f8 03 44 24 30"};
// 0x65b030, uint64_t (packed x, y): a legacy position on the screen
inline sigscan::Entry LegacyPosition {"LegacyPosition", "labels", sigscan::Kind::Rip, 10, 14,
                                      "89 44 24 54 48 8b 4c 24 50 e8 ?? ?? ?? ?? 44 8b 44 24 38 48 8b c8 44 8b 4c 24 3c"};
// 0x657b90, void (left, top, right, bottom, color, blend): a filled rectangle
inline sigscan::Entry FilledRect {"FilledRect", "labels", sigscan::Kind::Rip, 14, 18,
                                  "8b d1 48 89 5c 24 20 41 8b ca 45 03 c2 e8 ?? ?? ?? ?? e8 ?? ?? ?? ?? 84 c0 75 05"};
inline sigscan::Entry* const BorderSigs[] = {&HdMode, &LegacyPosition, &FilledRect};

// A label record: its unit id, box color and text.
inline constexpr std::size_t RecordId = 0x10;
inline constexpr std::size_t RecordColor = 0x14;
inline constexpr std::size_t RecordText = 0x24;

// The first bytes of the two hooked functions and of FilledRect, which must be there before anything is hooked or called.
inline constexpr std::array<std::uint8_t, 17> LabelPaintBytes{{
    0x48, 0x89, 0x5C, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18,
    0x57, 0x48, 0x83, 0xEC, 0x40, 0x49, 0x8B,
}};
inline constexpr std::array<std::uint8_t, 16> GlyphDrawBytes{{
    0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x18, 0x48,
    0x89, 0x78, 0x20, 0x55, 0x48, 0x8D, 0x68, 0xA8,
}};
inline constexpr std::array<std::uint8_t, 16> FilledRectBytes{{
    0x44, 0x3B, 0xC1, 0x0F, 0x8C, 0xD3, 0x02, 0x00,
    0x00, 0x4C, 0x8B, 0xDC, 0x55, 0x41, 0x54, 0x41,
}};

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
// (FilledRect, the same primitive LabelPaint calls).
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
    // the box are untouched and adjacent stacked labels (3px vertical gap)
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
