// core-ui: colours the Compendium gem, rune and material cells by stock (plugin/compendium/README.md).
// Preview geometry is generated from the final bank, including its origin.
struct CursorArt { Named image; int x,y,width,height; };
static CursorArt cursorArt[]{
#include "cursor_rows.inc"
};
static_assert(std::size(cursorArt)==map_slots::last+stock_counts::size);
static Named nativeShades[]{{"RXNativeShade"},{"RXNativeShadeTall"}};
static int nativeShown=0;
static int nativePending=-1;
static int shaded=0;

void ResetPreviews() noexcept {
    for(auto& icon:cursorArt) Show(icon.image,false);
    for(auto& shade:nativeShades) Show(shade,false);
    nativeShown=shaded=0;
    nativePending=-1;
}

void ShadeSource(int id) noexcept {
    if(shaded==id) return;
    if(shaded) Show(nativeShades[cursorArt[shaded-1].height==196],false);
    shaded=0;
    if(!id) return;
    const auto& icon=cursorArt[id-1];
    auto& shade=nativeShades[icon.height==196];
    const D2RL::Widgets::Rect local{icon.x,icon.y,icon.width,icon.height};
    const auto h=Find(shade);
    if(h && g_widgets->setWidgetRect(g_context,h,&local)==Result::Success) {
        Show(shade,true);
        shaded=id;
    }
}

void MovePreview(int& shown,int id,const POINT& point,const D2RL::Widgets::ScreenRect& cell) noexcept {
    if(id && cell.width>0 && cell.height>0 &&
       D2RL::HasWidgetServiceField(g_widgets,D2RL::WidgetServiceSetWidgetRectFieldEnd) && g_widgets->setWidgetRect) {
        auto& icon=cursorArt[id-1];
        const D2RL::Widgets::Rect local{
            icon.x+road_feedback::offset(float(point.x)-cell.x,cell.width,icon.width),
            icon.y+road_feedback::offset(float(point.y)-cell.y,cell.height,icon.height),
            icon.width,icon.height};
        const auto h=Find(icon.image);
        if(!h || g_widgets->setWidgetRect(g_context,h,&local)!=Result::Success) id=0;
    } else id=0;
    if(shown==id) return;
    if(shown) Show(cursorArt[shown-1].image,false);
    if(id) Show(cursorArt[id-1].image,true);
    shown=id;
}

// UI thread. The count of every cell of the season the stash shows, from the SDK's Advanced Stash entries (BRODIABLO/Diablo#1596).
void ReadStock(int (&stock)[stock_counts::size]) noexcept {
    namespace inv=D2RL::Inventory;
    static const D2RL::InventoryService* inventory{};
    static const D2RL::UnitService* units{};
    static uint32_t classes[stock_counts::size]{};
    static int ready=-1;
    if(ready<0) {
        namespace dt=D2RL::DataTables;
        const D2RL::DataTableService* tables{};
        ready=Query(inventory,D2RL::HasInventoryServiceField,D2RL::InventoryServiceAdvancedStashFieldEnd) &&
              Query(units,D2RL::HasUnitServiceField,D2RL::UnitServiceGetLocalPlayerFieldEnd) &&
              Query(tables,D2RL::HasDataTableServiceField,D2RL::DataTableServiceRequiredSize);
        for(int i=0;ready && i<stock_counts::size;++i) {
            dt::RowView row{.structSize=dt::RowViewSize};
            ready=tables->findRowByCode(g_context,dt::Bank::Rotw,dt::TableId::Items,pd2::affinity::Code(stock_counts::cells[i].code),&row)==dt::Result::Success;
            classes[i]=row.rowIndex;
        }
        plog::Info("stash tabs: gem, rune and material cell colours %s",ready?"read the Advanced Stash":"off (a service or item row is missing)");
    }
    D2RL::UnitHandle player=D2RL::InvalidUnitHandle;
    if(!ready || units->getLocalPlayer(g_context,&player)!=D2RL::Units::Result::Success) return;
    static Named season{"ShowPreviousLadderSeasonToggle"};
    bool previous=false;
    stock_counts::previousSeason=D2RL::HasWidgetServiceField(g_widgets,D2RL::WidgetServiceGetToggleStateFieldEnd) && Find(season) &&
        g_widgets->getToggleState(g_context,Find(season),&previous)==Result::Success && previous;
    struct Out { int* stock; const uint32_t* classes; } out{stock,classes};
    inventory->forEachAdvancedStashEntry(g_context,player,[](const D2RL::PluginContext*,const inv::AdvancedStashEntry* entry,void* data) noexcept {
        auto& to=*static_cast<Out*>(data);
        if(!stock_counts::shown(entry->flags & inv::AdvancedStashPreviousSeason,stock_counts::previousSeason)) return inv::IterationAction::Continue;
        for(int i=0;i<stock_counts::size;++i) if(to.classes[i]==entry->classId) to.stock[i]=static_cast<int>(entry->count);
        return inv::IterationAction::Continue;
    },&out,nullptr);
}

// Color layers sit below the native widget. The temporary shade and cursor sit above.
// Native widgets own the click. Only acknowledge an unchanged pre-press
// cursor and count. A native move may already have finished at either sample.
void StockInput(const D2RL::PluginContext*,void*) noexcept;
bool stockQueued=false;
void StockColors(bool gems,bool materials,bool early=false) noexcept {
    using namespace stock_counts;
    auto& pending=nativePending;
    static int before[stock_counts::size]{};
    static int64_t started{};
    static uint32_t priorCursor{};
    static int priorHeld=-1;
    static bool wasActive=false,wasDown=false,wasGems=false,wasMaterials=false;
    if(!gems && !materials && !wasActive) return;
    wasActive=gems || materials;
    static Named art[3]{{"advancedstash_gemsCells"},{"advancedstash_runesCells"},{"advancedstash_materialsCells"}};
    static Named groups[3]{{"advancedstash_gems"},{"advancedstash_runes"},{"advancedstash_materials"}};
    static int previous[stock_counts::size]{};
    static WidgetHandle lastPanel{};
    const bool reset=lastPanel!=g_panel || gems!=wasGems || materials!=wasMaterials;
    wasGems=gems;
    wasMaterials=materials;
    if(!early && wasActive && !stockQueued) {
        const D2RL::ThreadService* threads{};
        if(g_context->QueryService(&threads)==D2RL::ServiceQueryResult::Success && threads &&
           D2RL::HasThreadServiceField(threads,D2RL::ThreadServiceRequiredSize) && threads->runOnUiThread)
            stockQueued=threads->runOnUiThread(g_context,StockInput,nullptr)==D2RL::Threads::Result::Success;
    }
    lastPanel=g_panel;
    uint32_t cursor{},runtime{};
    const int held=wasActive ? stash_affinity::MapCursorSlot(&runtime,&cursor) : 0;
    POINT point{};
    HWND window=GetActiveWindow();
    const bool tracking=wasActive && window && window==GetForegroundWindow() &&
        GetCursorPos(&point) && ScreenToClient(window,&point) &&
        D2RL::HasWidgetServiceField(g_widgets,D2RL::WidgetServiceGetWidgetScreenRectFieldEnd) &&
        g_widgets->getWidgetScreenRect;
    const bool down=(GetKeyState(VK_LBUTTON)&0x8000)!=0;
    const bool edge=down && !wasDown;
    wasDown=down;
    static Named catalogue{"CollectionBody"};
    D2RL::Widgets::State state{};
    WidgetHandle pause{};
    const bool allowed=tracking && !reset && !g_pending && g_hasWidgetState &&
        !(GetKeyState(VK_CONTROL)&0x8000) && !(GetKeyState(VK_SHIFT)&0x8000) &&
        !(GetKeyState(VK_MENU)&0x8000) && !(GetKeyState(VK_RBUTTON)&0x8000) &&
        !(g_widgets->findPanel(g_context,"PauseLayout",&pause)==Result::Success && pause &&
          g_widgets->getWidgetState(g_context,pause,&state)==Result::Success && state.visible) &&
        Find(catalogue) && g_widgets->getWidgetState(g_context,Find(catalogue),&state)==Result::Success && !state.visible;
    const bool unchanged=runtime==priorCursor && held==priorHeld;
    const auto now=map_slots::micros();
    if(!allowed || edge || !unchanged || now-started>80000) pending=-1;
    const bool press=allowed && edge && unchanged;
    priorCursor=runtime;
    priorHeld=held;
    int preview=0;
    D2RL::Widgets::ScreenRect cell{};
    int stock[stock_counts::size]{};
    if(!early && (gems || materials)) ReadStock(stock);
    for(int i=0;i<stock_counts::size;++i) {
        const auto& c=cells[i];
        const int group=!std::strcmp(c.group,groups[2].name)?2:!std::strcmp(c.group,groups[1].name)?1:0;
        const bool visible=group==2?materials:gems;
        const int n=early ? before[i] : stock[i];
        const bool same=n==before[i];
        before[i]=n;
        if(early && !press && pending!=i) continue;
        WidgetHandle slot{};
        D2RL::Widgets::ScreenRect r{};
        const bool measured=visible && tracking &&
            g_widgets->findWidget(g_context,Find(groups[group]),c.code,&slot)==Result::Success &&
            g_widgets->getWidgetScreenRect(g_context,slot,&r)==Result::Success;
        const bool over=measured && point.x>=r.x && point.x<r.x+r.width && point.y>=r.y && point.y<r.y+r.height;
        if(over && !early) cursorCell=group==2?"Materials":group==1?"Runes":"Gems";
        const bool fits=stock_counts::accepts(i,cursor,n);
        if(press && same && over && ((!held && n>0) || (runtime && fits)) &&
           g_widgets->getWidgetState(g_context,slot,&state)==Result::Success && state.visible && state.enabled) {
            pending=i;
            started=now;
        }
        auto tint=map_slots::tint(visible,n,over,held,fits);
        if(pending==i) {
            if(!same || !measured || (held && !fits)) pending=-1;
            else {
                tint=n>1 || (held && n>0) ? map_slots::Stored : held ? map_slots::Valid : map_slots::None;
                if(!held) {
                    preview=map_slots::last+1+i;
                    cell=r;
                }
            }
        }
        const int next=tint==map_slots::Stored?1:tint==map_slots::Valid?2:tint==map_slots::Invalid?3:0;
        if(!reset && next==previous[i]) continue;
        const char* names[]{"","Blue","Green","Red"};
        bool applied=true;
        for(int part=0;part<c.parts;++part) for(int k=1;k<=3;++k) {
            char name[32]{};
            std::snprintf(name,sizeof name,"RX%s%d%s",names[k],part,c.code);
            WidgetHandle image{};
            if(g_widgets->findWidget(g_context,Find(art[group]),name,&image)!=Result::Success ||
               g_widgets->setWidgetVisible(g_context,image,next==k)!=Result::Success) applied=false;
        }
        if(applied) previous[i]=next;
    }
    MovePreview(nativeShown,preview,point,cell);
    ShadeSource(nativeShown && pending>=0 && before[pending]==1 ? nativeShown : 0);
}

void StockInput(const D2RL::PluginContext*,void*) noexcept {
    stockQueued=false;
    if(!g_inGame.load() || g_reset.load() || !g_stashOpen || g_pending || g_legacyLayout || !g_hasWidgetState) return;
    static Named gem{"advancedstash_gemsCells"},material{"advancedstash_materialsCells"};
    const auto visible=[](Named& layer) {
        D2RL::Widgets::State state{};
        return Find(layer) && g_widgets->getWidgetState(g_context,Find(layer),&state)==Result::Success && state.visible;
    };
    StockColors(visible(gem),visible(material),true);
}
