// Included once by Core Maps. Use the existing per-drop handler in all areas.
// Never infer the age of an item from its flag or from where the item is stored.
#include "discovery_rules.h"
#include "discovery_drop.h"
#include "discovery_storage.h"
#include "discovery_history.h"
#include "set_home.h"
#include "grail_identify.h"
#include <D2RLPlugin/api.h>
#include <algorithm>
#include <filesystem>
#include <initializer_list>
#include <list>
#include <mutex>
#include <optional>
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
// Open during one call of D2R's DropItemAt, so that only its items count as drops.
struct DropWatch {
    DropWatch* outer;
    bool seen{};
    DropWatch() noexcept;
    ~DropWatch();
    DropWatch(const DropWatch&)=delete;
    DropWatch& operator=(const DropWatch&)=delete;
    void finished(const Unit* item) const noexcept;  // the call is over: an item without a notice is logged
};
namespace net=D2RL::Network;
namespace life=D2RL::Lifecycle;
static Ledger ledger;
static const D2RL::NetworkService* network{};
static const D2RL::ThreadService* threads{};
static const Ctx* context{};
static IdentifyServices identifyServices{};
static HostReports reports;
static const D2RL::DataTableService* tables{};
static bool observing{};
static bool nativeRecipes{};
static bool dropColumns{};  // the drop rule can read the unique and set rows
static net::ChannelHandle channel{};
static std::atomic<uint32_t> local{UINT32_MAX};
static std::atomic<uint64_t> generation{};
static std::atomic<uint64_t> discoveryRevision{};
// Protected by historyLock. An entry here was rejected by the UI queue.
static std::list<uintptr_t> pendingFeedback;
static uint64_t current{};
static bool tracing{};
static std::mutex peerLock;
enum Message : uint16_t { PresenceMessage=1, DiscoveryMessage, ConfirmationMessage, DropMessage };
// Host to guest: an unidentified unique or set item fell in the guest's act. The guest's client decides whether its
// Grail misses it, and nothing is saved (BRODIABLO/Diablo#2052).
struct DropNotice { uint32_t player, quality, record, bank; };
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
// Discoveries go to historyPath, shared by the characters of one mode. deliveryScope is the character's own.
static std::filesystem::path saveProfile, historyPath, deliveryScope;
static HistoryRecord history{};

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
    history.clear();
    historyPath.clear();
    deliveryScope.clear();
    localToken.store(0);
    if(saveProfile.empty()) {
        plog::Warn("Grail history unavailable: save profile could not be resolved");
        return;
    }
    try {
        // This runs on the UI thread, where the services read the client's copy. A guest has its own player there too.
        D2RL::UnitHandle unit{};
        D2RL::Units::PlayerInfo player{.structSize=D2RL::Units::PlayerInfoSize};
        const bool readable=identifyServices.units &&
            identifyServices.units->getLocalPlayer(context,&unit)==D2RL::Units::Result::Success &&
            identifyServices.units->getPlayerInfo(context,unit,&player)==D2RL::Units::Result::Success && player.unitId==event.playerId;
        const auto name=characterName(readable ? player.name : nullptr);
        const auto scope=localHistoryScope(name);
        if(!scope) {
            plog::Warn("Grail history unavailable: active save or managed identity could not be verified");
            return;
        }
        if(!mergeCharacterHistories(saveProfile,scope->hardcore))
            plog::Warn("Grail history: some discoveries saved per character could not be read, retrying next game");
        auto path=sharedHistoryDirectory(saveProfile,scope->hardcore);
        if(!history.load(path)) {
            plog::Warn("Grail history unavailable: shared records could not be read");
            return;
        }
        const bool managed=scope->instance.starts_with("managed-");
        historyPath=std::move(path);
        deliveryScope=characterDirectory(saveProfile,*scope);
        plog::Info("Grail history ready character=%s instance=%s hardcore=%d unique=%zu set=%zu runeword=%zu",
                   scope->name.c_str(),managed?"managed":scope->instance.starts_with("file-")?"file":"native",
                   int(scope->hardcore),history.rows[0].count(),history.rows[1].count(),history.rows[2].count());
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
        if(historyPath.empty()) return SaveResult::Failed;
        switch(writeMarker(historyPath,type,identity)) {
            case WriteResult::Saved:
                history.rows[type].insert(identity);
                plog::Info("Grail discovery saved quality=%u row=%d",award.quality,identity);
                return SaveResult::Saved;
            case WriteResult::Duplicate:
                history.rows[type].insert(identity);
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

static void playDiscoverySound() noexcept {
    const auto sound=discovery_feedback::playSound;
    if(sound) sound(discovery_feedback::discoverySound,nullptr,0,0,0);
}

// A queued payload is the epoch, then 16 bits of kind and 16 of record. A drop's kind is DropKind, its table bank
// and its category; an award's is the category alone.
constexpr unsigned DropKind=0x8000;

static void queueFeedback(uintptr_t payload,uint64_t epoch) noexcept;
static void presentAward(const Ctx* ctx,void* data) noexcept;

// One compiled uniqueitems or setitems row's base code and rarity. False when the service does not give them.
static bool readBaseRow(const Ctx* ctx,D2RL::DataTables::Bank bank,int type,int record,BaseRow& out) noexcept {
    namespace dt=D2RL::DataTables;
    const auto table=type==0 ? dt::TableId::UniqueItems : dt::TableId::SetItems;
    dt::RowView row{.structSize=dt::RowViewSize};
    if(tables->getRow(ctx,bank,table,static_cast<uint32_t>(record),&row)!=dt::Result::Success) return false;
    const auto read=[&](const char* column,dt::ColumnValue& value) {
        dt::ColumnInfo info{.structSize=dt::ColumnInfoSize};
        if(tables->getColumnInfo(ctx,table,column,&info)!=dt::Result::Success) return false;
        value={.structSize=dt::ColumnValueSize,.type=info.type};
        return tables->readColumn(ctx,&row,&info,&value)==dt::Result::Success;
    };
    dt::ColumnValue code{},rarity{};
    if(!read(type==0 ? "code" : "item",code) || !read("rarity",rarity)) return false;
    out={code.code,static_cast<uint32_t>(rarity.integer)};
    return true;
}

static void presentDrop(const Ctx* ctx,int type,int record,D2RL::DataTables::Bank bank) noexcept {
    if(!dropColumns) return;
    try {
        DiscoverySnapshot known{};
        {
            // A history that is not loaded, or failed to load, keeps the drop silent.
            std::lock_guard lock(historyLock);
            if(historyPath.empty() || !history.copyTo(known)) return;
        }
        bool readable=true;
        const auto rowOf=[&](int id) {
            BaseRow row{};
            if(readable) readable=readBaseRow(ctx,bank,type,id,row);
            return row;
        };
        const bool announce=announcesDrop(type,record,rowOf,[&](int key) { return known[type].contains(key); });
        if(!readable) {
            static std::atomic<bool> warned{};
            if(!warned.exchange(true)) plog::Warn("Grail drop rows could not be read: drops stay silent");
            return;
        }
        if(!announce) {
            if(tracing) plog::Info("Grail drop feedback category=%d row=%d silent",type,record);
            return;
        }
        const bool chat=discovery_feedback::showDrop(ctx);
        playDiscoverySound();
        plog::Info("Grail drop feedback category=%d row=%d chat=%d sound=%d",type,record,int(chat),
                   discovery_feedback::playSound?discovery_feedback::discoverySound:0);
    } catch(...) {
        plog::Warn("Grail drop could not be announced");
    }
}

// Any thread: the line and the sound are posted on this client's UI thread.
static void queueDrop(const DropNotice& notice) noexcept {
    const auto type=category(notice.quality);
    if(type<0 || type>1 || notice.record>=65536 || notice.bank>=0x40 || !threads || !threads->runOnUiThread) return;
    const auto epoch=generation.load();
    const auto kind=DropKind | (notice.bank<<8) | static_cast<unsigned>(type);
    queueFeedback((static_cast<uintptr_t>(static_cast<uint32_t>(epoch))<<32)
        | (static_cast<uintptr_t>(kind)<<16) | static_cast<uintptr_t>(notice.record),epoch);
}

static void presentAward(const Ctx* ctx,void* data) noexcept {
    const auto payload=reinterpret_cast<uintptr_t>(data);
    if((payload>>32)!=static_cast<uint32_t>(generation.load()) || local.load()==UINT32_MAX) return;
    const auto type=static_cast<unsigned>((payload>>16)&0xffff);
    const auto identity=static_cast<unsigned>(payload&0xffff);
    if(type&DropKind) {
        presentDrop(ctx,static_cast<int>(type&0xff),static_cast<int>(identity),
                    static_cast<D2RL::DataTables::Bank>((type>>8)&0x3f));
        return;
    }
    const bool chat=discovery_feedback::show(ctx,type,identity);
    playDiscoverySound();
    plog::Info("Grail discovery feedback category=%u identity=%u chat=%d sound=%d",
               type,identity,int(chat),discovery_feedback::playSound?discovery_feedback::discoverySound:0);
}

static void queueFeedback(uintptr_t payload,uint64_t epoch) noexcept {
    const auto queued=threads->runOnUiThread(context,presentAward,reinterpret_cast<void*>(payload));
    if(queued==D2RL::Threads::Result::Success) return;
    if(queued==D2RL::Threads::Result::Busy || queued==D2RL::Threads::Result::Unavailable) {
        try {
            std::lock_guard lock(historyLock);
            if(epoch==generation.load()) pendingFeedback.push_back(payload);
            return;
        } catch(...) {
            // A saved marker still counts if presentation cannot be retained.
        }
    }
    plog::Warn("Grail discovery feedback could not be queued");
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
    queueFeedback(payload,epoch);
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
    if(kind==DropMessage && size==sizeof(DropNotice) && data) {
        DropNotice notice{};
        std::memcpy(&notice,data,sizeof notice);
        if(notice.player==local.load()) queueDrop(notice);
        return;
    }
    if(kind!=DiscoveryMessage || size!=sizeof(AwardMessage) || !data) return;
    AwardMessage a{};
    std::memcpy(&a,data,sizeof a);
    const auto epoch=generation.load();
    if(!a.serial || !a.token || a.reserved || a.player!=local.load() || a.token!=localToken.load()) return;
    const auto result=persistAndReport({a.player,a.quality,a.record},epoch,a.token);
    trace("save",0,{0,a.quality,a.record},a.player,name(result));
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
    if(player==UINT32_MAX || player!=local.load() || deliveryScope.empty()) return 0;
    try {
        if(!localToken.load()) localToken.store(deliveryToken(deliveryScope));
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
            history.clear();
            historyPath.clear();
            deliveryScope.clear();
            localToken.store(0);
            pendingFeedback.clear();
            reports.Take();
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

// Each message once: a read that fails on every drop must not fill the log.
static void warnOnce(std::atomic<bool>& warned,const char* what,uint32_t result) noexcept {
    if(!warned.exchange(true)) plog::Warn("Grail %s (result %u)",what,result);
}

// Whether the connected peer plays this roster player; empty when the game does not say yet.
static std::optional<bool> peerPlays(const Ctx* ctx,net::PeerHandle peer,const Player& player) noexcept {
    namespace units=D2RL::Units;
    D2RL::PlayerHandle connected{};
    D2RL::UnitHandle unit{};
    units::PlayerInfo info{.structSize=units::PlayerInfoSize};
    if(network->getPeerPlayer(ctx,channel,peer,&connected)!=net::Result::Success || !connected ||
       identifyServices.units->handleFromPlayer(ctx,connected,&unit)!=units::Result::Success ||
       identifyServices.units->getPlayerInfo(ctx,unit,&info)!=units::Result::Success) return std::nullopt;
    return info.unitId==player.id && info.clientId==player.client;
}

// The players of the host's game. A player whose client or act cannot be read is left out, so a failed read credits nobody.
static Roster roster() noexcept {
    namespace units=D2RL::Units;
    Roster result{};
    const auto visit=[](const Ctx* ctx,const units::PlayerInfo* player,void* data) noexcept {
        static std::atomic<bool> warned{};
        if(!(player->flags&units::PlayerHasUnit)) return units::Visit::Continue;
        units::UnitInfo unit{.structSize=units::UnitInfoSize};
        const auto read=identifyServices.units->getUnitInfo(ctx,player->unit,&unit);
        if(read!=units::Result::Success || player->clientId==life::InvalidUnitId) {
            warnOnce(warned,"player could not be read",static_cast<uint32_t>(read));
            return units::Visit::Continue;
        }
        static_cast<Roster*>(data)->add({player->unitId,player->clientId,
            player->partyId==units::InvalidPartyId ? solo : player->partyId,unit.act});
        return units::Visit::Continue;
    };
    const auto read=identifyServices.units->forEachPlayer(context,visit,&result,nullptr);
    if(read==units::Result::Success) return result;
    static std::atomic<bool> warned{};
    warnOnce(warned,"player list could not be read",static_cast<uint32_t>(read));
    return {};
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
};
static std::list<Dispatch> queue;
static std::filesystem::path outboxScope;
static std::array<BoundPeer,16> boundPeers{};
static uint64_t serial{};
// The SDK resolves peers only on a scheduled authoritative game callback. A peer counts only when the player that the
// loader connects it to is the player that it claims to be.
static void resolvePeers(const Ctx* ctx,const Roster& live,const std::array<Peer,16>& connections) noexcept {
    namespace units=D2RL::Units;
    boundPeers={};
    size_t count=0;
    for(const auto& peer:connections) {
        if(!peer.handle) continue;
        const auto* player=live.find(peer.presence.player);
        if(!player) { verifyPeers.store(true); continue; }
        if(player->id==local.load()) continue;
        const auto plays=peerPlays(ctx,peer.handle,*player);
        if(!plays) verifyPeers.store(true);
        if(!plays.value_or(false)) continue;
        boundPeers[count++]={peer,player->client};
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
    // The guest also verifies the target unit ID and character token under its history lock.
    if(!journal(job,*target)) return;
    auto& wire=job.delivery.message;
    wire.player=target->peer.presence.player;
    const auto result=network->sendToClient(ctx,channel,target->peer.handle,DiscoveryMessage,&wire,sizeof wire);
    if(result==net::Result::Success) job.delivery.sentTo(target->peer.handle);
    if(tracing)
        plog::Info("Grail delivery host award=%llu player=%u quality=%u row=%u send=%u",
                   static_cast<unsigned long long>(wire.serial),wire.player,wire.quality,wire.record,
                   static_cast<unsigned>(result));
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
            return deliveryScope;
        }();
        if(scope.empty()) {
            reloadOutbox.store(false);
            return;
        }
        std::list<Dispatch> restored;
        const bool complete=forEachPendingDelivery(scope,[&](uint64_t token,int type,int record) {
            constexpr uint32_t quality[]={uniqueQuality,setQuality,runewordQuality};
            const AwardMessage wire{++serial,quality[type],static_cast<uint32_t>(record),token,UINT32_MAX,0};
            restored.push_back({{0,wire.quality,wire.record},{},{wire},0,true,true});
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

// The running game, or 0 when this process does not host it.
static uint64_t gameKey() noexcept {
    namespace units=D2RL::Units;
    if(!observing) return 0;  // the services are not all there
    beginEpoch(generation.load());
    units::SessionInfo info{.structSize=units::SessionInfoSize};
    if(identifyServices.units->getSessionInfo(context,&info)!=units::Result::Success ||
       (info.role!=units::SessionRole::SinglePlayer && info.role!=units::SessionRole::MultiplayerHost)) return 0;
    return info.generation;
}

static void flush(const Ctx* ctx,void* ticket) noexcept {
    const auto epoch=generation.load();
    if(reinterpret_cast<uintptr_t>(ticket)!=epoch) return;
    const auto game=gameKey();
    if(!game) return;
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
    resolvePeers(ctx,roster(),connected);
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
                ledger.confirmed(game,job.item,job.original);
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
            trace("save",game,job.item,wire.player,name(saved));
            if(committed(saved)) {
                ledger.confirmed(game,job.item,job.original);
                return true;
            }
        } else if(channel && job.guest) {
            deliver(ctx,job);
        }
        return false;
    });
    pendingWork.store(!queue.empty());
}

static Item ledgerItem(const ReadItem& item) noexcept {
    return {item.item,item.quality,item.record,item.generationSeed,item.code};
}

// The item of a call that hands over a game pointer (the Almanac, Ctrl + right click, map Gheed).
// D2RLoader sends the Created notice during D2R's DropItemAt, with the item complete and readable. After the call the item
// is not always readable (a kill by the console), so the drop is recorded in the notice.
static thread_local DropWatch* dropping{};
DropWatch::DropWatch() noexcept : outer(dropping) { dropping=this; }
DropWatch::~DropWatch() { dropping=outer; }
void DropWatch::finished(const Unit* item) const noexcept {
    static std::atomic<bool> warned{};
    if(observing && item && !seen) warnOnce(warned,"drop came without a notice and does not count",0);
}

// Tells every player in the drop's act; each client compares with its own Grail.
static void announceDrop(const Ctx* ctx,Item row,uint32_t bank,uint32_t act,const Roster& players) noexcept {
    std::array<Peer,16> connections;
    {
        std::lock_guard lock(peerLock);
        connections=peers;
    }
    for(unsigned i=0;i<players.count;++i) {
        const auto& player=players.players[i];
        if(player.act!=act) continue;
        const DropNotice notice{player.id,row.quality,row.record,bank};
        if(player.id==local.load()) {
            queueDrop(notice);
            continue;
        }
        if(!channel) continue;
        for(const auto& peer:connections) {
            if(!peer.handle || peer.presence.player!=player.id || !peerPlays(ctx,peer.handle,player).value_or(false)) continue;
            const auto sent=network->sendToClient(ctx,channel,peer.handle,DropMessage,&notice,sizeof notice);
            if(tracing)
                plog::Info("Grail drop notice host player=%u quality=%u row=%u send=%u",player.id,row.quality,row.record,
                           static_cast<unsigned>(sent));
        }
    }
}

static void drop(const Ctx* ctx,D2RL::UnitHandle unit) noexcept {
    ReadItem read{};
    const auto readable=Read(ctx,identifyServices,unit,&read);
    if(readable==NoticeRead::NotTracked) return;
    if(readable!=NoticeRead::Ok) {
        static std::atomic<bool> warned{};
        warnOnce(warned,"drop could not be read and does not count",0);
        return;
    }
    const auto row=ledgerItem(read);
    const auto key=gameKey();
    trace("creation",key,row,UINT32_MAX,"drop-item-at");
    if(read.identified) {
        trace("drop-registration",key,row,UINT32_MAX,"already-identified");
        return;
    }
    // A new item lies in the act of the monster or object that dropped it.
    D2RL::Units::UnitInfo place{.structSize=D2RL::Units::UnitInfoSize};
    const auto placed=identifyServices.units->getUnitInfo(ctx,unit,&place);
    if(placed!=D2RL::Units::Result::Success) {
        static std::atomic<bool> warned{};
        warnOnce(warned,"drop has no act and does not count",static_cast<uint32_t>(placed));
        return;
    }
    try {
        const auto players=roster();
        const auto result=ledger.dropped(key,row,place.act,players);
        trace("drop-registration",key,row,UINT32_MAX,name(result));
        if(result==DropResult::Registered)
            announceDrop(ctx,row,static_cast<uint32_t>(place.bank),place.act,players);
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

// Both reports of an identified item end here. The ledger credits a drop once, so an item reported twice counts once.
static void credit(uint64_t key,const Item& row,uint32_t by,const char* source) noexcept {
    trace("identifier",key,row,by,"identified");
    const auto result=ledger.identified(key,row,by,roster());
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

static void created(const Ctx* ctx,const D2RL::ItemInteractions::ItemChangeEvent& event) noexcept {
    if(dropping) {
        dropping->seen=true;
        drop(ctx,event.item);
        return;
    }
    ReadItem offer{};
    if(IsGambleOffer(ctx,identifyServices,event,&offer)) stock(gameKey(),ledgerItem(offer));
}

static void identified(const Ctx* ctx,const D2RL::ItemInteractions::ItemChangeEvent& event) noexcept {
    IdentifiedItem notice{};
    const auto read=ReadNotice(ctx,identifyServices,event,&notice);
    if(read==NoticeRead::NotTracked) return;
    if(read!=NoticeRead::Ok) {
        static std::atomic<bool> warned{};
        if(!warned.exchange(true)) plog::Warn("Grail identify notice not counted: %s",Name(read));
        return;
    }
    credit(gameKey(),ledgerItem(notice.item),notice.player,"notice");
}

// The host's next update: reads what pd2rX's own hooks reported.
static void readReports(const Ctx* ctx,void*) noexcept {
    const auto key=gameKey();
    for(const auto& report:reports.Take()) {
        const bool sold=report.player==D2RL::InvalidUnitHandle;
        IdentifiedItem found{};
        const auto read=sold ? Read(ctx,identifyServices,report.item,&found.item)
                             : ReadIdentified(ctx,identifyServices,report.item,report.player,&found);
        if(read==NoticeRead::Ok) {
            if(sold) stock(key,ledgerItem(found.item));
            else credit(key,ledgerItem(found.item),found.player,"plugin");
        } else if(read!=NoticeRead::NotTracked) {
            static std::atomic<bool> warned{};
            if(!warned.exchange(true)) plog::Warn("Grail item report not counted: %s",Name(read));
        }
    }
}

// The loader sends no notice when a plugin calls the game's identify function itself, nor for map Gheed's stock. The caller
// reports the item here on the host's game thread. No player: a vendor made the item for sale.
static void report(const Unit* item,const Unit* player) noexcept {
    static std::atomic<bool> warned{};
    if(!observing) return;
    if(!threads || !threads->runOnGameThread ||
       !reports.Add(context,identifyServices,*threads,reinterpret_cast<const D2RL::Native::Unit*>(item),
                    reinterpret_cast<const D2RL::Native::Unit*>(player),readReports))
        warnOnce(warned,"item report could not be queued",0);
}

// D2RLoader 1.4.2 says that a Runeword is complete, but not which one: getItemDetails gives runewordRecordId -1 and
// prefixIds[0] is 0. D2R's own ResolveRuneword(item) returns the row's record; DataTableService gives the table that holds it.
static bool qualifyRecipes() noexcept {
    struct Witness {
        uint32_t offset;
        std::initializer_list<uint8_t> bytes;
    };
    const Witness witnesses[]{
        {0,{0x48,0x89,0x5c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x48,0x89,0x7c,0x24,0x20,
            0x55,0x41,0x54,0x41,0x55,0x41,0x56,0x41,0x57,0x48,0x8b,0xec,0x48,0x83,0xec,0x60}},
        {0x243,{0x48,0x8b,0x40,0x08,0x45,0x33,0xff,0x48,0x85,0xc0,0x74,0x91}},
        {0x275,{0x4c,0x69,0x75,0xc8,0xe8,0x00,0x00,0x00,0x4d,0x03,0x75,0x00}},
    };
    const auto& entry=d2r::sig::ResolveRuneword;
    if(entry.state!=sigscan::State::Ok) return false;
    for(const auto& witness:witnesses)
        if(std::memcmp(reinterpret_cast<const void*>(entry.address+witness.offset),
                       witness.bytes.begin(),witness.bytes.size())!=0) return false;
    return true;
}

static int32_t findRecipe(const Ctx* ctx,D2RL::UnitHandle item) noexcept {
    D2RL::Units::UnitInfo unit{.structSize=D2RL::Units::UnitInfoSize};
    D2RL::DataTables::TableView runes{.structSize=D2RL::DataTables::TableViewSize};
    if(!nativeRecipes || identifyServices.units->getUnitInfo(ctx,item,&unit)!=D2RL::Units::Result::Success ||
       tables->getTable(ctx,unit.bank,D2RL::DataTables::TableId::Runes,&runes)!=D2RL::DataTables::Result::Success ||
       runes.rowSize!=runewordStride) return -1;
    const void* record{};
    const auto resolve=[](const Ctx*,D2RL::Native::Game*,D2RL::Native::Unit* native,void* data) noexcept {
        *static_cast<const void**>(data)=d2r::Engine<const void* (*)(Unit*) noexcept>(d2r::sig::ResolveRuneword)(reinterpret_cast<Unit*>(native));
    };
    if(identifyServices.units->withNativeUnit(ctx,item,resolve,&record)!=D2RL::Units::Result::Success) return -1;
    return runewordRow(reinterpret_cast<uintptr_t>(runes.rows),runes.rowCount,reinterpret_cast<uintptr_t>(record));
}

struct MakerWork {
    uint64_t game,epoch;
    uint32_t maker,item;
    bool operator==(const MakerWork&) const = default;
};
static MakerWork lastMaker{};
static int32_t lastRecipe{-1};

// A player put an item into a socket. The notice for the last rune is the first that shows the finished Runeword.
static void socketed(const Ctx* ctx,const D2RL::ItemInteractions::ItemChangeEvent& event) noexcept {
    RunewordNotice made{};
    const auto read=ReadRuneword(ctx,identifyServices,event,&made);
    if(read==NoticeRead::NotTracked) return;
    if(read!=NoticeRead::Ok) {
        static std::atomic<bool> warned{};
        if(!warned.exchange(true)) plog::Warn("Grail Runeword notice not counted: %s",Name(read));
        return;
    }
    const auto key=gameKey();
    if(!key) return;
    const MakerWork work{key,generation.load(),made.maker,made.item};
    const auto record=findRecipe(ctx,event.otherItem);
    Item row{work.item,runewordQuality,0};
    if(tracing) plog::Info("Grail trace stage=runeword-notice item=%u row=%d",made.item,record);
    if(record<0) {
        trace("maker",key,row,work.maker,"recipe-unresolved");
        return;
    }
    if(work==lastMaker && record==lastRecipe) return;
    const auto now=roster();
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

// The loader's notice comes on the host's game thread, after the change is complete.
static void itemChanged(const Ctx* ctx,const D2RL::ItemInteractions::ItemChangeEvent* event,void*) noexcept {
    switch(event->kind) {
        case D2RL::ItemInteractions::ItemChangeKind::Created: created(ctx,*event); break;
        case D2RL::ItemInteractions::ItemChangeKind::Socketed: socketed(ctx,*event); break;
        case D2RL::ItemInteractions::ItemChangeKind::Identified: identified(ctx,*event); break;
        default: break;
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
    const bool tableService=ctx->QueryService(&tables)==ServiceQueryResult::Success &&
        D2RL::HasDataTableServiceField(tables,D2RL::DataTableServiceRequiredSize);
    nativeRecipes=qualifyRecipes() && tableService;
    if(!nativeRecipes) plog::Warn("Grail maker discovery disabled: native recipe witness mismatch or no table service");
    // Drop notices read the unique and set rows by column; without that they stay silent.
    if(!tableService || !D2RL::HasDataTableServiceField(tables,D2RL::DataTableServiceGetColumnInfoFieldEnd) ||
       !tables->getRow || !tables->getColumnInfo || !tables->readColumn) {
        plog::Warn("Grail drop notices off: no table columns");
    } else {
        dropColumns=true;
    }
    const net::ChannelRegistration registration{.structSize=net::ChannelRegistrationSize,
        .localChannelId=14,.compatibilityToken=0x475241494c41434bull,
        .hostMessage=hostMessage,.clientMessage=receive,.connectionState=connection};
    if(ctx->QueryService(&threads)!=ServiceQueryResult::Success ||
       !D2RL::HasThreadServiceField(threads,D2RL::ThreadServiceRequiredSize) || !threads->runOnGameThread || !threads->runOnUiThread ||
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

D2RL_PLUGIN_EXPORT void Pd2rXSeason14ItemIdentified(d2r::Game*,d2r::Unit* player,d2r::Unit* item) noexcept {
    if(player) grail::report(item,player);
}

void GrailVendorStock(d2r::Game* game,d2r::Unit* item) noexcept {
    if(game) grail::report(item,nullptr);
}

D2RL_PLUGIN_EXPORT uint64_t Pd2rXDiscoveryRevision() noexcept {
    return grail::discoveryRevision.load();
}

D2RL_PLUGIN_EXPORT void Pd2rXReadDiscoveryHistory(grail::DiscoverySnapshot* output,size_t size) noexcept {
    if(!output || size!=sizeof(*output)) return;
    std::lock_guard lock(grail::historyLock);
    *output=grail::history.rows;  // empty while nothing is loaded: the Compendium reads this one
}

// As above, but false, with `output` left as it is, while no record is loaded: none read yet, or the read failed.
D2RL_PLUGIN_EXPORT bool Pd2rXReadLoadedDiscoveryHistory(grail::DiscoverySnapshot* output,size_t size) noexcept {
    if(!output || size!=sizeof(*output)) return false;
    std::lock_guard lock(grail::historyLock);
    return grail::history.copyTo(*output);
}
