#include "buff_tracker.hpp"
#include "loose_buff_hud.hpp"
#include "timer_metadata.hpp"

#include "core/buff_display_bus.hpp"
#include "core/services.hpp"
#include "core/stat_list_post_bus.hpp"
#include "native/native_contract.hpp"
#include "native/signatures.hpp"

#include <D2RLPlugin/stats.h>
#include <D2RLPlugin/units.h>

#include <Windows.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>


namespace BuffPanel::Systems::BuffTracker {
namespace {

using GetStatListFromUnitAndStateFn = void*(__fastcall*)(void* unit, std::int32_t state) noexcept;

// StatList semantic field layout is runtime-qualified on D2R build 93847. The
// runtime catalog is derived directly from the active mod's Excel files
// (states.txt, skills.txt, itemstatcost.txt), with optional loose buff-hud.txt
// override support, and declares how each state is presented: finite timer or
// resource pool. Native CURSE lists remain excluded as a safety boundary. Timer
// rows require finite future expiry metadata. Native skill ID is preferred;
// timer skill_id is an optional fallback when the StatList exposes skill=0.
// skillLevel is not used for qualification. Resource rows read their
// state and their current/max values through the SDK's StatService and do not
// require an expiry. Timers keep the native list: StatListInfo has no curse,
// suppressed or disabled flag, and gives the skill of some lists only.
constexpr std::uint32_t UnitTypeOffset = 0x00;
constexpr std::uint32_t UnitIdOffset = 0x08;
constexpr std::uint32_t UnitStatListExOffset = 0x88;
constexpr std::uint32_t PlayerUnitType = 0;
constexpr std::uint32_t StatListPrevLinkOffset = 0x68;
constexpr std::uint32_t StatListActiveHeadOffset = 0x90;
constexpr std::uint32_t MaxStatListWalk = 256u;
constexpr std::uint32_t StatListCurseFlag = 0x00000020u;
constexpr std::uint32_t SharedStashProxyState = 186u; // states.txt: sharedstash; D2RLoader 1.3 proxy marker

const D2RL::PluginContext* Context{};
const D2RL::ThreadService* Threads{};
const D2RL::LifecycleService* Lifecycle{};
const D2RL::UnitService* Units{};
const D2RL::StatService* UnitStats{};
GetStatListFromUnitAndStateFn GetStatListFromUnitAndState{};
D2RL::Lifecycle::ListenerHandle DataTablesListener{D2RL::Lifecycle::InvalidHandle};
std::array<D2RL::Lifecycle::ListenerHandle, 3> GameplayListeners{};

struct BuffDefinition final {
    std::uint32_t stateId{};
    Core::BuffDisplayMode displayMode{Core::BuffDisplayMode::Timer};
    std::int32_t valueStatId{};
    std::int32_t maxStatId{};
    std::int32_t sourceSkillId{};
    std::uint8_t valueShift{};
};

struct WhitelistCache final {
    std::uint64_t revision{};
    std::vector<BuffDefinition> definitions;
};

std::mutex WhitelistUpdateMutex;
std::array<WhitelistCache, 4> WhitelistSlots{};
std::uint64_t WhitelistGeneration{};
std::atomic<const WhitelistCache*> Whitelist{nullptr};

struct TimerPresenceRecord final {
    std::uint64_t key{};
    std::uint32_t stateId{};
    std::uint32_t skillId{};
    std::uint32_t expireFrame{};
    std::uint32_t lastPostFrame{};
};

std::mutex TimerPresenceMutex;
std::array<TimerPresenceRecord, Core::MaximumPublishedBuffs> TimerPresenceRecords{};

std::atomic<std::uint64_t> CurrentSessionGeneration{};
std::atomic<bool> HasLocalGameAuthority{};
std::atomic<bool> FramePumpScheduled{};

std::atomic<bool> NoClockReported{};
std::atomic<bool> ClockReported{};

// A joined client's buffs come from its host (ApplyRemoteBuffs). Its own copy of
// the player has no game, so the HUD runs on a 25 Hz clock started when the
// game was joined.
std::mutex RemoteMutex;
std::vector<std::uint64_t> RemoteKeys;
std::atomic<std::int64_t> RemoteEpochMs{};
std::atomic<bool> RemoteReported{};
std::atomic<std::uint32_t> LastPumpedGameFrame{}; // once per 25 Hz game frame
std::atomic<std::uint32_t> LastTimerDiscoveryFrame{}; // once per game frame

[[nodiscard]] bool IsReadableRange(const void* address, std::size_t size) noexcept {
    if (address == nullptr || size == 0) return false;
    const auto start = reinterpret_cast<std::uintptr_t>(address);
    const auto end = start + size;
    if (start < 0x10000u || end < start) return false;
    __try {
        const auto* bytes = static_cast<const volatile std::uint8_t*>(address);
        for (std::size_t offset = 0; offset < size; offset += 4096) {
            (void)bytes[offset];
        }
        (void)bytes[size - 1];
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

template <typename T>
[[nodiscard]] bool ReadField(const void* base, std::size_t offset, T& value) noexcept {
    if (base == nullptr) return false;
    const auto start = reinterpret_cast<std::uintptr_t>(base);
    if (start < 0x10000u || offset > static_cast<std::size_t>(UINTPTR_MAX - start)) return false;
    const auto* address = reinterpret_cast<const void*>(start + offset);
    __try {
        std::memcpy(&value, address, sizeof(T));
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

void __cdecl AuthorityProbe(const D2RL::PluginContext*, void*) noexcept {}

[[nodiscard]] bool RefreshLocalGameAuthority() noexcept {
    if (Context == nullptr || Threads == nullptr || Threads->runOnGameThread == nullptr) {
        HasLocalGameAuthority.store(false, std::memory_order_release);
        return false;
    }
    const bool authoritative =
        Threads->runOnGameThread(Context, &AuthorityProbe, nullptr) == D2RL::Threads::Result::Success;
    HasLocalGameAuthority.store(authoritative, std::memory_order_release);
    return authoritative;
}

// Whether the unit has a stat list of the state, as D2R's own lookup finds it.
[[nodiscard]] bool HasStateList(D2RL::UnitHandle unit, std::uint32_t state) noexcept {
    D2RL::Stats::StatListInfo info{.structSize = D2RL::Stats::StatListInfoSize};
    return UnitStats != nullptr && UnitStats->getStateInfo(Context, unit, state, &info) == D2RL::Stats::Result::Success;
}

[[nodiscard]] std::int32_t ReadStat(D2RL::UnitHandle unit, std::int32_t stat) noexcept {
    std::int32_t value{};
    return UnitStats != nullptr
            && UnitStats->readStat(Context, unit, static_cast<std::uint32_t>(stat), 0, D2RL::Stats::ValueKind::Effective, &value)
                == D2RL::Stats::Result::Success
        ? value : 0;
}

// This client's player. On the game thread the handle reads the host's copy, and a joined client has none.
// D2RLoader 1.3 materializes the shared stash as a UNIT_PLAYER-shaped proxy carrying state 186 (sharedstash):
// it is not the gameplay player and is never taken for it.
[[nodiscard]] bool HostPlayer(D2RL::UnitHandle& player) noexcept {
    player = D2RL::InvalidUnitHandle;
    return Units != nullptr
        && Units->getLocalPlayer(Context, &player) == D2RL::Units::Result::Success
        && !HasStateList(player, SharedStashProxyState);
}

[[nodiscard]] bool IsSameHostUnit(D2RL::UnitHandle player, const void* unit) noexcept {
    struct Match final {
        const void* unit{};
        bool same{};
    } match{.unit = unit};
    const auto compare = [](const D2RL::PluginContext*, D2RL::Native::Game* game, D2RL::Native::Unit* native, void* userData) noexcept {
        auto& out = *static_cast<Match*>(userData);
        out.same = game != nullptr && native == out.unit;
    };
    return Units->withNativeUnit(Context, player, compare, &match) == D2RL::Units::Result::Success && match.same;
}

// The host game's frame counter, the clock of every StatList expiry. The client's own counter is never used.
[[nodiscard]] bool ReadGameFrame(std::uint32_t& frame) noexcept {
    frame = 0;
    D2RL::Units::SessionInfo session{.structSize = D2RL::Units::SessionInfoSize};
    if (Units == nullptr || Units->getSessionInfo(Context, &session) != D2RL::Units::Result::Success
        || (session.flags & D2RL::Units::SessionClientCopy) != 0) {
        return false;
    }
    frame = session.frame;
    return frame != 0;
}

void ReportClock(std::uint32_t frame) noexcept {
    if (ClockReported.exchange(true, std::memory_order_relaxed) || Context == nullptr) return;
    char line[160]{};
    std::snprintf(line, sizeof(line), "Buff HUD: tracking buffs from a player unit with a game clock (frame %u).", frame);
    Context->LogInfo(line);
}

[[nodiscard]] const BuffDefinition* FindBuffDefinition(
    const WhitelistCache* cache,
    std::uint32_t state) noexcept {
    if (cache == nullptr) return nullptr;
    const auto it = std::lower_bound(
        cache->definitions.begin(),
        cache->definitions.end(),
        state,
        [](const BuffDefinition& definition, std::uint32_t value) noexcept {
            return definition.stateId < value;
        });
    return it != cache->definitions.end() && it->stateId == state ? &*it : nullptr;
}

[[nodiscard]] const char* CatalogSourceLabel(LooseBuffHud::CatalogSource source) noexcept {
    switch (source) {
    case LooseBuffHud::CatalogSource::LooseOverride:
        return "loose-override";
    case LooseBuffHud::CatalogSource::ExcelFiles:
        return "excel-files";
    case LooseBuffHud::CatalogSource::BuiltinFallback:
        return "builtin-fallback";
    default:
        return "none";
    }
}

[[nodiscard]] bool RefreshWhitelist(std::uint64_t revision) noexcept {
    if (Context == nullptr) return false;
    const auto resolution = LooseBuffHud::ResolveCatalog(
        Context->modSupportDirectory != nullptr ? Context->modSupportDirectory : L"",
        Context->modDirectory != nullptr ? Context->modDirectory : L"",
        Context->activeMod != nullptr ? Context->activeMod : "");
    if (resolution.source == LooseBuffHud::CatalogSource::InvalidOverride
        || resolution.entries.empty()) {
        Whitelist.store(nullptr, std::memory_order_release);
        char line[512]{};
        std::snprintf(
            line,
            sizeof(line),
            "Buff HUD: catalog resolution failed (%s); whitelist-driven BuffHud publishing is disabled.",
            resolution.error.c_str());
        Context->LogError(line);
        return false;
    }

    std::size_t count{};
    std::uint64_t publishedRevision{};
    {
        std::lock_guard lock(WhitelistUpdateMutex);
        ++WhitelistGeneration;
        auto& slot = WhitelistSlots[WhitelistGeneration % WhitelistSlots.size()];
        slot.revision = revision != 0 ? revision : WhitelistGeneration;
        slot.definitions.clear();
        slot.definitions.reserve(resolution.entries.size());
        for (const auto& entry : resolution.entries) {
            slot.definitions.push_back(BuffDefinition{
                .stateId = entry.stateId,
                .displayMode = entry.isResource
                    ? Core::BuffDisplayMode::Resource
                    : Core::BuffDisplayMode::Timer,
                .valueStatId = entry.valueStatId,
                .maxStatId = entry.maxStatId,
                .sourceSkillId = entry.sourceSkillId,
                .valueShift = entry.valueShift,
            });
        }
        count = slot.definitions.size();
        publishedRevision = slot.revision;
        Whitelist.store(&slot, std::memory_order_release);
    }

    const auto sourcePath = resolution.path.empty()
        ? std::string{"<builtin>"}
        : resolution.path.string();
    char line[512]{};
    std::snprintf(
        line,
        sizeof(line),
        "Buff HUD: catalog ready; source=%s path=%s enabledDefinitions=%zu revision=%llu.",
        CatalogSourceLabel(resolution.source),
        sourcePath.c_str(),
        count,
        static_cast<unsigned long long>(publishedRevision));
    Context->LogInfo(line);
    return true;
}

void __cdecl OnTablesLoaded(
    const D2RL::PluginContext* context,
    const D2RL::Lifecycle::DataTablesLoadedEvent* event,
    void*) noexcept {
    if (context == nullptr
        || !D2RL::Lifecycle::HasDataTablesLoadedEventField(
            event, D2RL::Lifecycle::DataTablesLoadedEventRequiredSize)) {
        return;
    }
    (void)RefreshWhitelist(event->revision);
}

[[nodiscard]] std::uint64_t AutomaticBuffKey(std::uint32_t state, std::uint32_t skill) noexcept {
    // Numeric FNV-1a namespace so automatic StatList entries cannot collide
    // with the readable keys used by explicit gameplay producers.
    std::uint64_t hash = 14695981039346656037ULL;
    constexpr char tag[] = "buff-panel:auto-statlist-buff";
    for (const unsigned char ch : tag) {
        if (ch == 0) break;
        hash ^= ch;
        hash *= 1099511628211ULL;
    }
    for (unsigned shift = 0; shift < 32; shift += 8) {
        hash ^= static_cast<std::uint8_t>(state >> shift);
        hash *= 1099511628211ULL;
    }
    for (unsigned shift = 0; shift < 32; shift += 8) {
        hash ^= static_cast<std::uint8_t>(skill >> shift);
        hash *= 1099511628211ULL;
    }
    return hash == 0 ? 1 : hash;
}

[[nodiscard]] bool IsFrameInFuture(std::uint32_t future, std::uint32_t now) noexcept {
    return static_cast<std::int32_t>(future - now) > 0;
}

void ClearTimerPresenceRecords() noexcept {
    std::lock_guard lock(TimerPresenceMutex);
    TimerPresenceRecords = {};
}

void RecordTimerPresence(
    std::uint64_t key,
    std::uint32_t stateId,
    std::uint32_t skillId,
    std::uint32_t expireFrame,
    std::uint32_t postFrame) noexcept {
    if (key == 0 || stateId == 0 || skillId == 0 || expireFrame == 0) return;
    std::lock_guard lock(TimerPresenceMutex);
    TimerPresenceRecord* empty = nullptr;
    for (auto& record : TimerPresenceRecords) {
        if (record.key == key) {
            record.stateId = stateId;
            record.skillId = skillId;
            record.expireFrame = expireFrame;
            record.lastPostFrame = postFrame;
            return;
        }
        if (record.key == 0 && empty == nullptr) empty = &record;
    }
    if (empty != nullptr) {
        *empty = TimerPresenceRecord{
            .key = key,
            .stateId = stateId,
            .skillId = skillId,
            .expireFrame = expireFrame,
            .lastPostFrame = postFrame,
        };
    }
}

// The native list can be re-used when a skill such as Venom is recast. A
// STATLIST_PostStatList notification is not guaranteed for an in-place update:
// read the *currently attached* state every frame, not only its presence.
// Keep the original 0x30 native readable-range qualification, while the logical
// timer model intentionally stops before the unused skillLevel field at +0x2C.
using NativeTimerMetadata = Internal::TimerMetadata;

[[nodiscard]] bool TryResolveStatListTimer(
    void* statList,
    std::uint32_t expectedState,
    std::uint32_t configuredSkill,
    std::uint32_t currentFrame,
    std::uint32_t& skill,
    std::uint32_t& expiry,
    std::uint32_t requiredSkill = 0) noexcept {
    NativeTimerMetadata metadata{};
    if (!IsReadableRange(statList, Native::Contract::StatListBuffMetadataBytes)
        || !ReadField(statList, Native::Contract::StatListBuffFlagsOffset, metadata)
        || !Internal::ResolveTimer(
            metadata, expectedState, configuredSkill, currentFrame, skill, expiry)) {
        return false;
    }
    return requiredSkill == 0 || skill == requiredSkill;
}

// STATLIST_GetStatListFromUnitAndState (0x2F5940) inspects both the active
// (+0x90) and secondary/suppressed (+0x98) chains and returns the first state
// match. If that first match is non-temporary or suppressed, walk the active
// +0x90 chain directly so an active timer is never hidden by a secondary list.
// No match at all means that chain holds no list of the state, so there is
// nothing to walk: the usual case for each catalog state on every game frame.
[[nodiscard]] bool FindActiveTimerOnUnit(
    void* unit,
    std::uint32_t expectedState,
    std::uint32_t configuredSkill,
    std::uint32_t currentFrame,
    std::uint32_t& skill,
    std::uint32_t& expiry,
    std::uint32_t requiredSkill = 0) noexcept {
    skill = 0;
    expiry = 0;
    if (unit == nullptr || expectedState == 0 || currentFrame == 0) return false;
    if (GetStatListFromUnitAndState != nullptr) {
        void* candidate = GetStatListFromUnitAndState(unit, static_cast<std::int32_t>(expectedState));
        if (candidate == nullptr) return false;
        if (TryResolveStatListTimer(
                candidate, expectedState, configuredSkill, currentFrame, skill, expiry, requiredSkill)) {
            return true;
        }
    }
    void* statListEx{};
    std::uint32_t exFlags{};
    if (!ReadField(unit, UnitStatListExOffset, statListEx)
        || statListEx == nullptr
        || !ReadField(statListEx, Native::Contract::StatListBuffFlagsOffset, exFlags)
        || (exFlags & Internal::StatListExtendedFlag) == 0) {
        return false;
    }
    void* list{};
    if (!ReadField(statListEx, StatListActiveHeadOffset, list)) return false;
    for (std::uint32_t step = 0; list != nullptr && step < MaxStatListWalk; ++step) {
        if (TryResolveStatListTimer(
                list, expectedState, configuredSkill, currentFrame, skill, expiry, requiredSkill)) {
            return true;
        }
        void* prev{};
        if (!ReadField(list, StatListPrevLinkOffset, prev) || prev == list) break;
        list = prev;
    }
    return false;
}

void RefreshTimerPresence(void* player, std::uint32_t currentFrame) noexcept {
    if (player == nullptr || GetStatListFromUnitAndState == nullptr || currentFrame == 0) return;

    struct Removal final {
        std::uint64_t key{};
        std::uint32_t stateId{};
        std::uint32_t skillId{};
        std::uint32_t expireFrame{};
    };
    struct Refresh final {
        std::uint64_t key{};
        std::uint32_t stateId{};
        std::uint32_t skillId{};
        std::uint32_t oldExpireFrame{};
        std::uint32_t newExpireFrame{};
    };
    std::array<Removal, Core::MaximumPublishedBuffs> removals{};
    std::size_t removalCount{};
    std::array<Refresh, Core::MaximumPublishedBuffs> refreshes{};
    std::size_t refreshCount{};

    {
        std::lock_guard lock(TimerPresenceMutex);
        for (auto& record : TimerPresenceRecords) {
            if (record.key == 0) continue;

            // Preserve the original countdown lifecycle: natural expiration
            // belongs to BuffHud; never reinterpret it as early removal.
            if (!IsFrameInFuture(record.expireFrame, currentFrame)) {
                record = {};
                continue;
            }
            if (record.lastPostFrame == currentFrame) continue;

            std::uint32_t liveSkill{};
            std::uint32_t liveExpire{};
            if (FindActiveTimerOnUnit(
                    player,
                    record.stateId,
                    record.skillId,
                    currentFrame,
                    liveSkill,
                    liveExpire,
                    record.skillId)) {
                const auto delta = liveExpire > record.expireFrame
                    ? (liveExpire - record.expireFrame)
                    : (record.expireFrame - liveExpire);
                if (delta >= 3u && refreshCount < refreshes.size()) {
                    refreshes[refreshCount++] = Refresh{
                        .key = record.key,
                        .stateId = record.stateId,
                        .skillId = record.skillId,
                        .oldExpireFrame = record.expireFrame,
                        .newExpireFrame = liveExpire,
                    };
                    record.expireFrame = liveExpire;
                    record.lastPostFrame = currentFrame;
                }
                continue;
            }

            // No active temporary timer for this state/skill remains on the
            // unit (either the state was removed or only a non-timer/suppressed
            // StatList remains). Remove the HUD entry immediately.
            if (removalCount < removals.size()) {
                removals[removalCount++] = Removal{
                    .key = record.key,
                    .stateId = record.stateId,
                    .skillId = record.skillId,
                    .expireFrame = record.expireFrame,
                };
            }
            record = {};
        }
    }

    for (std::size_t i = 0; i < refreshCount; ++i) {
        const auto& refresh = refreshes[i];
        const auto snapshot = Core::BuffDisplays().Snapshot();
        for (std::size_t j = 0; j < snapshot.count; ++j) {
            const auto& entry = snapshot.entries[j];
            if (entry.key != refresh.key || entry.displayMode != Core::BuffDisplayMode::Timer
                || entry.expireGameFrame != refresh.oldExpireFrame) continue;
            auto updated = entry;
            updated.expireGameFrame = refresh.newExpireFrame;
            if (!Core::BuffDisplays().Upsert(updated)) {
                break;
            }
            break;
        }
    }

    for (std::size_t i = 0; i < removalCount; ++i) {
        const auto& removal = removals[i];
        if (Core::BuffDisplays().Remove(removal.key)) {
        } else {
        }
    }
}

[[nodiscard]] std::int32_t NormalizeResourceValue(std::int32_t rawValue, std::uint8_t valueShift) noexcept {
    if (valueShift == 0) return rawValue;
    const auto divisor = static_cast<std::int64_t>(1) << valueShift;
    return static_cast<std::int32_t>(static_cast<std::int64_t>(rawValue) / divisor);
}

void RefreshResourceBuffs(D2RL::UnitHandle player) noexcept {
    const auto* cache = Whitelist.load(std::memory_order_acquire);
    if (cache == nullptr) return;

    const auto snapshot = Core::BuffDisplays().Snapshot();
    for (const auto& definition : cache->definitions) {
        if (definition.displayMode != Core::BuffDisplayMode::Resource
            || definition.valueStatId <= 0
            || definition.maxStatId <= 0
            || definition.sourceSkillId <= 0) {
            continue;
        }

        const auto key = AutomaticBuffKey(
            definition.stateId,
            static_cast<std::uint32_t>(definition.sourceSkillId));
        const Core::BuffDisplayEntry* existing = nullptr;
        for (std::size_t index = 0; index < snapshot.count; ++index) {
            if (snapshot.entries[index].key == key) {
                existing = &snapshot.entries[index];
                break;
            }
        }

        // A positive stat pool alone does not prove that its buff is active.
        // Mods can reuse stat IDs (Reimagined uses stock Psychic Ward IDs for
        // corruption flags), and a depleted buff can leave its maximum behind.
        // Require the attached native state for EVERY resource definition.
        if (!HasStateList(player, definition.stateId)) {
            if (existing != nullptr && Core::BuffDisplays().Remove(key)) {
            }
            continue;
        }

        const auto rawCurrent = ReadStat(player, definition.valueStatId);
        const auto rawMaximum = ReadStat(player, definition.maxStatId);
        const auto current = NormalizeResourceValue(rawCurrent, definition.valueShift);
        const auto maximum = NormalizeResourceValue(rawMaximum, definition.valueShift);

        if (rawCurrent <= 0 || rawMaximum <= 0) {
            if (existing != nullptr && Core::BuffDisplays().Remove(key)) {
            }
            if (rawCurrent > 0 && rawMaximum <= 0) {
            }
            continue;
        }

        if (existing != nullptr
            && existing->displayMode == Core::BuffDisplayMode::Resource
            && existing->sourceSkillId == definition.sourceSkillId
            && existing->valueStatId == definition.valueStatId
            && existing->maxStatId == definition.maxStatId
            && existing->currentValue == current
            && existing->maximumValue == maximum) {
            continue;
        }

        Core::BuffDisplayEntry entry{};
        entry.key = key;
        entry.sourceSkillId = definition.sourceSkillId;
        entry.displayMode = Core::BuffDisplayMode::Resource;
        entry.valueStatId = definition.valueStatId;
        entry.maxStatId = definition.maxStatId;
        entry.currentValue = current;
        entry.maximumValue = maximum;
        entry.stacks = 1;
        entry.priority = 100;
        if (!Core::BuffDisplays().Upsert(entry)) {
            continue;
        }

        if (existing == nullptr) {
        } else {
        }
    }
}

// Some duration effects renew an attached StatList in place, without a new
// STATLIST_PostStatList event. Discover only explicitly whitelisted timer
// states from the authoritative player's currently attached native lists.
// This is a read-only fallback, not a second native hook or a new buff source.
void DiscoverAttachedTimers(void* player, std::uint32_t currentFrame) noexcept {
    if (currentFrame == 0 || LastTimerDiscoveryFrame.load(std::memory_order_relaxed) == currentFrame) return;
    LastTimerDiscoveryFrame.store(currentFrame, std::memory_order_relaxed);
    const auto* cache = Whitelist.load(std::memory_order_acquire);
    if (player == nullptr || GetStatListFromUnitAndState == nullptr || cache == nullptr) return;

    auto snapshot = Core::BuffDisplays().Snapshot();
    for (const auto& definition : cache->definitions) {
        if (definition.displayMode != Core::BuffDisplayMode::Timer) continue;
        const auto state = definition.stateId;
        std::uint32_t skill{}, expiry{};
        if (!FindActiveTimerOnUnit(
                player,
                state,
                definition.sourceSkillId > 0
                    ? static_cast<std::uint32_t>(definition.sourceSkillId) : 0u,
                currentFrame,
                skill,
                expiry)) {
            continue;
        }
        const TimerPresenceRecord witness{
            .key = AutomaticBuffKey(state, skill),
            .stateId = state,
            .skillId = skill,
        };
        bool alreadyPublished = false;
        for (std::size_t i = 0; i < snapshot.count; ++i) {
            if (snapshot.entries[i].key == witness.key
                && snapshot.entries[i].displayMode == Core::BuffDisplayMode::Timer) {
                alreadyPublished = true;
                break;
            }
        }
        if (alreadyPublished) {
            continue;
        }
        Core::BuffDisplayEntry entry{};
        entry.key = witness.key;
        entry.sourceSkillId = static_cast<std::int32_t>(skill);
        entry.nameKey = LooseBuffHud::StateNameKey(state);
        entry.displayMode = Core::BuffDisplayMode::Timer;
        entry.expireGameFrame = expiry;
        entry.stacks = 1;
        entry.priority = 100;
        if (!Core::BuffDisplays().Upsert(entry)) {
            continue;
        }
        RecordTimerPresence(witness.key, state, skill, expiry, currentFrame);
        // Keep the per-frame snapshot in step so a duplicate table row or key
        // cannot consume two HUD positions during this scan.
        snapshot = Core::BuffDisplays().Snapshot();
    }
}

void QueueFramePump() noexcept;

// The timers of the player's native lists. The pointer is used only here, inside withNativeUnit's callback.
void PumpTimers(const D2RL::PluginContext*, D2RL::Native::Game* game, D2RL::Native::Unit* player, void* userData) noexcept {
    if (game == nullptr) return;
    const auto frame = *static_cast<const std::uint32_t*>(userData);
    RefreshTimerPresence(player, frame);
    DiscoverAttachedTimers(player, frame);
}

void __cdecl FramePumpOnGameThread(const D2RL::PluginContext* context, void*) noexcept {
    FramePumpScheduled.store(false, std::memory_order_release);
    if (context == nullptr || context != Context) return;
    const auto session = CurrentSessionGeneration.load(std::memory_order_acquire);
    D2RL::UnitHandle player = D2RL::InvalidUnitHandle;
    std::uint32_t frame{};
    if (session == 0 || !HostPlayer(player) || !ReadGameFrame(frame)) return;
    ReportClock(frame);
    if (LastPumpedGameFrame.exchange(frame, std::memory_order_acq_rel) != frame) {
        Core::BuffDisplays().PublishGameFrame(session, frame);
        RefreshResourceBuffs(player);
        (void)Units->withNativeUnit(Context, player, &PumpTimers, &frame);
    }
    QueueFramePump();
}

void QueueFramePump() noexcept {
    if (Context == nullptr || Threads == nullptr
        || CurrentSessionGeneration.load(std::memory_order_acquire) == 0
        || !HasLocalGameAuthority.load(std::memory_order_acquire)) {
        return;
    }
    bool expected = false;
    if (!FramePumpScheduled.compare_exchange_strong(
            expected,
            true,
            std::memory_order_acq_rel,
            std::memory_order_relaxed)) {
        return;
    }
    if (Threads->runOnGameThread(Context, &FramePumpOnGameThread, nullptr)
        != D2RL::Threads::Result::Success) {
        FramePumpScheduled.store(false, std::memory_order_release);
    }
}

void OnStatListPost(
    const Core::StatListPostEvent& event,
    Core::StatListPostPhase phase,
    void*) noexcept {
    if (event.unit == nullptr || event.statList == nullptr) return;
    if (!HasLocalGameAuthority.load(std::memory_order_acquire) && !RefreshLocalGameAuthority()) {
        return;
    }

    // Read StatList metadata before any native unit helper. D2RLoader 1.3
    // creates its shared-stash proxy by posting state 186 to a UNIT_PLAYER-
    // shaped proxy. During BeforeNative that marker is not attached yet.
    if (!IsReadableRange(event.statList, Native::Contract::StatListBuffMetadataBytes)) {
        return;
    }

    std::uint32_t flags{};
    std::uint32_t state{};
    float expireFrameFloat{};
    std::uint32_t skill{};
    if (!ReadField(event.statList, Native::Contract::StatListBuffFlagsOffset, flags)
        || !ReadField(event.statList, Native::Contract::StatListBuffStateOffset, state)
        || !ReadField(event.statList, Native::Contract::StatListBuffExpireFrameFloatOffset, expireFrameFloat)
        || !ReadField(event.statList, Native::Contract::StatListBuffSkillIdOffset, skill)) {
        return;
    }

    if (state == SharedStashProxyState) {
        return;
    }

    // Only this client's player, and only the host's copy of it: a party member's
    // unit or a client-side unit would publish wrong buffs or a wrong clock.
    std::uint32_t unitType{};
    D2RL::UnitHandle player = D2RL::InvalidUnitHandle;
    if (!ReadField(event.unit, UnitTypeOffset, unitType) || unitType != PlayerUnitType
        || !HostPlayer(player) || !IsSameHostUnit(player, event.unit)) {
        return;
    }

    std::uint32_t currentFrame{};
    if (!ReadGameFrame(currentFrame)) {
        // Diagnostics: say once per game why buffs are not being tracked.
        if (!NoClockReported.exchange(true, std::memory_order_relaxed) && Context != nullptr) {
            std::uint32_t unitId{};
            (void)ReadField(event.unit, UnitIdOffset, unitId);
            char line[256]{};
            std::snprintf(line, sizeof(line),
                "Buff HUD: ignoring a buff post for player unit %u (state %u): its game has no readable frame; buffs are not tracked from this unit.",
                unitId, state);
            Context->LogWarn(line);
        }
        return;
    }
    ReportClock(currentFrame);

    if (phase == Core::StatListPostPhase::BeforeNative) {
        const auto session = CurrentSessionGeneration.load(std::memory_order_acquire);
        if (session != 0) {
            Core::BuffDisplays().PublishGameFrame(session, currentFrame);
            QueueFramePump();
        }
    }

    if (phase == Core::StatListPostPhase::BeforeNative) {
    }

    const auto* cache = Whitelist.load(std::memory_order_acquire);
    const auto* definition = FindBuffDefinition(cache, state);
    if (definition == nullptr) {
        if (phase == Core::StatListPostPhase::BeforeNative) {
        }
        return;
    }
    if ((flags & StatListCurseFlag) != 0) {
        if (phase == Core::StatListPostPhase::BeforeNative) {
        }
        return;
    }
    const auto session = CurrentSessionGeneration.load(std::memory_order_acquire);
    if (session == 0) return;

    if (definition->displayMode == Core::BuffDisplayMode::Timer) {
        if (phase != Core::StatListPostPhase::BeforeNative) return;
        const NativeTimerMetadata metadata{flags, state, expireFrameFloat, skill};
        std::uint32_t resolvedSkill{};
        std::uint32_t expireFrame{};
        if (!Internal::ResolveTimer(
                metadata,
                definition->stateId,
                definition->sourceSkillId > 0
                    ? static_cast<std::uint32_t>(definition->sourceSkillId) : 0u,
                currentFrame,
                resolvedSkill,
                expireFrame)) {
            return;
        }

        Core::BuffDisplayEntry entry{};
        entry.key = AutomaticBuffKey(state, resolvedSkill);
        entry.sourceSkillId = static_cast<std::int32_t>(resolvedSkill);
        entry.nameKey = LooseBuffHud::StateNameKey(state);
        entry.displayMode = Core::BuffDisplayMode::Timer;
        entry.expireGameFrame = expireFrame;
        entry.stacks = 1;
        entry.priority = 100;
        if (!Core::BuffDisplays().Upsert(entry)) {
            return;
        }
        RecordTimerPresence(entry.key, state, resolvedSkill, expireFrame, currentFrame);
        return;
    }

    // Resource-mode rows are not classified from StatList metadata. Some
    // absorb-pool skills (notably Bone Armor) do not expose a reliable
    // state/skill/level tuple on the posted list. Refresh resource buffs once
    // the native post completes and again on 25 Hz frame advances.
    if (phase == Core::StatListPostPhase::AfterNative) {
        RefreshResourceBuffs(player);
    }
    return;

}

[[nodiscard]] std::int64_t SteadyMs() noexcept {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
}

void ResetRemoteBuffs() noexcept {
    std::lock_guard lock(RemoteMutex);
    RemoteKeys.clear();
    RemoteEpochMs.store(SteadyMs(), std::memory_order_relaxed);
    RemoteReported.store(false, std::memory_order_relaxed);
}

// 25 Hz frames since the game was joined; never 0, which the HUD reads as no clock.
[[nodiscard]] std::uint32_t RemoteClockFrame() noexcept {
    const auto elapsed = SteadyMs() - RemoteEpochMs.load(std::memory_order_relaxed);
    return static_cast<std::uint32_t>((elapsed > 0 ? elapsed : 0) * 25 / 1000) + 1u;
}

void __cdecl OnGameplayEvent(
    const D2RL::PluginContext*,
    const D2RL::Lifecycle::GameplayEvent* event,
    void*) noexcept {
    if (event == nullptr) return;
    switch (event->kind) {
    case D2RL::Lifecycle::GameplayEventKind::GameJoined:
        NoClockReported.store(false, std::memory_order_relaxed);
        ClockReported.store(false, std::memory_order_relaxed);
        (void)RefreshLocalGameAuthority();
        ResetRemoteBuffs();
        ClearTimerPresenceRecords();
        LastPumpedGameFrame.store(0, std::memory_order_relaxed);
        LastTimerDiscoveryFrame.store(0, std::memory_order_relaxed);
        CurrentSessionGeneration.store(event->sessionGeneration, std::memory_order_release);
        QueueFramePump();
        break;
    case D2RL::Lifecycle::GameplayEventKind::LocalPlayerReady:
        (void)RefreshLocalGameAuthority();
        LastPumpedGameFrame.store(0, std::memory_order_relaxed);
        CurrentSessionGeneration.store(event->sessionGeneration, std::memory_order_release);
        QueueFramePump();
        break;
    case D2RL::Lifecycle::GameplayEventKind::GameLeft:
        CurrentSessionGeneration.store(0, std::memory_order_release);
        HasLocalGameAuthority.store(false, std::memory_order_release);
        FramePumpScheduled.store(false, std::memory_order_release);
        LastPumpedGameFrame.store(0, std::memory_order_relaxed);
        LastTimerDiscoveryFrame.store(0, std::memory_order_relaxed);
        ClearTimerPresenceRecords();
        ResetRemoteBuffs();
        break;
    default:
        break;
    }
}

[[nodiscard]] bool RegisterLifecycle() noexcept {
    if (Context == nullptr || Lifecycle == nullptr) return false;
    const D2RL::Lifecycle::DataTablesLoadedListener tableListener{
        .structSize = D2RL::Lifecycle::DataTablesLoadedListenerSize,
        .flags = 0,
        .callback = &OnTablesLoaded,
        .userData = nullptr,
    };
    if (Lifecycle->registerDataTablesLoadedListener(Context, &tableListener, &DataTablesListener)
            != D2RL::Lifecycle::Result::Success
        || DataTablesListener == D2RL::Lifecycle::InvalidHandle) {
        return false;
    }
    constexpr std::array kinds{
        D2RL::Lifecycle::GameplayEventKind::GameJoined,
        D2RL::Lifecycle::GameplayEventKind::LocalPlayerReady,
        D2RL::Lifecycle::GameplayEventKind::GameLeft,
    };
    for (std::size_t i = 0; i < kinds.size(); ++i) {
        const D2RL::Lifecycle::GameplayEventListener listener{
            .structSize = D2RL::Lifecycle::GameplayEventListenerSize,
            .flags = 0,
            .kind = kinds[i],
            .reserved = 0,
            .callback = &OnGameplayEvent,
            .userData = nullptr,
        };
        if (Lifecycle->registerGameplayEventListener(Context, &listener, &GameplayListeners[i])
            != D2RL::Lifecycle::Result::Success) {
            return false;
        }
    }
    return true;
}

} // namespace

bool Initialize(const D2RL::PluginContext* context) noexcept {
    Shutdown();
    if (context == nullptr || context->exeBase == 0) return false;
    Context = context;
    const auto& services = Core::Services();
    Threads = services.threads;
    Lifecycle = services.lifecycle;
    if (Threads == nullptr || Lifecycle == nullptr
        || !D2RL::HasThreadServiceField(Threads, D2RL::ThreadServiceRequiredSize)
        || !D2RL::HasLifecycleServiceField(Lifecycle, D2RL::LifecycleServiceRequiredSize)) {
        Context->LogError("Buff HUD: required Thread/Lifecycle service unavailable.");
        Shutdown();
        return false;
    }

    if (Context->QueryService(&Units) != D2RL::ServiceQueryResult::Success
        || !D2RL::HasUnitServiceField(Units, D2RL::UnitServiceWithNativeUnitFieldEnd)) {
        Units = nullptr;
        Context->LogError("Buff HUD: required Unit service unavailable; refusing whitelist-driven buff tracking.");
        Shutdown();
        return false;
    }
    if (Context->QueryService(&UnitStats) != D2RL::ServiceQueryResult::Success
        || !D2RL::HasStatServiceField(UnitStats, D2RL::StatServiceGetStateInfoFieldEnd)) {
        UnitStats = nullptr;
        Context->LogError("Buff HUD: required Stat service unavailable; resource-mode BuffHud entries cannot be supported.");
        Shutdown();
        return false;
    }

    if (d2r::sig::UnitStateList.state != sigscan::State::Ok || !Context->CheckExpectedBytes(
            Native::Sig::CurseStateLookupCall.rva,
            Native::Contract::GenericCurseStateLookupCallExpected.data(),
            static_cast<std::uint32_t>(Native::Contract::GenericCurseStateLookupCallExpected.size()))) {
        Context->LogError("Buff HUD: exact-state StatList lookup native fingerprint mismatch; refusing premature timer-removal tracking.");
        Shutdown();
        return false;
    }
    GetStatListFromUnitAndState = reinterpret_cast<GetStatListFromUnitAndStateFn>(
        d2r::sig::UnitStateList.address);

    if (!Core::StatListPosts().EnsureInstalled(
            d2r::sig::AttachStatList.rva,
            Native::Contract::PostStatListExpected,
            Native::Contract::PostStatListBridgeSlotRva)
        || !Core::StatListPosts().Register({
            .owner = "buff-tracker.player-buffs",
            .priority = 50,
            .callback = &OnStatListPost,
            .userData = nullptr,
        })) {
        Context->LogError("Buff HUD: failed to register with the shared Core STATLIST_PostStatList bus.");
        Shutdown();
        return false;
    }

    if (!RegisterLifecycle() || !RefreshWhitelist(0)) {
        Context->LogError("Buff HUD: failed to initialize runtime buff catalog or lifecycle listeners.");
        Shutdown();
        return false;
    }
    Context->LogInfo(
        "Buff HUD 1.3.2-pd2r.1 BuffTracker initialized: runtime Excel buff catalog tracking with native skill attribution, configured skill fallback, exact-state lifetime checks, and finite native expiry validation.");
    return true;
}

void Shutdown() noexcept {
    if (Lifecycle && Context) {
        if (Lifecycle->unregisterGameplayEventListener)
            for (auto handle : GameplayListeners)
                if (handle) Lifecycle->unregisterGameplayEventListener(Context, handle);
        if (DataTablesListener && Lifecycle->unregisterDataTablesLoadedListener)
            Lifecycle->unregisterDataTablesLoadedListener(Context, DataTablesListener);
    }
    CurrentSessionGeneration.store(0, std::memory_order_release);
    HasLocalGameAuthority.store(false, std::memory_order_release);
    FramePumpScheduled.store(false, std::memory_order_release);
    LastPumpedGameFrame.store(0, std::memory_order_relaxed);
    LastTimerDiscoveryFrame.store(0, std::memory_order_relaxed);
    Whitelist.store(nullptr, std::memory_order_release);
    DataTablesListener = D2RL::Lifecycle::InvalidHandle;
    GameplayListeners = {};
    ClearTimerPresenceRecords();
    GetStatListFromUnitAndState = nullptr;
    Units = nullptr;
    UnitStats = nullptr;
    Threads = nullptr;
    Lifecycle = nullptr;
    Context = nullptr;
    ResetRemoteBuffs();
}

void CollectRemoteBuffs(void* serverUnit, Core::RemoteBuffList& list) noexcept {
    list = {};
    const auto* cache = Whitelist.load(std::memory_order_acquire);
    if (serverUnit == nullptr || cache == nullptr
        || GetStatListFromUnitAndState == nullptr) {
        return;
    }
    D2RL::UnitHandle player = D2RL::InvalidUnitHandle;
    std::uint32_t frame{};
    if (!ReadGameFrame(frame)
        || Units->handleFromNative(Context, static_cast<const D2RL::Native::Unit*>(serverUnit), &player)
            != D2RL::Units::Result::Success) {
        return;
    }
    list.sampledFrame = frame;

    for (const auto& definition : cache->definitions) {
        if (list.count >= list.buffs.size()) break;
        const auto state = definition.stateId;
        if (!HasStateList(player, state)) continue;

        // The same rules the local tracker applies (RefreshResourceBuffs,
        // DiscoverAttachedTimers), read from the server's copy of the player.
        if (definition.displayMode == Core::BuffDisplayMode::Resource) {
            if (definition.valueStatId <= 0 || definition.maxStatId <= 0
                || definition.sourceSkillId <= 0) {
                continue;
            }
            const auto rawCurrent = ReadStat(player, definition.valueStatId);
            const auto rawMaximum = ReadStat(player, definition.maxStatId);
            if (rawCurrent <= 0 || rawMaximum <= 0) continue;
            list.buffs[list.count++] = Core::RemoteBuff{
                .state = static_cast<std::uint16_t>(state),
                .skill = static_cast<std::int16_t>(definition.sourceSkillId),
                .value = NormalizeResourceValue(rawCurrent, definition.valueShift),
                .maximum = NormalizeResourceValue(rawMaximum, definition.valueShift),
            };
            continue;
        }

        std::uint32_t skill{};
        std::uint32_t expiry{};
        if (!FindActiveTimerOnUnit(
                serverUnit,
                state,
                definition.sourceSkillId > 0 ? static_cast<std::uint32_t>(definition.sourceSkillId) : 0u,
                frame,
                skill,
                expiry)) {
            continue;
        }
        list.buffs[list.count++] = Core::RemoteBuff{
            .state = static_cast<std::uint16_t>(state),
            .skill = static_cast<std::int16_t>(skill),
            .value = static_cast<std::int32_t>(expiry - frame),
        };
    }
}

void ApplyRemoteBuffs(const Core::RemoteBuffList& list) noexcept {
    const auto session = CurrentSessionGeneration.load(std::memory_order_acquire);
    const auto* cache = Whitelist.load(std::memory_order_acquire);
    if (session == 0 || cache == nullptr || ClockReported.load(std::memory_order_relaxed)) return;

    std::lock_guard lock(RemoteMutex);
    const auto now = RemoteClockFrame();
    Core::BuffDisplays().PublishGameFrame(session, now);
    const auto snapshot = Core::BuffDisplays().Snapshot();
    std::vector<std::uint64_t> keys;
    keys.reserve(list.count);
    for (std::size_t i = 0; i < list.count; ++i) {
        const auto& buff = list.buffs[i];
        const auto* definition = FindBuffDefinition(cache, buff.state);
        if (definition == nullptr) continue;
        const bool resource = definition->displayMode == Core::BuffDisplayMode::Resource;
        const auto skill = resource ? definition->sourceSkillId : static_cast<std::int32_t>(buff.skill);
        if (skill <= 0) continue;

        Core::BuffDisplayEntry entry{};
        entry.key = AutomaticBuffKey(buff.state, static_cast<std::uint32_t>(skill));
        entry.sourceSkillId = skill;
        entry.nameKey = LooseBuffHud::StateNameKey(buff.state);
        entry.displayMode = definition->displayMode;
        entry.stacks = 1;
        entry.priority = 100;
        if (resource) {
            entry.valueStatId = definition->valueStatId;
            entry.maxStatId = definition->maxStatId;
            entry.currentValue = buff.value;
            entry.maximumValue = buff.maximum;
        } else {
            entry.expireGameFrame = now + static_cast<std::uint32_t>(buff.value > 0 ? buff.value : 1);
        }
        keys.push_back(entry.key);

        // Touch the bus only for a real change, so an idle HUD stays idle: a
        // timer whose deadline moved by at most two frames is the same timer.
        const Core::BuffDisplayEntry* existing = nullptr;
        for (std::size_t j = 0; j < snapshot.count; ++j) {
            if (snapshot.entries[j].key == entry.key) {
                existing = &snapshot.entries[j];
                break;
            }
        }
        if (existing != nullptr && existing->displayMode == entry.displayMode) {
            if (resource && existing->currentValue == entry.currentValue && existing->maximumValue == entry.maximumValue) continue;
            if (!resource) {
                if (Core::SameDeadline(existing->expireGameFrame, entry.expireGameFrame)) continue;
            }
        }
        (void)Core::BuffDisplays().Upsert(entry);
    }
    for (const auto key : RemoteKeys) {
        if (std::find(keys.begin(), keys.end(), key) == keys.end()) (void)Core::BuffDisplays().Remove(key);
    }
    RemoteKeys = std::move(keys);

    if (!RemoteReported.exchange(true, std::memory_order_relaxed) && Context != nullptr) {
        char line[160]{};
        std::snprintf(line, sizeof(line), "Buff HUD: showing %zu buff%s from the host (this client has no game clock of its own).",
            list.count, list.count == 1 ? "" : "s");
        Context->LogInfo(line);
    }
}

void TickRemoteClock() noexcept {
    const auto session = CurrentSessionGeneration.load(std::memory_order_acquire);
    if (session == 0) return;
    if (HasLocalGameAuthority.load(std::memory_order_acquire)) {
        if (!FramePumpScheduled.load(std::memory_order_relaxed)) {
            QueueFramePump();
        }
        return;
    }
    if (ClockReported.load(std::memory_order_relaxed)
        || !RemoteReported.load(std::memory_order_relaxed)) {
        return;
    }
    Core::BuffDisplays().PublishGameFrame(session, RemoteClockFrame());
}

} // namespace BuffPanel::Systems::BuffTracker
