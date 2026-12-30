#pragma once
// Which ground items lose their 3D model because a rule hides them (BRODIABLO/Diablo#1932). No game calls.

#include "../rules/filter_schema.h"

#include <algorithm>
#include <compare>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
#include <utility>
#include <vector>

namespace RuffLootFilter::HiddenModels {

inline constexpr std::uint64_t FreshMs = 2500;  // an older list hides nothing, as in PD2R
inline constexpr float Tiny = 0.00001f;         // PD2R's scale; 0 would leave a matrix without an inverse

// The one rule for labels, clicks and models. Gold and quest items have no exception here.
[[nodiscard]] inline bool Hides(const Schema::EvaluatedDecision& decision) noexcept { return decision.matched && !decision.show; }

// The class too: the game uses unit ids again.
struct Item {
    std::uint32_t unitId{};
    std::uint32_t classId{};
    auto operator<=>(const Item&) const = default;
};

// The hidden items of one scan. Never changes, so any thread can read it.
class List {
public:
    List(std::vector<Item> items, std::uint64_t ms) : items_(std::move(items)), ms_(ms) { std::sort(items_.begin(), items_.end()); }

    // Mode 3 lies on the ground. A falling item (5) keeps its model, as in PD2R, and so does an item not in the list.
    [[nodiscard]] bool Hides(Item item, std::uint32_t mode, bool showsHidden, std::uint64_t now) const noexcept {
        return !showsHidden && mode == 3 && (now <= ms_ || now - ms_ <= FreshMs) &&
               std::binary_search(items_.begin(), items_.end(), item);
    }

private:
    std::vector<Item> items_;
    std::uint64_t ms_;
};

// Hands the newest list to any thread. The lock covers the pointer only; an old list goes away with its last reader.
class Latest {
public:
    void Publish(std::shared_ptr<const List> list) {
        std::lock_guard lock(mutex_);
        list_.swap(list);
    }
    [[nodiscard]] std::shared_ptr<const List> Get() const {
        std::lock_guard lock(mutex_);
        return list_;
    }

private:
    mutable std::mutex mutex_;
    std::shared_ptr<const List> list_;
};

// The game's block that places a model.
struct Placement {
    float position[3]{};
    float rotation[4]{0, 0, 0, 1};
    float scale[3]{1, 1, 1};
};
static_assert(sizeof(Placement) == 0x28 && offsetof(Placement, scale) == 0x1C);

// A copy too small to see. The game may give no block: then the copy starts from the neutral one.
[[nodiscard]] inline Placement Shrunk(const Placement* given) noexcept {
    Placement out = given ? *given : Placement{};
    for (float& s : out.scale) s = Tiny;
    return out;
}

} // namespace RuffLootFilter::HiddenModels
