// core-ui: which Shared stash pages are public, around the reserved Maps and Bossing pages (plugin/compendium/README.md).
#pragma once
#include <cstdint>

// Storage indices are the stash's own zero-based Shared pages. Public ordinals number only the pages a player pages
// through: storage 0-14, then storage 22 onward, so the reserved pages 15-21 (Maps, map storage, Bossing) sit in a gap
// the Shared arrows, Stash Page Grid's paging and its search never show. Labels are ordinal + 1.
// Core checks the gap against stash_home.h's reserved pages; Stash Page Grid carries a copy of this header.
namespace pd2rx_shared {
inline constexpr std::uint32_t publicPages = 15;    // storage pages before the reserved ones
inline constexpr std::uint32_t reservedPages = 7;   // storage 15-21
inline constexpr std::uint32_t resumePage = publicPages + reservedPages;  // the first public storage page after them
inline constexpr std::uint32_t maxNativePages = 1000;  // D2RLoader: 5 stock + at most 995 added Shared tabs

// Public pages in a stash of `nativeCount` storage pages
constexpr std::uint32_t count(std::uint64_t nativeCount) noexcept {
    if (nativeCount > maxNativePages) nativeCount = maxNativePages;
    return nativeCount <= publicPages ? static_cast<std::uint32_t>(nativeCount)
         : nativeCount <= resumePage  ? publicPages
                                      : static_cast<std::uint32_t>(nativeCount) - reservedPages;
}

// A storage index a player may page to
constexpr bool accepts(std::uint64_t index, std::uint64_t nativeCount) noexcept {
    return index < nativeCount && index < maxNativePages && (index < publicPages || index >= resumePage);
}

constexpr std::uint64_t storageOf(std::uint64_t ordinal) noexcept {
    return ordinal < publicPages ? ordinal : ordinal + reservedPages;
}

// The public ordinal of a public storage index; a reserved index maps to the last page before the gap
constexpr std::uint64_t ordinalOf(std::uint64_t index) noexcept {
    return index < publicPages ? index : index < resumePage ? publicPages - 1 : index - reservedPages;
}

constexpr bool CheckTotal(std::uint64_t total) noexcept {
    std::uint32_t seen = 0;
    for (std::uint64_t i = 0; i < total; ++i) {
        if (!accepts(i, total)) continue;
        if (ordinalOf(i) != seen || storageOf(seen) != i) return false;
        ++seen;
    }
    return seen == count(total);
}
constexpr bool SelfCheck() noexcept {
    for (std::uint64_t total = 0; total <= 64; ++total) {
        if (!CheckTotal(total)) return false;
    }
    return CheckTotal(998) && CheckTotal(1000) && count(15) == 15 && count(22) == 15 && count(23) == 16 &&
           count(998) == 991 && count(1000) == 993;
}
static_assert(SelfCheck());
}
