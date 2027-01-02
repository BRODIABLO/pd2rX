// Ruff Loot Filter (plugin id loot-filter): pd2rX's own ground item filter, built from PyreFly's Pyre Loot Filter (see
// LICENSE). It reads PD2R's filter files. It covers rules, labels, map icons, light beams and glows, hidden models, drop
// sounds, sell prices, labels on at join, settings and the /filter chat command (BRODIABLO/Diablo#1932).

#include "commands.h"
#include "drop_sounds.h"
#include "effects/engine.h"
#include "effects/hidden_models.h"
#include "ground_items.h"
#include "image_gate.h"
#include "item_stats.h"
#include "join_labels.h"
#include "label_text.h"
#include "labels.h"
#include "map_icons.h"
#include "pickup.h"
#include "rule_store.h"
#include "rules/personal_changes.h"
#include "sell_price.h"
#include "settings.h"
#include "settings_client.h"

#include <D2RLPlugin/api.h>
#include <D2RLPlugin/chat_commands.h>
#include <D2RLPlugin/sounds.h>
#include <intrin.h>

#include <atomic>
#include <condition_variable>
#include <iterator>
#include <memory>
#include <set>
#include <thread>

namespace RuffLootFilter {
namespace {

constexpr DWORD PollMs = 250;
constexpr std::uint64_t QuietMs = 200;
constexpr std::uint64_t RetryMs = 1000;  // after a file could not be read
// Before listeners that add to a label, such as core-ui's ground tags (priority 0): our own name replaces the whole text, and
// an item we hide needs no tags.
constexpr std::int32_t LabelPriority = 100;
constexpr char HostId[] = "aa-settings-host";

// The Esc > Loot Filter toggles, by their key in loot-filter.toml. Read on any thread.
struct Toggle {
    const char* key;
    const char* label;
    const char* tooltip;
    bool Settings::* field;
    std::atomic<bool> on;
    std::atomic<SettingsHost::RowHandle> row{};
};
Toggle g_altPickup{"alt_pickup_override", "Ctrl Shows Hidden Items", "Hold Ctrl to see and pick up items the filter hides.",
                   &Settings::altPickupOverride, true};
Toggle g_autoReload{"auto_reload", "Reload Edited Filters", "Load a filter file again after it changes.", &Settings::autoReload, true};
Toggle g_autoShow{"auto_show_items_on_join", "Show Items on Join", "Turn item labels on when a game starts.",
                  &Settings::autoShowItemsOnJoin, true};
Toggle g_dropSounds{"drop_sounds", "Drop Sounds", "Play the filter's own drop sounds.", &Settings::dropSounds, true};
Toggle g_dropSound3d{"drop_sound_3d_attenuation", "Distant Drops Are Quieter", "Drop sounds fade with distance.",
                     &Settings::dropSound3dAttenuation, false};
Toggle g_lightBeams{"light_beams", "Light Beams", "Show the filter's light beams.", &Settings::lightBeams, true};
Toggle g_lightGlows{"light_glows", "Light Glows", "Show the filter's glows.", &Settings::lightGlows, true};
Toggle g_mapIcons{"minimap_icons", "Map Icons", "Show the filter's icons on the map.", &Settings::minimapIcons, true};
Toggle* const g_toggles[] = {&g_altPickup, &g_autoReload, &g_autoShow, &g_dropSounds,
                             &g_dropSound3d, &g_lightBeams, &g_lightGlows, &g_mapIcons};

const D2RL::PluginContext* g_context = nullptr;
const D2RL::SharedEventService* g_events = nullptr;
const D2RL::ItemService* g_items = nullptr;
const D2RL::StatService* g_stats = nullptr;
const D2RL::InputService* g_input = nullptr;
const D2RL::UnitService* g_units = nullptr;
const D2RL::OverlayService* g_overlay = nullptr;
const D2RL::ThreadService* g_threads = nullptr;
D2RL::SharedEvents::ListenerHandle g_listener{};
D2RL::Input::ListenerHandle g_clickListener{};
D2RL::Overlay::ListenerHandle g_mapListener{};
D2RL::Threads::CallbackHandle g_updates{};

RuleStore g_rules;
Cache::UnitEvaluationCache g_cache;
std::atomic<bool> g_enabled{false};
std::atomic<bool> g_bordersReady{false};

// Owned by the loading thread, then by the worker.
Settings g_settings;
Schema::FilterPathInputs g_paths;
std::filesystem::path g_active;
Schema::LiveReloadWatcher g_ruleWatch;
Schema::LiveReloadWatcher g_changesWatch;
std::uint64_t g_rulesRetryAt = 0;  // 0: no try is due
std::uint64_t g_settingsRetryAt = 0;
const char* g_readyNote = "";  // ends the Ready line; set before the worker starts

// Loader unload joins this thread. Process termination skips unload, so no destructor may see it still joinable.
std::thread* g_worker = nullptr;
std::mutex g_stopMutex;
std::condition_variable g_stopSignal;
bool g_stop = false;
std::atomic<bool> g_configChanged{false};
D2RL::Config::ListenerHandle g_configListener{};

const D2RL::PluginCommunicationService* g_comms = nullptr;
const SettingsHost::ServiceV1* g_host = nullptr;
std::mutex g_profileMutex;  // the four below; never held during a call to the host
SettingsHost::Profiles g_profiles;
std::int32_t g_option = 0;
std::string g_filterName;  // of the filter in use; empty: none
std::string g_loadError;   // why its last load failed; empty: it did not
std::atomic<SettingsHost::RowHandle> g_filterRow{0};
std::atomic<bool> g_rescan{false};
std::atomic<bool> g_reload{false};  // /filter reload

Labels::SharedLabelPaintFn g_paint = nullptr;
Labels::CorrectedGlyphBFn g_glyph = nullptr;
thread_local const float* t_textColor = nullptr;

void Warn(const char* text) {
    D2RL::LogWarnF(g_context, "[RuffLootFilter] %s", text);
}

// --- Settings and rules -------------------------------------------------------------------------

[[nodiscard]] bool IsNone(std::string_view value) noexcept {
    std::string lower(Trim(value));
    for (char& c : lower) c = c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
    return lower.empty() || lower == "none" || lower == "off" || lower == "none (off)";
}

void SetLoadError(std::string text) {
    std::lock_guard lock(g_profileMutex);
    g_loadError = std::move(text);
}

[[nodiscard]] std::filesystem::path ConfigFile(const char* name) { return g_paths.pluginConfigPath.parent_path() / name; }

// The player's changes (loot-filter-changes.json) on top of a shipped profile; another filter is used as it is. Anything
// that goes wrong leaves the profile's own rules. False when a file cannot be read now.
[[nodiscard]] bool AddChanges(Schema::FilterRuleTable& table) {
    namespace C = RuffLootFilter::Changes;
    const auto file = ConfigFile(C::ChangesFile);
    const auto stamp = Schema::ReadFilterFileStamp(file);
    g_changesWatch.Resync(stamp);
    if (!stamp.exists) return true;
    std::string text, error;
    C::Catalog catalog;
    if (!C::ReadText(ConfigFile(C::DataFile), text) || !C::ParseCatalog(text, catalog, error)) {
        D2RL::LogWarnF(g_context, "[RuffLootFilter] %s cannot be used, so your changes are not applied. %s", C::DataFile, error.c_str());
        return true;
    }
    const int strictness = catalog.StrictnessOf(Utf8(g_active.filename()));
    if (strictness < 0) return true;
    if (!C::ReadText(file, text)) return false;
    C::Changes changes;
    auto result = C::Applied::BadChanges;
    if (C::ParseChanges(text, changes, error))
        result = C::Apply(table, catalog, changes, strictness, g_active, Schema::ResolveActiveModRoot(g_paths),
                          [](const char* line) { Warn(line); }, error);
    if (result == C::Applied::Ok) {
        D2RL::LogInfoF(g_context, "[RuffLootFilter] Your changes: %zu groups, %zu items.", changes.groups.size(), changes.items.size());
    } else if (result == C::Applied::BadData) {
        D2RL::LogWarnF(g_context, "[RuffLootFilter] %s cannot be used, so your changes are not applied. %s", C::DataFile, error.c_str());
    } else {
        const auto aside = C::SetAside(file);
        D2RL::LogWarnF(g_context, "[RuffLootFilter] %s is damaged: %s. %s%s The filter works without your changes.", C::ChangesFile,
                       error.c_str(), aside.empty() ? "It is left as it is." : "It is now ",
                       aside.empty() ? "" : Utf8(aside.filename()).c_str());
        g_changesWatch.Resync(Schema::ReadFilterFileStamp(file));
    }
    return true;
}

// A file that cannot be read now is tried again later. Those tries are silent until one can read it.
void LoadRules(bool edited, bool again = false) {
    std::string error;
    std::string lines;
    bool unreadable = false;
    const auto log = [&](const char* text) {
        if (again) lines += (lines.empty() ? "" : "; ") + std::string(text);
        else Warn(text);
    };
    const auto name = Utf8(g_active.filename());
    bool changesHeld = false;
    const bool loaded = g_rules.Load(g_active, Schema::ResolveActiveModRoot(g_paths), log, error, &unreadable,
                                     [&](Schema::FilterRuleTable& table) { changesHeld = !AddChanges(table); });
    g_rulesRetryAt = unreadable || changesHeld ? GetTickCount64() + RetryMs : 0;
    if (again && unreadable) return;
    if (!lines.empty()) Warn(lines.c_str());
    if (loaded) {
        SetLoadError({});
        const auto table = g_rules.Current();
        D2RL::LogInfoF(g_context, "[RuffLootFilter] %s %s: %zu rules (%zu hide, %zu with a map icon)", edited ? "Reloaded" : "Loaded",
                       name.c_str(), table->rules.size(), table->hiddenRules, table->minimapIconRules);
        return;
    }
    D2RL::LogWarnF(g_context, "[RuffLootFilter] %s not loaded: %s The last good rules stay active.", name.c_str(), error.c_str());
    SetLoadError(std::move(error));
}

// Each file that cannot be listed is named once, not at every look.
[[nodiscard]] SettingsHost::Profiles FindProfiles() {
    static std::set<std::string> told;
    return Schema::DiscoverFilterProfiles(g_paths, [](const char* text) {
        if (told.insert(text).second) Warn(text);
    });
}

// Finds the filter files again. The dropdown gets the new list when it differs or when the choice moved.
void UpdateProfiles(SettingsHost::Profiles found) {
    const auto option = SettingsHost::OptionOf(found, g_active, g_enabled);
    const auto listed = SettingsHost::OptionOf(found, g_active);
    const auto texts = SettingsHost::OptionTexts(found);
    {
        std::lock_guard lock(g_profileMutex);
        const bool same = option == g_option && texts == SettingsHost::OptionTexts(g_profiles);
        g_filterName = g_active.empty() ? "" : listed > 0 ? found[static_cast<std::size_t>(listed - 1)].displayName : "your filter file";
        g_profiles = std::move(found);
        g_option = option;
        if (same) return;
    }
    if (const auto row = g_filterRow.load()) {
        std::vector<const char*> options;
        for (const auto& text : texts) options.push_back(text.c_str());
        (void)g_host->setDropdownOptions(row, options.data(), static_cast<std::uint32_t>(options.size()), option);
    }
}

// False when loot-filter.toml cannot be read now: the settings in use stay, which are the defaults at start.
[[nodiscard]] bool ReadAndApply() {
    static bool applied = false;
    const bool read = ReadSettings(g_paths.pluginConfigPath, g_settings);
    if (!read && applied) return false;
    for (Toggle* t : g_toggles) {
        const bool on = g_settings.*(t->field);
        if (t->on.exchange(on) != on && t->row) (void)g_host->setToggle(t->row, on);
    }

    auto profiles = FindProfiles();
    std::filesystem::path chosen;
    constexpr char Unusable[] = "The chosen filter file cannot be used, so no filter is on.";
    const bool none = IsNone(g_settings.selectedFilter);
    if (!none) {
        chosen = Schema::ResolveConfiguredProfilePath(g_settings.selectedFilter, profiles);
        if (chosen.empty()) Warn(Unusable);
    }
    if (chosen.empty()) SetLoadError(none ? "" : Unusable);
    if (chosen != g_active) {
        g_active = chosen;
        g_rules.Clear();  // another profile's rules never stand in for this one
        if (!g_active.empty()) {
            g_ruleWatch.Resync(Schema::ReadFilterFileStamp(g_active));
            LoadRules(false);
        }
    }
    g_enabled = g_settings.enabled;
    UpdateProfiles(std::move(profiles));
    applied = true;
    return read;
}

// Never throws: at start the settings page, /filter and the worker still come up, and the worker tries again.
void ApplySettings() noexcept {
    static bool told = false;
    const char* why = nullptr;
    try {
        if (!ReadAndApply()) why = "loot-filter.toml cannot be read now. The settings in use stay.";
    } catch (...) {
        why = "The settings were not applied.";
    }
    g_settingsRetryAt = why ? GetTickCount64() + RetryMs : 0;
    if (why && !told) Warn(why);
    told = why != nullptr;
}

void ReloadByCommand();

void Poll() {
    const auto now = GetTickCount64();
    if (g_configChanged.exchange(false) || (g_settingsRetryAt != 0 && now >= g_settingsRetryAt)) ApplySettings();
    if (g_rescan.exchange(false)) UpdateProfiles(FindProfiles());
    if (g_reload.exchange(false)) ReloadByCommand();
    if (g_rulesRetryAt != 0 && now >= g_rulesRetryAt && !g_active.empty()) LoadRules(g_rules.Current() != nullptr, true);
    if (g_autoReload.on && !g_active.empty()) {
        const auto stamp = Schema::ReadFilterFileStamp(g_active);
        if (stamp.exists && g_ruleWatch.Observe(stamp, now, QuietMs)) LoadRules(true);
        const auto changes = Schema::ReadFilterFileStamp(ConfigFile(RuffLootFilter::Changes::ChangesFile));
        if (g_changesWatch.Observe(changes, now, QuietMs)) LoadRules(true);
    }
}

void Work() {
    std::unique_lock lock(g_stopMutex);
    while (!g_stopSignal.wait_for(lock, std::chrono::milliseconds(PollMs), [] { return g_stop; })) {
        lock.unlock();
        try {
            Poll();
        } catch (...) {
        }
        lock.lock();
    }
}

// --- Esc > Loot Filter ---------------------------------------------------------------------------

// The loader calls this after the plugin's own writes and after an edit of loot-filter.toml. The worker reads the file.
void __cdecl OnConfigChanged(const D2RL::PluginContext*, const D2RL::Config::ConfigChangedEvent*, void*) noexcept {
    g_configChanged = true;
}

void Save(const char* key, D2RL::Config::ValueType type, D2RL::Config::Value& value) noexcept {
    value.structSize = D2RL::Config::ValueSize;
    const std::string path = std::string("loot-filter.") + key;
    const auto write = g_context->api->writeConfigValue;
    const auto result = write ? write(g_context, path.c_str(), type, &value) : D2RL::Config::Result::Unavailable;
    if (result == D2RL::Config::Result::Success) return;
    D2RL::LogWarnF(g_context, "[RuffLootFilter] %s not saved (result %u).", key, static_cast<unsigned>(result));
}

void __cdecl OnToggle(bool on, void* user) noexcept {
    auto* toggle = static_cast<Toggle*>(user);
    toggle->on = on;
    D2RL::LogInfoF(g_context, "[RuffLootFilter] %s = %s", toggle->key, on ? "true" : "false");
    D2RL::Config::Value value{};
    value.boolean = on ? 1U : 0U;
    Save(toggle->key, D2RL::Config::ValueType::Bool, value);
}

// `enabled` has no row of its own: the Filter row shows None (Off) while it is false.
void SetEnabled(bool on) noexcept {
    g_enabled = on;
    D2RL::LogInfoF(g_context, "[RuffLootFilter] enabled = %s", on ? "true" : "false");
    D2RL::Config::Value value{};
    value.boolean = on ? 1U : 0U;
    Save("enabled", D2RL::Config::ValueType::Bool, value);
}

bool __cdecl ToggleValue(void* user) noexcept { return static_cast<Toggle*>(user)->on; }

void __cdecl OnFilterPicked(std::int32_t option, void*) noexcept {
    try {
        std::string name;
        {
            std::lock_guard lock(g_profileMutex);
            name = SettingsHost::SavedName(g_profiles, option);
        }
        if (name.empty()) return;
        D2RL::LogInfoF(g_context, "[RuffLootFilter] selected_filter = %s", name.c_str());
        D2RL::Config::Value value{};
        value.text = name.data();  // a write reads up to the final null
        Save("selected_filter", D2RL::Config::ValueType::Text, value);
        if (option > 0 && !g_enabled) SetEnabled(true);
    } catch (...) {
    }
}

std::int32_t __cdecl FilterOption(void*) noexcept {
    g_rescan = true;  // the panel opened: a filter file may be new
    std::lock_guard lock(g_profileMutex);
    return g_option;
}

// Once the settings host is there: now, or at its "ready" event.
void AddRows() {
    namespace H = SettingsHost;
    namespace C = D2RL::PluginCommunication;
    if (g_filterRow) return;
    const C::AcquireServiceRequest request{.structSize = C::AcquireServiceRequestSize,
                                           .providerPluginId = HostId,
                                           .name = "settings",
                                           .minimumVersion = 1,
                                           .minimumTableSize = sizeof(H::ServiceV1)};
    C::AcquiredService acquired{};
    acquired.structSize = C::AcquiredServiceSize;
    if (g_comms->acquireService(g_context, &request, &acquired) != C::Result::Success || !acquired.table) return;
    g_host = static_cast<const H::ServiceV1*>(acquired.table);
    unsigned added = 0;
    for (Toggle* t : g_toggles) {
        H::ToggleSpec row{.structSize = sizeof(H::ToggleSpec), .pluginId = "loot-filter"};
        const std::string key = std::string("loot-filter_") + t->key;  // the layout's row names
        row.key = key.c_str();
        row.label = t->label;
        row.tooltip = t->tooltip;
        row.value = t->on;
        row.defaultValue = Settings{}.*(t->field);
        row.onApplied = &OnToggle;
        row.userData = t;
        row.onRefresh = &ToggleValue;
        H::RowHandle handle = 0;
        if (g_host->addToggle(&row, &handle) != H::Result::Success) continue;
        t->row = handle;
        ++added;
    }
    std::vector<std::string> texts;
    H::DropdownSpec filter{};
    {
        std::lock_guard lock(g_profileMutex);
        texts = H::OptionTexts(g_profiles);
        filter.selectedIndex = g_option;
    }
    std::vector<const char*> options;
    for (const auto& text : texts) options.push_back(text.c_str());
    filter.structSize = sizeof(filter);
    filter.pluginId = "loot-filter";
    filter.key = "loot-filter_selected_filter";
    filter.label = "Filter";
    filter.tooltip = "The filter file in use.";
    filter.options = options.data();
    filter.optionCount = static_cast<std::uint32_t>(options.size());
    filter.onApplied = &OnFilterPicked;
    filter.onRefresh = &FilterOption;
    H::RowHandle row = 0;
    if (g_host->addDropdown(&filter, &row) == H::Result::Success) {
        g_filterRow = row;
        ++added;
    }
    D2RL::LogInfoF(g_context, "[RuffLootFilter] Settings rows added: %u of %zu.", added, std::size(g_toggles) + 1);
}

void __cdecl OnHostReady(const D2RL::PluginContext*, const D2RL::PluginCommunication::EventView*, void*) noexcept {
    try {
        AddRows();
    } catch (...) {
    }
}

void ConnectSettings() {
    namespace C = D2RL::PluginCommunication;
    const D2RL::Config::ConfigChangedListener listener{.structSize = D2RL::Config::ConfigChangedListenerSize,
                                                       .callback = &OnConfigChanged};
    const auto add = g_context->api->registerConfigChangedListener;
    if (!add || add(g_context, &listener, &g_configListener) != D2RL::Config::Result::Success) {
        Warn("The settings listener was refused: a change needs a restart.");
    }
    (void)D2RL::QueryService(g_context, &g_comms);
    if (!g_comms) {
        Warn("No settings rows: the plugin communication service is missing.");
        return;
    }
    const C::EventSubscription ready{.structSize = C::EventSubscriptionSize,
                                     .publisherPluginId = HostId,
                                     .name = "ready",
                                     .minimumVersion = 1,
                                     .callback = &OnHostReady};
    C::SubscriptionHandle handle{};
    (void)g_comms->subscribeEvent(g_context, &ready, &handle);
    AddRows();
}

// --- The /filter chat command --------------------------------------------------------------------

const D2RL::ChatCommandService* g_chat = nullptr;  // set only while /filter is registered

using SayFn = D2RL::ChatCommands::ReplyFn;  // `reply` inside the command, `postLocalLine` outside it

void SayState(SayFn say) {
    const auto table = g_rules.Current();
    Commands::State state{.enabled = g_enabled, .loaded = table != nullptr};
    if (table) {
        state.rules = table->rules.size();
        state.hiding = table->hiddenRules;
    }
    std::string error;
    {
        std::lock_guard lock(g_profileMutex);
        state.filter = g_filterName;
        error = g_loadError;
    }
    (void)say(g_context, Commands::StateLine(state).c_str());
    if (!error.empty()) (void)say(g_context, Commands::Line("Last load failed: " + error).c_str());
}

[[nodiscard]] std::string SettingText(const Toggle& t) { return std::string(t.label) + (t.on ? ": on" : ": off"); }

// UI thread. Outside a game there is no chat, and the line is dropped.
void __cdecl PostState(const D2RL::PluginContext*, void*) noexcept {
    try {
        SayState(g_chat->postLocalLine);
    } catch (...) {
    }
}

// The worker owns the rules, so the command only asks for this and the result follows as a chat line of its own.
void ReloadByCommand() {
    if (g_active.empty()) {
        ApplySettings();  // the chosen file may be there now
    } else {
        g_ruleWatch.Resync(Schema::ReadFilterFileStamp(g_active));
        LoadRules(true);
    }
    (void)g_threads->runOnUiThread(g_context, &PostState, nullptr);
}

// UI thread. A change goes the way of the Esc > Loot Filter page: applied at once, then saved to loot-filter.toml.
void __cdecl OnCommand(const D2RL::PluginContext*, const char* typed, void*) noexcept {
    using Commands::Action;
    try {
        const auto command = Commands::Parse(typed ? typed : "");
        switch (command.action) {
        case Action::Usage: (void)g_chat->reply(g_context, Commands::Usage); break;
        case Action::Status: {
            SayState(g_chat->reply);
            std::string all;
            for (const Toggle* t : g_toggles) all += (all.empty() ? "" : ", ") + SettingText(*t);
            (void)g_chat->reply(g_context, Commands::Line(std::move(all)).c_str());
            break;
        }
        case Action::Reload:
            (void)g_chat->reply(g_context, "Loading the filter file again.");
            g_reload = true;
            break;
        case Action::On:
        case Action::Off:
        case Action::Toggle:
            SetEnabled(command.action == Action::Toggle ? !g_enabled : command.action == Action::On);
            SayState(g_chat->reply);
            break;
        case Action::Setting:
            for (Toggle* t : g_toggles) {
                if (std::string_view(t->key) != command.key) continue;
                OnToggle(Commands::Wanted(command.want, t->on), t);
                (void)g_chat->reply(g_context, Commands::Line(SettingText(*t)).c_str());
            }
            break;
        }
    } catch (...) {
    }
}

// Without it only /filter is missing.
void ConnectCommand() {
    const auto off = [](const char* why) { D2RL::LogWarnF(g_context, "[RuffLootFilter] No /filter chat command: %s.", why); };
    const D2RL::ChatCommandService* chat = nullptr;
    (void)D2RL::QueryService(g_context, &chat);
    (void)D2RL::QueryService(g_context, &g_threads);
    if (!D2RL::HasChatCommandServiceField(chat, D2RL::ChatCommandServicePostLocalLineFieldEnd) || !g_threads) {
        return off("a PluginSDK service is missing");
    }
    g_chat = chat;
    const auto result = chat->registerCommand(g_context, "filter", &OnCommand, nullptr);
    if (result != D2RL::ChatCommands::Result::Success) {
        g_chat = nullptr;
        return off(result == D2RL::ChatCommands::Result::Conflict ? "another plugin has it" : "it was refused");
    }
    D2RL::LogInfoF(g_context, "[RuffLootFilter] The /filter chat command is ready.");
}

[[nodiscard]] Schema::FilterPathInputs ReadPaths() {
    Schema::FilterPathInputs in{};
    const auto set = [](std::filesystem::path& out, const auto* text) {
        if (text && text[0]) out = text;
    };
    set(in.modDirectory, g_context->modDirectory);
    set(in.modSupportDirectory, g_context->modSupportDirectory);
    set(in.pluginConfigPath, g_context->pluginConfigPath);
    set(in.scopeRootDirectory, g_context->scopeRootDirectory);
    if (g_context->activeMod) in.activeMod = g_context->activeMod;
    wchar_t exe[4096]{};
    const DWORD length = GetModuleFileNameW(nullptr, exe, 4096);
    if (length > 0 && length < 4096) in.gameDirectory = std::filesystem::path(exe).parent_path();
    return in;
}

// --- Item facts ---------------------------------------------------------------------------------

SellPrice::Natives g_priceCalls{};
std::atomic<bool> g_pricesReady{false};
std::atomic<DWORD> g_uiThread{0};  // 0 until the first client update: no price before that
D2RL::Threads::CallbackHandle g_priceUpdates{};

void __cdecl OnPriceUpdate(const D2RL::PluginContext*, const D2RL::Threads::ClientUpdateEvent*, void*) noexcept {
    g_uiThread = GetCurrentThreadId();
}

// Without it a sellPrice rule never matches. Everything else works.
void ConnectPrices() {
    namespace P = SellPrice;
    const auto off = [](const char* why, const char* what) {
        D2RL::LogWarnF(g_context, "[RuffLootFilter] No sell prices: %s%s.", why, what);
    };
    (void)D2RL::QueryService(g_context, &g_threads);
    if (!g_threads || g_threads->serviceSize < D2RL::ThreadServiceRegisterClientUpdateCallbackFieldEnd ||
        !D2RL::HasUnitServiceField(g_units, D2RL::UnitServiceGetLocalPlayerFieldEnd) ||
        !D2RL::HasUnitServiceField(g_units, D2RL::UnitServiceGetSessionInfoFieldEnd) ||
        !D2RL::HasUnitServiceField(g_units, D2RL::UnitServiceWithNativeUnitFieldEnd)) {
        return off("a PluginSDK service is missing", "");
    }
    sigscan::Resolve(P::Sigs, std::size(P::Sigs), g_context->exeBase, nullptr, 0);
    for (const sigscan::Entry* e : P::Sigs) {
        if (e->state != sigscan::State::Ok) return off("signature not found: ", e->name);
    }
    g_priceCalls = {.price = reinterpret_cast<decltype(P::Natives::price)>(P::ItemPrice.address),
                    .questRecord = reinterpret_cast<decltype(P::Natives::questRecord)>(P::QuestRecord.address),
                    .parentOwner = reinterpret_cast<decltype(P::Natives::parentOwner)>(P::ParentOwner.address)};
    D2RL::Threads::ClientUpdateCallbackRegistration updates{};
    updates.structSize = D2RL::Threads::ClientUpdateCallbackRegistrationSize;
    updates.callback = &OnPriceUpdate;
    if (g_threads->registerClientUpdateCallback(g_context, &updates, &g_priceUpdates) != D2RL::Threads::Result::Success) {
        return off("the update callback was refused", "");
    }
    g_pricesReady = true;
    D2RL::LogInfoF(g_context, "[RuffLootFilter] Sell prices are ready: price 0x%llX, quest record 0x%llX, holder 0x%llX.",
                   static_cast<unsigned long long>(P::ItemPrice.rva), static_cast<unsigned long long>(P::QuestRecord.rva),
                   static_cast<unsigned long long>(P::ParentOwner.rva));
}

[[nodiscard]] bool CtrlHeld() noexcept {
    D2RL::Input::InputState state{};
    state.structSize = D2RL::Input::InputStateSize;
    return g_input->getInputState(g_context, &state) == D2RL::Input::Result::Success && D2RL::Input::IsKeyHeld(state, VK_CONTROL);
}

[[nodiscard]] bool OnController() noexcept {
    D2RL::Input::InputModeInfo info{};
    info.structSize = sizeof(info);
    return g_input->getInputMode(g_context, &info) == D2RL::Input::Result::Success &&
           info.mode == D2RL::Input::InputMode::Controller;
}

[[nodiscard]] bool LbHeld() noexcept {
    D2RL::Input::ControllerState pad{};
    pad.structSize = sizeof(pad);
    return g_input->getControllerState(g_context, D2RL::Input::ControllerView::Device, &pad) == D2RL::Input::Result::Success &&
           pad.valid && (pad.held & static_cast<std::uint32_t>(D2RL::Input::ControllerButton::LeftBumper)) != 0U;
}

[[nodiscard]] bool ShowsHidden() noexcept {
    const bool pad = OnController();
    return Pickup::ShowsHidden(g_altPickup.on, pad, !pad && CtrlHeld(), pad && LbHeld());
}

void Evaluate(const D2RL::Items::ItemInfo& info, const Schema::FilterRuleTable& table, Schema::ItemFacts& facts,
              Schema::EvaluatedDecision& decision) noexcept {
    static std::atomic<bool> told{false};
    static std::atomic<bool> priced{false};
    static std::atomic<std::uint32_t> unpriced{0};  // one bit a reason
    const SellPrice::Reader prices{g_context, g_units, g_priceCalls, GetCurrentThreadId() == g_uiThread};
    const auto failed = ItemStats::Evaluate({g_context, g_items, g_stats, g_units, g_pricesReady ? &prices : nullptr}, g_cache, info,
                                            table, GetTickCount64(), facts, decision);
    if (facts.sellPriceKnown && !priced.exchange(true)) {
        D2RL::LogInfoF(g_context, "[RuffLootFilter] First sell price: item %u, row %u, %u gold.", info.runtimeId, info.classId,
                       facts.sellPrice);
    }
    if (failed && failed.price != SellPrice::Why::Known) {
        const std::uint32_t bit = 1U << static_cast<std::uint32_t>(failed.price);
        if (!(unpriced.fetch_or(bit) & bit)) {
            D2RL::LogWarnF(g_context, "[RuffLootFilter] First sell price not read for this reason: %s (%d), item %u, row %u. The item keeps showing.",
                           failed.step, static_cast<int>(failed.result), info.runtimeId, info.classId);
        }
        return;
    }
    if (failed && !told.exchange(true)) {
        D2RL::LogWarnF(g_context, "[RuffLootFilter] First item stats not read: %s (result %u), item %u, row %u. The item keeps showing.",
                       failed.step, failed.result, info.runtimeId, info.classId);
    }
}

void __cdecl OnLabel(const D2RL::PluginContext*, D2RL::SharedEvents::GroundItemLabelEvent* event, void*) noexcept {
    if (!g_enabled || !event || !event->text) return;
    const auto table = g_rules.Current();
    if (!table) return;
    D2RL::Items::ItemInfo info{};
    info.structSize = D2RL::Items::ItemInfoSize;
    if (g_items->getItemInfo(g_context, event->item, &info) != D2RL::Items::Result::Success) return;
    Schema::ItemFacts facts{};
    Schema::EvaluatedDecision decision{};
    Evaluate(info, *table, facts, decision);
    if (HiddenModels::Hides(decision) && !ShowsHidden()) {
        event->hidden = 1;
        return;
    }
    event->replacementLength = static_cast<std::uint32_t>(
        BuildLabelText(decision, std::string_view(event->text, event->length), facts.quantity,
                       Tables::IsGoldCode(facts.code), event->replacement, event->replacementCapacity));
}

// Before the game walks to a clicked item or takes it: a press, or its repeat while the button is held.
void __cdecl OnClick(const D2RL::PluginContext*, D2RL::Input::WorldActionEvent* event, void*) noexcept {
    namespace I = D2RL::Input;
    if (!g_enabled || !event || event->phase == I::WorldActionPhase::Release ||
        !(event->flags & static_cast<std::uint32_t>(I::WorldActionEventFlags::HasTarget)) ||
        event->target.identity.type != D2RL::Lifecycle::UnitType::Item) {
        return;
    }
    const auto table = g_rules.Current();
    if (!table || table->hiddenRules == 0) return;
    D2RL::UnitHandle unit{};
    D2RL::Items::ItemInfo info{};
    info.structSize = D2RL::Items::ItemInfoSize;
    if (g_units->handleFromIdentity(g_context, &event->target.identity, &unit) != D2RL::Units::Result::Success ||
        g_items->getItemInfoForUnit(g_context, unit, &info) != D2RL::Items::Result::Success) {
        return;
    }
    Schema::ItemFacts facts{};
    Schema::EvaluatedDecision decision{};
    Evaluate(info, *table, facts, decision);
    const Pickup::Click click{
        .left = event->button == I::WorldActionButton::Left,
        .standStill = (event->actionFlags & static_cast<std::uint32_t>(I::WorldActionFlags::StandStill)) != 0U,
        .onGroundItem = info.container == D2RL::Items::ItemContainer::Ground,
        .controller = OnController()};
    if (Pickup::Stops(click, HiddenModels::Hides(decision), Tables::IsGoldCode(facts.code), ShowsHidden())) {
        event->decision = I::WorldActionDecision::Skip;
    }
}

// --- Map icons ----------------------------------------------------------------------------------

std::vector<MapIcons::Icon> g_icons;  // UI thread only
std::uint64_t g_iconsMs = 0;

// Each way to draw nothing is logged once per result.
void NoIcons(MapIcons::Once& once, const char* step, std::uint32_t result, bool normal = false) {
    if (!once.First(result)) return;
    (normal ? D2RL::LogInfoF : D2RL::LogWarnF)(g_context, "[RuffLootFilter] No map icons: %s, result %u.", step, result);
}

// Once each: the first look that lists no item at all, and the first with an item on the ground.
void TellScan(const MapIcons::ScanReport& scan) {
    static MapIcons::Once failed, unread, looks;
    if (scan.result != D2RL::Units::Result::Success) return NoIcons(failed, "forEachUnit", static_cast<std::uint32_t>(scan.result));
    if (scan.step) NoIcons(unread, scan.step, scan.code);
    if (scan.listed && !scan.onGround) return;
    if (!looks.First(scan.listed ? 1U : 0U)) return;
    D2RL::LogInfoF(g_context, "[RuffLootFilter] Map open: %u items listed, %u on the ground, %u not read, %zu with an icon.", scan.listed,
                   scan.onGround, scan.unread, g_icons.size());
}

// UI thread, every frame. The items are looked up ten times a second, as PyreFly's plugin does; their places on the map
// are worked out each frame, because the map moves with the player.
D2RL::Overlay::FrameResult __cdecl OnMapFrame(const D2RL::PluginContext*, const D2RL::Overlay::Frame* frame, void*) noexcept {
    namespace O = D2RL::Overlay;
    constexpr std::uint64_t ScanMs = 100;
    if (!g_enabled || !g_mapIcons.on) return O::FrameResult::Nothing;
    const auto table = g_rules.Current();
    if (!table || table->minimapIconRules == 0) return O::FrameResult::Nothing;
    O::AutomapInfo map{};
    map.structSize = O::AutomapInfoSize;
    static MapIcons::Once noMap, noClip, noPlace, noDrawing, outside;
    if (const auto got = g_overlay->getAutomapInfo(g_context, &map); got != O::Result::Success) {
        D2RL::UnitHandle player{};
        const auto tell = MapIcons::NoMap(got, g_units->getLocalPlayer(g_context, &player) == D2RL::Units::Result::Success);
        if (tell != MapIcons::Tell::Nothing) {
            NoIcons(noMap, "getAutomapInfo", static_cast<std::uint32_t>(got), tell == MapIcons::Tell::Info);
        }
        return O::FrameResult::Nothing;
    }
    if (!map.shown) return O::FrameResult::Nothing;
    const auto now = GetTickCount64();
    if (now - g_iconsMs >= ScanMs) {
        g_iconsMs = now;
        TellScan(MapIcons::Scan(g_context, *g_units, *g_items, AllItems(), g_icons,
                                [&](const D2RL::Items::ItemInfo& info, Schema::EvaluatedDecision& decision) {
                                    Schema::ItemFacts facts{};
                                    Evaluate(info, *table, facts, decision);
                                }));
    }
    if (g_icons.empty()) return O::FrameResult::Nothing;
    const O::ClipRequest clip{.structSize = O::ClipRequestSize, .flags = 0, .canvas = frame->canvas, .rect = map.rectangle};
    if (const auto pushed = g_overlay->pushClip(g_context, &clip); pushed != O::Result::Success) {
        NoIcons(noClip, "pushClip", static_cast<std::uint32_t>(pushed));
        return O::FrameResult::Nothing;
    }
    unsigned drawn = 0;
    unsigned hidden = 0;
    for (const auto& icon : g_icons) {
        O::Point at{};
        bool visible = false;
        if (const auto placed = g_overlay->worldToAutomap(g_context, &icon.at, &at, &visible); placed != O::Result::Success) {
            NoIcons(noPlace, "worldToAutomap", static_cast<std::uint32_t>(placed));
        } else if (!visible) {
            ++hidden;
        } else if (const auto done = MapIcons::Draw(g_context, *g_overlay, frame->canvas, at.x, at.y, icon.style);
                   done != O::Result::Success) {
            NoIcons(noDrawing, "drawing", static_cast<std::uint32_t>(done));
        } else {
            ++drawn;
        }
    }
    (void)g_overlay->popClip(g_context, frame->canvas);
    if (hidden == g_icons.size() && outside.First(0)) {
        const auto& first = g_icons.front().at;
        D2RL::LogInfoF(g_context, "[RuffLootFilter] Map open: all %u icons are outside it (first at %.0f, %.0f; map %.0f, %.0f to %.0f, %.0f).",
                       hidden, first.x, first.y, map.rectangle.left, map.rectangle.top, map.rectangle.right, map.rectangle.bottom);
    }
    static bool logged = false;
    if (drawn && !logged) {
        logged = true;
        D2RL::LogInfoF(g_context, "[RuffLootFilter] First map icons drawn: %u of %zu found.", drawn, g_icons.size());
    }
    return drawn ? O::FrameResult::Drawn : O::FrameResult::Nothing;
}

void ConnectMap() {
    namespace O = D2RL::Overlay;
    (void)D2RL::QueryService(g_context, &g_overlay);
    if (!D2RL::HasOverlayServiceField(g_overlay, D2RL::OverlayServiceWorldToAutomapFieldEnd) ||
        !D2RL::HasUnitServiceField(g_units, D2RL::UnitServiceForEachUnitFieldEnd)) {
        Warn("No map icons: a PluginSDK service is missing.");
        return;
    }
    O::FrameListenerRegistration frames{};
    frames.structSize = O::FrameListenerRegistrationSize;
    frames.phase = O::Phase::AfterGameUi;
    frames.callback = &OnMapFrame;
    if (g_overlay->registerFrameListener(g_context, &frames, &g_mapListener) != O::Result::Success) {
        Warn("No map icons: the map listener was refused.");
    }
}

// --- Paint hooks --------------------------------------------------------------------------------

[[nodiscard]] bool FindDecision(const void* rect, const void* text, const void* color,
                                Schema::EvaluatedDecision& decision) noexcept {
    const auto record = reinterpret_cast<std::uintptr_t>(rect);
    if (!record || reinterpret_cast<std::uintptr_t>(text) != record + Labels::RecordText ||
        reinterpret_cast<std::uintptr_t>(color) != record + Labels::RecordColor) {
        return false;
    }
    std::uint32_t id = 0;
    const auto table = g_rules.Current();
    Schema::ItemFacts facts{};
    return table &&
           Reader::CopyReadable(reinterpret_cast<const void*>(record + Labels::RecordId), &id, sizeof(id)) &&
           g_cache.LookupByUnitId(id, table->generation, GetTickCount64(), false, facts, decision) && decision.matched;
}

void __fastcall HookPaint(void* rect, void* text, void* color) noexcept {
    const auto caller = reinterpret_cast<std::uintptr_t>(_ReturnAddress());
    Schema::EvaluatedDecision decision{};
    if (!g_enabled || (caller != Labels::LabelPaintReturn.address && caller != Labels::PadLabelPaintReturn.address) ||
        !FindDecision(rect, text, color, decision)) {
        g_paint(rect, text, color);
        return;
    }
    // A label under the pointer has its own box color, which stays.
    void* box = color;
    std::array<float, 4> native{};
    if (decision.hasBackground && Reader::CopyReadable(color, native.data(), sizeof(native)) &&
        Labels::IsKnownNativeBlackBackground(native)) {
        box = decision.background.data();
    }
    const float* const before = t_textColor;
    t_textColor = decision.hasTextColor ? decision.textColor.data() : nullptr;
    g_paint(rect, text, box);
    t_textColor = before;
    if (decision.hasBorderColor && g_bordersReady) {
        Labels::DrawLabelBorder(rect, decision.borderColor,
                                reinterpret_cast<Labels::IsHdModeFn>(Labels::HdMode.address),
                                reinterpret_cast<Labels::LegacyCoordToScreenFn>(Labels::LegacyPosition.address),
                                reinterpret_cast<Labels::DrawUiFilledRectFn>(Labels::FilledRect.address));
    }
}

std::uint64_t __fastcall HookGlyph(void* glyph, float x, float y, const float* color) noexcept {
    const auto caller = reinterpret_cast<std::uintptr_t>(_ReturnAddress());
    const bool ours = t_textColor && color && caller == Labels::GlyphDrawReturn.address;
    return g_glyph(glyph, x, y, ours ? t_textColor : color);
}

// Finds every entry of a list; each one that misses is named in the log.
template <std::size_t N>
[[nodiscard]] bool FindAll(sigscan::Entry* const (&entries)[N]) noexcept {
    sigscan::Resolve(entries, N, g_context->exeBase, nullptr, 0);
    bool all = true;
    for (const sigscan::Entry* e : entries) {
        if (e->state == sigscan::State::Ok) continue;
        all = false;
        D2RL::LogWarnF(g_context, "[RuffLootFilter] Signature %s: %s.", e->name, sigscan::StateText(e->state));
    }
    return all;
}

template <std::size_t N>
[[nodiscard]] bool Matches(const sigscan::Entry& entry, const std::array<std::uint8_t, N>& bytes) noexcept {
    const bool same = g_context->CheckExpectedBytes(entry.rva, bytes.data(), static_cast<std::uint32_t>(N));
    if (same) {
        D2RL::LogInfoF(g_context, "[RuffLootFilter] %s found at 0x%llX.", entry.name, static_cast<unsigned long long>(entry.rva));
    } else {
        D2RL::LogWarnF(g_context, "[RuffLootFilter] Unexpected bytes at %s (0x%llX).", entry.name,
                       static_cast<unsigned long long>(entry.rva));
    }
    return same;
}

[[nodiscard]] bool InstallHooks() noexcept {
    namespace L = Labels;
    if (!FindAll(L::PaintSigs)) return false;
    if (L::LabelPaint.rva != L::PadLabelPaint.rva) {
        Warn("The two label loops paint with different functions.");
        return false;
    }
    if (!Matches(L::LabelPaint, L::LabelPaintBytes) || !Matches(L::GlyphDraw, L::GlyphDrawBytes)) return false;
    g_bordersReady = FindAll(L::BorderSigs) && Matches(L::FilledRect, L::FilledRectBytes);
    if (!g_bordersReady) Warn("Label borders are off.");
    return g_context->InstallInlineHook(L::GlyphDraw.rva, L::GlyphDrawBytes.data(),
                                        static_cast<std::uint32_t>(L::GlyphDrawBytes.size()), &HookGlyph, &g_glyph) &&
           g_context->InstallInlineHook(L::LabelPaint.rva, L::LabelPaintBytes.data(),
                                        static_cast<std::uint32_t>(L::LabelPaintBytes.size()), &HookPaint, &g_paint);
}

// --- Labels on at join --------------------------------------------------------------------------

// UI thread. The labels are looked at only until they are on, and again after a change from controller to keyboard.
void __cdecl OnUpdate(const D2RL::PluginContext*, const D2RL::Threads::ClientUpdateEvent* event, void*) noexcept {
    namespace J = JoinLabels;
    static J::Joiner joiner;
    J::Update u{.now = GetTickCount64()};
    std::uint8_t loading = 1;
    const auto now = J::ReadSwitch();
    u.ready = g_enabled && (event->flags & D2RL::Threads::ClientUpdateInGame) != 0U &&
              (event->flags & D2RL::Threads::ClientUpdateLocalPlayerReady) != 0U && now.readable &&
              Reader::CopyReadable(reinterpret_cast<const void*>(J::LoadingScreen.address), &loading, 1) && loading == 0;
    if (u.ready) {
        u.wanted = g_autoShow.on && g_rules.Current() != nullptr;
        u.on = now.on;
        u.panel = now.panel;
        u.controller = OnController();
        D2RL::Input::InputState keys{};
        keys.structSize = D2RL::Input::InputStateSize;
        u.altDown = g_input->getInputState(g_context, &keys) == D2RL::Input::Result::Success &&
                    D2RL::Input::IsKeyHeld(keys, VK_MENU);
    }
    switch (joiner.Next(u)) {
    case J::Step::None: break;
    case J::Step::TurnOn: J::TurnOn(); break;
    case J::Step::Shown: D2RL::LogInfoF(g_context, "[RuffLootFilter] Item labels are on."); break;
    case J::Step::GaveUp: Warn("The item labels did not stay on."); break;
    }
}

void ConnectJoin() {
    (void)D2RL::QueryService(g_context, &g_threads);
    if (!g_threads || g_threads->serviceSize < D2RL::ThreadServiceRegisterClientUpdateCallbackFieldEnd) {
        Warn("Labels are not turned on at join: a PluginSDK service is missing.");
        return;
    }
    if (!FindAll(JoinLabels::Sigs)) {
        Warn("Labels are not turned on at join.");
        return;
    }
    D2RL::Threads::ClientUpdateCallbackRegistration updates{};
    updates.structSize = D2RL::Threads::ClientUpdateCallbackRegistrationSize;
    updates.callback = &OnUpdate;
    if (g_threads->registerClientUpdateCallback(g_context, &updates, &g_updates) != D2RL::Threads::Result::Success) {
        Warn("Labels are not turned on at join: the update callback was refused.");
    }
}

// --- Light beams, glows and hidden models -------------------------------------------------------

// What the UI thread hands to the frame hook, ten times a second.
struct Scan {
    std::vector<Effects::Seen> items;  // item and parent stay empty: the frame hook fills them in
    std::uint64_t ms{};
    Effects::Switches on{};
    bool inGame{};
};
std::mutex g_scanMutex;  // the pointer only
std::shared_ptr<const Scan> g_scan;
Effects::Placements g_placed;
std::atomic<std::uintptr_t> g_registry{0};
std::atomic<std::uint64_t> g_frame{0};
std::atomic<std::uint32_t> g_registryResets{0};
D2RL::Threads::CallbackHandle g_effectUpdates{};
HiddenModels::Latest g_hiddenModels;
std::atomic<bool> g_showsHidden{false};  // Ctrl or LB, read by the UI thread for the model hook
Effects::Natives g_natives;

using FrameCloseFn = void(__fastcall*)(std::uintptr_t, std::uint8_t) noexcept;
using RegistryFn = std::uintptr_t(__fastcall*)(std::uintptr_t) noexcept;
using WorldCleanupFn = std::uintptr_t(__fastcall*)(void*, std::uintptr_t) noexcept;
using PlaceModelFn = void(__fastcall*)(void*, void*, std::uint32_t, void**, void*, std::uint32_t, void*, void*, void*, void*, void*,
                                       std::uint8_t*) noexcept;
FrameCloseFn g_frameClose = nullptr;
RegistryFn g_registryReset = nullptr;
RegistryFn g_registryTeardown = nullptr;
WorldCleanupFn g_worldCleanup = nullptr;
PlaceModelFn g_placeModel = nullptr;

void Publish(std::shared_ptr<const Scan> scan) noexcept {
    std::lock_guard lock(g_scanMutex);
    g_scan.swap(scan);
}

struct ScanJob {
    const Schema::FilterRuleTable* table;
    Scan* scan;
    std::vector<HiddenModels::Item>* hidden;
};

D2RL::Units::Visit __cdecl SeeItem(const D2RL::PluginContext*, const D2RL::Units::UnitInfo* unit, void* user) noexcept {
    constexpr auto Next = D2RL::Units::Visit::Continue;
    const auto& job = *static_cast<const ScanJob*>(user);
    if (!MapIcons::OnGround(unit->mode)) return Next;
    D2RL::UnitHandle handle{};
    D2RL::Items::ItemInfo info{};
    info.structSize = D2RL::Items::ItemInfoSize;
    if (g_units->handleFromIdentity(g_context, &unit->identity, &handle) != D2RL::Units::Result::Success ||
        g_items->getItemInfoForUnit(g_context, handle, &info) != D2RL::Items::Result::Success) {
        return Next;
    }
    Schema::ItemFacts facts{};
    Schema::EvaluatedDecision decision{};
    Evaluate(info, *job.table, facts, decision);
    try {
        job.scan->items.push_back({.unitId = unit->identity.id, .classId = unit->identity.classId, .mode = unit->mode,
                                   .look = Effects::LookOf(decision)});
        if (HiddenModels::Hides(decision)) job.hidden->push_back({unit->identity.id, unit->identity.classId});
    } catch (...) {
        return D2RL::Units::Visit::Stop;
    }
    return Next;
}

void __cdecl NoWork(const D2RL::PluginContext*, void*) noexcept {}

// UI thread.
void __cdecl OnEffectScan(const D2RL::PluginContext*, const D2RL::Threads::ClientUpdateEvent* event, void*) noexcept {
    constexpr std::uint64_t ScanMs = 100;
    static std::uint64_t last = 0;
    static bool wasInGame = false;
    static bool hosted = false;
    const auto now = GetTickCount64();
    const bool inGame = (event->flags & D2RL::Threads::ClientUpdateInGame) != 0U;
    g_showsHidden = inGame && g_enabled && ShowsHidden();
    if (inGame == wasInGame && (!inGame || now - last < ScanMs)) return;
    last = now;
    if (inGame != wasInGame) hosted = false;
    wasInGame = inGame;
    // As in PD2R, a TCP/IP guest gets no beams or glows: game work is refused there.
    if (inGame && !hosted) hosted = g_threads->runOnGameThread(g_context, &NoWork, nullptr) == D2RL::Threads::Result::Success;
    try {
        auto scan = std::make_shared<Scan>();
        scan->ms = now;
        scan->inGame = inGame;
        const auto table = g_rules.Current();
        const bool show = g_enabled && hosted && table && (table->lightBeamRules || table->lightGlowRules) &&
                          (event->flags & D2RL::Threads::ClientUpdateLocalPlayerReady) != 0U &&
                          Labels::HdMode.state == sigscan::State::Ok && reinterpret_cast<Labels::IsHdModeFn>(Labels::HdMode.address)();
        scan->on = {show && g_lightBeams.on, show && g_lightGlows.on};
        std::vector<HiddenModels::Item> hidden;
        if (inGame && table) {
            ScanJob job{table.get(), scan.get(), &hidden};
            const auto query = AllItems();
            if (g_units->forEachUnit(g_context, &query, &SeeItem, &job, nullptr) != D2RL::Units::Result::Success) return;
        }
        Publish(std::move(scan));
        g_hiddenModels.Publish(std::make_shared<const HiddenModels::List>(std::move(hidden), now));
    } catch (...) {
    }
}

// Only for the thread that owns the registry. Made on first use, after Bind.
struct EffectRun {
    Effects::Planner planner;
    Effects::Engine engine{g_natives};
};
EffectRun& Run() {
    static EffectRun run;
    return run;
}

// Inside the frame hook, before the registry closes: the only place where effects are made and changed. They end here, or in
// the world cleanup.
void RunEffects(std::uintptr_t registry) {
    using namespace Effects;
    auto& [planner, engine] = Run();
    static std::uint32_t resets = 0;
    static std::shared_ptr<const Scan> scan;
    static std::vector<Seen> seen;
    static bool shown = false, broken = false, compared = false;
    if (!engine.Open(registry)) return;
    g_registry = registry;
    if (const auto n = g_registryResets.load(); n != resets) {
        resets = n;
        planner.ForgetHandles();
        engine.Forget();
    }
    std::shared_ptr<const Scan> latest;
    {
        std::lock_guard lock(g_scanMutex);
        latest = g_scan;
    }
    if (!latest) return;
    if (latest != scan) {
        scan = latest;
        seen = scan->items;
        const auto late = g_placed.Keep(seen);
        if (static bool told = false; late && !told) {
            told = true;
            D2RL::LogInfoF(g_context, "[RuffLootFilter] First item placed before a scan listed it: entity 0x%X, placed %u times by then.",
                           late->parent, late->times);
        }
    }
    for (Seen& s : seen) {
        const auto at = g_placed.Find(s.unitId);
        const bool usable = at && engine.Alive(at->parent) && engine.Alive(at->model);
        s.item = usable ? at->item : 0;
        s.parent = usable ? at->parent : None;
        if (usable && !compared) {
            compared = true;  // not proven that they differ: if equal, a scaled model scales its beam too
            D2RL::LogInfoF(g_context, "[RuffLootFilter] First placed item: effect entity 0x%X, model entity 0x%X%s.", at->parent,
                           at->model, at->parent == at->model ? " (the same)" : "");
        }
    }
    const auto now = GetTickCount64();
    unsigned ended = 0;
    for (const Step& step : planner.Update(seen, scan->inGame ? scan->ms : now, scan->on, now)) {
        if (g_registryResets != resets) break;  // the handles are gone; the next frame forgets them
        switch (step.what) {
        case Do::End:
            engine.End(step.handle, step.parent, Engine::PathOf(step.part));
            ++ended;
            break;
        case Do::Start: {
            const Handle handle = engine.Start(step.parent, step.part, step.params);
            planner.Started(step.unitId, step.part, handle, now);
            if (handle != None && step.part == Part::Beam && !shown) {
                shown = true;
                D2RL::LogInfoF(g_context, "[RuffLootFilter] First light beam shown.");
            }
            break;
        }
        case Do::Change:
            if (!engine.Set(step.handle, step.parent, step.part, step.params, &step.before)) {
                engine.End(step.handle, step.parent, Engine::PathOf(step.part));
                planner.Lost(step.unitId, step.part, now);
            }
            break;
        case Do::Flash: (void)engine.Flash(step.parent, step.params.fade); break;
        }
    }
    if (!scan->inGame && ended) D2RL::LogInfoF(g_context, "[RuffLootFilter] Left the game: %u effects ended by the client update.", ended);
    if (engine.Broken() && !broken) {
        broken = true;
        Warn("Light beams and glows are off: a new effect was not as expected.");
    }
}

void __fastcall HookFrameClose(std::uintptr_t registry, std::uint8_t open) noexcept {
    if (!open && reinterpret_cast<std::uintptr_t>(_ReturnAddress()) == Effects::FrameReturn.address) {
        try {
            RunEffects(registry);
        } catch (...) {
        }
        ++g_frame;
    }
    g_frameClose(registry, open);
}

void ForgetEffects() noexcept {
    ++g_registryResets;
    g_placed.Clear();
    Publish(nullptr);
}

std::uintptr_t __fastcall HookRegistryReset(std::uintptr_t registry) noexcept {
    ForgetEffects();
    return g_registryReset(registry);
}

std::uintptr_t __fastcall HookRegistryTeardown(std::uintptr_t registry) noexcept {
    ForgetEffects();
    return g_registryTeardown(registry);
}

// The last moment to end our effects: the game stops itself on those that are left (BRODIABLO/Diablo#1331).
std::uintptr_t __fastcall HookWorldCleanup(void* pool, std::uintptr_t registry) noexcept {
    try {
        auto& [planner, engine] = Run();
        if (const auto ended = Effects::LeaveWorld(engine, planner, registry)) {
            D2RL::LogInfoF(g_context, "[RuffLootFilter] Left the game: %u effects ended by the world cleanup.", *ended);
        } else {
            Warn("Left the game: the world cleanup came with a closed registry, no effect was ended.");
        }
    } catch (...) {
    }
    ForgetEffects();
    return g_worldCleanup(pool, registry);
}

struct UnitHead {
    std::uint32_t type, classId, id, mode;
};

// Any thread: only notes which entities carry a ground item.
void NotePlaced(void* entities, std::uint32_t entity, void** model, void* unit, const UnitHead& head) noexcept {
    const auto registry = g_registry.load();
    const auto at = reinterpret_cast<std::uintptr_t>(unit);
    std::uintptr_t body = 0;
    Effects::Placed placed{.parent = entity, .frame = g_frame};
    if (!registry || reinterpret_cast<std::uintptr_t>(entities) != registry + 0x70 ||
        !MapIcons::OnGround(head.mode) || !Effects::Peek(at + 0xD8, placed.item) || !placed.item ||
        !Effects::Peek(reinterpret_cast<std::uintptr_t>(model), body) || !body || !Effects::Peek(body + 0xA8, placed.model)) {
        return;
    }
    try {
        g_placed.Note(head.id, placed);
    } catch (...) {
    }
}

// Any thread: only reads the last published list, evaluates no rule. In doubt the item shows.
[[nodiscard]] bool HidesModel(const UnitHead& head) noexcept {
    try {
        const auto list = g_hiddenModels.Get();
        return list && list->Hides({head.id, head.classId}, head.mode, g_showsHidden, GetTickCount64());
    } catch (...) {
        return false;
    }
}

void __fastcall HookPlaceModel(void* self, void* entities, std::uint32_t entity, void** model, void* unit, std::uint32_t unitType,
                               void* transform, void* state, void* rotation, void* placement, void* extra, std::uint8_t* out) noexcept {
    // The game writes an item's whole matrix on every call, so passing its own block again is all that brings a model back.
    // Effects hang on `entity`. If that is the model's own entity they shrink too, which is harmless: hidden items have none.
    alignas(16) HiddenModels::Placement ours;
    UnitHead head{};
    if (unitType == 4 && g_enabled && Effects::Peek(reinterpret_cast<std::uintptr_t>(unit), head) && head.type == 4) {
        NotePlaced(entities, entity, model, unit, head);
        if (HidesModel(head) && (!placement || Effects::Peek(reinterpret_cast<std::uintptr_t>(placement), ours))) {
            ours = HiddenModels::Shrunk(placement ? &ours : nullptr);
            placement = &ours;
            static std::atomic<bool> told{false};
            if (!told.exchange(true)) {
                const auto before = g_placed.Find(head.id);
                D2RL::LogInfoF(g_context, "[RuffLootFilter] First item model hidden: unit %u, class %u, at its placement number %u.", head.id,
                               head.classId, before ? before->times : 0U);
            }
        }
    }
    g_placeModel(self, entities, entity, model, unit, unitType, transform, state, rotation, placement, extra, out);
}

// The hook and the item scan, which beams and glows use too. Nothing else is needed to hide models.
[[nodiscard]] bool ConnectModels() {
    namespace E = Effects;
    const auto off = [](const char* why) {
        D2RL::LogWarnF(g_context, "[RuffLootFilter] Hidden items keep their models, and no light beams or glows: %s.", why);
        return false;
    };
    if (!g_threads || g_threads->serviceSize < D2RL::ThreadServiceRegisterClientUpdateCallbackFieldEnd ||
        !D2RL::HasUnitServiceField(g_units, D2RL::UnitServiceForEachUnitFieldEnd)) {
        return off("a PluginSDK service is missing");
    }
    sigscan::Resolve(E::PlaceSigs, std::size(E::PlaceSigs), g_context->exeBase, nullptr, 0);
    if (E::PlaceModel.state != sigscan::State::Ok) return off("signature PlaceModel was not found");
    if (!g_context->InstallInlineHook(E::PlaceModel.rva, E::PlaceModelBytes.data(),
                                      static_cast<std::uint32_t>(E::PlaceModelBytes.size()), &HookPlaceModel, &g_placeModel)) {
        return off("the hook at PlaceModel was refused");
    }
    D2RL::Threads::ClientUpdateCallbackRegistration updates{};
    updates.structSize = D2RL::Threads::ClientUpdateCallbackRegistrationSize;
    updates.callback = &OnEffectScan;
    if (g_threads->registerClientUpdateCallback(g_context, &updates, &g_effectUpdates) != D2RL::Threads::Result::Success) {
        return off("the update callback was refused");
    }
    D2RL::LogInfoF(g_context, "[RuffLootFilter] Hiding item models is ready.");
    return true;
}

void ConnectEffects() {
    namespace E = Effects;
    constexpr char Off[] = "No light beams or glows.";
    if (Labels::HdMode.state != sigscan::State::Ok || !FindAll(E::Sigs)) {
        Warn(Off);
        return;
    }
    if (!E::Bind(g_natives)) {
        Warn("No light beams or glows: a game function calls others than expected.");
        return;
    }
    // The frame hook, which makes the effects, comes last: without the others it is not there either.
    const auto hook = [](const sigscan::Entry& at, const auto& bytes, auto* target, auto** original) {
        const bool done = g_context->InstallInlineHook(at.rva, bytes.data(), static_cast<std::uint32_t>(bytes.size()), target, original);
        if (!done) D2RL::LogWarnF(g_context, "[RuffLootFilter] No light beams or glows: the hook at %s was refused.", at.name);
        return done;
    };
    if (!hook(E::RegistryReset, E::RegistryResetBytes, &HookRegistryReset, &g_registryReset) ||
        !hook(E::RegistryTeardown, E::RegistryTeardownBytes, &HookRegistryTeardown, &g_registryTeardown) ||
        !hook(E::WorldCleanup, E::WorldCleanupBytes, &HookWorldCleanup, &g_worldCleanup)) {
        return;
    }
    if (hook(E::FrameClose, E::FrameCloseBytes, &HookFrameClose, &g_frameClose)) {
        D2RL::LogInfoF(g_context, "[RuffLootFilter] Light beams and glows are ready.");
    }
}

// --- Drop sounds --------------------------------------------------------------------------------

const D2RL::SoundService* g_sounds = nullptr;
D2RL::Sounds::ListenerHandle g_soundListener{};
D2RL::Threads::CallbackHandle g_soundUpdates{};
std::atomic<std::uint32_t> g_soundUpdate{0};  // the number of the client update; see Drops::Mutes
thread_local DropSounds::Drops t_drops;

void __cdecl OnSoundUpdate(const D2RL::PluginContext*, const D2RL::Threads::ClientUpdateEvent*, void*) noexcept { ++g_soundUpdate; }

// The game keeps its own sound unless ours has started.
[[nodiscard]] bool PlayOwn(const char* name, D2RL::UnitHandle item) noexcept {
    namespace S = D2RL::Sounds;
    static std::atomic<bool> played{false};
    static std::atomic<std::uint32_t> told{0};  // one bit a reason
    const bool distant = g_dropSound3d.on;
    // The game applies the player's sliders to every sound: 1.0 counts them once.
    const S::SoundRequest request{.structSize = S::SoundRequestSize,
                                  .kind = S::SoundKind::Name,
                                  .name = name,
                                  .source = distant ? item : D2RL::InvalidUnitHandle,
                                  .volume = 1.0F};
    const auto result = g_sounds->playSound(g_context, &request, nullptr);
    if (result == S::Result::Success) {
        if (!played.exchange(true)) {
            D2RL::LogInfoF(g_context, "[RuffLootFilter] First own drop sound played: %s, %s.", name,
                           distant ? "at the item" : "without a position");
        }
        return true;
    }
    const auto code = static_cast<std::uint32_t>(result);
    const std::uint32_t bit = 1U << (code < 31U ? code : 31U);
    if (!(told.fetch_or(bit) & bit)) {
        D2RL::LogWarnF(g_context, "[RuffLootFilter] Drop sound %s did not play (result %u): the game's own sound plays.", name, code);
    }
    return false;
}

// Any thread: the one that starts the sound. In doubt the game's own sound plays.
void __cdecl OnSound(const D2RL::PluginContext*, D2RL::Sounds::SoundEvent* event, void*) noexcept {
    static std::atomic<bool> seen{false};
    if (!event) return;
    try {
        const auto item = event->source;
        if (event->soundId == DropSounds::FlippyRow && !seen.exchange(true)) {
            D2RL::Items::ItemInfo info{};
            info.structSize = D2RL::Items::ItemInfoSize;
            const auto result = g_items->getItemInfoForUnit(g_context, item, &info);
            D2RL::LogInfoF(g_context, "[RuffLootFilter] First drop sound event: row %u, source is %s (result %u).", event->soundId,
                           result == D2RL::Items::Result::Success ? "an item" : "not a readable item", static_cast<unsigned>(result));
        }
        Schema::EvaluatedDecision decision{};
        const auto want = [&] {
            const auto table = g_enabled ? g_rules.Current() : nullptr;
            if (!table || (table->hiddenRules == 0 && table->soundRules == 0)) return DropSounds::Want::Native;
            D2RL::Items::ItemInfo info{};
            info.structSize = D2RL::Items::ItemInfoSize;
            if (g_items->getItemInfoForUnit(g_context, item, &info) != D2RL::Items::Result::Success) return DropSounds::Want::Native;
            Schema::ItemFacts facts{};
            Evaluate(info, *table, facts, decision);
            return DropSounds::WantOf(decision, g_dropSounds.on);
        };
        const auto play = [&] { return PlayOwn(decision.dropSound.data(), item); };
        if (t_drops.Mutes(event->soundId, item, g_soundUpdate, want, play)) event->decision = D2RL::Sounds::SoundDecision::Mute;
    } catch (...) {
    }
}

void ConnectSounds() {
    const auto off = [](const char* why) {
        D2RL::LogWarnF(g_context, "[RuffLootFilter] Every drop keeps the game's own sound: %s.", why);
    };
    (void)D2RL::QueryService(g_context, &g_sounds);
    if (!D2RL::HasSoundServiceField(g_sounds, D2RL::SoundServiceUnregisterSoundListenerFieldEnd) || !g_threads ||
        g_threads->serviceSize < D2RL::ThreadServiceRegisterClientUpdateCallbackFieldEnd) {
        return off("a PluginSDK service is missing");
    }
    D2RL::Threads::ClientUpdateCallbackRegistration updates{};
    updates.structSize = D2RL::Threads::ClientUpdateCallbackRegistrationSize;
    updates.callback = &OnSoundUpdate;
    if (g_threads->registerClientUpdateCallback(g_context, &updates, &g_soundUpdates) != D2RL::Threads::Result::Success) {
        return off("the update callback was refused");
    }
    D2RL::Sounds::SoundListener listener{};
    listener.structSize = D2RL::Sounds::SoundListenerSize;
    listener.callback = &OnSound;
    if (g_sounds->registerSoundListener(g_context, &listener, &g_soundListener) != D2RL::Sounds::Result::Success) {
        return off("the sound listener was refused");
    }
    D2RL::LogInfoF(g_context, "[RuffLootFilter] Drop sounds are ready.");
}

[[nodiscard]] const char* Install() {
    if (GetModuleHandleW(L"pyre-lootfilter.dll") || GetModuleHandleW(L"unhoarder.dll")) {
        return "another loot filter is loaded";
    }
    (void)D2RL::QueryService(g_context, &g_events);
    (void)D2RL::QueryService(g_context, &g_items);
    (void)D2RL::QueryService(g_context, &g_stats);
    (void)D2RL::QueryService(g_context, &g_input);
    (void)D2RL::QueryService(g_context, &g_units);
    if (!g_events || g_events->serviceSize < D2RL::SharedEventServiceGroundItemLabelFieldEnd ||
        !D2RL::HasItemServiceField(g_items, D2RL::ItemServiceDetailsFieldEnd) ||
        !D2RL::HasStatServiceField(g_stats, D2RL::StatServiceForEachStatFieldEnd) ||
        !g_input || g_input->serviceSize < D2RL::InputServiceUnregisterListenerFieldEnd || !g_units) {
        return "a PluginSDK service is missing";
    }
    if (!InstallHooks()) return "a label hook was not installed";
    ConnectPrices();
    g_paths = ReadPaths();
    ApplySettings();
    if (!g_enabled) g_readyNote = g_settings.enabled ? ", but its settings are not applied yet" : ", switched off in loot-filter.toml";
    D2RL::SharedEvents::GroundItemLabelListener listener{};
    listener.structSize = D2RL::SharedEvents::GroundItemLabelListenerSize;
    listener.priority = LabelPriority;
    listener.callback = &OnLabel;
    if (g_events->registerGroundItemLabelListener(g_context, &listener, &g_listener) != D2RL::SharedEvents::Result::Success) {
        g_enabled = false;
        return "the label listener was refused";
    }
    D2RL::Input::WorldActionListenerRegistration clicks{};
    clicks.structSize = sizeof(clicks);
    clicks.callback = &OnClick;
    if (g_input->registerWorldActionListener(g_context, &clicks, &g_clickListener) != D2RL::Input::Result::Success) {
        Warn("The click listener was refused: a click can take a hidden item.");
    }
    ConnectMap();
    ConnectJoin();
    if (ConnectModels()) ConnectEffects();
    ConnectSounds();
    ConnectSettings();
    ConnectCommand();
    g_worker = new std::thread(Work);
    return nullptr;
}

constexpr D2RL::PluginInfo Info{
    .infoSize = D2RL::PluginInfoSize,
    .abiVersion = D2RL_PLUGIN_ABI_VERSION,
    .id = "loot-filter",
    .name = "Ruff Loot Filter",
    .version = "0.1.0",
    .author = "PyreFly, RuffnecKk",
    .description = "Colors, renames and hides ground items by the rules in a filter file.",
    .flags = D2RL::PluginFlags::Client | D2RL::PluginFlags::NativeHooks,
};

} // namespace
} // namespace RuffLootFilter

D2RL_PLUGIN_EXPORT auto D2RLoaderGetPluginInfo() noexcept -> const D2RL::PluginInfo* { return &RuffLootFilter::Info; }

D2RL_PLUGIN_EXPORT auto D2RLoaderLoadPlugin(const D2RL::PluginContext* context) noexcept -> bool {
    using namespace RuffLootFilter;
    if (!D2RL::HasContext(context)) return false;
    g_context = context;
    // ADR 0004: matching signatures do not prove the fixed structure layouts, so any other game image keeps every part off.
    const std::uint32_t stamp = build_guard::ImageStamp(static_cast<uintptr_t>(context->exeBase));
    if (stamp != image_gate::GameStamp) {
        D2RL::LogErrorF(context, "[RuffLootFilter] Off: game image %08x is not the one pd2rX accepts (%08x).", stamp, image_gate::GameStamp);
        return true;
    }
    const char* why = "an unexpected failure at start";
    try {
        why = Install();
    } catch (...) {
    }
    if (why) {
        D2RL::LogErrorF(context, "[RuffLootFilter] Off: %s.", why);
    } else {
        D2RL::LogInfoF(context, "[RuffLootFilter] Ready%s.", g_readyNote);
    }
    return true;
}

D2RL_PLUGIN_EXPORT void D2RLoaderUnloadPlugin() noexcept {
    using namespace RuffLootFilter;
    if (g_chat) (void)g_chat->unregisterCommand(g_context, "filter");
    g_enabled = false;
    {
        std::lock_guard lock(g_stopMutex);
        g_stop = true;
    }
    g_stopSignal.notify_all();
    if (g_worker) {
        g_worker->join();
        delete g_worker;
        g_worker = nullptr;
    }
    if (g_host) {
        for (Toggle* t : g_toggles) {
            if (const auto row = t->row.exchange(0)) g_host->removeRow(row);
        }
        if (const auto row = g_filterRow.exchange(0)) g_host->removeRow(row);
    }
    if (g_soundListener) (void)g_sounds->unregisterSoundListener(g_context, g_soundListener);
    g_soundListener = {};
    if (g_soundUpdates) (void)g_threads->unregisterCallback(g_context, g_soundUpdates);
    g_soundUpdates = {};
    if (g_effectUpdates) (void)g_threads->unregisterCallback(g_context, g_effectUpdates);
    g_effectUpdates = {};
    g_pricesReady = false;
    if (g_priceUpdates) (void)g_threads->unregisterCallback(g_context, g_priceUpdates);
    g_priceUpdates = {};
    if (g_updates) (void)g_threads->unregisterCallback(g_context, g_updates);
    g_updates = {};
    if (g_mapListener) (void)g_overlay->unregisterListener(g_context, g_mapListener);
    g_mapListener = {};
    if (g_clickListener) (void)g_input->unregisterListener(g_context, g_clickListener);
    g_clickListener = {};
    if (g_configListener) (void)g_context->api->unregisterConfigChangedListener(g_context, g_configListener);
    g_configListener = {};
    if (g_listener != D2RL::SharedEvents::ListenerHandle{}) (void)g_events->unregisterGroundItemLabelListener(g_context, g_listener);
    g_listener = {};
}
