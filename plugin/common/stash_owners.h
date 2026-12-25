// core-rules, core-ui: the player's list of stash page owners. No engine types, so the host checks build it.
#pragma once
#include "shared_pages.h"

#include <cstdint>
#include <cstring>

// D2R keeps each stash page as a unit and lists them on the player's inventory (magic 0x1020304) at +0x68 in tab order:
// {owner id +0, remove-only +8, active +9, RotW advanced stash +0xa, next +0x10}. No SDK call answers "which owner is the
// advanced stash" or "which tab is this owner".
namespace pd2rx_shared {
// The advanced stash comes after every Shared page, and pd2rX has 1000 of those. 8 is room for the advanced stashes and
// a bound for a broken list.
inline constexpr unsigned maxStashOwners = maxNativePages + 8;

inline std::uint32_t ownerId(const std::uint8_t* node) noexcept {
    std::uint32_t id;
    std::memcpy(&id, node, sizeof(id));
    return id;
}

// The first node that `match` accepts, null when none does. Every search of the list goes through here.
template <class Match>
const std::uint8_t* findOwner(const std::uint8_t* node, Match match) noexcept {
    for (unsigned left = maxStashOwners; node && left; --left) {
        if (match(node)) return node;
        std::memcpy(&node, node + 0x10, sizeof(node));
    }
    return nullptr;
}

// The advanced stash as the client's Ctrl+click picks it (0x46da50): flagged, and not remove-only
inline const std::uint8_t* advancedStash(const std::uint8_t* first) noexcept {
    return findOwner(first, [](const std::uint8_t* node) noexcept { return node[0x0a] == 1 && node[8] == 0; });
}

// The Shared page of `owner`, and its zero-based storage index in `page`. The index counts the normal pages as the SDK's
// sharedStashPage does, so an advanced stash is skipped and never matches.
inline const std::uint8_t* sharedPage(const std::uint8_t* first, std::uint32_t owner, std::uint32_t& page) noexcept {
    page = 0;
    return findOwner(first, [&](const std::uint8_t* node) noexcept {
        if (node[0x0a] != 0) return false;
        if (ownerId(node) == owner) return true;
        ++page;
        return false;
    });
}
}
