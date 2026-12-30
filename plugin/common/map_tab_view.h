// core-ui: the Maps tab's contract with the Compendium DLL (BRODIABLO/Diablo#1709), which draws the stash tooltips. Read-only but
// for the selection. Every call and message is the UI thread's. No engine types, so tests/map_grid_check.cpp builds it.
//
// Hover: core-ui.dll exports RXCoreMapHover. It fills the highlighted map of the Maps tab's grid, as last drawn (the pad's
// focused cell in controller mode, else the cell under the pointer), and returns true; false: no stored map is highlighted
// (another tab, an empty cell, a map in hand) and only `size` and `item` (0) are written. The caller looks the item up by its runtime ID and draws nothing when it is gone.
// Select: dispatchUiAction PanelManager:OpenPanel:core-ui/StashMap_<code>, such as core-ui/StashMap_m13. It opens that
// map's tier and selects the map; it moves no item and does not open the Maps tab. An unknown code does nothing.
#pragma once
#include "map_grid.h"
#include "map_slots.h"
#include <cstdio>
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

// The pad on the Maps tab (BRODIABLO/Diablo#1710).
// Each tier's map row left to right, as both HD stash layouts place the RXMapSlot buttons (tools/tests/test_maps_tab.py)
inline constexpr uint8_t Rows[pd2::affinity::Tiers][10]={
    {13,6,4,23,24,1,16,20,26,3},
    {8,17,2,15,5,21,10,25,28,29},
    {18,9,7,12,11,22,14,27,19},
    {30,31,32},
    {33,34,35,36,37,38,39,40},
};
// The map one LB (by -1) or RB (+1) from `selected` in its tier's row, round from either end
constexpr int stepMap(int tier,int selected,int by) noexcept {
    if(tier<0 || tier>=pd2::affinity::Tiers) return selected;
    int count=0, at=0;
    for(;count<10 && Rows[tier][count];++count)
        if(Rows[tier][count]==selected) at=count;
    return Rows[tier][((at+by)%count+count)%count];
}
// A slot's two buttons, its own and the drop face of an empty one
struct SlotFace { bool drop, enabled; };
// pad: the game is in controller mode. There the slot's own button stays, enabled, on every tab that has slots: D2R's focus
// is lost with a button that hides or is disabled, so after a take or a put A would do nothing (BRODIABLO/Diablo#1834)
constexpr SlotFace slotFace(int id,int count,int held,bool visible,bool pad) noexcept {
    const bool row=id<=40;  // the map row selects: a button of it answers an empty hand even when nothing is stored
    return {visible && !pad && map_slots::dropTarget(id,count,held),
            visible && (pad || (row && !held ? true : map_slots::selectable(id,count,held) &&
                                 (!held || (held==id && count<map_slots::cap(id)))))};
}
// A held or repeated A is one press (BRODIABLO/Diablo#1834). down: each A the pad reports going down, not a repeat. take:
// true once for each; always true before the first one, so a missing input listener blocks nothing.
struct PadPress {
    unsigned downs{},taken{};
    void down() noexcept { ++downs; }
    bool take() noexcept {
        if(downs && taken==downs) return false;
        taken=downs;
        return true;
    }
};
// The last name of a focused widget's path
inline const char* leaf(const char* path) noexcept {
    const char* slash=std::strrchr(path,'/');
    return slash ? slash+1 : path;
}
// The number after `prefix` in `name`, and what follows it; 0 for another name
inline int numbered(const char* name,const char* prefix,const char** rest) noexcept {
    const size_t skip=std::strlen(prefix);
    if(std::strncmp(name,prefix,skip)) return 0;
    int n=0;
    for(name+=skip;*name>='0' && *name<='9' && n<1000;++name) n=n*10+(*name-'0');
    *rest=name;
    return n;
}
// "RXGridCell5" -> 4; -1 for anything but a grid cell
inline int focusedCell(const char* name) noexcept {
    const char* rest="";
    const int n=numbered(name,"RXGridCell",&rest);
    return n>=1 && n<=map_grid::Cells && !*rest ? n-1 : -1;
}
// The widget that takes the pad's focus when a tier, map or page change hid `name`; false: `name` is still on show.
// tier: the tier on show; selected: its selected map; pages: the grid's
inline bool refocus(const char* name,int tier,int selected,int pages,char (&out)[24]) noexcept {
    const char* rest="";
    if(const int map=numbered(name,"RXMapSlot",&rest); map>=1 && map<=40 && !*rest) {
        if(pd2::affinity::BaseOf(map_slots::code(map)).tier==tier) return false;
        std::snprintf(out,sizeof out,"RXMapSlot%d",selected);
        return true;
    }
    // The shown tier's button is pd2rTier<n>On, every other tier's pd2rTier<n>
    if(const int n=numbered(name,"pd2rTier",&rest); n>=1 && n<=pd2::affinity::Tiers) {
        const bool on=!std::strcmp(rest,"On");
        if((!on && *rest) || on==(n-1==tier)) return false;
        std::snprintf(out,sizeof out,"pd2rTier%d%s",n,on ? "" : "On");
        return true;
    }
    if(pages<=1 && (!std::strcmp(name,"RXGridPrev") || !std::strcmp(name,"RXGridNext"))) {
        std::snprintf(out,sizeof out,"RXGridCell1");
        return true;
    }
    return false;
}
}
