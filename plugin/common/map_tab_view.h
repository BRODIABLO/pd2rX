// core-ui: the Maps tab's contract with the Compendium DLL (BRODIABLO/Diablo#1709), which draws the stash tooltips. Read-only but
// for the selection. Every call and message is the UI thread's. No engine types, so tests/map_grid_check.cpp builds it.
//
// Hover: core-ui.dll exports RXCoreMapHover. It fills the map under the pointer in the Maps tab's grid, as last drawn, and
// returns true; false: no stored map is under the pointer (another tab, an empty cell, a map in hand) and only `size` and
// `item` (0) are written. The caller looks the item up by its runtime ID and draws nothing when it is gone.
// Select: dispatchUiAction PanelManager:OpenPanel:core-ui/StashMap_<code>, such as core-ui/StashMap_m13. It opens that
// map's tier and selects the map; it moves no item and does not open the Maps tab. An unknown code does nothing.
#pragma once
#include "map_grid.h"
#include "map_slots.h"
#include <cstring>

struct RXMapHover {
    uint32_t size;   // the caller's sizeof(RXMapHover)
    uint32_t item;   // runtime ID
    uint32_t code;   // the map's item code, as D2R stores it
    int32_t units;   // a white stack's count, else 1
    int32_t cell;    // 0-44 on the page on show, row by row
    float x,y,width,height;  // the cell in screen pixels
};
static_assert(sizeof(RXMapHover)==36);
using RXMapHoverFn=bool(__cdecl*)(RXMapHover*) noexcept;

namespace map_tab_view {
inline constexpr char HoverExport[]="RXCoreMapHover";
inline constexpr char SelectPrefix[]="Map_";  // after core-ui/Stash

inline bool hover(const map_grid::View& view,int tier,RXMapHover* out) noexcept {
    if(!out || out->size<sizeof(RXMapHover)) return false;
    out->item=0;
    const auto* entry=view.hovered();
    if(!entry || tier<0 || tier>=pd2::affinity::Tiers) return false;
    *out={sizeof(RXMapHover),entry->item,map_slots::code(view.selected[tier]),entry->units,view.hover,
          view.x,view.y,view.width,view.height};
    return true;
}
// "Map_m13" -> 13; 0 for anything but a map
inline int selectId(const char* command) noexcept {
    constexpr size_t skip=sizeof SelectPrefix-1;
    if(!command || std::strncmp(command,SelectPrefix,skip) || std::strlen(command)!=skip+3) return 0;
    const int id=map_slots::index(pd2::affinity::Code(command+skip));
    return id<=40 ? id : 0;
}
}
