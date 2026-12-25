// Included once by Core Maps. Use the existing per-drop handler in all areas.
// Never infer the age of an item from its flag or from where the item is stored.
#include "discovery_rules.h"
#include "discovery_storage.h"
#include "discovery_history.h"
#include "set_home.h"
#include "kick_base.h"
#include "host_game.h"
#include "grail_identify.h"
#include <D2RLPlugin/api.h>
#include <algorithm>
#include <filesystem>
#include <initializer_list>
#include <list>
#include <mutex>
#include <span>
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include "discovery_feedback.inc"
#include <knownfolders.h>
#include <shlobj.h>
#include <fstream>
#include <memory>
#pragma comment(lib,"shell32.lib")
#pragma comment(lib,"ole32.lib")

namespace grail {
using d2r::Unit;
using d2r::Game;
using d2r::At;
using Ctx=D2RL::PluginContext;
namespace net=D2RL::Network;
namespace life=D2RL::Lifecycle;
namespace inv=D2RL::Inventory;
namespace items=D2RL::Items;
using Party=uint16_t (*)(Game*,Unit*) noexcept;
static Party party{};
static Ledger ledger;
static const D2RL::NetworkService* network{};
static const D2RL::ThreadService* threads{};
static const D2RL::InventoryService* inventory{};
static const Ctx* context{};
static IdentifyServices identifyServices{};
static bool observing{};
static bool nativeRecipes{};
static net::ChannelHandle channel{};
static std::atomic<uint32_t> local{UINT32_MAX};
static std::atomic<uint64_t> generation{};
static std::atomic<uint64_t> discoveryRevision{};
// Protected by historyLock. An entry here was rejected by the UI queue.
static std::list<uintptr_t> pendingFeedback;
static uint64_t current{};
static bool tracing{};
static std::mutex peerLock;
enum Message : uint16_t { PresenceMessage=1, DiscoveryMessage, ConfirmationMessage };
struct Presence {
    uint64_t token;
    uint32_t player, reserved;
};
struct Peer {
    net::PeerHandle handle{};
    Presence presence{};
};
struct Receipt {
    net::PeerHandle peer;
    Confirmation message;
};
static std::array<Peer,16> peers{};
static std::array<Receipt,128> receipts{};
static size_t receiptCount{};
static std::atomic<bool> pendingWork{};
static std::atomic<bool> verifyPeers{};
static std::atomic<bool> reloadOutbox{};
static std::atomic<bool> registered{};
static std::atomic<uint64_t> localToken{};
static std::atomic<uint64_t> nextPump{};
struct Award { uint32_t player, quality, record; };
static std::mutex historyLock;
static std::filesystem::path saveProfile, historyScope;
static DiscoverySnapshot history{};

static std::filesystem::path profileDirectory(const Ctx* ctx) {
    const std::filesystem::path mod=ctx->modDirectory;
    std::ifstream info(mod/"modinfo.json",std::ios::binary);
    if(!info) info.open(mod/(std::string(ctx->activeMod)+".mpq")/"modinfo.json",std::ios::binary);
    if(!info) return {};
    char json[8192]{}, path[260]{};
    info.read(json,sizeof(json)-1);
    if(info.bad() || !info.eof() || !pd2::sethome::SavePath(json,path,sizeof(path))) return {};
    const auto profile=std::filesystem::path(std::u8string_view(reinterpret_cast<const char8_t*>(path)));
    if(profile.has_root_path()) return {};
    for(const auto& part:profile) {
        if(part==".." || part==".") return {};
    }
    PWSTR raw=nullptr;
    const auto result=SHGetKnownFolderPath(FOLDERID_SavedGames,0,nullptr,&raw);
    const std::unique_ptr<wchar_t,decltype(&CoTaskMemFree)> saved(raw,CoTaskMemFree);
    if(FAILED(result) || !saved) return {};
    const auto base=std::filesystem::path(saved.get())/"Diablo II Resurrected";
    return profile.empty() ? base : base/"mods"/profile;
}

static std::optional<CharacterScope> localHistoryScope(const std::string& name) {
    HMODULE module{};
    if(!GetModuleHandleExW(0,L"core-rules.dll",&module)) return readCharacterScope(saveProfile,name);
    const std::unique_ptr<std::remove_pointer_t<HMODULE>,decltype(&FreeLibrary)> rules(module,FreeLibrary);
    ResolveManagedScope resolve{};
    const auto address=GetProcAddress(rules.get(),"Pd2rXResolveCompendiumManagedScopeV1");
    static_assert(sizeof resolve==sizeof address);
    std::memcpy(&resolve,&address,sizeof resolve);
    return readCharacterScope(saveProfile,name,resolve);
}

static void loadHistory(const life::GameplayEvent& event) noexcept {
    history={};
    historyScope.clear();
    localToken.store(0);
    if(saveProfile.empty()) {
        plog::Warn("Grail history unavailable: save profile could not be resolved");
        return;
    }
    try {
        // Core UI's inventory lock uses the same qualified client lookup and
        // 16-byte UnitData name. It resolves the local player even on a guest.
        auto* player=d2r::Engine<Unit* (*)(uint32_t,int32_t) noexcept>(d2r::sig::ClientFindUnit)(event.playerId,0);
        const auto* data=player ? At<const char*>(player,d2r::rva::UnitData) : nullptr;
        const auto name=characterName(data);
        const auto scope=localHistoryScope(name);
        if(!scope) {
            plog::Warn("Grail history unavailable: active save or managed identity could not be verified");
            return;
        }
        auto path=historyDirectory(saveProfile,*scope);
        auto rows=readHistory(path);
        if(!rows) {
            plog::Warn("Grail history unavailable: scoped records could not be read");
            return;
        }
        const bool managed=scope->instance.starts_with("managed-");
        if(tracing && !managed) {
            const auto relative=path.lexically_relative(saveProfile).generic_string();
            plog::Info("Grail unmanaged restore destination character=%s relative=%s",
                       scope->name.c_str(),relative.c_str());
        }
        historyScope=std::move(path);
        history=*rows;
        plog::Info("Grail history ready character=%s instance=%s hardcore=%d unique=%zu set=%zu runeword=%zu",
                   scope->name.c_str(),managed?"managed":scope->instance.starts_with("file-")?"file":"native",
                   int(scope->hardcore),history[0].count(),history[1].count(),history[2].count());
    } catch(...) {
        plog::Warn("Grail history unavailable: scope initialization failed");
    }
}

static void trace(const char* stage,uint64_t game,Item item,uint32_t player,const char* result,
                  unsigned recipients=0) noexcept {
    if(tracing)
        plog::Info("Grail trace stage=%s game=%llu item=%u quality=%u row=%u player=%u result=%s recipients=%u",
                   stage,static_cast<unsigned long long>(game),item.id,item.quality,item.record,player,result,recipients);
}

static const char* name(DropResult result) noexcept {
    switch(result) {
        case DropResult::Registered: return "registered";
        case DropResult::Duplicate: return "duplicate";
        case DropResult::Invalid: return "invalid-drop";
        case DropResult::NoPlayers: return "no-players-in-act";
    }
    return "unknown";
}

static const char* name(IdentifyResult result) noexcept {
    switch(result) {
        case IdentifyResult::Eligible: return "eligible";
        case IdentifyResult::MissingDrop: return "missing-drop";
        case IdentifyResult::GameMismatch: return "game-mismatch";
        case IdentifyResult::ChangedIdentity: return "changed-identity";
        case IdentifyResult::RosterRejected: return "roster-rejected";
    }
    return "unknown";
}

enum class SaveResult { Saved, Duplicate, Invalid, Excluded, Failed };

static const char* name(SaveResult result) noexcept {
    switch(result) {
        case SaveResult::Saved: return "saved";
        case SaveResult::Duplicate: return "duplicate";
        case SaveResult::Invalid: return "invalid-recipient-or-identity";
        case SaveResult::Excluded: return "excluded-catalogue-record";
        case SaveResult::Failed: return "save-failed";
    }
    return "unknown";
}

static SaveResult persist(Award award,uint64_t epoch,uint64_t token=0) noexcept {
    const auto type=category(award.quality);
    if(type<0 || award.player==UINT32_MAX || award.record>=65536) return SaveResult::Invalid;
    try {
        const int identity=historyIdentity(type,static_cast<int>(award.record));
        if(identity<0) return SaveResult::Excluded;
        std::lock_guard lock(historyLock);
        if(epoch!=generation.load() || award.player!=local.load() ||
           (token && token!=localToken.load())) return SaveResult::Invalid;
        if(historyScope.empty()) return SaveResult::Failed;
        switch(writeMarker(historyScope,type,identity)) {
            case WriteResult::Saved:
                history[type].insert(identity);
                plog::Info("Grail discovery saved quality=%u row=%d",award.quality,identity);
                return SaveResult::Saved;
            case WriteResult::Duplicate:
                history[type].insert(identity);
                return SaveResult::Duplicate;
            case WriteResult::Failed:
                break;
        }
    } catch(...) {}
    plog::Warn("Grail discovery marker could not be saved");
    return SaveResult::Failed;
}

static bool committed(SaveResult result) noexcept {
    return result==SaveResult::Saved || result==SaveResult::Duplicate;
}

static void presentAward(const Ctx* ctx,void* data) noexcept {
    const auto payload=reinterpret_cast<uintptr_t>(data);
    if((payload>>32)!=static_cast<uint32_t>(generation.load()) || local.load()==UINT32_MAX) return;
    const auto type=static_cast<unsigned>((payload>>16)&0xffff);
    const auto identity=static_cast<unsigned>(payload&0xffff);
    const bool chat=discovery_feedback::show(ctx,type,identity);
    const auto sound=discovery_feedback::playSound;
    if(sound) sound(discovery_feedback::discoverySound,nullptr,0,0,0);
    plog::Info("Grail discovery feedback category=%u identity=%u chat=%d sound=%d",
               type,identity,int(chat),sound?discovery_feedback::discoverySound:0);
}

static SaveResult persistAndReport(Award award,uint64_t epoch,uint64_t token=0) noexcept {
    const auto result=persist(award,epoch,token);
    if(!committed(result) || epoch!=generation.load() || award.player!=local.load()) return result;
    discoveryRevision.fetch_add(1);
    if(result!=SaveResult::Saved || !threads || !threads->runOnUiThread) return result;
    const auto type=category(award.quality);
    const auto identity=historyIdentity(type,static_cast<int>(award.record));
    // Pass value-only data through the loader queue. Session changes cancel
    // a delayed callback so it cannot present an old award in a new game.
    const auto payload=(static_cast<uintptr_t>(static_cast<uint32_t>(epoch))<<32)
        | (static_cast<uintptr_t>(type)<<16) | static_cast<uintptr_t>(identity);
    const auto queued=threads->runOnUiThread(context,presentAward,reinterpret_cast<void*>(payload));
    if(queued==D2RL::Threads::Result::Success) return result;
    if(queued==D2RL::Threads::Result::Busy || queued==D2RL::Threads::Result::Unavailable) {
        try {
            std::lock_guard lock(historyLock);
            if(epoch==generation.load()) pendingFeedback.push_back(payload);
            return result;
        } catch(...) {
            // A saved marker still counts if presentation cannot be retained.
        }
    }
    plog::Warn("Grail discovery feedback could not be queued");
    return result;
}

static void hostMessage(const Ctx*,net::ChannelHandle,net::PeerHandle peer,uint16_t kind,
                        const void* data,uint32_t size,void*) noexcept {
    if(!peer || !data) return;
    std::lock_guard lock(peerLock);
    if(kind==PresenceMessage && size==sizeof(Presence)) {
        Presence presence{};
        std::memcpy(&presence,data,sizeof presence);
        if(!presence.token || presence.player==UINT32_MAX || presence.reserved) return;
        for(auto& p:peers) {
            if(p.handle!=peer) continue;
            return; // A connected peer cannot switch its claimed player or scope.
        }
        for(auto& p:peers) if(!p.handle) { p={peer,presence}; verifyPeers.store(true); return; }
    } else if(kind==ConfirmationMessage && size==sizeof(Confirmation) && receiptCount<receipts.size()) {
        auto& receipt=receipts[receiptCount++];
        receipt.peer=peer;
        std::memcpy(&receipt.message,data,sizeof receipt.message);
    }
}
static void receive(const Ctx* ctx,net::ChannelHandle,uint16_t kind,const void* data,uint32_t size,void*) noexcept {
    if(kind!=DiscoveryMessage || size!=sizeof(AwardMessage) || !data) return;
    AwardMessage a{};
    std::memcpy(&a,data,sizeof a);
    const auto epoch=generation.load();
    if(!a.serial || !a.token || a.reserved || a.player!=local.load() || a.token!=localToken.load()) return;
    const auto result=persistAndReport({a.player,a.quality,a.record},epoch,a.token);
    trace("save",0,{0,a.quality,a.record,0},a.player,name(result));
    if(!committed(result)) return;
    const Confirmation reply{a.serial,a.token};
    const auto sent=network->sendToHost(ctx,channel,ConfirmationMessage,&reply,sizeof reply);
    if(tracing)
        plog::Info("Grail delivery guest award=%llu player=%u quality=%u row=%u save=%s reply=%u",
                   static_cast<unsigned long long>(a.serial),a.player,a.quality,a.record,name(result),
                   static_cast<unsigned>(sent));
}
static void flush(const Ctx*,void*) noexcept;

static uint64_t activeDeliveryToken(uint32_t player) noexcept {
    std::lock_guard lock(historyLock);
    if(player==UINT32_MAX || player!=local.load() || historyScope.empty()) return 0;
    try {
        if(!localToken.load()) localToken.store(deliveryToken(historyScope));
        return localToken.load();
    } catch(...) {
        return 0;
    }
}

static void pump(const Ctx* ctx,void* ticket) noexcept {
    if(reinterpret_cast<uintptr_t>(ticket)!=generation.load() || local.load()==UINT32_MAX) return;
    const auto now=GetTickCount64();
    if(now>=nextPump) {
        nextPump=now+250;
        std::list<uintptr_t> readyFeedback;
        {
            std::lock_guard lock(historyLock);
            readyFeedback.splice(readyFeedback.end(),pendingFeedback);
        }
        for(const auto payload:readyFeedback) presentAward(ctx,reinterpret_cast<void*>(payload));
        if(channel && (pendingWork.load() || verifyPeers.load() || reloadOutbox.load()))
            threads->runOnGameThread(ctx,flush,ticket);
        if(channel && !registered.load()) {
            net::ChannelInfo info{.structSize=net::ChannelInfoSize};
            if(network->getChannelInfo(ctx,channel,&info)==net::Result::Success) {
                if(info.connectionState==net::ConnectionState::Connected) {
                    const auto player=local.load();
                    const Presence presence{activeDeliveryToken(player),player,0};
                    if(presence.token &&
                       network->sendToHost(ctx,channel,PresenceMessage,&presence,sizeof presence)==net::Result::Success)
                        registered.store(true);
                } else if(info.connectionState==net::ConnectionState::Disconnected ||
                          (info.connectionState==net::ConnectionState::Rejected &&
                           info.rejectionReason==net::RejectionReason::HostUnavailable)) {
                    if(network->connectToHost(ctx,channel)==net::Result::WrongRole)
                        registered.store(true);
                }
            }
        }
    }
    threads->runOnUiThread(ctx,pump,ticket);
}
static void connection(const Ctx*,const net::ConnectionEvent* e,void*) noexcept {
    if(e->state==net::ConnectionState::Disconnected || e->state==net::ConnectionState::Rejected) {
        registered.store(false);
        std::lock_guard lock(peerLock);
        for(auto& p:peers) if(p.handle==e->peer) { p={}; verifyPeers.store(true); }
    }
}
static void session(const Ctx* ctx,const life::GameplayEvent* e,void*) noexcept {
    const bool ready=e->kind==life::GameplayEventKind::LocalPlayerReady;
    {
        std::lock_guard lock(historyLock);
        if(ready) {
            loadHistory(*e);
        } else {
            generation.fetch_add(1);
            history={};
            historyScope.clear();
            localToken.store(0);
            pendingFeedback.clear();
        }
        local.store(ready?e->playerId:UINT32_MAX);
    }
    discoveryRevision.fetch_add(1);
    if(!ready) {
        if(pendingWork.exchange(false))
            plog::Warn("Grail game ended with unconfirmed discovery deliveries; bound approvals can be replayed");
        std::lock_guard lock(peerLock);
        peers={};
        receiptCount=0;
        verifyPeers.store(false);
        reloadOutbox.store(false);
        registered.store(false);
    } else if(threads && threads->runOnUiThread) {
        reloadOutbox.store(channel!=net::InvalidChannelHandle);
        nextPump.store(0);
        threads->runOnUiThread(ctx,pump,reinterpret_cast<void*>(static_cast<uintptr_t>(generation.load())));
    }
}

static Unit* playerOf(void* client) noexcept {
    return d2r::Engine<Unit* (*)(void*,int32_t) noexcept>(d2r::sig::ClientUnit)(client,0);
}
static uint32_t unitId(Unit* u) noexcept { return At<uint32_t>(u,d2r::rva::UnitIdField); }
static Roster roster(Game* game) noexcept {
    using namespace d2r::rva;
    Roster result{};
    unsigned n=0;
    for(auto* c=At<void*>(game,GameClients);c;c=At<void*>(c,ClientNext)) {
        if(++n>16) return {};
        auto* p=playerOf(c);
        if(!p || At<int32_t>(p,UnitType)!=0 || At<Game*>(p,UnitGame)!=game) continue;
        if(!result.add({unitId(p),At<uint32_t>(c,0),party(game,p),At<uintptr_t>(p,UnitAct)})) return {};
    }
    return result;
}
struct Dispatch {
    Item item;
    Player original;
    Delivery delivery;
    uint64_t nextAttempt{};
    bool journaled{};
    bool guest{};
};
struct BoundPeer {
    Peer peer{};
    uint32_t client{};
    bool populated{};
};
static std::list<Dispatch> queue;
static std::filesystem::path outboxScope;
static std::array<BoundPeer,16> boundPeers{};
static uint64_t serial{};
struct Anchor { bool valid{}; uint32_t id{}; };
static inv::IterationAction anchor(const Ctx*,const items::ItemInfo* item,void* state) noexcept {
    if(!item || !item->handle) return inv::IterationAction::Continue;
    *static_cast<Anchor*>(state)={true,item->runtimeId};
    return inv::IterationAction::Stop;
}
static bool owns(Unit* p,uint32_t id) noexcept {
    const auto bag=d2r::Engine<void* (*)(Unit*,const char*,int32_t) noexcept>(d2r::sig::UnitInventory)(p,__FILE__,__LINE__);
    if(!bag) return false;
    unsigned count=0;
    const auto next=d2r::Engine<Unit* (*)(Unit*) noexcept>(d2r::sig::InventoryNextItem);
    for(auto* i=d2r::Engine<Unit* (*)(void*) noexcept>(d2r::sig::InventoryFirstItem)(bag);
        i && ++count<=2048;i=next(i))
        if(unitId(i)==id) return true;
    return false;
}
static Unit* findRecipient(Game* game,const Player& player) noexcept {
    unsigned n=0;
    for(auto* c=At<void*>(game,d2r::rva::GameClients);c && ++n<=16;c=At<void*>(c,d2r::rva::ClientNext)) {
        if(At<uint32_t>(c,0)!=player.client) continue;
        auto* unit=playerOf(c);
        return unit && unitId(unit)==player.id ? unit : nullptr;
    }
    return nullptr;
}

// The SDK resolves peers only on a scheduled authoritative game callback.
static void resolvePeers(const Ctx* ctx,Game* game,const Roster& live,
                         const std::array<Peer,16>& connections) noexcept {
    using Container=items::ItemContainer;
    const inv::ItemFilter filter{.structSize=inv::ItemFilterSize,
        .containerMask=items::ContainerBit(Container::Inventory)|items::ContainerBit(Container::Equipment)};
    boundPeers={};
    size_t count=0;
    for(const auto& peer:connections) {
        if(!peer.handle) continue;
        const auto* player=live.find(peer.presence.player);
        if(!player) { verifyPeers.store(true); continue; }
        if(player->id==local.load()) continue;
        auto* recipient=findRecipient(game,*player);
        D2RL::PlayerHandle p{};
        Anchor first{};
        if(!recipient || network->getPeerPlayer(ctx,channel,peer.handle,&p)!=net::Result::Success || !p ||
           inventory->forEachInventoryItem(ctx,p,&filter,anchor,&first)!=inv::Result::Success) {
            verifyPeers.store(true);
            continue;
        }
        if(first.valid && !owns(recipient,first.id)) continue;
        boundPeers[count++]={peer,player->client,first.valid};
    }
}

static const BoundPeer* matchingPeer(const Dispatch& job) noexcept {
    const BoundPeer* match=nullptr;
    for(const auto& candidate:boundPeers) {
        if(!candidate.peer.handle) continue;
        const auto& presence=candidate.peer.presence;
        if(!job.delivery.targets(job.original,presence.token,presence.player,candidate.client)) continue;
        if(match) return nullptr;
        match=&candidate;
    }
    return match;
}

static bool journal(Dispatch& job,const BoundPeer& target) noexcept {
    {
        std::lock_guard lock(peerLock);
        if(std::none_of(peers.begin(),peers.end(),[&](const Peer& currentPeer) {
            return currentPeer.handle==target.peer.handle &&
                   currentPeer.presence.token==target.peer.presence.token;
        })) return false;
    }
    auto& wire=job.delivery.message;
    wire.token=target.peer.presence.token;
    if(job.journaled) return true;
    try {
        if(!outboxScope.empty() &&
           writeMarker(outboxRecipient(outboxScope,wire.token),category(wire.quality),static_cast<int>(wire.record))!=
               WriteResult::Failed) {
            job.journaled=true;
            trace("delivery",0,job.item,wire.player,"host-approved");
            return true;
        }
    } catch(...) {}
    trace("delivery",0,job.item,job.original.id,"outbox-write-failed");
    return false;
}

static void deliver(const Ctx* ctx,Dispatch& job) noexcept {
    const auto* target=matchingPeer(job);
    if(!target) {
        trace("delivery",0,job.item,job.original.id,"waiting-for-peer");
        return;
    }
    // An empty inventory has no native item to cross-check. The guest also
    // verifies the target unit ID and character token under its history lock.
    if(!journal(job,*target)) return;
    auto& wire=job.delivery.message;
    wire.player=target->peer.presence.player;
    const auto result=network->sendToClient(ctx,channel,target->peer.handle,DiscoveryMessage,&wire,sizeof wire);
    if(result==net::Result::Success) job.delivery.sentTo(target->peer.handle);
    if(tracing)
        plog::Info("Grail delivery host award=%llu player=%u quality=%u row=%u inventory=%s send=%u",
                   static_cast<unsigned long long>(wire.serial),wire.player,wire.quality,wire.record,
                   target->populated?"populated":"empty",static_cast<unsigned>(result));
}

static void beginEpoch(uint64_t epoch) noexcept {
    if(current==epoch) return;
    current=epoch;
    ledger.reset(0);
    queue.clear();
    outboxScope.clear();
    boundPeers={};
    pendingWork.store(false);
}

static void restoreOutbox() noexcept {
    try {
        auto scope=[] {
            std::lock_guard lock(historyLock);
            return historyScope;
        }();
        if(scope.empty()) {
            reloadOutbox.store(false);
            return;
        }
        std::list<Dispatch> restored;
        const bool complete=forEachPendingDelivery(scope,[&](uint64_t token,int type,int record) {
            constexpr uint32_t quality[]={uniqueQuality,setQuality,runewordQuality};
            const AwardMessage wire{++serial,quality[type],static_cast<uint32_t>(record),token,UINT32_MAX,0};
            restored.push_back({{0,wire.quality,wire.record,0},{},{wire},0,true,true});
            return true;
        });
        if(complete) {
            outboxScope=std::move(scope);
            queue.splice(queue.end(),restored);
            reloadOutbox.store(false);
            return;
        }
    } catch(...) {}
    plog::Warn("Grail discovery outbox could not be restored");
}

static void flush(const Ctx* ctx,void* ticket) noexcept {
    const auto epoch=generation.load();
    if(reinterpret_cast<uintptr_t>(ticket)!=epoch) return;
    const auto host=d2r::FindHostGame();
    if(!host.game) return;
    beginEpoch(epoch);
    if(reloadOutbox.load()) restoreOutbox();
    std::array<Peer,16> connected;
    std::array<Receipt,128> replies;
    size_t count;
    {
        std::lock_guard lock(peerLock);
        verifyPeers.store(false);
        connected=peers;
        count=receiptCount;
        std::copy_n(receipts.begin(),count,replies.begin());
        receiptCount=0;
    }
    const auto now=GetTickCount64();
    const auto live=roster(host.game);
    resolvePeers(ctx,host.game,live,connected);
    for(auto it=queue.begin();it!=queue.end();) {
        auto& job=*it;
        const auto& wire=job.delivery.message;
        const bool confirmed=std::any_of(replies.begin(),replies.begin()+count,[&](const Receipt& reply) {
            return job.delivery.confirms(reply.peer,reply.message);
        });
        if(confirmed) {
            bool retired=false;
            try {
                retired=retireDelivery(outboxScope,wire.token,category(wire.quality),static_cast<int>(wire.record));
            } catch(...) {}
            if(retired) {
                ledger.confirmed(host.key,job.item,job.original);
                if(tracing)
                    plog::Info("Grail delivery confirmed award=%llu player=%u quality=%u row=%u",
                               static_cast<unsigned long long>(wire.serial),wire.player,wire.quality,wire.record);
                it=queue.erase(it);
                continue;
            }
        }
        ++it;
    }
    retryDeliveries(queue,now,4,[&](Dispatch& job) noexcept {
        const auto& wire=job.delivery.message;
        if(!job.guest && job.original.id==local.load()) {
            const auto saved=persistAndReport({wire.player,wire.quality,wire.record},epoch);
            trace("save",host.key,job.item,wire.player,name(saved));
            if(committed(saved)) {
                ledger.confirmed(host.key,job.item,job.original);
                return true;
            }
        } else if(channel && job.guest) {
            deliver(ctx,job);
        }
        return false;
    });
    pendingWork.store(!queue.empty());
}

static uint64_t gameKey(Game* game) noexcept {
    beginEpoch(generation.load());
    return d2r::Engine<uint64_t (*)(uint16_t) noexcept>(d2r::sig::GameKey)(At<uint16_t>(game,d2r::rva::GameIdField));
}
static bool readItem(Unit* item,Item& result) noexcept {
    using namespace d2r::rva;
    if(!item || At<int32_t>(item,UnitType)!=4) return false;
    const void* data=At<void*>(item,UnitData);
    if(!data) return false;
    // Same pinned ItemData layout as core-rules/item/crafted_level_req.cpp.
    const auto q=At<uint32_t>(data,0);
    if(q!=7 && q!=5) return false;
    result={unitId(item),q,At<uint32_t>(data,0x34),reinterpret_cast<uintptr_t>(item)};
    return result.record<65536;
}
static bool known(Unit* item) noexcept {
    return d2r::Engine<int32_t (*)(Unit*,uint32_t,int32_t,const char*) noexcept>
        (d2r::sig::ItemTestFlag)(item,d2r::rva::ItemFlagIdentified,__LINE__,__FILE__)!=0;
}
static void drop(Game* game,Unit* source,Unit* item) noexcept {
    Item row{};
    if(!observing || !game || !source || !readItem(item,row)) return;
    const auto key=gameKey(game);
    trace("creation",key,row,UINT32_MAX,"drop-item-at");
    if(known(item)) {
        trace("drop-registration",key,row,UINT32_MAX,"already-identified");
        return;
    }
    const auto act=At<uintptr_t>(source,d2r::rva::UnitAct);
    try {
        const auto result=ledger.dropped(key,row,act,roster(game));
        trace("drop-registration",key,row,UINT32_MAX,name(result));
    } catch(...) {
        plog::Warn("Grail drop could not be recorded");
        trace("drop-registration",key,row,UINT32_MAX,"allocation-failed");
    }
}

static bool award(uint64_t key,Item row,Player recipient) noexcept {
    // The ledger matches the exact instance before credit is normalized.
    const auto type=category(row.quality);
    const int identity=type==2 ? static_cast<int>(row.record)
        : catalogue_identity::discoveryKey(type,static_cast<int>(row.record));
    if(identity<0) {
        trace("save",key,row,recipient.id,"excluded-catalogue-record");
        ledger.confirmed(key,row,recipient);
        return false;
    }
    const Award award{recipient.id,row.quality,static_cast<uint32_t>(identity)};
    if(recipient.id==local.load()) {
        trace("delivery",key,row,recipient.id,"local");
        const auto epoch=generation.load();
        const auto result=persistAndReport(award,epoch);
        trace("save",key,row,recipient.id,name(result));
        if(committed(result)) {
            ledger.confirmed(key,row,recipient);
            return true;
        }
    }
    if(!channel) {
        trace("delivery",key,row,recipient.id,"no-channel");
        return false;
    }
    try {
        const AwardMessage message{++serial,award.quality,award.record,0,award.player,0};
        queue.push_back({row,recipient,{message},0,false,recipient.id!=local.load()});
        auto& job=queue.back();
        // Persist a bound award on the approval hook itself. Queued SDK
        // callbacks can disappear if the host immediately leaves the game.
        if(job.guest)
            if(const auto* target=matchingPeer(job)) journal(job,*target);
        pendingWork.store(true);
        trace("delivery",key,row,recipient.id,"queued");
        return true;
    } catch(...) {
        trace("delivery",key,row,recipient.id,"allocation-failed");
        return false;
    }
}

struct NativeItem {
    Game* game;
    uint64_t key;
    Item row;
};
static void nativeItem(const Ctx*,D2RL::Native::Game* game,D2RL::Native::Unit* unit,void* data) noexcept {
    auto& found=*static_cast<NativeItem*>(data);
    auto* item=reinterpret_cast<Unit*>(unit);
    if(!game || !readItem(item,found.row)) return;
    found.game=reinterpret_cast<Game*>(game);
    found.key=gameKey(found.game);
}

// Both reports of an identified item end here. The ledger credits a drop once, so an item reported twice counts once.
static void credit(Game* game,uint64_t key,const Item& row,uint32_t by,const char* source) noexcept {
    trace("identifier",key,row,by,"identified");
    const auto result=ledger.identified(key,row,by,roster(game));
    trace("recipients",key,row,by,name(result.result),result.recipients.count);
    plog::Info("Grail identified player=%u quality=%u row=%u recipients=%u source=%s",by,row.quality,row.record,
               result.recipients.count,source);
    for(unsigned i=0;i<result.recipients.count;++i)
        award(key,row,result.recipients.players[i]);
}

// A vendor made this unique or set item. Remember it so that its buyer is credited when the purchase identifies it.
static void stock(uint64_t key,const Item& row) noexcept {
    if(!observing) return;
    try {
        const bool added=ledger.stocked(key,row);
        trace("vendor-stock",key,row,UINT32_MAX,added?"registered":"invalid");
    } catch(...) {
        plog::Warn("Grail vendor item could not be recorded");
    }
}

// The loader's notice comes on the host's game thread, after the identify is complete.
static void itemChanged(const Ctx* ctx,const D2RL::ItemInteractions::ItemChangeEvent* event,void*) noexcept {
    if(event->kind==D2RL::ItemInteractions::ItemChangeKind::Created) {
        NativeItem offer{};
        if(IsGambleOffer(ctx,identifyServices,*event) &&
           identifyServices.units->withNativeUnit(ctx,event->item,nativeItem,&offer)==D2RL::Units::Result::Success && offer.key)
            stock(offer.key,offer.row);
        return;
    }
    IdentifiedItem notice{};
    const auto read=ReadNotice(ctx,identifyServices,*event,&notice);
    if(read==NoticeRead::NotTracked) return;
    // The ledger matches the exact unit registered at the drop, so read that unit once here.
    NativeItem found{};
    if(read!=NoticeRead::Ok ||
       identifyServices.units->withNativeUnit(ctx,event->item,nativeItem,&found)!=D2RL::Units::Result::Success ||
       !found.key || found.row.id!=notice.item) {
        static std::atomic<bool> warned{};
        if(!warned.exchange(true)) plog::Warn("Grail identify notice not counted: %s",Name(read));
        return;
    }
    credit(found.game,found.key,found.row,notice.player,"notice");
}

// A plugin that calls the game's identify function itself reports here, on the host's game thread: the loader sends no
// notice for that call.
static void identifiedByPlugin(Game* game,Unit* player,Unit* item) noexcept {
    Item row{};
    if(!observing || !game || !player || At<int32_t>(player,d2r::rva::UnitType)!=0 || !readItem(item,row) || !known(item)) return;
    credit(game,gameKey(game),row,unitId(player),"plugin");
}

// The existing socket insertion calls ResolveRuneword(item) at +0x46efe5.
// That resolver uses the same data-flag vector and stride to return a row.
struct RuneTable {
    uintptr_t rows;
    uint64_t count;
};

static bool qualifyRecipes(const Ctx* ctx) noexcept {
    struct Witness {
        const sigscan::Entry& entry;
        uint32_t offset;
        std::initializer_list<uint8_t> bytes;
    };
    const Witness witnesses[]{
        {d2r::sig::ResolveRuneword,0,{0x48,0x89,0x5c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x48,0x89,0x7c,0x24,0x20,
                          0x55,0x41,0x54,0x41,0x55,0x41,0x56,0x41,0x57,0x48,0x8b,0xec,0x48,0x83,0xec,0x60}},
        {d2r::sig::ResolveRuneword,0x243,{0x48,0x8b,0x40,0x08,0x45,0x33,0xff,0x48,0x85,0xc0,0x74,0x91}},
        {d2r::sig::ResolveRuneword,0x275,{0x4c,0x69,0x75,0xc8,0xe8,0x00,0x00,0x00,0x4d,0x03,0x75,0x00}},
        {d2r::sig::RunesVector,0,{0x48,0x83,0xec,0x28,0xe8,0xd7,0xc6,0xfe,0xff,0x48,0x05,0x60,0x18,0x00,0x00,0x48,0x83,0xc4,0x28,0xc3}},
        {d2r::sig::DataTables,0,{0x48,0x83,0xec,0x28,0x0f,0xb6,0xc1,0x48,0x89,0x44,0x24,0x38,0x48,0x83,0xf8,0x04}},
        {d2r::sig::UnitDataFlag,0,{0x48,0x83,0xec,0x28,0x48,0x85,0xc9,0x75,0x1a,0x88,0x4c,0x24,0x30,0x48,0x8d,0x4c}},
        {d2r::sig::FindUnit,0,{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x74,0x24,0x18,0x57,0x48,0x83,0xec,0x20}},
    };
    for(const auto& witness:witnesses)
        if(witness.entry.state!=sigscan::State::Ok ||
           std::memcmp(reinterpret_cast<const void*>(witness.entry.address+witness.offset),
                       witness.bytes.begin(),witness.bytes.size())!=0) return false;
    return true;
}

static int32_t findRecipe(Game* game,uint32_t itemId) noexcept {
    const auto find=d2r::Engine<Unit* (*)(Game*,int32_t,uint32_t) noexcept>(d2r::sig::FindUnit);
    auto* item=find(game,4,itemId);
    if(!item || At<int32_t>(item,d2r::rva::UnitType)!=4) return -1;
    constexpr uint32_t runewordFlag=0x04000000;
    const auto hasFlag=d2r::Engine<int32_t (*)(Unit*,uint32_t,int32_t,const char*) noexcept>(d2r::sig::ItemTestFlag);
    if(!hasFlag(item,runewordFlag,__LINE__,__FILE__)) return -1;
    const auto flag=d2r::Engine<uint8_t (*)(Unit*) noexcept>(d2r::sig::UnitDataFlag)(item);
    if(flag>=4) return -1;
    const auto* table=d2r::Engine<const RuneTable* (*)(uint8_t) noexcept>(d2r::sig::RunesVector)(flag);
    if(!table || !table->rows || !table->count || table->count>65536) return -1;
    const auto record=d2r::Engine<const void* (*)(Unit*) noexcept>(d2r::sig::ResolveRuneword)(item);
    return runewordRow(table->rows,table->count,reinterpret_cast<uintptr_t>(record));
}

struct MakerWork {
    uint64_t game,epoch;
    uint32_t maker,item;
    bool operator==(const MakerWork&) const = default;
};
static MakerWork lastMaker{};
static int32_t lastRecipe{-1};

static void madeRuneword(Game* game,Unit* maker,Unit* item) noexcept {
    if(!observing || !nativeRecipes || !game || !maker || !item ||
       At<int32_t>(maker,d2r::rva::UnitType)!=0 ||
       At<Game*>(maker,d2r::rva::UnitGame)!=game) return;
    const auto host=d2r::FindHostGame();
    if(host.game!=game) return;
    const auto key=gameKey(game);
    if(!key || host.key!=key) return;
    const MakerWork work{key,generation.load(),unitId(maker),unitId(item)};
    // The original authoritative insertion has already applied the recipe.
    // Admit either maker while that transaction's native evidence is live.
    const auto record=findRecipe(game,work.item);
    Item row{work.item,runewordQuality,0,0};
    if(record<0) {
        trace("maker",key,row,work.maker,"recipe-unresolved");
        return;
    }
    if(work==lastMaker && record==lastRecipe) return;
    const auto now=roster(game);
    const auto* recipient=now.find(work.maker);
    if(!recipient) {
        trace("recipients",key,row,work.maker,"maker-not-in-roster");
        return;
    }
    row.record=static_cast<uint32_t>(record);
    trace("maker",key,row,work.maker,"completed-at-insertion");
    trace("recipients",key,row,work.maker,"maker-only",1);
    if(award(key,row,*recipient)) {
        lastMaker=work;
        lastRecipe=record;
    }
}

static void install(const Ctx* ctx) noexcept {
    using D2RL::ServiceQueryResult;
    const D2RL::LifecycleService* lifecycle{};
    if(!ctx->modDirectory || ctx->QueryService(&lifecycle)!=ServiceQueryResult::Success ||
       !D2RL::HasLifecycleServiceField(lifecycle,D2RL::LifecycleServiceRequiredSize) ||
       !lifecycle->registerGameplayEventListener) return;
    for(auto kind:{life::GameplayEventKind::LocalPlayerReady,life::GameplayEventKind::GameLeft}) {
        const life::GameplayEventListener listener{.structSize=life::GameplayEventListenerSize,
            .kind=kind,.callback=session};
        life::ListenerHandle handle{};
        if(lifecycle->registerGameplayEventListener(ctx,&listener,&handle)!=life::Result::Success) return;
    }
    // Same validated party getter as core-rules/missile/holy_bolt.cpp.
    party=reinterpret_cast<Party>(kick_base::CallTarget(ctx->exeBase,
        "48 8b bb d8 00 00 00 48 85 ff 74 ?? 48 8b cb e8 ?? ?? ?? ?? 85 c0 75 ?? 48 8b d3 48 8b cf e8 ?? ?? ?? ?? "
        "0f b7 f0 b8 ff ff 00 00 66 3b f0",30));
    if(!party) { plog::Warn("Grail party lookup unavailable");return; }
    context=ctx;
    discovery_feedback::install(ctx);
    try {
        saveProfile=profileDirectory(ctx);
        const std::filesystem::path legacy=ctx->modDirectory;
        const auto converted=convertLegacy(legacy/"d2rloader"/"holy-grail"/"season14",
                                           legacy/"d2rloader"/"holy-grail"/"season14-history-v1"/"unattributed");
        if(converted) {
            plog::Info("Grail history conversion unattributed unique=%zu set=%zu runeword=%zu",
                       (*converted)[0].count(),(*converted)[1].count(),(*converted)[2].count());
        } else {
            plog::Warn("Grail history conversion incomplete: original records retained");
        }
    } catch(...) {
        plog::Warn("Grail history initialization failed");
    }
    // Read once before hooks install. Tracing cannot influence the ledger or awards.
    wchar_t traceSetting[2]{};
    tracing=GetEnvironmentVariableW(L"PD2RX_GRAIL_DISCOVERY_TRACE",traceSetting,2)==1 && traceSetting[0]==L'1';
    nativeRecipes=qualifyRecipes(ctx);
    if(!nativeRecipes) plog::Warn("Grail maker discovery disabled: native recipe witness mismatch");
    if(ctx->QueryService(&inventory)!=ServiceQueryResult::Success ||
        !D2RL::HasInventoryServiceField(inventory,D2RL::InventoryServiceRequiredSize) ||
        !inventory->forEachInventoryItem || !inventory->getLocalPlayer)
        inventory=nullptr;
    const net::ChannelRegistration registration{.structSize=net::ChannelRegistrationSize,
        .localChannelId=14,.compatibilityToken=0x475241494c41434bull,
        .hostMessage=hostMessage,.clientMessage=receive,.connectionState=connection};
    if(ctx->QueryService(&threads)!=ServiceQueryResult::Success ||
       !D2RL::HasThreadServiceField(threads,D2RL::ThreadServiceRequiredSize) || !threads->runOnGameThread || !threads->runOnUiThread ||
       !inventory ||
       ctx->QueryService(&network)!=ServiceQueryResult::Success ||
       !D2RL::HasNetworkServiceField(network,D2RL::NetworkServiceRequiredSize) || !network->registerChannel ||
       !network->getPeerPlayer || !network->getChannelInfo || !network->connectToHost ||
       !network->sendToClient || !network->sendToHost ||
       network->registerChannel(ctx,&registration,&channel)!=net::Result::Success) {
        channel=net::InvalidChannelHandle;
        plog::Warn("Grail party channel unavailable");
    }
    const char* missing=ListenForIdentify(ctx,&identifyServices,itemChanged);
    observing=missing==nullptr;
    if(missing) plog::Warn("Grail discovery off: %s",missing);
    plog::Info("Grail Season 14 drop and identification observer=%d party channel=%d trace=%d identify=loader notice",
               int(observing),int(channel!=0),int(tracing));
}
}

D2RL_PLUGIN_EXPORT void Pd2rXSeason14RunewordCompleted(d2r::Game* game,d2r::Unit* maker,d2r::Unit* item) noexcept {
    grail::madeRuneword(game,maker,item);
}

D2RL_PLUGIN_EXPORT void Pd2rXSeason14ItemIdentified(d2r::Game* game,d2r::Unit* player,d2r::Unit* item) noexcept {
    grail::identifiedByPlugin(game,player,item);
}

void GrailVendorStock(d2r::Game* game,d2r::Unit* item) noexcept {
    grail::Item row{};
    if(game && grail::readItem(item,row)) grail::stock(grail::gameKey(game),row);
}

D2RL_PLUGIN_EXPORT uint64_t Pd2rXDiscoveryRevision() noexcept {
    return grail::discoveryRevision.load();
}

D2RL_PLUGIN_EXPORT void Pd2rXReadDiscoveryHistory(grail::DiscoverySnapshot* output,size_t size) noexcept {
    if(!output || size!=sizeof(*output)) return;
    std::lock_guard lock(grail::historyLock);
    *output=grail::history;
}
