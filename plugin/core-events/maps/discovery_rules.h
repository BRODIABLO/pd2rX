#pragma once

#include <array>
#include <cstdint>
#include <map>
#include <tuple>

// The drop belongs to a single running game. Never persist live unit identities.
// D2R makes a new unit when it loads an area again: the unit ID, the address and the item seed of an item on the
// ground all change (BRODIABLO/Diablo#1938). The generation seed, quality, row and base code stay, so they name a drop.
// Party membership is compared independently at each event. Two unpartied
// players are never a party. Act equality applies only at the original drop.
namespace grail {
constexpr uint32_t solo = 0xffffffff;
constexpr uint32_t noAct = 0xffffffff;
struct Player {
    uint32_t id, client;
    uint32_t party;
    uint32_t act;
};
struct Roster {
    std::array<Player,16> players{};
    unsigned count{};
    const Player* find(uint32_t id) const noexcept {
        for(unsigned i=0;i<count;++i) if(players[i].id==id) return &players[i];
        return nullptr;
    }
    bool add(Player p) noexcept {
        if(count==players.size() || find(p.id)) return false;
        players[count++]=p;
        return true;
    }
};
struct Item {
    uint32_t id, quality, record;  // the unit ID is for the trace only
    uint32_t seed, code;           // generation seed and base item code
    auto key() const noexcept { return std::tuple{seed,quality,record,code}; }
};
struct ItemOrder {
    bool operator()(const Item& a,const Item& b) const noexcept { return a.key()<b.key(); }
};
struct Drop {
    Item item;
    Roster present;
    Roster pending;
    bool approved{};
    bool stock{};  // made by a vendor, not dropped: only the buyer is credited
};

struct AwardMessage {
    uint64_t serial;
    uint32_t quality, record;
    uint64_t token;
    uint32_t player, reserved;
};
struct Confirmation {
    uint64_t serial, token;
};
static_assert(sizeof(AwardMessage)==32 && sizeof(Confirmation)==16);

struct Delivery {
    AwardMessage message;
    uint64_t peer{};

    void sentTo(uint64_t handle) noexcept { peer=handle; }
    bool confirms(uint64_t sender,Confirmation reply) const noexcept {
        return peer && sender==peer && reply.serial==message.serial && reply.token==message.token;
    }
    bool targets(const Player& original,uint64_t token,uint32_t player,uint32_t client) const noexcept {
        if(!token) return false;
        if(message.token) return message.token==token;
        return original.id==player && original.client==client;
    }
};

template<class Queue,class Attempt>
void retryDeliveries(Queue& queue,uint64_t now,unsigned budget,Attempt attempt) {
    auto remaining=queue.size();
    for(auto cursor=queue.begin();remaining && budget && cursor!=queue.end();--remaining) {
        const auto delivery=cursor++;
        if(now<delivery->nextAttempt) continue;
        --budget;
        delivery->nextAttempt=now+1000;
        if(attempt(*delivery)) queue.erase(delivery);
        else queue.splice(queue.end(),queue,delivery);
    }
}

constexpr bool completedRuneword(bool playerInsertion,bool inserted,bool before,bool after) noexcept {
    return playerInsertion && inserted && !before && after;
}

constexpr int32_t runewordRow(uintptr_t first,uint64_t count,uintptr_t record) noexcept {
    constexpr uintptr_t stride=0xe8;
    if(!first || record<first || !count || count>65536) return -1;
    const auto offset=record-first;
    return offset%stride==0 && offset/stride<count ? static_cast<int32_t>(offset/stride) : -1;
}

inline bool together(const Player& a,const Player& b) noexcept {
    return a.id==b.id || (a.party!=solo && a.party==b.party);
}

enum class DropResult { Registered, Duplicate, Invalid, NoPlayers };
enum class IdentifyResult { Eligible, MissingDrop, GameMismatch, RosterRejected };

struct Identification {
    IdentifyResult result;
    Roster recipients{};
};

class Ledger {
    uint64_t gameKey{};
    std::map<Item,Drop,ItemOrder> drops;
public:
    void reset(uint64_t next) {
        drops.clear();
        gameKey=next;
    }
    DropResult dropped(uint64_t game,Item item,uint32_t act,const Roster& atDrop) {
        if(!game || act==noAct || (item.quality!=5 && item.quality!=7)) return DropResult::Invalid;
        if(gameKey!=game) reset(game);
        Drop drop{item,{}};
        for(unsigned i=0;i<atDrop.count;++i) {
            const Player& p=atDrop.players[i];
            if(p.act==act) drop.present.add(p);
        }
        if(!drop.present.count) return DropResult::NoPlayers;
        const auto [entry,inserted]=drops.try_emplace(item,drop);
        if(inserted) return DropResult::Registered;
        if(!entry->second.stock) return DropResult::Duplicate;
        entry->second=drop;
        return DropResult::Registered;
    }
    // A unique or set item a vendor made for sale or gamble. It is identified when it is bought.
    bool stocked(uint64_t game,Item item) {
        if(!game || (item.quality!=5 && item.quality!=7)) return false;
        if(gameKey!=game) reset(game);
        Drop entry{item};
        entry.stock=true;
        drops.insert_or_assign(item,entry);
        return true;
    }
    Identification identified(uint64_t game,Item item,uint32_t by,const Roster& now) {
        Roster winners{};
        if(!game || (gameKey && game!=gameKey)) return {IdentifyResult::GameMismatch};
        const auto it=drops.find(item);
        if(it==drops.end()) return {IdentifyResult::MissingDrop};
        auto& drop=it->second;
        if(drop.approved) return {IdentifyResult::MissingDrop};
        const auto& before=drop.present;
        const auto* then=before.find(by);
        const auto* current=now.find(by);
        if(drop.stock) {
            if(!current) return {IdentifyResult::RosterRejected};
            winners.add(*current);
            drop.approved=true;
            drop.pending=winners;
            return {IdentifyResult::Eligible,winners};
        }
        if(!then || !current || then->client!=current->client) return {IdentifyResult::RosterRejected};
        for(unsigned i=0;i<before.count;++i) {
            const auto& old=before.players[i];
            const auto* p=now.find(old.id);
            if(p && p->client==old.client && together(old,*then) && together(*p,*current))
                winners.add(*p);
        }
        drop.approved=true;
        drop.pending=winners;
        return {IdentifyResult::Eligible,winners};
    }

    bool confirmed(uint64_t game,Item item,const Player& player) noexcept {
        if(!game || game!=gameKey) return false;
        const auto it=drops.find(item);
        if(it==drops.end() || !it->second.approved) return false;
        auto& pending=it->second.pending;
        for(unsigned index=0;index<pending.count;++index) {
            const auto& candidate=pending.players[index];
            if(candidate.id!=player.id || candidate.client!=player.client) continue;
            pending.players[index]=pending.players[--pending.count];
            if(!pending.count) drops.erase(it);
            return true;
        }
        return false;
    }
};
}
