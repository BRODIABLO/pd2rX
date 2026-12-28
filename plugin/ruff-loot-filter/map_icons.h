#pragma once
// The map icon shapes, from Pyre Loot Filter (see LICENSE), as one closed outline around a center each.

#include "rules/filter_schema.h"

#include <D2RLPlugin/overlay.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace RuffLootFilter::MapIcons {

// An item unit's mode: lying on the ground, or still falling to it.
[[nodiscard]] constexpr bool OnGround(std::uint32_t mode) noexcept { return mode == 3U || mode == 5U; }

struct Outline {
    std::array<D2RL::Overlay::Point, 16> points{};
    std::uint32_t count{};
    D2RL::Overlay::Point center{};  // sees every edge, so triangles from it fill the shape
};

[[nodiscard]] inline Outline Ring(float x, float y, float r, std::uint32_t corners, float firstAngle, float innerRadius) noexcept {
    Outline out{.count = corners, .center = {x, y}};
    for (std::uint32_t i = 0; i < corners; ++i) {
        const float angle = firstAngle + 6.2831853f * static_cast<float>(i) / static_cast<float>(corners);
        const float radius = i % 2 ? innerRadius : r;
        out.points[i] = {x + std::cos(angle) * radius, y + std::sin(angle) * radius};
    }
    return out;
}

[[nodiscard]] inline Outline ShapeOutline(Schema::MinimapShape shape, float x, float y, float r) noexcept {
    using S = Schema::MinimapShape;
    constexpr float Up = -1.5707963f;
    const auto corners = [&](std::initializer_list<D2RL::Overlay::Point> units, float centerY = 0.0f) {
        Outline out{.center = {x, y + centerY * r}};
        for (const auto& p : units) out.points[out.count++] = {x + p.x * r, y + p.y * r};
        return out;
    };
    switch (shape) {
    case S::Circle:
    case S::Bullseye: return Ring(x, y, r, 16, 0.0f, r);
    case S::Square: return corners({{-1, -1}, {1, -1}, {1, 1}, {-1, 1}});
    case S::Diamond: return Ring(x, y, r, 4, Up, r);
    case S::Triangle: return Ring(x, y, r, 3, Up, r);
    case S::TriangleDown: return Ring(x, y, r, 3, -Up, r);
    case S::Hexagon: return Ring(x, y, r, 6, 0.0f, r);
    case S::Kite: return corners({{0, -1}, {0.8f, -0.3f}, {0, 1}, {-0.8f, -0.3f}});
    case S::Spark: return Ring(x, y, r, 8, Up, r * 0.28f * 1.4142136f);
    case S::Cross:
        return corners({{-0.36f, -1}, {0.36f, -1}, {0.36f, -0.36f}, {1, -0.36f}, {1, 0.36f}, {0.36f, 0.36f},
                        {0.36f, 1}, {-0.36f, 1}, {-0.36f, 0.36f}, {-1, 0.36f}, {-1, -0.36f}, {-0.36f, -0.36f}});
    case S::Chevron:
        return corners({{0, -1}, {1, 0.25f}, {0.65f, 0.75f}, {0, -0.1f}, {-0.65f, 0.75f}, {-1, 0.25f}}, -0.4f);
    case S::Star: break;
    }
    return Ring(x, y, r, 10, Up, r * 0.45f);
}

inline void Draw(const D2RL::PluginContext* context, const D2RL::OverlayService& overlay, D2RL::Overlay::CanvasHandle canvas,
                 float x, float y, const Schema::EvaluatedDecision& style) noexcept {
    namespace O = D2RL::Overlay;
    const auto color = [](const std::array<float, 4>& c) { return O::Color{c[0], c[1], c[2], c[3]}; };
    const float r = std::clamp(style.minimapSizePx, Schema::MinMinimapSizePx, Schema::MaxMinimapSizePx) * 0.5f;
    const O::Color fill = color(style.minimapFillColor);
    const O::Color border = color(style.minimapBorderColor);
    const auto outline = ShapeOutline(style.minimapShape, x, y, r);
    if (fill.alpha > 0.001f) {
        // A bullseye fills only its dot.
        const auto area = style.minimapShape == Schema::MinimapShape::Bullseye
                              ? ShapeOutline(Schema::MinimapShape::Circle, x, y, r * 0.45f)
                              : outline;
        std::array<O::Vertex, 17> vertices{};
        std::array<std::uint16_t, 48> indices{};
        vertices[0] = {area.center, {}, fill};
        for (std::uint32_t i = 0; i < area.count; ++i) {
            vertices[i + 1] = {area.points[i], {}, fill};
            indices[i * 3 + 1] = static_cast<std::uint16_t>(i + 1);
            indices[i * 3 + 2] = static_cast<std::uint16_t>((i + 1) % area.count + 1);
        }
        (void)overlay.drawTriangles(context, canvas, O::InvalidImageHandle, vertices.data(), area.count + 1, indices.data(),
                                    area.count * 3);
    }
    if (border.alpha > 0.001f) {
        (void)overlay.drawPolyline(context, canvas, outline.points.data(), outline.count, &border,
                                   std::clamp(r * 0.12f, 2.0f, 4.0f), true);
    }
}

} // namespace RuffLootFilter::MapIcons
