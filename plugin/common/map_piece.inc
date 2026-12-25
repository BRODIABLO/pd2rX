// core-ui: moves one map between the Compendium map slots and the cursor (plugin/compendium/README.md).
// Inside stash_affinity::detail. Match core-ui/stack_split.cpp. A split map
// gets its own area level, so adding that stat a second time would double it.
void CollectMapStats(const D2RL::PluginContext*,D2RL::Native::Unit*,void*) noexcept;
bool CanSetMapCount() noexcept { return d2r::sig::SetUnitStat.rva!=0; }
struct MapEvent {
    pd2::mapstack::Saved saved{};
    static bool read(D2RL::ItemHandle item,pd2::mapstack::Saved& out) noexcept {
        if(g_items->editNativeItem(g_context,item,CollectMapStats,&out)!=items::Result::Success) return false;
        int n=0;
        for(int i=0;i<out.count;++i)
            if(out.entry[i].stat==d2r::rva::StatMapForceEvent) out.entry[n++]=out.entry[i];
        out.count=n;
        return true;
    }
    bool capture(D2RL::ItemHandle source) noexcept {
        return read(source,saved) && (!saved.count || CanSetMapCount());
    }
    static void apply(const D2RL::PluginContext*,D2RL::Native::Unit* native,void* data) noexcept {
        pd2::mapstack::Apply(reinterpret_cast<d2r::Unit*>(native),*static_cast<pd2::mapstack::Saved*>(data),
            [](d2r::Unit* unit,int32_t stat,int32_t value,int32_t layer) noexcept {
                d2r::Engine<void (*)(d2r::Unit*,int32_t,int32_t,int32_t) noexcept>(d2r::sig::SetUnitStat)(unit,stat,value,layer);
            });
    }
    // Writes the event only on a piece without one: the loader's split may have copied it (map_stack.h, RestoreMissing).
    void restore(D2RL::ItemHandle source,D2RL::ItemHandle piece) noexcept {
        if(!saved.count) return;
        const auto done=pd2::mapstack::RestoreMissing(saved,
            [&](pd2::mapstack::Saved& out) noexcept { return read(piece,out); },
            [&](const pd2::mapstack::Saved& missing) noexcept {
                auto some=missing;
                return g_items->editNativeItem(g_context,piece,apply,&some)==items::Result::Success;
            });
        pd2::mapstack::Saved now;
        const bool known=read(source,now);
        if(!done.ok) plog::Warn("Maps: could not apply forced event to split map");
        plog::Info("Maps: split forced event (553): source %d -> %d, piece %d -> %d",pd2::mapstack::FirstValue(saved),
            known ? pd2::mapstack::FirstValue(now) : -1,done.before,done.after);
    }
};
