// core-ui: the Maps tab's grid (BRODIABLO/Diablo#1709): the stored copies of the selected map, one stored item a cell, in
// the order and pages the player sees. A view only: it holds item IDs, never handles, and moves nothing. No engine types,
// so tests/map_grid_check.cpp builds it on the host.
#pragma once
#include "stash_home.h"
#include <algorithm>
#include <cstdint>

namespace map_grid {
constexpr int Columns=15, Rows=3, Cells=Columns*Rows;
// A tier's storage page, and the Maps page cells Legacy graphics shows its selected base in
constexpr int MaxEntries=pd2::affinity::PageWidth*pd2::affinity::PageWidth+pd2::affinity::MapViewCells;

// In grid order. Corrupted wins over the quality, as its frame does.
enum class Kind : uint8_t { White, Corrupted, Rare, Magic, Unique };

// quality: D2RL::Items::Quality's values (D2R's own: 4 magic, 5 set, 6 rare, 7 unique, 8 crafted)
constexpr Kind kindOf(uint32_t quality,bool corrupted) noexcept {
    if(corrupted) return Kind::Corrupted;
    switch(quality) {
    case 4: return Kind::Magic;
    case 5: case 7: return Kind::Unique;
    case 6: case 8: return Kind::Rare;
    default: return Kind::White;
    }
}

struct Entry {
    uint32_t item{};  // runtime ID
    int32_t units{};
    int32_t place{};  // map_slots::withdrawalOrder: a stored item's own cell, so the order never ties
    Kind kind{};
    bool identified{};
};

struct List {
    Entry entry[MaxEntries]{};
    int count{};

    bool add(const Entry& e) noexcept {
        if(!e.item || count>=MaxEntries) return false;
        entry[count++]=e;
        return true;
    }
    void sort() noexcept {
        std::sort(entry,entry+count,[](const Entry& a,const Entry& b) {
            return a.kind!=b.kind ? a.kind<b.kind : a.place<b.place;
        });
    }
    int pages() const noexcept { return count<=Cells ? 1 : (count+Cells-1)/Cells; }
    // The page to show when the one on show is gone (its last map was taken)
    int page(int wanted) const noexcept { return std::clamp(wanted,0,pages()-1); }
    const Entry* at(int page,int cell) const noexcept {
        if(page<0 || cell<0 || cell>=Cells) return nullptr;
        const int i=page*Cells+cell;
        return i<count ? entry+i : nullptr;
    }
};

// What the Maps tab shows, UI thread only. Each tier remembers its selected map (a map_slots id): the first of its row
// until the player picks one.
struct View {
    int selected[pd2::affinity::Tiers]{13,8,18,30,33};
    List list{};     // the selected map's copies as last drawn: a click acts on these IDs, checked again when the item moves
    int page{};
    int turned{};    // pages turned since the last drawing: `page` stays the drawn one until the next
    bool open{};     // the grid is on show
    int hover{-1};   // the cell under the pointer
    float x{},y{},width{},height{};  // that cell in screen pixels

    void close() noexcept { open=false; hover=-1; turned=0; list.count=0; }
    // Another map: no cell names one until it is drawn
    void reset() noexcept { page=turned=0; list.count=0; }
    void settle() noexcept { page=list.page(page+turned); turned=0; }
    // cell: 0 to Cells-1 on the page on show
    const Entry* at(int cell) const noexcept { return open ? list.at(list.page(page),cell) : nullptr; }
    const Entry* hovered() const noexcept { return at(hover); }
};
inline View view;

// The map a mouse button went down on, with any modifier. Ctrl+click reaches the grid as a button message at release, when
// the grid may have moved on: the message then names this map. One more frame after the release keeps it, as
// map_slots::Gesture does for a message that comes late.
struct Press {
    int cell{-1};
    uint32_t item{};
    bool down{};

    void sample(bool held,bool frame,int over,uint32_t drawn) noexcept {
        if(held) {
            if(down) return;
            down=true;
            cell=over;
            item=drawn;
        } else if(frame) {
            if(!down) cell=-1;
            down=false;
        }
    }
    // The map a message for `at` names, once: the pressed one, else (a controller, a click between two samples) the drawn one
    uint32_t take(int at,uint32_t drawn) noexcept {
        if(at<0 || at!=cell) return drawn;
        cell=-1;
        return item;
    }
};
inline Press pressed;

// A click on a cell. Put: the held map goes into its own grid, wherever it is dropped.
enum class Act : uint8_t { None, Take, Put };
constexpr Act act(bool filled,int held,int selected,bool accepts) noexcept {
    if(held) return held==selected && accepts ? Act::Put : Act::None;
    return filled ? Act::Take : Act::None;
}
}
