// core-ui: click feedback for the Compendium map slots (plugin/compendium/README.md).
#pragma once
#include "map_slots.h"

// Shared Demon Road timing. A native widget can acknowledge input while the SDK waits
// for an authoritative update. Only the artwork moves. Inventory and cursor stay game-owned.
namespace road_feedback {
enum class Face { Normal, Dim, Solid };

constexpr Face face(int slot,int action,int count,bool visible,bool waiting,int64_t elapsed) noexcept {
    if(!map_slots::code(slot) || !visible || !waiting || elapsed<0 || elapsed>80000) return Face::Normal;
    if(action==slot && count>0) return count==1 ? Face::Dim : Face::Solid;
    if(action==slot+map_slots::putOffset && map_slots::fits(slot,count,1)) return count==0 ? Face::Dim : Face::Solid;
    return Face::Normal;
}

constexpr bool follow(Face pending,int action,int held,bool direct) noexcept {
    return direct && pending!=Face::Normal && action>0 && action<=map_slots::last && held==0;
}

constexpr int offset(float delta,float size,int extent=98) noexcept {
    return static_cast<int>(delta*float(extent)/size)-extent/2;
}

constexpr bool leading(bool down,const map_slots::Gesture& g) noexcept {
    return down && !g.down && !g.handled && !g.owner;
}
// Written and read only on the UI thread. The game thread publishes busy
// and completedAt and never receives a pointer to this presentation state.
inline int action{};
}
