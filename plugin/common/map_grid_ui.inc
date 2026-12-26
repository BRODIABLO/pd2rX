// core-ui: draws the Maps tab's selected map and its grid (BRODIABLO/Diablo#1709). Included by map_ui.inc, UI thread only.
// A view: a click names the item ID drawn in the cell, and the owner of the stash checks that ID again before it moves
// anything (map_watch.inc). Changing the tier, the map or the page moves nothing.
constexpr const char* mapArt[41]{"",
#include "map_art.inc"
};
constexpr int gridOwner=200;       // map_slots::gesture's owner for cell 1 is gridOwner+1
constexpr uint32_t GridEvery=4;    // frames between two readings of the stash while nothing changed
bool gridDirty=true;
uint32_t gridRead=0;

struct GridCell {
    char names[6][20]{};
    Named cell{},stored{},art{},frame{},mark{},count{};
    int look{-1},units{};
    int drawn{-1};                 // the map whose picture the art widget holds
    int framed{-1};                // the kind whose frame the frame widget holds
};
GridCell gridCells[map_grid::Cells];
bool mapSlotsDrawn=false;   // false: DrawMapSlots draws everything again

// A new game (#1709): its widgets hold the layout's own pictures and its items have other runtime IDs. Each tier keeps
// its selected map.
void ForgetMapGrid() noexcept {
    mapSlotsDrawn=false;
    map_grid::view.close();
    map_grid::view.reset();
    map_grid::pressed={};
    map_slots::gesture={};
}

const char* MapName(int id) noexcept {
    static char names[41][96]{};
    char* out=names[id];
    if(*out) return out;
    static const D2RL::LocalizationService* strings{};
    char key[16]{},text[160]{};
    std::snprintf(key,sizeof key,"d2r:m%02d",id);
    if((!strings && (g_context->QueryService(&strings)!=D2RL::ServiceQueryResult::Success)) ||
       !D2RL::HasLocalizationServiceField(strings,D2RL::LocalizationServiceRequiredSize) ||
       strings->getStringByKey(g_context,key,text,sizeof text,nullptr)!=D2RL::Localization::Result::Success) return "";
    // The item name carries the tier's icon glyphs before it and " Map" after it.
    const char* from=text;
    while(*from && (static_cast<unsigned char>(*from)>=0x80 || *from==' ')) ++from;
    size_t n=std::strlen(from);
    if(n>4 && !std::strcmp(from+n-4," Map")) n-=4;
    std::snprintf(out,sizeof names[id],"%.*s",static_cast<int>(n),from);
    return out;
}

void SelectMap(int id) noexcept {
    const auto base=aff::BaseOf(map_slots::code(id));
    if(id<1 || id>40 || base.tier<0) return;
    if(map_grid::view.selected[base.tier]!=id || g_tier!=base.tier) map_grid::view.reset();
    map_grid::view.selected[base.tier]=id;
    g_tier=base.tier;
    gridDirty=true;
}

void GridPage(int by) noexcept {
    auto& view=map_grid::view;
    if(!view.open) return;
    view.turned+=by;
    gridDirty=true;
}

// cell: 0 to 44. True: the click was queued.
bool GridClick(int cell,bool press) noexcept {
    const auto& view=map_grid::view;
    const int id=view.selected[g_tier];
    if(!view.open || cell<0 || cell>=map_grid::Cells || !map_slots::available(id,map_slots::activeTier.load())) return false;
    uint32_t runtime=0;
    const int held=stash_affinity::MapCursorSlot(&runtime);
    const auto* entry=view.at(cell);
    const uint32_t drawn=entry ? entry->item : 0, item=press ? drawn : map_grid::pressed.take(cell,drawn);
    switch(map_grid::act(item!=0,held,id,runtime && map_slots::acceptedCursor.load()==runtime)) {
    case map_grid::Act::Put: return stash_affinity::QueueMapClick(id+map_slots::putOffset,runtime,press);
    case map_grid::Act::Take: {
        const bool quick=(GetKeyState(VK_CONTROL)&0x8000)!=0;
        const bool modified=((GetKeyState(VK_SHIFT)|GetKeyState(VK_MENU)|GetKeyState(VK_RBUTTON))&0x8000)!=0;
        return stash_affinity::QueueMapClick(quick ? -id : id,runtime,press,modified,item);
    }
    default: return false;
    }
}

void GridNames() noexcept {
    if(gridCells[0].cell.name) return;
    static constexpr const char* parts[]{"Cell","Stored","Art","Frame","Mark","Count"};
    for(int c=0;c<map_grid::Cells;++c) {
        auto& g=gridCells[c];
        Named* widgets[]{&g.cell,&g.stored,&g.art,&g.frame,&g.mark,&g.count};
        for(int k=0;k<6;++k) {
            std::snprintf(g.names[k],sizeof g.names[k],"RXGrid%s%d",parts[k],c+1);
            widgets[k]->name=g.names[k];
        }
    }
}

// The one-frame picture `file` in `image`, at the spot of `at`
bool Picture(Named& image,Named& at,const char* file) noexcept {
    D2RL::Widgets::Rect box{};
    return D2RL::HasWidgetServiceField(g_widgets,D2RL::WidgetServiceSetImageSpriteFieldEnd) && g_widgets->setImageSprite &&
        Find(image) && Find(at) && g_widgets->getWidgetRect(g_context,Find(at),&box)==Result::Success &&
        g_widgets->setImageSprite(g_context,Find(image),file,&box)==Result::Success;
}

void DrawCell(GridCell& g,const map_grid::Entry* entry,int id,bool enabled,bool reset) noexcept {
    static constexpr const char* frames[]{"white","red","yellow","blue","gold"};
    if(reset) g.drawn=g.framed=g.units=-1;  // the widgets may be new: what they hold is not known
    if(entry) {
        if(g.drawn!=id && Picture(g.art,g.cell,mapArt[id])) g.drawn=id;
        const int kind=static_cast<int>(entry->kind);
        if(g.framed!=kind) {
            char file[64]{};
            std::snprintf(file,sizeof file,"PANEL\\pd2rx\\collection\\unified\\mapframe_%s",frames[kind]);
            if(Picture(g.frame,g.cell,file)) g.framed=kind;
        }
    }
    const int look=1 | (entry!=nullptr)<<1 | (entry && !entry->identified)<<2 | (entry && entry->units>1)<<3 | int(enabled)<<4;
    if(reset || look!=g.look) {
        g.look=look;
        if(const auto h=Find(g.cell)) {
            g_widgets->setWidgetVisible(g_context,h,true);
            g_widgets->setWidgetEnabled(g_context,h,enabled);
        }
        Show(g.stored,entry!=nullptr);
        Show(g.art,entry!=nullptr);
        Show(g.frame,entry!=nullptr);
        Show(g.mark,(look&4)!=0);
        Show(g.count,(look&8)!=0);
    }
    if(entry && entry->units>1 && entry->units!=g.units && Find(g.count)) {
        char text[16]{};
        std::snprintf(text,sizeof text,"%d",entry->units);
        if(g_widgets->setText(g_context,Find(g.count),text)==Result::Success) g.units=entry->units;
    }
}

// Moves `marker` over `at` and shows it, or hides it
void Mark(Named& marker,Named* at) noexcept {
    D2RL::Widgets::Rect box{};
    const bool shown=at && Find(marker) && Find(*at) && g_widgets->getWidgetRect(g_context,Find(*at),&box)==Result::Success &&
        D2RL::HasWidgetServiceField(g_widgets,D2RL::WidgetServiceSetWidgetRectFieldEnd) && g_widgets->setWidgetRect &&
        g_widgets->setWidgetRect(g_context,Find(marker),&box)==Result::Success;
    Show(marker,shown);
}

struct GridInput {
    int held{};
    uint32_t runtime{};
    bool tracking{},press{},inputOnly{};
    bool down{},frame{};  // the left button; the normal frame, not a pass inside the root's update
    POINT mouse{};
    bool pad{};           // the game is in controller mode (#1710)
    int focus{-1};        // the grid cell the pad's focus is on
};

// on: the Maps tab is on show with no other panel over it. slot: the selected map's button. True: the pointer is on a cell.
// In controller mode the highlighted cell is the pad's, wherever the pointer is, and every cell and arrow is enabled: D2R's
// focus cannot rest on a disabled widget, and a take or a page turn must not leave it on one (#1710).
bool DrawMapGrid(bool on,bool reset,Named* slot,const GridInput& in) noexcept {
    using namespace map_grid;
    static Named title{"RXMapTitle"},selected{"RXMapSelected"},hover{"RXGridHover"},refuse{"RXGridRefuse"};
    static Named previous{"RXGridPrev"},next{"RXGridNext"},pageText{"RXGridPage"};
    static int drawnMap{},drawnTotal{},drawnPage{-1},drawnHeld{};
    static int marked{-1};
    GridNames();
    if(!on) {
        if(in.inputOnly || (!reset && !view.open)) return false;
        view.close();
        pressed={};
        for(auto& g:gridCells) {
            ShowButton(g.cell,false);
            for(Named* w:{&g.stored,&g.art,&g.frame,&g.mark,&g.count}) Show(*w,false);
            g.look=-1;
        }
        for(Named* w:{&selected,&hover,&refuse,&pageText}) Show(*w,false);
        ShowButton(previous,false);
        ShowButton(next,false);
        drawnMap=0;
        drawnPage=-1;
        marked=-1;
        return false;
    }
    // The cells are a regular grid: the first and the last give every rect.
    D2RL::Widgets::ScreenRect first{},end{};
    int over=-1;
    float stepX=0,stepY=0;
    if((in.tracking || in.pad) && D2RL::HasWidgetServiceField(g_widgets,D2RL::WidgetServiceGetWidgetScreenRectFieldEnd) &&
       g_widgets->getWidgetScreenRect && g_widgets->getWidgetScreenRect(g_context,Find(gridCells[0].cell),&first)==Result::Success &&
       g_widgets->getWidgetScreenRect(g_context,Find(gridCells[Cells-1].cell),&end)==Result::Success) {
        stepX=(end.x-first.x)/(Columns-1);
        stepY=(end.y-first.y)/(Rows-1);
    }
    const bool measured=stepX>0 && stepY>0;
    if(measured && in.tracking && in.mouse.x>=first.x && in.mouse.y>=first.y && in.mouse.x<end.x+end.width && in.mouse.y<end.y+end.height) {
        over=std::min(Rows-1,int((in.mouse.y-first.y)/stepY))*Columns+std::min(Columns-1,int((in.mouse.x-first.x)/stepX));
    }
    // The highlighted cell, and its screen rect for the tooltip
    const int lit=!measured ? -1 : in.pad ? in.focus : over;
    if(lit>=0) {
        view.x=first.x+stepX*(lit%Columns);
        view.y=first.y+stepY*(lit/Columns);
        view.width=first.width;
        view.height=first.height;
    }
    // The click comes before the list is read again: it names the map the player saw in the cell.
    const auto* under=view.at(over);
    if(!in.tracking) pressed={};  // Alt+Tab while holding can lose the release: its ID must not serve a later click
    pressed.sample(in.down,in.frame,over,under ? under->item : 0);
    if(in.press && over>=0 && !map_slots::gesture.owner && GridClick(over,true)) {
        map_slots::gesture.owner=gridOwner+over+1;
        if(in.inputOnly) map_slots::gesture.down=true;
    }
    const int id=view.selected[g_tier];
    if(!in.inputOnly) {
        view.open=true;
        const int count=map_slots::total[id].load();
        const bool other=drawnMap!=id;
        if(other || gridDirty || reset || count!=drawnTotal || in.held!=drawnHeld || g_frames-gridRead>=GridEvery) {
            gridRead=g_frames;
            gridDirty=false;
            static List fresh;
            if(stash_affinity::ReadStoredMaps(id,fresh)) view.list=fresh;
            else if(other) view.list.count=0;
        }
        drawnTotal=count;
        drawnHeld=in.held;
        view.settle();
        if(other || reset) {
            drawnMap=id;
            if(Find(title)) g_widgets->setText(g_context,Find(title),MapName(id));
            Mark(selected,slot);
        }
        const int pages=view.list.pages(), state=view.page*16+pages*2+int(in.pad);
        if(reset || state!=drawnPage) {
            drawnPage=state;
            for(Named* arrow:{&previous,&next}) {
                Show(*arrow,pages>1);
                if(const auto h=Find(*arrow)) g_widgets->setWidgetEnabled(g_context,h,in.pad || (arrow==&next ? view.page+1<pages : view.page>0));
            }
            char text[16]{};
            std::snprintf(text,sizeof text,"%d/%d",view.page+1,pages);
            if(Find(pageText)) g_widgets->setText(g_context,Find(pageText),text);
            Show(pageText,pages>1);
        }
        // A held map of this grid keeps the cells enabled while the host has not accepted it yet: a guest's quick take holds one
        // for some frames, and a right click soon after a disabled cell found no cell under a still pointer. GridClick checks.
        for(int c=0;c<Cells;++c) {
            const auto* entry=view.at(c);
            DrawCell(gridCells[c],entry,id,in.pad || act(entry!=nullptr,in.held,id,true)!=Act::None,reset);
        }
    }
    if(!in.inputOnly) {
        view.hover=in.held ? -1 : lit;
        const bool accepts=in.runtime && map_slots::acceptedCursor.load()==in.runtime;
        const auto what=lit<0 ? Act::None : act(view.at(lit)!=nullptr,in.held,id,accepts);
        const int face=lit<0 || (what==Act::None && !in.held) ? -1 : lit*2+(what==Act::None);
        if(reset || face!=marked) {
            marked=face;
            Mark(hover,face>=0 && !(face&1) ? &gridCells[lit].cell : nullptr);
            Mark(refuse,face>=0 && (face&1) ? &gridCells[lit].cell : nullptr);
        }
    }
    return over>=0;
}
