#pragma once
// The Esc > Loot Filter rows: the settings service of aa-settings-host as its clients call it (plain C structs; the
// host's own copy is in settings-host/plugin.cpp), and the filter dropdown's choices.

#include "rules/filter_files.h"

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace RuffLootFilter::SettingsHost {

enum class Result : std::uint32_t { Success = 0, InvalidArgument = 1, Conflict = 2, Unavailable = 3 };
using RowHandle = std::uint64_t;

struct ToggleSpec {
    std::uint32_t structSize;
    std::uint32_t section;
    const char* pluginId;
    const char* key;
    const char* label;
    const char* tooltip;
    bool value;
    bool defaultValue;
    void(__cdecl* onApplied)(bool value, void* userData) noexcept;
    void* userData;
    bool(__cdecl* onRefresh)(void* userData) noexcept;
};
struct DropdownSpec {
    std::uint32_t structSize;
    std::uint32_t section;
    const char* pluginId;
    const char* key;
    const char* label;
    const char* tooltip;
    const char* const* options;
    std::uint32_t optionCount;
    std::int32_t selectedIndex;
    std::int32_t defaultIndex;
    void(__cdecl* onApplied)(std::int32_t value, void* userData) noexcept;
    void* userData;
    std::int32_t(__cdecl* onRefresh)(void* userData) noexcept;
};
struct ServiceV1 {
    std::uint32_t serviceSize;
    std::uint32_t serviceVersion;
    Result(__cdecl* addToggle)(const ToggleSpec*, RowHandle*) noexcept;
    void(__cdecl* removeRow)(RowHandle) noexcept;
    void* addSlider;
    Result(__cdecl* setToggle)(RowHandle, bool) noexcept;
    void* setSlider;
    Result(__cdecl* addDropdown)(const DropdownSpec*, RowHandle*) noexcept;
    Result(__cdecl* setDropdown)(RowHandle, std::int32_t) noexcept;
    Result(__cdecl* setDropdownOptions)(RowHandle, const char* const*, std::uint32_t, std::int32_t) noexcept;
};
static_assert(sizeof(ToggleSpec) == 72 && sizeof(DropdownSpec) == 88 && sizeof(ServiceV1) == 72);

inline constexpr std::size_t MaxOptions = 250;  // the host refuses a longer list

using Profiles = std::vector<Schema::FilterProfileDescriptor>;

// The dropdown lists "None (Off)", then the filters in their found order.
[[nodiscard]] inline std::vector<std::string> OptionTexts(const Profiles& profiles) {
    std::vector<std::string> out{"None (Off)"};
    for (const auto& p : profiles) {
        if (out.size() == MaxOptions) break;
        out.push_back(p.displayName);
    }
    return out;
}

// A filter switched off by /filter off shows as None (Off); picking it again turns it on.
[[nodiscard]] inline std::int32_t OptionOf(const Profiles& profiles, const std::filesystem::path& active, bool enabled = true) {
    if (!enabled) return 0;
    for (std::size_t i = 0; !active.empty() && i < profiles.size() && i + 1 < MaxOptions; ++i) {
        if (profiles[i].path == active) return static_cast<std::int32_t>(i + 1);
    }
    return 0;
}

// The selected_filter value of an option; empty for an option that does not exist.
[[nodiscard]] inline std::string SavedName(const Profiles& profiles, std::int32_t option) {
    if (option == 0) return "none";
    const auto i = static_cast<std::size_t>(option - 1);
    return option > 0 && i < profiles.size() ? profiles[i].shortPath : std::string{};
}

} // namespace RuffLootFilter::SettingsHost
