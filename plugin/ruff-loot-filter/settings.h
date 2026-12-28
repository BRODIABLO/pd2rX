#pragma once
// loot-filter.toml, section [loot-filter]: the names PD2R's filter used, so an update keeps a player's choices.
// From Pyre Loot Filter (see LICENSE).

#include <cstddef>
#include <string>
#include <string_view>

namespace RuffLootFilter {

struct Settings {
    bool enabled{true};
    bool autoReload{true};
    bool autoShowItemsOnJoin{true};
    bool altPickupOverride{true};
    bool lightBeams{true};
    bool lightGlows{true};
    bool minimapIcons{true};
    bool dropSounds{true};
    bool dropSound3dAttenuation{false};
    bool xrayMode{false};
    std::string selectedFilter{"filter/pd2r-starter.json"};
};

[[nodiscard]] constexpr std::string_view Trim(std::string_view text) noexcept {
    const auto first = text.find_first_not_of(" \t\r");
    if (first == text.npos) return {};
    return text.substr(first, text.find_last_not_of(" \t\r") - first + 1);
}

[[nodiscard]] inline Settings ParseTomlConfig(std::string_view text) noexcept {
    Settings s{};
    bool inSection = false;
    for (std::size_t cursor = 0; cursor < text.size();) {
        const auto nl = text.find('\n', cursor);
        const auto end = (nl == text.npos) ? text.size() : nl;
        auto line = text.substr(cursor, end - cursor);
        if (cursor == 0 && line.starts_with("\xEF\xBB\xBF")) line.remove_prefix(3);
        const auto comment = line.find('#');
        const auto logical = Trim(line.substr(0, comment));
        if (!logical.empty() && logical.front() == '[') {
            inSection = (logical == "[loot-filter]");
        } else if (inSection) {
            const auto eq = logical.find('=');
            if (eq != logical.npos) {
                const auto k = Trim(logical.substr(0, eq));
                const auto v = Trim(logical.substr(eq + 1));
                if (v == "true" || v == "false") {
                    const bool b = (v == "true");
                    if (k == "enabled") s.enabled = b;
                    else if (k == "auto_reload") s.autoReload = b;
                    else if (k == "auto_show_items_on_join") s.autoShowItemsOnJoin = b;
                    else if (k == "alt_pickup_override" || k == "ctrl_pickup_override") s.altPickupOverride = b;
                    else if (k == "minimap_icons") s.minimapIcons = b;
                    else if (k == "light_beams") s.lightBeams = b;
                    else if (k == "light_glows") s.lightGlows = b;
                    else if (k == "drop_sounds") s.dropSounds = b;
                    else if (k == "drop_sound_3d_attenuation" || k == "drop_sound_attenuation" ||
                             k == "positional_drop_sounds" || k == "sound_3d_attenuation") {
                        s.dropSound3dAttenuation = b;
                    }
                    else if (k == "xray_mode") s.xrayMode = b;
                } else if (k == "selected_filter" && v.size() >= 2 &&
                           ((v.front() == '"' && v.back() == '"') ||
                            (v.front() == '\'' && v.back() == '\''))) {
                    s.selectedFilter = std::string(v.substr(1, v.size() - 2));
                }
            }
        }
        cursor = (nl == text.npos) ? text.size() : nl + 1;
    }
    return s;
}

} // namespace RuffLootFilter
