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

// Whose slots. guest is null for the local player. For a guest's peer it takes the answer: the host can split, merge
// and move stored items there, but not move that player's cursor item (executeLocalPlayerMove is local, and a
// transaction refuses a cursor item), so those two moves are named in the reply and the guest asks D2R for them.
struct SlotUser {
    SlotReply* guest{};
    uint32_t page{};
    int tier{-1};
    uint32_t cursor{};
    bool modified{};
};
SlotUser LocalSlots() noexcept {
    return {nullptr,g_viewPage.load(),map_slots::activeTier.load(),map_slots::clickCursor.load(),map_slots::modifiedPickup.load()};
}
uint32_t CursorId(D2RL::PlayerHandle player) noexcept {
    D2RL::ItemHandle held{};
    items::ItemInfo info{.structSize=items::ItemInfoSize};
    return g_inventory->getCursorItem(g_context,player,&held)==D2RL::Inventory::Result::Success && held &&
        g_items->getItemInfo(g_context,held,&info)==items::Result::Success ? info.runtimeId : 0;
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
int DepositPlan(int id,int count,const items::ItemInfo& item,bool guest) noexcept {
    if(id==map_slots::legacyBones || !map_slots::code(id) || item.container!=C::Cursor || map_slots::index(item.code)!=id ||
       count<0 || count>=map_slots::cap(id) || (!guest && map_transfer::recover.load())) return Refused;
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
       (!guest && map_transfer::page==D2RL::Inventory::InvalidHandle)) return Refused;
    const auto home=aff::HomeOf(item.code);
    if(map_slots::tall(id) && At(home.page,home.row+1,home.column)!=-1) return Refused;
    if(id>40) return At(home.page,home.row,home.column)==-1 ? NewCell : Refused;
    for(auto row:g_pass.used[home.page-aff::FirstReservedPage])
        if((row&1023u)!=1023u) return NewCell;
    return Refused;
}

uint32_t PreviewSlot(D2RL::PlayerHandle player,const int* counts,bool guest) noexcept {
    D2RL::ItemHandle held{};
    items::ItemInfo item{.structSize=items::ItemInfoSize};
    uint32_t allowed=0;
    if(g_inventory->getCursorItem(g_context,player,&held)==D2RL::Inventory::Result::Success &&
       g_items->getItemInfo(g_context,held,&item)==items::Result::Success) {
        const int id=map_slots::index(item.code);
        if(id && DepositPlan(id,counts[id],item,guest)!=Refused) allowed=item.runtimeId;
    }
    return allowed;
}

void ConfirmSlot(const SlotUser& who,int id,int count,bool pickup) noexcept {
    if(who.guest) {
        *who.guest={.sequence=who.guest->sequence,.result=SlotResult::Done,.slot=id,.count=count};
        return;
    }
    map_slots::total[id].store(count);
    map_slots::completedSlot.store(id);
    map_slots::transferStart.store(map_slots::clickedAt.load());
    map_slots::completedAt.store(map_slots::micros());
    hotkeys::MapSound(pickup ? 0 : id);
}

// The cell ToStorage would use: the base's row, else the first free one on its page.
aff::Cell StorageCell(const aff::Home& home) noexcept {
    const auto& used=g_pass.used[home.page-aff::FirstReservedPage];
    if(const int x=aff::FreeColumn(used[home.row]); x>=0) return {x,home.row};
    for(int y=0;y<aff::PageWidth;++y)
        if(const int x=aff::FreeColumn(used[y]); x>=0) return {x,y};
    return {-1,-1};
}

void DepositSlot(D2RL::PlayerHandle player,const SlotUser& who,int id,int count,D2RL::ItemHandle held) noexcept {
    items::ItemInfo item{.structSize=items::ItemInfoSize};
    if(g_items->getItemInfo(g_context,held,&item)!=items::Result::Success ||
       (who.cursor && item.runtimeId!=who.cursor)) return;
    const int plan=DepositPlan(id,count,item,who.guest!=nullptr);
    if(plan==Refused) return;
    const int qty=SlotUnits(id,item);
    if(plan>=0) {
        auto& stack=g_pass.reserved[plan];
        const auto runtime=item.runtimeId;
        const int before=SlotUnits(id,stack);
        if(Merge(player,item,stack,true)==items::Result::Success && stack.container==C::SharedStash)
            ConfirmSlot(who,id,count-before+stack.quantity,false);
        ResendCursor(player,runtime);
        return;
    }
    const auto home=aff::HomeOf(item.code);
    if(who.guest) {
        const aff::Cell cell=id<=40 ? StorageCell(home) : aff::Cell{home.column,home.row};
        if(cell.x>=0) *who.guest={.sequence=who.guest->sequence,.result=SlotResult::Put,.item=item.runtimeId,
            .slot=id,.count=count+qty,.page=home.page,.x=cell.x,.y=cell.y};
        return;
    }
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
            ConfirmSlot(who,id,count+qty,false);
            return;
        }
    }
    plog::Warn("Maps: stash placement failed, returning item to cursor");
    RecoverHand();
}

// Loader rejects splitStack directly on shared storage (#1820). Keep the
// source identity and exact cell. A full bag can use the private page.
// A guest has no private page here: with a full bag its stack stays put.
void TakeOne(D2RL::PlayerHandle player,const SlotUser& who,const items::ItemInfo& item,int id,int units,int count) noexcept {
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
    if(staged && (who.guest || map_transfer::page==D2RL::Inventory::InvalidHandle ||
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
    if(!who.guest) map_slots::acceptedCursor.store(home ? piece.runtimeId : 0);
    ConfirmSlot(who,id,count-(home ? 1 : units),true);
}

void PickupSlot(D2RL::PlayerHandle player,const SlotUser& who,const items::ItemInfo& item,bool quick,int units,int count) noexcept {
    const int id=map_slots::index(item.code);
    if(!quick && !who.modified && id<=map_slots::lastMap && units>1) {
        TakeOne(player,who,item,id,units,count);
        return;
    }
    if(who.guest && units>aff::WithdrawMax) {
        WithdrawGuest(player,{item.runtimeId,item.sharedStashPage,item.code,units,!quick});
        if(Quantity(item.handle)==units-aff::WithdrawMax) ConfirmSlot(who,id,count-aff::WithdrawMax,!quick);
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
        ConfirmSlot(who,id,count-(units>aff::WithdrawMax ? aff::WithdrawMax : units),!quick);
        return;
    }
    if(who.guest) {
        *who.guest={.sequence=who.guest->sequence,.result=SlotResult::Take,.item=item.runtimeId,.slot=id,
            .count=count-units,.page=item.sharedStashPage,.x=item.x,.y=item.y};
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
        ConfirmSlot(who,id,count-units,true);
        return;
    }
    plog::Warn("Maps: cursor pickup failed, restoring stash position");
    const items::ItemDestination original{.structSize=items::ItemDestinationSize,
        .container=C::SharedStash,.placement=items::Placement::Exact,
        .x=uint32_t(item.x),.y=uint32_t(item.y),.sharedStashPage=item.sharedStashPage};
    if(Move(player,item.handle,original)!=items::Result::Success) RecoverHand();
}

// Action 0 counts: into the local slots, or into out for a guest.
void RefreshSlots(D2RL::PlayerHandle player,int action,const SlotUser& who,SlotCounts* out=nullptr) noexcept {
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
        const uint32_t allowed=PreviewSlot(player,counts,out!=nullptr);
        if(out) {
            out->accepted=allowed;
            for(int id=1;id<=last;++id) out->total[id]=counts[id];
            return;
        }
        for(int id=1;id<=last;++id) total[id].store(counts[id]);
        acceptedCursor.store(allowed);
        return;
    }
    if(!code(take) || counts[take]<0 || who.page!=viewPage(who.tier) ||
       !available(take,who.tier) || who.tier<0) return;
    D2RL::ItemHandle held{};
    const auto cursor=g_inventory->getCursorItem(g_context,player,&held);
    if(cursor==D2RL::Inventory::Result::Success) {
        if(put && (who.guest || !map_transfer::recover.load())) DepositSlot(player,who,take,counts[take],held);
    } else if(!put && cursor==D2RL::Inventory::Result::NotFound) {
        if(!who.guest && map_transfer::recover.load()) { RecoverHand(); return; }
        if(chosen<0) return;
        const auto& item=g_pass.reserved[chosen];
        PickupSlot(player,who,item,quick,SlotUnits(take,item),counts[take]);
    }
}

// Sends a guest what its slots hold, when that changed or the page was just opened.
void SendCounts(Peer& peer,net::PeerHandle handle,D2RL::PlayerHandle player,uint32_t page,bool opened) noexcept {
    SlotCounts now{.page=page};
    RefreshSlots(player,0,{},&now);
    if(!opened && !std::memcmp(&now,&peer.sent,sizeof now)) return;
    if(g_network->sendToClient(g_context,g_channel,handle,MessageCounts,&now,sizeof now)==net::Result::Success) peer.sent=now;
    else peer.slots.viewing=false;  // again on the next update
}
