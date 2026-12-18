// core-ui: samples the stash cell under the cursor for the Compendium stash (plugin/compendium/README.md).
const char* cursorCell=nullptr;
// Passive slot-5 comparison: time a physical button edge to the first frame
// that observes the cursor change. No inventory writes or widget dispatch.
void SampleStashCursor(bool maps,bool materials,bool gems,bool shared) noexcept {
    static bool ready=false,down=false;
    static uint32_t previous=0;
    static int64_t started=0;
    static const char* source=nullptr;
    static bool putting=false;
    const HWND window=GetActiveWindow();
    if(!g_stashOpen || g_pending || !window || window!=GetForegroundWindow() ||
       !D2RL::HasWidgetServiceField(g_widgets,D2RL::WidgetServiceGetWidgetScreenRectFieldEnd) ||
       !g_widgets->getWidgetScreenRect) {
        ready=false;
        source=nullptr;
        return;
    }
    const bool held=(GetKeyState(VK_LBUTTON)&0x8000)!=0;
    uint32_t current=0;
    const int slot=stash_affinity::MapCursorSlot(&current);
    if(slot<0 && !current) { ready=false; source=nullptr; return; }
    const auto now=map_slots::micros();
    if(ready && !down && held) {
        source=nullptr;
        POINT mouse{};
        if(!(GetKeyState(VK_CONTROL)&0x8000) && !(GetKeyState(VK_SHIFT)&0x8000) &&
           GetCursorPos(&mouse) && ScreenToClient(window,&mouse)) {
            const auto over=[&](WidgetHandle h) noexcept {
                D2RL::Widgets::ScreenRect r{};
                return h && g_widgets->getWidgetScreenRect(g_context,h,&r)==Result::Success &&
                    mouse.x>=r.x && mouse.y>=r.y && mouse.x<r.x+r.width && mouse.y<r.y+r.height;
            };
            for(const auto* panelName:{"PlayerInventoryExpansionLayout","PlayerInventoryOriginalLayout"}) {
                WidgetHandle panel{},grid{};
                if(g_widgets->findPanel(g_context,panelName,&panel)==Result::Success &&
                   g_widgets->findWidget(g_context,panel,"grid",&grid)==Result::Success && over(grid)) {
                    source="Inventory"; break;
                }
            }
            if(!source && (materials || gems || maps)) source=cursorCell;
            else if(!source && over(Find(g_grid))) source=shared?"Shared":"Personal";
            started=now;
            putting=previous!=0;
        }
    }
    if(source && (now-started>500000 || (!!previous!=!!current))) {
        if(now-started<=500000)
            plog::Info("Stash cursor %s %s: press to observed change %lld us",source,
                putting?"put":"take",static_cast<long long>(now-started));
        source=nullptr;
    }
    previous=current;
    down=held;
    ready=true;
}
