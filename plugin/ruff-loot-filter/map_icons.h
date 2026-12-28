#pragma once
// The map icon shapes, from Pyre Loot Filter (see LICENSE), as one closed outline around a center each.

#include "rules/filter_schema.h"

#include <D2RLPlugin/api.h>
#include <D2RLPlugin/overlay.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace RuffLootFilter::MapIcons {

// An item unit's mode: lying on the ground, or still falling to it.
[[nodiscard]] constexpr bool OnGround(std::uint32_t mode) noexcept { return mode == 3U || mode == 5U; }

struct Icon {
    D2RL::Overlay::WorldPosition at;
    Schema::EvaluatedDecision style;
};

// What one look for items found, so that a log line can say where they went missing.
struct ScanReport {
    D2RL::Units::Result result{};
    std::uint32_t listed{};    // the player's own items too
    std::uint32_t onGround{};
    std::uint32_t unread{};    // on the ground, but the SDK gave no facts
    const char* step{};        // the read that failed last, with its result
    std::uint32_t code{};
};

// Fills `icons` with the ground items that `evaluate` gives an icon.
template <typename Evaluate>
[[nodiscard]] ScanReport Scan(const D2RL::PluginContext* context, const D2RL::UnitService& units, const D2RL::ItemService& items,
                              const D2RL::Units::UnitQuery& query, std::vector<Icon>& icons, const Evaluate& evaluate) noexcept {
    struct Job {
        const D2RL::UnitService& units;
        const D2RL::ItemService& items;
        std::vector<Icon>& icons;
        const Evaluate& evaluate;
        ScanReport report;
    } job{units, items, icons, evaluate, {}};
    icons.clear();
    const auto visit = [](const D2RL::PluginContext* from, const D2RL::Units::UnitInfo* unit, void* user) noexcept {
        constexpr auto Next = D2RL::Units::Visit::Continue;
        auto& to = *static_cast<Job*>(user);
        ++to.report.listed;
        if (!OnGround(unit->mode)) return Next;
        ++to.report.onGround;
        const auto unread = [&](const char* step, auto result) {
            ++to.report.unread;
            to.report.step = step;
            to.report.code = static_cast<std::uint32_t>(result);
            return Next;
        };
        D2RL::UnitHandle handle{};
        const auto found = to.units.handleFromIdentity(from, &unit->identity, &handle);
        if (found != D2RL::Units::Result::Success) return unread("handleFromIdentity", found);
        D2RL::Items::ItemInfo info{};
        info.structSize = D2RL::Items::ItemInfoSize;
        const auto read = to.items.getItemInfoForUnit(from, handle, &info);
        if (read != D2RL::Items::Result::Success) return unread("getItemInfoForUnit", read);
        Schema::EvaluatedDecision decision{};
        to.evaluate(info, decision);
        if (!decision.matched || !decision.hasMinimapIcon) return Next;  // a hidden item has none
        try {
            to.icons.push_back({{static_cast<float>(unit->x), static_cast<float>(unit->y)}, decision});
        } catch (...) {
            return D2RL::Units::Visit::Stop;
        }
        return Next;
    };
    job.report.result = units.forEachUnit(context, &query, visit, &job, nullptr);
    if (job.report.result != D2RL::Units::Result::Success) icons.clear();
    return job.report;
}

// True the first time for each result number. One thread only.
struct Once {
    std::uint32_t seen{};
    [[nodiscard]] bool First(std::uint32_t code) noexcept {
        const std::uint32_t bit = 1U << (code < 31U ? code : 31U);
        const bool first = !(seen & bit);
        seen |= bit;
        return first;
    }
};

enum class Tell : std::uint8_t { Nothing, Info, Warning };

// What to log when the game gives no map. It has none at the main menu, or for a moment while an area loads.
[[nodiscard]] constexpr Tell NoMap(D2RL::Overlay::Result result, bool inGame) noexcept {
    if (result != D2RL::Overlay::Result::NotReady) return Tell::Warning;
    return inGame ? Tell::Info : Tell::Nothing;
}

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

// The first refusal, if any.
inline D2RL::Overlay::Result Draw(const D2RL::PluginContext* context, const D2RL::OverlayService& overlay,
                                  D2RL::Overlay::CanvasHandle canvas, float x, float y,
                                  const Schema::EvaluatedDecision& style) noexcept {
    namespace O = D2RL::Overlay;
    auto result = O::Result::Success;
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
        result = overlay.drawTriangles(context, canvas, O::InvalidImageHandle, vertices.data(), area.count + 1, indices.data(),
                                       area.count * 3);
    }
    if (border.alpha > 0.001f) {
        const auto line = overlay.drawPolyline(context, canvas, outline.points.data(), outline.count, &border,
                                               std::clamp(r * 0.12f, 2.0f, 4.0f), true);
        if (result == O::Result::Success) result = line;
    }
    return result;
}

} // namespace RuffLootFilter::MapIcons
