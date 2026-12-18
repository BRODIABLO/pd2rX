// core-ui: how many Shared stash pages are public, ahead of the Compendium pages (plugin/compendium/README.md).
#pragma once
#include <cstdint>

// Both Thin plugins use zero-based storage indices and one-based player labels.
// Core checks this boundary against the first storage page owned by Maps.
namespace pd2rx_shared {
inline constexpr std::uint32_t publicPages = 15;

constexpr std::uint32_t count(std::uint64_t nativeCount) noexcept {
    return nativeCount < publicPages ? static_cast<std::uint32_t>(nativeCount) : publicPages;
}

constexpr bool accepts(std::uint64_t index, std::uint64_t nativeCount) noexcept {
    return index < count(nativeCount);
}
}
