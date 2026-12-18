// core-ui: keeps the Compendium map slots in step with the stash (plugin/compendium/README.md).
// Inside stash_affinity::detail, on the existing game-thread watch.
// Only the UI count crosses threads. Item handles stay within a fresh pass.
int SlotUnits(int id,const items::ItemInfo& item) noexcept {
    if(map_slots::individual(id)) return 1;
    const int n=Quantity(item.handle);
    return n>0 ? n : item.quantity;
}

bool FitsMap(const items::ItemInfo& item) noexcept {
    const int id=map_slots::index(item.code);
    if(id<1 || id>40) return true;
    int count=0;
    for(uint32_t i=0;i<g_pass.reservedCount;++i) {
        const auto& other=g_pass.reserved[i];
        if(other.runtimeId==item.runtimeId || other.container!=C::SharedStash ||
           map_slots::index(other.code)!=id ||
           !map_slots::belongs(id,other.sharedStashPage,other.x,other.y)) continue;
        const int n=SlotUnits(id,other);
        if(n<=0 || n>50-count) return false;
        count+=n;
    }
    return map_slots::fits(id,count,SlotUnits(id,item));
}

using CursorMove=D2RL::Inventory::LocalPlayerPageMoveKind;

// If the second leg fails, put the original item back. If even that fails,
// the next empty-handed click retrieves the one item on the private page.
void RecoverHand() noexcept {
    const bool ok=map_transfer::cursor(g_context,CursorMove::PageToCursor);
    map_transfer::recover.store(!ok);
    if(!ok) plog::Warn("Maps: transfer pending, click a Maps slot with an empty cursor to recover");
}

// Both preview and deposit use this decision on the game thread.
constexpr int Refused=-2, NewCell=-1;
int DepositPlan(int id,int count,const items::ItemInfo& item) noexcept {
    if(id==map_slots::legacyBones || !map_slots::code(id) || item.container!=C::Cursor || map_slots::index(item.code)!=id ||
       count<0 || count>=map_slots::cap(id) || map_transfer::recover.load()) return Refused;
    const int qty=SlotUnits(id,item);
    if(qty<=0) return Refused;
    // A rolled map is an individual item. Only identical normal maps merge.
    // With multiple stacks, a partial merge may not exceed the aggregate cap.
    if(!map_slots::individual(id)) {
        for(uint32_t i=0;i<g_pass.reservedCount;++i) {
            auto& stack=g_pass.reserved[i];
            if(stack.container!=C::SharedStash || map_slots::index(stack.code)!=id ||
               !map_slots::belongs(id,stack.sharedStashPage,stack.x,stack.y) ||
               !StackAllowed(item,stack)) continue;
            if(count!=SlotUnits(id,stack) && !map_slots::fits(id,count,qty)) return Refused;
            return static_cast<int>(i);
        }
    }
    if((id>40 && count) || !map_slots::fits(id,count,qty) ||
       map_transfer::page==D2RL::Inventory::InvalidHandle) return Refused;
    const auto home=aff::HomeOf(item.code);
    if(map_slots::tall(id) && At(home.page,home.row+1,home.column)!=-1) return Refused;
    if(id>40) return At(home.page,home.row,home.column)==-1 ? NewCell : Refused;
    for(auto row:g_pass.used[home.page-aff::FirstReservedPage])
        if((row&1023u)!=1023u) return NewCell;
    return Refused;
}

void PreviewSlot(D2RL::PlayerHandle player) noexcept {
    D2RL::ItemHandle held{};
    items::ItemInfo item{.structSize=items::ItemInfoSize};
    uint32_t allowed=0;
    if(g_inventory->getCursorItem(g_context,player,&held)==D2RL::Inventory::Result::Success &&
       g_items->getItemInfo(g_context,held,&item)==items::Result::Success) {
        const int id=map_slots::index(item.code);
        if(id && DepositPlan(id,map_slots::total[id].load(),item)!=Refused) allowed=item.runtimeId;
    }
    map_slots::acceptedCursor.store(allowed);
}

void ConfirmSlot(int id,int count,bool pickup) noexcept {
    map_slots::total[id].store(count);
    map_slots::completedSlot.store(id);
    map_slots::transferStart.store(map_slots::clickedAt.load());
    map_slots::completedAt.store(map_slots::micros());
    hotkeys::MapSound(pickup ? 0 : id);
}

void DepositSlot(D2RL::PlayerHandle player,int id,int count,D2RL::ItemHandle held) noexcept {
    items::ItemInfo item{.structSize=items::ItemInfoSize};
    if(g_items->getItemInfo(g_context,held,&item)!=items::Result::Success ||
       (map_slots::clickCursor.load() && item.runtimeId!=map_slots::clickCursor.load())) return;
    const int plan=DepositPlan(id,count,item);
    if(plan==Refused) return;
    const int qty=SlotUnits(id,item);
    if(plan>=0) {
        auto& stack=g_pass.reserved[plan];
        const auto runtime=item.runtimeId;
        const int before=SlotUnits(id,stack);
        if(Merge(player,item,stack,true)==items::Result::Success && stack.container==C::SharedStash)
            ConfirmSlot(id,count-before+stack.quantity,false);
        ResendCursor(player,runtime);
        return;
    }
    const auto home=aff::HomeOf(item.code);
    map_transfer::Scope scope;
    if(!map_transfer::cursor(g_context,CursorMove::CursorToPage)) {
        plog::Warn("Maps: cursor placement refused by transfer page");
        return;
    }
    items::ItemInfo stored{.structSize=items::ItemInfoSize};
    if(g_items->getItemInfo(g_context,held,&stored)==items::Result::Success &&
       stored.container==C::CustomPage && stored.runtimeId==item.runtimeId &&
       stored.code==item.code) {
        const auto result=id<=40 ? ToStorage(player,stored) :
            MoveTo(player,stored,home.page,home.column,home.row);
        if(result==items::Result::Success) {
            ConfirmSlot(id,count+qty,false);
            return;
        }
    }
    plog::Warn("Maps: stash placement failed, returning item to cursor");
    RecoverHand();
}

// Loader rejects splitStack directly on shared storage (#1820). Keep the
// source identity and exact cell. A full bag can use the private page.
void TakeOne(D2RL::PlayerHandle player,const items::ItemInfo& item,int id,int units,int count) noexcept {
    const bool over=units>aff::WithdrawMax;
    if(!g_items->splitStack || (over && !CanSetMapCount()) ||
       (id<=40 && item.quality!=items::Quality::Normal)) return;
    const items::ItemDestination original{.structSize=items::ItemDestinationSize,
        .container=C::SharedStash,.placement=items::Placement::Exact,
        .x=uint32_t(item.x),.y=uint32_t(item.y),.sharedStashPage=item.sharedStashPage};
    const items::ItemDestination bag{.structSize=items::ItemDestinationSize,
        .container=C::Inventory,.placement=items::Placement::Automatic};
    const items::ItemDestination cell{.structSize=items::ItemDestinationSize,
        .container=C::CustomPage,.placement=items::Placement::Exact,.customPageHandle=map_transfer::page};
    map_transfer::Scope scope;
    const bool staged=Move(player,item.handle,bag)!=items::Result::Success;
    if(staged && (map_transfer::page==D2RL::Inventory::InvalidHandle ||
       Move(player,item.handle,cell)!=items::Result::Success)) return;

    MapEvent event;
    const items::SplitStackRequest req{.structSize=items::SplitStackRequestSize,
        .player=player,.sourceItem=item.handle,.quantity=1};
    items::SplitStackResult result{.structSize=items::SplitStackResultSize};
    bool split=false;
    if(Quantity(item.handle)==units && (id>40 || event.capture(item.handle))) {
        // As in Withdraw (#1763), stacks above maxstack require a temporary
        // pair. Restore the original count on *any* failed split.
        if(!over || SetQuantity(player,item.handle,2)==items::Result::Success)
            split=g_items->splitStack(g_context,&req,&result)==items::Result::Success;
        const int remaining=units-int(split);
        if(over && Quantity(item.handle)!=remaining &&
           SetQuantity(player,item.handle,remaining)!=items::Result::Success &&
           SetQuantity(player,item.handle,remaining)!=items::Result::Success)
            plog::Warn("Maps: failed to restore source count after oversized split");
    }
    if(split) event.restore(result.cursorItem);
    const bool home=Move(player,item.handle,original)==items::Result::Success;
    if(!home) {
        if(staged) map_transfer::recover.store(true);
        plog::Warn("Maps: return failed, source remains in inventory or on transfer page");
    }
    if(!split) return;
    items::ItemInfo piece{.structSize=items::ItemInfoSize};
    if(g_items->getItemInfo(g_context,result.cursorItem,&piece)!=items::Result::Success) return;
    // The move home can hide the piece on the client (#1772).
    ResendCursor(player,piece.runtimeId);
    if(piece.code!=item.code || Quantity(result.cursorItem)!=1 ||
       Quantity(item.handle)!=units-1) {
        plog::Warn("Maps: single pickup count mismatch");
        return;
    }
    map_slots::acceptedCursor.store(home ? piece.runtimeId : 0);
    ConfirmSlot(id,count-(home ? 1 : units),true);
}

void PickupSlot(D2RL::PlayerHandle player,const items::ItemInfo& item,bool quick,int units,int count) noexcept {
    const int id=map_slots::index(item.code);
    if(!quick && !map_slots::modifiedPickup.load() && id<=map_slots::lastMap && units>1) {
        TakeOne(player,item,id,units,count);
        return;
    }
    if(quick || units>aff::WithdrawMax) {
        const items::ItemDestination bag{.structSize=items::ItemDestinationSize,
            .container=C::Inventory,.placement=items::Placement::Automatic};
        if(Move(player,item.handle,bag)!=items::Result::Success) return;
        if(units>aff::WithdrawMax) {
            // The existing split returns the excess to this cell. Let it see
            // the vacancy immediately instead of waiting for another watch.
            At(item.sharedStashPage,item.y,item.x)=-1;
            Use(item.sharedStashPage,item.x,item.y,false);
            g_handTaken=quick ? 0 : item.runtimeId;
            Withdraw(player,{item.runtimeId,item.code,item.handle});
            if(!quick) {
                D2RL::ItemHandle piece{};
                if(g_inventory->getCursorItem(g_context,player,&piece)!=D2RL::Inventory::Result::Success) return;
            }
        }
        ConfirmSlot(id,count-(units>aff::WithdrawMax ? aff::WithdrawMax : units),!quick);
        return;
    }
    if(map_transfer::page==D2RL::Inventory::InvalidHandle) return;
    const items::ItemDestination cell{.structSize=items::ItemDestinationSize,
        .container=C::CustomPage,.placement=items::Placement::Exact,.customPageHandle=map_transfer::page};
    map_transfer::Scope scope;
    if(Move(player,item.handle,cell)!=items::Result::Success) {
        plog::Warn("Maps: stash pickup refused by transfer page");
        return;
    }
    if(map_transfer::cursor(g_context,CursorMove::PageToCursor)) {
        // The hand just vacated an exact cell. A direct return fits there.
        map_slots::acceptedCursor.store(item.runtimeId);
        ConfirmSlot(id,count-units,true);
        return;
    }
    plog::Warn("Maps: cursor pickup failed, restoring stash position");
    const items::ItemDestination original{.structSize=items::ItemDestinationSize,
        .container=C::SharedStash,.placement=items::Placement::Exact,
        .x=uint32_t(item.x),.y=uint32_t(item.y),.sharedStashPage=item.sharedStashPage};
    if(Move(player,item.handle,original)!=items::Result::Success) RecoverHand();
}

void RefreshSlots(D2RL::PlayerHandle player,int action) noexcept {
    using namespace map_slots;
    const bool quick=action<0;
    const bool put=action>putOffset;
    const int take=put ? action-putOffset : quick ? -action : action;
    int counts[last+1]{};
    int chosen=-1;
    int first=INT32_MAX;
    for(uint32_t i=0;i<g_pass.reservedCount;++i) {
        const auto& item=g_pass.reserved[i];
        if(item.container!=C::SharedStash) continue;
        const int id=index(item.code);
        if(action && id!=take) continue;
        if(!id || !belongs(id,item.sharedStashPage,item.x,item.y)) continue;
        const int n=SlotUnits(id,item);
        if(n<1 || n>cap(id) || counts[id]<0) { counts[id]=-1; continue; }
        counts[id]+=n;
        const int order=map_slots::withdrawalOrder(item.sharedStashPage,item.x,item.y);
        if(take==id && order<first) { first=order; chosen=int(i); }
    }
    if(!action) {
        for(int id=1;id<=last;++id) total[id].store(counts[id]);
        PreviewSlot(player);
        return;
    }
    if(!code(take) || counts[take]<0 || g_viewPage.load()!=viewPage(activeTier.load()) ||
       !available(take,activeTier.load()) || activeTier.load()<0) return;
    D2RL::ItemHandle held{};
    const auto cursor=g_inventory->getCursorItem(g_context,player,&held);
    if(cursor==D2RL::Inventory::Result::Success) {
        if(put && !map_transfer::recover.load()) DepositSlot(player,take,counts[take],held);
    } else if(!put && cursor==D2RL::Inventory::Result::NotFound) {
        if(map_transfer::recover.load()) { RecoverHand(); return; }
        if(chosen<0) return;
        const auto& item=g_pass.reserved[chosen];
        PickupSlot(player,item,quick,SlotUnits(take,item),counts[take]);
    }
}
