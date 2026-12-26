// core-ui: draws the Compendium map slots (plugin/compendium/README.md).
// The root callback samples only visible cells. The normal frame is
// still responsible for resetting layers and consuming completion signals.
void SlotInput(const D2RL::PluginContext*,void*) noexcept;
bool slotQueued=false;
int customShown=0;
#include "map_grid_ui.inc"

// A boss entry item's slot names it and its difficulty tier, which the slot's art does not show (BRODIABLO/Diablo#1711).
// False: the stored item or a string is not readable yet
bool BossTip(int id,WidgetHandle slot) noexcept {
    static const D2RL::LocalizationService* strings{};
    const int tier=stash_affinity::StoredTier(id);
    const uint32_t code=map_slots::code(id);
    char key[16]{},name[160]{},label[64]{},text[240]{};
    std::snprintf(key,sizeof key,"d2r:%.4s",reinterpret_cast<const char*>(&code));
    if(tier<0 || (!strings && g_context->QueryService(&strings)!=D2RL::ServiceQueryResult::Success) ||
       !D2RL::HasLocalizationServiceField(strings,D2RL::LocalizationServiceRequiredSize) ||
       strings->getStringByKey(g_context,key,name,sizeof name,nullptr)!=D2RL::Localization::Result::Success ||
       strings->getStringByKey(g_context,"d2r:MapTier",label,sizeof label,nullptr)!=D2RL::Localization::Result::Success) return false;
    std::snprintf(text,sizeof text,"%s - %s %d",name,label,tier);
    return g_widgets->setTooltipText(g_context,slot,text)==Result::Success;
}

void DrawMapSlots(bool maps,bool materials,bool early=false,bool inputOnly=false) noexcept {
    using namespace map_slots;
    static Named marker{"RXMapTitle"};
    static Named catalogue{"CollectionBody"};

    if(!inputOnly) stash_affinity::TickGuestSlot();
    const bool down=(GetKeyState(VK_LBUTTON)&0x8000)!=0;
    const bool edge=inputOnly ? road_feedback::leading(down,gesture) : !early && gesture.sample(down);
    if(g_legacyLayout || !Find(marker)) {
        MovePreview(customShown,0,{},{});
        map_grid::view.close();
        if(activeTier.exchange(-1)>=0 && g_view==View::None) stash_affinity::SetTabOpen(false);
        return;
    }
    const bool hide=(maps || materials) && g_stashOpen;
    D2RL::Widgets::State state{};
    const bool covered=g_hasWidgetState && Find(catalogue) &&
        g_widgets->getWidgetState(g_context,Find(catalogue),&state)==Result::Success && state.visible;
    const bool active=hide && !g_pending && !covered;
    const int tier=active ? (materials ? materialsView : g_tier) : -1;
    if(inputOnly && ((!edge && !customShown) || tier<0 || activeTier.load()!=tier || !g_hasWidgetState)) return;
    const int previous=activeTier.exchange(tier);
    if(previous!=tier) {
        stash_affinity::SetTabOpen(active,viewPage(tier));
        reconcile.store(true);
    }
    // The bank can re-show children on first open and after a tab switch.
    // Enforce visibility even if Maps has never been selected.
    static bool opened=false;
    static int lastTab=-1;
    const bool reset=!mapSlotsDrawn || opened!=g_stashOpen || lastTab!=int(g_tab) || previous!=tier ||
        !g_hasWidgetState || g_widgets->getWidgetState(g_context,Find(marker),&state)!=Result::Success ||
        state.visible!=(active && maps);
    if(inputOnly && reset) return;
    mapSlotsDrawn=true;
    opened=g_stashOpen;
    lastTab=int(g_tab);
    if(reset) {
        ResetPreviews();
        customShown=0;
    } else if(!active) MovePreview(customShown,0,{},{});
    if(!(active && maps)) DrawMapGrid(false,reset,nullptr,{.inputOnly=inputOnly});
    if(!reset && !active) return;
    if(!early && active && !slotQueued) {
        const D2RL::ThreadService* threads{};
        if(g_context->QueryService(&threads)==D2RL::ServiceQueryResult::Success && threads &&
           D2RL::HasThreadServiceField(threads,D2RL::ThreadServiceRequiredSize) && threads->runOnUiThread)
            slotQueued=threads->runOnUiThread(g_context,SlotInput,nullptr)==D2RL::Threads::Result::Success;
    }
    if(!inputOnly) Show(marker,active && maps);
    static Named slots[last+1]{}, labels[last+1]{}, ghost[last+1]{}, art[last+1]{};
    static Named drops[last+1]{};
    static Named shades[last+1][TintCount]{};
    static char names[last+1][5+TintCount][32]{};
    static constexpr const char* states[]{"Stored","Preview","Valid","Invalid","InvalidPreview"};
    uint32_t runtime=0;
    const int held=active ? stash_affinity::MapCursorSlot(&runtime) : -1;
    POINT mouse{};
    HWND window=GetActiveWindow();
    const bool tracking=active && window && window==GetForegroundWindow() &&
        GetCursorPos(&mouse) && ScreenToClient(window,&mouse) &&
        D2RL::HasWidgetServiceField(g_widgets,D2RL::WidgetServiceGetWidgetScreenRectFieldEnd) &&
        g_widgets->getWidgetScreenRect;
    WidgetHandle pause{};
    const bool press=edge && tracking && !reset && !gesture.owner && g_hasWidgetState &&
        !(GetKeyState(VK_CONTROL)&0x8000) && !(GetKeyState(VK_SHIFT)&0x8000) &&
        !(GetKeyState(VK_MENU)&0x8000) && !(GetKeyState(VK_RBUTTON)&0x8000) &&
        !(g_widgets->findPanel(g_context,"PauseLayout",&pause)==Result::Success && pause &&
          g_widgets->getWidgetState(g_context,pause,&state)==Result::Success && state.visible);
    auto done=completedAt.load();
    static int lastFlags[last+1]{},lastColor[last+1]{};
    static int printed[last+1]{};
    static bool tipped[last+1]{};
    int previewId=0;
    D2RL::Widgets::ScreenRect previewRect{};
    for(int id=1;id<=last;++id) {
        if(inputOnly && (!available(id,tier) || (!edge && id!=customShown))) continue;
        if(!slots[id].name) {
            std::snprintf(names[id][0],32,"RXMapSlot%d",id);
            std::snprintf(names[id][1],32,"RXMapCount%d",id);
            slots[id].name=names[id][0];
            labels[id].name=names[id][1];
            std::snprintf(names[id][2],32,"RXMapGhost%d",id);
            std::snprintf(names[id][3],32,"RXMapArt%d",id);
            ghost[id].name=names[id][2];
            art[id].name=names[id][3];
            std::snprintf(names[id][4],32,"RXMapDrop%d",id);
            drops[id].name=names[id][4];
            for(int k=0;k<TintCount;++k) {
                std::snprintf(names[id][5+k],32,"RXMap%s%d",states[k],id);
                shades[id][k].name=names[id][5+k];
            }
        }
        const int n=total[id].load();
        const bool visible=active && available(id,tier) && (id!=legacyBones || n>0);
        if(!visible && !reset && id!=legacyBones) continue;
        const bool accepts=held==id && runtime && acceptedCursor.load()==runtime && n>=0 && n<cap(id);
        const bool drop=visible && dropTarget(id,n,held);
        // The map row selects: a button of it answers an empty hand even when nothing is stored.
        const bool row=id<=40;
        const bool enabled=visible && (row && !held ? true : selectable(id,n,held) && (!held || (held==id && n<cap(id))));
        const int flags=int(visible) | (drop<<1) | (enabled<<2) | ((n>0)<<3) | ((n!=0)<<4);
        if(reset || flags!=lastFlags[id]) {
            lastFlags[id]=flags;
            ShowButton(drops[id],drop);
            if(auto h=Find(slots[id])) {
                g_widgets->setWidgetVisible(g_context,h,visible && !drop);
                g_widgets->setWidgetEnabled(g_context,h,enabled);
            }
            Show(art[id],visible);
            Show(labels[id],visible && n!=0);
            if(row && visible && reset && D2RL::HasWidgetServiceField(g_widgets,D2RL::WidgetServiceSetTooltipTextFieldEnd) &&
               g_widgets->setTooltipText && Find(slots[id])) g_widgets->setTooltipText(g_context,Find(slots[id]),MapName(id));
            tipped[id]=false;
        }
        if(bossEntry(id) && visible && n>0 && !tipped[id] && g_hasWidgetState &&
           D2RL::HasWidgetServiceField(g_widgets,D2RL::WidgetServiceSetTooltipTextFieldEnd) && g_widgets->setTooltipText &&
           Find(slots[id])) tipped[id]=BossTip(id,Find(slots[id]));
        D2RL::Widgets::ScreenRect rect{};
        const bool measured=tracking && visible && (held || n>0 || row) &&
            g_widgets->getWidgetScreenRect(g_context,Find(drop?drops[id]:slots[id]),&rect)==Result::Success;
        const bool over=measured &&
            mouse.x>=rect.x && mouse.x<rect.x+rect.width && mouse.y>=rect.y && mouse.y<rect.y+rect.height;
        if(over && !early) cursorCell=materials?"Bossing":"Maps";
        // The approved cursor identity must still match at commit. A widget
        // message remains the fallback for modifiers and unobserved edges.
        if(press && !gesture.owner && over && (drop || enabled)) {
            D2RL::Widgets::State button{};
            const auto h=Find(drop?drops[id]:slots[id]);
            if(h && g_widgets->getWidgetState(g_context,h,&button)==Result::Success &&
               directPress(press,over,button.visible,button.enabled,!held || accepts) &&
               (row && !held ? (SelectMap(id),true) : stash_affinity::QueueMapClick(held ? putOffset+id : id,runtime,true)))
            {
                gesture.owner=id;
                if(inputOnly) gesture.down=true;
            }
        }
        using road_feedback::Face;
        const auto pending=road_feedback::face(id,road_feedback::action,n,visible,
            busy.load() && !completedAt.load(),micros()-clickedAt.load());
        if(measured && road_feedback::follow(pending,road_feedback::action,held,pressPath.load())) {
            previewId=id;
            previewRect=rect;
        }
        const bool dim=pending==Face::Dim || (pending==Face::Normal && n<=0);
        const auto color=row && !(over && held) ? None : pending==Face::Dim ? (road_feedback::action==putOffset+id ? Valid : None) : pending==Face::Solid ? Stored :
            tint(visible,n,over,held,accepts);
        const auto preview=placeholderTint(color,dim?0:1);
        const int appearance=static_cast<int>(color)+8*dim;
        if(reset || appearance!=lastColor[id]) {
            for(int k=0;k<TintCount;++k) Show(shades[id][k],k==color || k==preview);
            Show(ghost[id],visible && dim && preview==None);
            if(pending!=Face::Normal)
                plog::Info("Slot %d pending %s: widget update %lld us (%s)",
                    id,road_feedback::action==putOffset+id?"put":"take",
                    static_cast<long long>(micros()-clickedAt.load()),inputOnly?"root":"frame");
            lastColor[id]=appearance;
        }
        if(reset || !visible || !n) printed[id]=0;
        if(visible && n!=0 && n!=printed[id] && Find(labels[id])) {
            char text[24]="?";
            if(n>0) std::snprintf(text,sizeof text,"%d",n);
            if(g_widgets->setText(g_context,Find(labels[id]),text)==Result::Success) printed[id]=n;
        }
    }
    if(maps && active && DrawMapGrid(true,reset,&slots[map_grid::view.selected[g_tier]],
           {.held=held,.runtime=runtime,.tracking=tracking,.press=press,.inputOnly=inputOnly,
            .down=down,.frame=!early,.mouse=mouse}) && !early) cursorCell="Maps";
    MovePreview(customShown,previewId,mouse,previewRect);
    if(!inputOnly && done && active && completedAt.compare_exchange_strong(done,0)) {
        const auto start=transferStart.load();
        const auto claim=claimedAt.load(), scan=scannedAt.load(); const int action=completedAction.load();
        plog::Info("Maps slot %d %s %s: queue %lld us, scan %lld us, move %lld us, UI %lld us (%s)",
            completedSlot.load(),action>putOffset?"put":action<0?"quick":"take",pressPath.load()?"press":"click",
            static_cast<long long>(claim-start),static_cast<long long>(scan-claim),
            static_cast<long long>(done-scan),static_cast<long long>(micros()-done),early?"root":"frame");
    }
}

void SlotInput(const D2RL::PluginContext*,void*) noexcept {
    slotQueued=false;
    const int tier=map_slots::activeTier.load();
    const bool materials=tier==map_slots::materialsView;
    if(!g_inGame.load() || g_reset.load() || !g_stashOpen || g_pending || g_legacyLayout ||
       tier<0 || (!materials && tier!=g_tier) || !g_hasWidgetState ||
       (!customShown && !road_feedback::leading((GetKeyState(VK_LBUTTON)&0x8000)!=0,map_slots::gesture))) return;
    static Named material{"advancedstash_materialsCells"};
    auto& layer=materials?material:g_background;
    D2RL::Widgets::State state{};
    if(Find(layer) && g_widgets->getWidgetState(g_context,Find(layer),&state)==Result::Success &&
       state.visible) DrawMapSlots(!materials,materials,true,true);
}
