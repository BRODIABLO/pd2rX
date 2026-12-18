// core-ui: the cursor transfer page behind the Compendium map slots (plugin/compendium/README.md).
#pragma once
#include <D2RLPlugin/inventory.h>
#include <atomic>

// Private 1x2 handoff between the SDK's stored-item and cursor APIs.
// No new items are created. Never borrow the sacrifice altar's page.
namespace map_transfer {
namespace inv = D2RL::Inventory;
inline inv::PageRegistrationHandle page=inv::InvalidHandle;
inline const D2RL::InventoryService* service{};
inline std::atomic<bool> recover{};
inline std::atomic<bool> restored{};
inline thread_local bool transferring=false;

inline inv::ItemPolicyDecision policy(const D2RL::PluginContext*,const inv::ItemPolicyRequest* request,void*) noexcept {
    if(request && request->reason==inv::ItemPlacementReason::SavedItemRestore) {
        restored.store(true);
        return inv::ItemPolicyDecision::RemoveOnly;
    }
    return transferring ? inv::ItemPolicyDecision::Allow : inv::ItemPolicyDecision::Reject;
}
inline bool install(const D2RL::PluginContext* ctx,const D2RL::InventoryService* api) noexcept {
    const inv::PlayerPageRegistration reg{.structSize=inv::PlayerPageRegistrationSize,.logicalId="pd2rx-map-transfer"};
    const inv::PlayerPageConfiguration size{.structSize=inv::PlayerPageConfigurationSize,.width=1,.height=2};
    inv::PageRegistrationHandle handle=inv::InvalidHandle;
    if(api->registerPlayerPage(ctx,&reg,&handle)!=inv::Result::Success) return false;
    const inv::PlayerPageItemPolicy rule{.structSize=inv::PlayerPageItemPolicySize,.page=handle,.callback=policy};
    if(api->configurePlayerPage(ctx,handle,&size)!=inv::Result::Success ||
       api->configurePlayerPageItemPolicy(ctx,&rule)!=inv::Result::Success) {
        api->unregisterPlayerPage(ctx,handle);
        return false;
    }
    page=handle;
    service=api;
    return true;
}
inline void unload(const D2RL::PluginContext* ctx) noexcept {
    if(service && page!=inv::InvalidHandle) service->unregisterPlayerPage(ctx,page);
    page=inv::InvalidHandle;
    service=nullptr;
}
struct Scope {
    Scope() noexcept { transferring=true; }
    ~Scope() { transferring=false; }
};
inline bool cursor(const D2RL::PluginContext* ctx,inv::LocalPlayerPageMoveKind kind) noexcept {
    const inv::LocalPlayerPageMoveRequest request{.structSize=inv::LocalPlayerPageMoveRequestSize,.kind=kind};
    return service && service->executeLocalPlayerMove(ctx,page,&request)==inv::Result::Success;
}
}
