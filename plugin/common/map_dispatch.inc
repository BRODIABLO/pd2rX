// core-ui: runs a queued Compendium map-slot click on the game thread (plugin/compendium/README.md).
// Called on the game thread. The first of the regular watch and the
// immediate callback claims a pending action. Never retain an item handle.
bool RunMapClick(uintptr_t generation) noexcept {
    using namespace map_slots;
    if(generation!=g_generation.load() || generation!=g_seen) return false;
    const int action=request.exchange(0);
    if(!action) return false;
    claimedAt.store(micros());
    completedAction.store(action);
    SlotReply reply{};
    bool native=false;
    D2RL::PlayerHandle player{};
    if(g_viewPage.load()==viewPage(activeTier.load()) && activeTier.load()>=0 &&
       g_inventory->getLocalPlayer(g_context,&player)==D2RL::Inventory::Result::Success) {
        g_pass.gone.count=0;
        ResetPass();
        // Direct slot moves only consult shared storage. The regular routing
        // pass still needs Personal for Ctrl-clicks and inventory overflow.
        constexpr D2RL::Inventory::ItemFilter sharedOnly{
            .structSize=D2RL::Inventory::ItemFilterSize,.containerMask=items::ContainerBit(C::SharedStash)};
        if(g_inventory->forEachInventoryItem(g_context,player,&sharedOnly,ReadStash,&g_pass)==D2RL::Inventory::Result::Success) {
            scannedAt.store(micros());
            native=RunLocalSlot(player,action,reply);
            // The affected count was published at commit. Reconcile the rest
            // on the next watch, including the new cursor's placement rules.
            reconcile.store(true);
        }
    }
    clickCursor.store(0);
    clickItem.store(0);
    // A native move is still to be made: a click before then would take over its answer.
    if(native) AnswerLocalSlot(reply);
    else busy.store(false);
    return true;
}
void OnMapClick(const D2RL::PluginContext*,void* token) noexcept {
    RunMapClick(reinterpret_cast<uintptr_t>(token));
}
