// core-ui: item counts the Compendium stash shows on gem, rune and material cells (plugin/compendium/README.md).
#pragma once
#include "stash_home.h"
namespace stock_counts {
struct Cell { const char* code; const char* group; int parts; };
inline constexpr Cell cells[]{
#include "stock_rows.inc"
};
inline constexpr int size=sizeof(cells)/sizeof(Cell);
static_assert(size==103);
inline int capacity=0;  // UI thread: a cell's limit, from its Advanced Stash entry
inline bool accepts(int i,uint32_t cursor,int n) noexcept {
    return cursor && pd2::affinity::Normal(cursor)==pd2::affinity::Code(cells[i].code) && n<capacity;
}
}
