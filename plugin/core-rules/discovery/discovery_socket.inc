// Included beside the existing Core Rules socket hook. Save loading and other
// native inserts can use the same engine function without a held filler.
static bool HasRuneword(Unit* item) noexcept {
    const auto* data=IsItem(item)?d2r::At<void*>(item,d2r::rva::UnitData):nullptr;
    constexpr uint32_t runewordFlag=0x04000000;
    return data && (d2r::At<uint32_t>(data,d2r::rva::ItemDataFlags)&runewordFlag)!=0;
}

static int32_t InsertAndNotify(void* game,Unit* player,uint32_t fillerId,uint32_t parentId,
                               uint8_t flag,bool onCursor) noexcept {
    if(!player || !onCursor) return g_insert(game,player,fillerId,parentId,flag);
    const auto find=d2r::Engine<Unit* (*)(void*,int32_t,uint32_t) noexcept>(d2r::rva::FindUnit);
    auto* before=find(game,4,parentId);
    const bool hadRuneword=HasRuneword(before);
    const auto result=g_insert(game,player,fillerId,parentId,flag);
    if(!result || !before || hadRuneword) return result;
    auto* after=find(game,4,parentId);
    if(after!=before || !grail::completedRuneword(onCursor,result!=0,hadRuneword,HasRuneword(after))) return result;

    // Core Events owns award routing. Ordinary Core Rules works with or without
    // this experiment. Hold a module reference for the duration of the callback.
    HMODULE events{};
    if(GetModuleHandleExW(0,L"core-events.dll",&events)) {
        using Notify=void (*)(d2r::Game*,Unit*,Unit*) noexcept;
        const auto address=GetProcAddress(events,"Pd2rXSeason14RunewordCompleted");
        if(address) {
            Notify notify{};
            static_assert(sizeof notify==sizeof address);
            std::memcpy(&notify,&address,sizeof notify);
            notify(static_cast<d2r::Game*>(game),player,after);
        }
        FreeLibrary(events);
    }
    return result;
}
