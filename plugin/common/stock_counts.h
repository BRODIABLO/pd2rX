// core-ui: item counts the Compendium stash shows on gem, rune and material cells (plugin/compendium/README.md).
#pragma once
#include "stash_home.h"
#include <atomic>
namespace stock_counts {
struct Cell { const char* code; const char* group; int parts; };
inline constexpr Cell cells[]{
#include "stock_rows.inc"
};
inline constexpr int size=sizeof(cells)/sizeof(Cell);
static_assert(size==103);
inline std::atomic<int> counts[size]{};
inline std::atomic<int> capacity{};
// SlotDraw publishes only live counter units. Consume once after game UI
// so an absent counter on the next frame immediately means empty.
inline int take(int i) noexcept { return counts[i].exchange(0); }
inline bool accepts(int i,uint32_t cursor,int n) noexcept {
    return cursor && pd2::affinity::Normal(cursor)==pd2::affinity::Code(cells[i].code) && n<capacity.load();
}
inline void publish(uint32_t code,int n) noexcept {
    for(int i=0;i<size;++i) {
        if(pd2::affinity::Code(cells[i].code)!=pd2::affinity::Normal(code)) continue;
        counts[i].store(n);
        break;
    }
}
}
