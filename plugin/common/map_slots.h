// core-ui: the Compendium map slots: ids, pages and click state (plugin/compendium/README.md).
#pragma once
#include "stash_home.h"
#include <atomic>
#include <chrono>
namespace stash_affinity {
int MapCursorSlot(uint32_t* runtime=nullptr,uint32_t* code=nullptr) noexcept;
// item: the stored map to take, by runtime ID; 0 takes the slot's first one.
bool QueueMapClick(int action,uint32_t runtime,bool press=false,bool modified=false,uint32_t item=0) noexcept;
// UI thread, once a frame: a TCP/IP guest's quick take of one map waits here for that map to reach the cursor.
void TickGuestSlot() noexcept;
}
namespace stash_tabs { void PresentMapMove() noexcept; }
namespace hotkeys { void MapSound(int id) noexcept; }

namespace map_slots {
namespace a=pd2::affinity;
constexpr int lastMap=40+a::CurrencyCells;
constexpr int lastBoss=lastMap+int(std::size(a::Bossing));
inline constexpr const char* miscSingles[]{"lsvl","llmr"};
constexpr int last=lastBoss+int(std::size(miscSingles));
constexpr bool tall(int id) { return id>lastBoss && id<=last; }
constexpr int materialsView=a::Tiers;
static_assert(lastBoss==78 && last==80);
static_assert(lastMap==64 && a::CurrencyCell(23).x==9 && a::CurrencyCell(23).y==9);
constexpr uint32_t code(int id) {
    if(id<1 || id>last) return 0;
    if(tall(id)) return a::Code(miscSingles[id-lastBoss-1]);
    if(id>lastMap) return a::Code(a::Bossing[id-lastMap-1]);
    if(id>40) return a::Code(a::MapMaterials[id-41]);
    return a::Code("m00")+((id/10)<<8)+((id%10)<<16);
}
constexpr int index(uint32_t raw) {
    const auto item=a::Normal(raw);
    if((item&255)=='m') {
        int i=(int((item>>8)&255)-48)*10+int((item>>16)&255)-48;
        if(i>=1 && i<=40 && code(i)==item) return i;
    }
    const int currency=a::IndexIn(a::MapMaterials,item);
    if(currency>=0) return currency+41;
    const int single=a::IndexIn(miscSingles,item);
    if(single>=0) return lastBoss+1+single;
    const int boss=a::IndexIn(a::Bossing,item);
    return boss<0 ? 0 : boss+lastMap+1;
}
static_assert([] {  // every slot id answers its own item code, so no code opens a neighbour's slot (#1712)
    for(int id=1;id<=last;++id) if(index(code(id))!=id) return false;
    return true;
}());
static_assert(code(64)==a::Code("ivew") && code(63)==a::Code("std") && code(65)==a::Code("ubtm"));
constexpr int legacyBones=index(a::Code("rtmf"));
static_assert(legacyBones==73);
constexpr bool belongs(int id,uint32_t page,int x,int y) {
    if(!code(id) || x<0 || y<0 || x>=10 || y>=10) return false;
    const auto home=a::HomeOf(code(id));
    if(id<=40) return page==home.page || (page==a::MapsPage && a::InMapView(x,y));
    return page==home.page && x==home.column && y==home.row;
}
constexpr int withdrawalOrder(uint32_t page,int x,int y) {
    return int(page)*100+y*10+x;
}
constexpr bool individual(int id) {
    return (id>=33 && id<=40) || (id>lastMap && !a::Stacks(code(id)));
}
constexpr uint32_t viewPage(int tier) {
    return tier==materialsView ? a::BossingPage : tier>=0 && tier<materialsView ? a::MapsPage : 0;
}
constexpr int units(int id,int quantity) {
    return individual(id) ? 1 : quantity;
}
constexpr int stackCap(int id) { return individual(id) ? 1 : id<=40 ? 50 : 255; }
// A map base has no limit but its tier's storage page (BRODIABLO/Diablo#1709).
constexpr int cap(int id) { return id<=40 ? a::PageWidth*a::PageWidth*stackCap(id) : stackCap(id); }
constexpr bool fits(int id,int stored,int incoming) {
    return id!=legacyBones && code(id) && stored>=0 && incoming>0 && incoming<=cap(id)-stored;
}
constexpr bool available(int id,int tier) {
    if(tier==materialsView) return id>lastMap && code(id);
    return tier>=0 && tier<materialsView && id<=lastMap && code(id) && (id>40 || a::BaseOf(code(id)).tier==tier);
}
inline std::atomic<int> total[last+1]{};
inline std::atomic<int> request{};
inline std::atomic<bool> busy{},reconcile{};
inline std::atomic<uint32_t> acceptedCursor{},clickCursor{},clickItem{};
inline std::atomic<int64_t> clickedAt{},completedAt{},transferStart{};
inline std::atomic<int> completedSlot{},completedAction{};
inline std::atomic<int64_t> claimedAt{},scannedAt{};
inline std::atomic<bool> pressPath{},modifiedPickup{};
inline std::atomic<uint32_t> nativeAsk{};  // the sequence of the local click whose move is a native one
// UI thread only. An accepted button press owns its subsequent release,
// even if the original widget has changed from Drop to Take or vice versa.
struct Gesture {
    bool down{},handled{},released{};
    int owner{};
    bool sample(bool held) noexcept {
        const bool edge=held && !down && !handled;
        // Some native clicks arrive just after the first up sample. Keep the
        // released slot through that frame, but never across a fresh press.
        if(released) { owner=0; released=false; }
        if(!held) {
            released=down && owner!=0;
            if(!released) owner=0;
            handled=false;
        }
        down=held;
        return edge;
    }
    bool message(int id,bool held) noexcept {
        if(held) {
            if(released) { owner=0; released=false; }
            handled=true;
        }
        return owner==id;
    }
};
inline Gesture gesture;
// Keyboard focus belongs to controller navigation. A mouse press targets
// the live, visible button under the pointer, including an empty drop face.
constexpr bool directPress(bool press,bool over,bool visible,bool enabled,bool eligible) {
    return press && over && visible && enabled && eligible;
}
inline int64_t micros() noexcept {
    return std::chrono::duration_cast<std::chrono::microseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
}
enum Tint { None=-1,Stored,Preview,Valid,Invalid,InvalidPreview,TintCount };
constexpr Tint placeholderTint(Tint color,int count) {
    if(count>0) return None;
    return color==Invalid ? InvalidPreview : color==Valid ? Preview : None;
}
constexpr Tint tint(bool visible,int count,bool over,int held,bool accepts) {
    if(!visible) return None;
    if(over && held!=0) return accepts ? Valid : Invalid;
    if(count<=0) return None;
    return over ? Valid : Stored;
}
inline std::atomic<int> activeTier{-1};
constexpr bool dropTarget(int id,int count,int held) {
    return id!=legacyBones && count==0 && held==id && code(id);
}
constexpr bool selectable(int id,int count,int held) {
    return count>0 && (held==0 || (id!=legacyBones && held==id));
}
constexpr int putOffset=100;
// A tall item's take to the cursor or put from it. A quick take (negative) does not use the cursor.
constexpr bool nativeHand(int action) { return tall(action>putOffset ? action-putOffset : action); }
inline void clear() noexcept {
    request.store(0);
    busy.store(false);
    nativeAsk.store(0);
    clickCursor.store(0);
    clickItem.store(0);
    reconcile.store(true);
    acceptedCursor.store(0);
    completedAt.store(0);
    completedSlot.store(0);
    for(auto& n:total) n.store(0);
}
}
