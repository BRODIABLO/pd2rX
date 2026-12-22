// core-ui: moves one map between the Compendium map slots and the cursor (plugin/compendium/README.md).
// Inside stash_affinity::detail. Match core-ui/stack_split.cpp. A split map
// gets its own area level, so adding that stat a second time would double it.
void CollectMapStats(const D2RL::PluginContext*,D2RL::Native::Unit*,void*) noexcept;
bool CanSetMapCount() noexcept { return d2r::sig::SetUnitStat.rva!=0; }
struct MapEvent {
    pd2::mapstack::Saved saved{};
    bool capture(D2RL::ItemHandle source) noexcept {
        if(g_items->editNativeItem(g_context,source,CollectMapStats,&saved)!=items::Result::Success) return false;
        int n=0;
        for(int i=0;i<saved.count;++i)
            if(saved.entry[i].stat==d2r::rva::StatMapForceEvent) saved.entry[n++]=saved.entry[i];
        saved.count=n;
        return !n || CanSetMapCount();
    }
    static void apply(const D2RL::PluginContext*,D2RL::Native::Unit* native,void* data) noexcept {
        pd2::mapstack::Apply(reinterpret_cast<d2r::Unit*>(native),*static_cast<pd2::mapstack::Saved*>(data),
            [](d2r::Unit* unit,int32_t stat,int32_t value,int32_t layer) noexcept {
                d2r::Engine<void (*)(d2r::Unit*,int32_t,int32_t,int32_t) noexcept>(d2r::sig::SetUnitStat)(unit,stat,value,layer);
            });
    }
    void restore(D2RL::ItemHandle piece) noexcept {
        if(saved.count && g_items->editNativeItem(g_context,piece,apply,&saved)!=items::Result::Success)
            plog::Warn("Maps: could not apply forced event to split map");
    }
};
