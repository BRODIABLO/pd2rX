#pragma once
// Reads an item's facts through PluginSDK and evaluates it, for labels, clicks, map icons, effects and drop sounds.

#include "sell_price.h"
#include "unit_cache.h"

#include <D2RLPlugin/api.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <limits>

namespace RuffLootFilter::ItemStats {

struct Services {
    const D2RL::PluginContext* context;
    const D2RL::ItemService* items;
    const D2RL::StatService* stats;
    const D2RL::UnitService* units;
    const SellPrice::Reader* prices{};  // null: no sell price can be read
};

// Which read failed, with its service's result number. No step: nothing failed.
struct Failure {
    const char* step{};
    std::uint32_t result{};
    SellPrice::Why price{};  // set: the sell price failed, not the stats
    explicit operator bool() const noexcept { return step != nullptr; }
};

inline constexpr std::uint32_t FirstEnhanced = 16;  // enhanced defense; 17 and 18 are enhanced damage
inline constexpr std::uint32_t LastEnhanced = 18;

// The game keeps life, mana and stamina in 256ths of a point; filter files count points, as PyreFly's plugin does.
[[nodiscard]] constexpr std::int32_t InPoints(std::uint32_t statId, std::int32_t value) noexcept {
    return statId >= 6U && statId <= 11U ? value / 256 : value;
}

// The game folds enhanced defense and damage into other stats; only the item's own lists still name them.
[[nodiscard]] inline Failure ReadEnhanced(const Services& s, const D2RL::Items::ItemInfo& info,
                                          Schema::ItemFacts& facts) noexcept {
    auto item = info.handle;
    if (item == D2RL::InvalidItemHandle) {  // always so after getItemInfoForUnit
        if (!D2RL::HasUnitServiceField(s.units, D2RL::UnitServiceToItemHandleFieldEnd)) return {"toItemHandle is missing"};
        const auto made = s.units->toItemHandle(s.context, info.unit, &item);
        if (made != D2RL::Units::Result::Success) return {"toItemHandle", static_cast<std::uint32_t>(made)};
    }
    D2RL::Items::ItemDetails details{};
    details.structSize = D2RL::Items::ItemDetailsSize;
    std::array<D2RL::Items::ItemStatValue, 128> own{};
    const auto read = s.items->getItemDetails(s.context, item, &details, own.data(), static_cast<std::uint32_t>(own.size()));
    if (read != D2RL::Items::Result::Success) return {"getItemDetails", static_cast<std::uint32_t>(read)};
    std::array<std::int64_t, LastEnhanced - FirstEnhanced + 1> sums{};  // several lists can name the same stat
    for (std::uint32_t i = 0; i < details.statCount && i < own.size(); ++i) {
        if (own[i].statId >= FirstEnhanced && own[i].statId <= LastEnhanced) sums[own[i].statId - FirstEnhanced] += own[i].value;
    }
    for (std::uint32_t i = 0; i < sums.size(); ++i) {
        using Limits = std::numeric_limits<std::int32_t>;
        const auto sum = static_cast<std::int32_t>(std::clamp<std::int64_t>(sums[i], Limits::min(), Limits::max()));
        // A total the game still names stays.
        if (!facts.SetOrAddStat(static_cast<std::uint16_t>(FirstEnhanced + i), 0, sum, false)) return {"too many stats"};
    }
    return {};
}

// After a failure the stats are unknown, never partly known.
[[nodiscard]] inline Failure Read(const Services& s, const D2RL::Items::ItemInfo& info, bool enhanced,
                                  Schema::ItemFacts& facts) noexcept {
    facts.statsKnown = false;
    facts.statCount = 0;
    struct Out {
        Schema::ItemFacts* facts;
        bool full;
    } out{&facts, false};
    const auto add = [](const D2RL::PluginContext*, const D2RL::Stats::StatEntry* entry, void* user) noexcept {
        auto& to = *static_cast<Out*>(user);
        to.full |= !to.facts->SetOrAddStat(static_cast<std::uint16_t>(entry->statId), static_cast<std::uint16_t>(entry->layer),
                                           InPoints(entry->statId, entry->value));
        return D2RL::Units::Visit::Continue;
    };
    // forEachStat takes Base or Effective only. Plugin stat rules never change an item's stats.
    const auto listed = s.stats->forEachStat(s.context, info.unit, D2RL::Stats::ValueKind::Effective, add, &out, nullptr);
    Failure failed{};
    if (listed != D2RL::Stats::Result::Success) {
        failed = {"forEachStat", static_cast<std::uint32_t>(listed)};
    } else if (out.full) {
        failed = {"too many stats"};
    } else if (enhanced) {
        failed = ReadEnhanced(s, info, facts);
    }
    if (failed) facts.statCount = 0;
    facts.statsKnown = !failed;
    return failed;
}

// Stats and the sell price are read only when a rule that could still match asks for them. If that read fails, the rule
// stops the search, the item keeps showing, and nothing is stored: the next look reads again. An unidentified item has no
// known price for as long as it lies there, so its decision is stored, with the price unknown.
[[nodiscard]] inline Failure Evaluate(const Services& s, Cache::UnitEvaluationCache& cache, const D2RL::Items::ItemInfo& info,
                                      const Schema::FilterRuleTable& table, std::uint64_t now, Schema::ItemFacts& facts,
                                      Schema::EvaluatedDecision& decision) noexcept {
    const std::uint32_t code = Tables::CanonicalItemCode(info.code);
    if (cache.Lookup(info.runtimeId, code, info.classId, table.generation, now, false, facts, decision)) return {};
    facts.ResetScalars();
    facts.code = code;
    facts.classIdKnown = true;
    facts.classId = info.classId;
    facts.quantityKnown = true;
    facts.quantity = info.quantity > 0 ? static_cast<std::uint32_t>(info.quantity) : 1U;
    facts.qualityKnown = true;
    facts.quality = static_cast<std::uint32_t>(info.quality);
    facts.itemLevelKnown = true;
    facts.itemLevel = info.itemLevel;
    facts.socketsKnown = true;
    facts.sockets = info.socketCount;
    facts.etherealKnown = true;
    facts.ethereal = (info.stateFlags & D2RL::Items::ItemStateEthereal) != 0U;
    facts.identifiedKnown = true;
    facts.identified = (info.stateFlags & D2RL::Items::ItemStateIdentified) != 0U;
    Failure failed{};
    while (!failed) {
        const auto next = Schema::NextRequiredProperty(table.rules, facts, table.xrayMode);
        if (next == Schema::NextProperty::Stats) {
            failed = Read(s, info, table.usesEnhancedStats && !Tables::IsGoldCode(code), facts);
        } else if (next == Schema::NextProperty::SellPrice) {
            const auto price = s.prices ? SellPrice::Read(*s.prices, info) : SellPrice::Price{};
            if (price.why != SellPrice::Why::Known) {
                if (!SellPrice::Lasting(price.why)) failed = {SellPrice::Text(price.why), price.code, price.why};
                break;
            }
            facts.sellPriceKnown = true;
            facts.sellPrice = price.gold;
            facts.sellPriceObservedMs = now;
        } else {
            break;
        }
    }
    (void)Schema::ResolveDecision(&table, facts, decision);
    if (!failed) cache.Store(info.runtimeId, code, info.classId, table.generation, now, facts, decision);
    return failed;
}

} // namespace RuffLootFilter::ItemStats
