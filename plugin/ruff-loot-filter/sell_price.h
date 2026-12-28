#pragma once
// What Malah pays for an identified item on the ground, for the filter's sellPrice rules. No PluginSDK service gives the
// price of an item outside a shop, so this calls the game's own price function, as core-ui's ground tags do. That function
// stops the game on input it does not expect: every check below comes before the call (BRODIABLO/Diablo#1932).

#include "sig.h"

#include <D2RLPlugin/api.h>

#include <cstddef>
#include <cstdint>
#include <limits>

namespace RuffLootFilter::SellPrice {

// 0x2c7930, the client's own sell price in the inventory grid: esi = the vendor, rdi = QuestRecord(), then the difficulty
// and the local player, `mov r9, rdi`, `mov dword [rsp+28h], 1 (sell)`, `call ItemPrice`
inline constexpr char ClientSellPrice[] = "8b f0 e8 ?? ?? ?? ?? 48 8b f8 e8 ?? ?? ?? ?? 0f b6 d8 e8 ?? ?? ?? ?? 8b c8 e8 ?? ?? ?? ?? "
                                          "4c 8b cf c7 44 24 28 01 00 00 00 44 8b c3 89 74 24 20 49 8b d6 48 8b c8 e8 ?? ?? ?? ??";
// 0x36f0b0: only read. The call reaches D2RLoader's price listeners, which leave Malah's price alone.
inline sigscan::Entry ItemPrice {"ItemPrice", "sellprice", sigscan::Kind::Rip, 55, 59, ClientSellPrice};
// 0x10f180: the local player's quest record, null outside a game
inline sigscan::Entry QuestRecord {"QuestRecord", "sellprice", sigscan::Kind::Rip, 3, 7, ClientSellPrice};
// 0x2f8120: the unit that holds an item. With no second argument it only reads. The price function takes an item off its
// holder while it works, so an item with one is never priced.
inline sigscan::Entry ParentOwner {"ParentOwner", "sellprice", sigscan::Kind::Code, 0, 0,
                                   "40 53 48 83 ec 20 48 8b da 48 85 c9 75 ?? 88 4c 24 30 48 8d 4c 24 30 e8 ?? ?? ?? ?? 84 c0 74 ?? "
                                   "cc eb ?? e8 ?? ?? ?? ?? 48 8b c8 48 85 c0 74 ?? 48 8b 40 78 48 85 c0 74 ?? 83 78 1c 00 7c"};
inline sigscan::Entry* const Sigs[] = {&ItemPrice, &QuestRecord, &ParentOwner};

using Unit = D2RL::Native::Unit;
struct Natives {
    std::int32_t (*price)(Unit* player, Unit* item, std::uint8_t difficulty, void* quests, std::int32_t npc, std::int32_t kind) noexcept;
    void* (*questRecord)() noexcept;
    Unit* (*parentOwner)(Unit* item, std::int32_t* out) noexcept;
};

inline constexpr std::int32_t Malah = 0x201;  // whom the game itself prices with away from a shop
inline constexpr std::int32_t Sell = 1;

enum class Why : std::uint8_t {
    Known,
    Off,           // no price can be read at all
    Unidentified,  // a price would tell what the item hides
    OtherThread,
    NoGame,
    BadDifficulty,
    NoQuestRecord,
    NoUnit,
    NotOnGround,
    Held,
    NoPrice,
};

[[nodiscard]] constexpr const char* Text(Why why) noexcept {
    switch (why) {
    case Why::Known: return "known";
    case Why::Off: return "sell prices are off";
    case Why::Unidentified: return "unidentified";
    case Why::OtherThread: return "asked on another thread";
    case Why::NoGame: return "no game or player";
    case Why::BadDifficulty: return "unknown difficulty";
    case Why::NoQuestRecord: return "no quest record";
    case Why::NoUnit: return "the player or the item was not found";
    case Why::NotOnGround: return "not an item on the ground";
    case Why::Held: return "something holds the item";
    case Why::NoPrice: return "the game gave no price";
    }
    return "";
}

struct Price {
    Why why{Why::Off};
    std::uint32_t gold{};  // only when known
    std::uint32_t code{};  // a service's result, or the game's odd price
};

// Asking again would give the same answer, so the decision made without a price may be kept.
[[nodiscard]] constexpr bool Lasting(Why why) noexcept { return why == Why::Off || why == Why::Unidentified; }

struct Reader {
    const D2RL::PluginContext* context;
    const D2RL::UnitService* units;
    Natives game;
    bool uiThread;  // this call runs on the client's UI thread
};

struct Job {
    const Reader& r;
    D2RL::UnitHandle item;
    std::uint8_t difficulty;
    void* quests;
    Unit* player;
    Price out;
};

// The SDK gives the client's units with a null game. The host's come with one, and are not for the client's price.
inline void __cdecl WithItem(const D2RL::PluginContext*, D2RL::Native::Game* game, Unit* item, void* user) noexcept {
    auto& to = *static_cast<Job*>(user);
    if (game || !item) return;
    const auto* const head = reinterpret_cast<const std::uint32_t*>(item);  // type, class, id, mode
    if (head[0] != 4U || (head[3] != 3U && head[3] != 5U)) {
        to.out = {Why::NotOnGround, 0, head[3]};
        return;
    }
    if (to.r.game.parentOwner(item, nullptr)) {
        to.out = {Why::Held};
        return;
    }
    const auto gold = to.r.game.price(to.player, item, to.difficulty, to.quests, Malah, Sell);
    const bool good = gold > 0 && gold < std::numeric_limits<std::int32_t>::max();
    to.out = good ? Price{Why::Known, static_cast<std::uint32_t>(gold)} : Price{Why::NoPrice, 0, static_cast<std::uint32_t>(gold)};
}

inline void __cdecl WithPlayer(const D2RL::PluginContext* context, D2RL::Native::Game* game, Unit* player, void* user) noexcept {
    auto& to = *static_cast<Job*>(user);
    if (game || !player) return;
    to.player = player;
    const auto got = to.r.units->withNativeUnit(context, to.item, &WithItem, user);
    if (got != D2RL::Units::Result::Success) to.out = {Why::NoUnit, 0, static_cast<std::uint32_t>(got)};
}

[[nodiscard]] inline Price Read(const Reader& r, const D2RL::Items::ItemInfo& info) noexcept {
    namespace U = D2RL::Units;
    if (!(info.stateFlags & D2RL::Items::ItemStateIdentified)) return {Why::Unidentified};
    if (!r.uiThread) return {Why::OtherThread};
    U::SessionInfo session{};
    session.structSize = U::SessionInfoSize;
    if (const auto got = r.units->getSessionInfo(r.context, &session); got != U::Result::Success) {
        return {Why::NoGame, 0, static_cast<std::uint32_t>(got)};
    }
    D2RL::UnitHandle player{};
    if (const auto got = r.units->getLocalPlayer(r.context, &player); got != U::Result::Success) {
        return {Why::NoGame, 0, static_cast<std::uint32_t>(got)};
    }
    if (session.difficulty > 2U) return {Why::BadDifficulty, 0, session.difficulty};
    void* const quests = r.game.questRecord();
    if (!quests) return {Why::NoQuestRecord};
    Job job{r, info.unit, static_cast<std::uint8_t>(session.difficulty), quests, nullptr, {Why::NoUnit}};
    const auto got = r.units->withNativeUnit(r.context, player, &WithPlayer, &job);
    if (got != U::Result::Success) return {Why::NoUnit, 0, static_cast<std::uint32_t>(got)};
    return job.out;
}

} // namespace RuffLootFilter::SellPrice
