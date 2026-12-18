#pragma once

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>

namespace grail {
inline constexpr uint32_t runewordQuality = 0;
inline constexpr uint32_t setQuality = 5;
inline constexpr uint32_t uniqueQuality = 7;
inline constexpr int category(uint32_t quality) noexcept {
    switch(quality) {
        case uniqueQuality: return 0;
        case setQuality: return 1;
        case runewordQuality: return 2;
        default: return -1;
    }
}

inline constexpr int recordLimit=65536;
struct RecordBits {
    std::array<uint64_t,recordLimit/64> words{};

    bool contains(int key) const noexcept {
        return key>=0 && key<recordLimit && (words[key/64]&(uint64_t{1}<<(key%64)));
    }
    void insert(int key) noexcept {
        if(key>=0 && key<recordLimit) words[key/64]|=uint64_t{1}<<(key%64);
    }
    void clear() noexcept { words={}; }
    bool empty() const noexcept {
        for(auto word:words) if(word) return false;
        return true;
    }
    size_t count() const noexcept {
        size_t result=0;
        for(auto word:words) result+=static_cast<size_t>(std::popcount(word));
        return result;
    }
};

// Shared by the Core Events export and the Compendium UI. The payload owns
// only fixed-width words and carries no allocator state across DLLs.
using DiscoverySnapshot=std::array<RecordBits,3>;
}
