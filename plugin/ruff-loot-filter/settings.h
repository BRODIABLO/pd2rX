#pragma once
// loot-filter.toml, section [loot-filter]: the names PD2R's filter used, so an update keeps a player's choices.
// From Pyre Loot Filter (see LICENSE).

#include <charconv>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <system_error>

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

// The line up to its comment; a # inside quotes is part of the value.
[[nodiscard]] constexpr std::string_view WithoutComment(std::string_view line) noexcept {
    char quote = 0;
    for (std::size_t i = 0; i < line.size(); ++i) {
        const char c = line[i];
        if (quote == '"' && c == '\\') ++i;
        else if (quote != 0) quote = c == quote ? 0 : quote;
        else if (c == '"' || c == '\'') quote = c;
        else if (c == '#') return line.substr(0, i);
    }
    return line;
}

inline void AppendUtf8(std::string& out, std::uint32_t code) {
    if (code < 0x80) {
        out += static_cast<char>(code);
        return;
    }
    const int more = code < 0x800 ? 1 : code < 0x10000 ? 2 : 3;
    constexpr unsigned Lead[] = {0, 0xC0, 0xE0, 0xF0};
    out += static_cast<char>(Lead[more] | (code >> (6 * more)));
    for (int i = more - 1; i >= 0; --i) out += static_cast<char>(0x80 | ((code >> (6 * i)) & 0x3F));
}

// The text inside "...". Decodes \" \\ \uXXXX \UXXXXXXXX. Any other backslash stays: a player may type filter\mine.json.
[[nodiscard]] inline std::string Unescape(std::string_view text) {
    std::string out;
    while (!text.empty()) {
        const char next = text[0] == '\\' && text.size() > 1 ? text[1] : '\0';
        if (next == '"' || next == '\\') {
            out += next;
            text.remove_prefix(2);
            continue;
        }
        const std::size_t digits = next == 'u' ? 4 : next == 'U' ? 8 : 0;
        if (digits != 0 && text.size() >= 2 + digits) {
            std::uint32_t code = 0;
            const char* const end = text.data() + 2 + digits;
            const auto [stop, error] = std::from_chars(text.data() + 2, end, code, 16);
            if (error == std::errc{} && stop == end && code != 0 && code <= 0x10FFFF && (code < 0xD800 || code > 0xDFFF)) {
                AppendUtf8(out, code);
                text.remove_prefix(2 + digits);
                continue;
            }
        }
        out += text[0];
        text.remove_prefix(1);
    }
    return out;
}

[[nodiscard]] inline Settings ParseTomlConfig(std::string_view text) noexcept {
    Settings s{};
    bool inSection = false;
    for (std::size_t cursor = 0; cursor < text.size();) {
        const auto nl = text.find('\n', cursor);
        const auto end = (nl == text.npos) ? text.size() : nl;
        auto line = text.substr(cursor, end - cursor);
        if (cursor == 0 && line.starts_with("\xEF\xBB\xBF")) line.remove_prefix(3);
        const auto logical = Trim(WithoutComment(line));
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
                    const auto inside = v.substr(1, v.size() - 2);
                    s.selectedFilter = v.front() == '"' ? Unescape(inside) : std::string(inside);
                }
            }
        }
        cursor = (nl == text.npos) ? text.size() : nl + 1;
    }
    return s;
}

// False, and `settings` stay as they are, when the file is there but cannot be read. No file means the defaults.
[[nodiscard]] inline bool ReadSettings(const std::filesystem::path& file, Settings& settings) {
    std::error_code ec;
    if (std::filesystem::status(file, ec).type() == std::filesystem::file_type::not_found) {
        settings = {};
        return true;
    }
    const auto size = std::filesystem::file_size(file, ec);
    std::ifstream in(file, std::ios::binary);
    if (ec || !in) return false;
    std::string text(static_cast<std::size_t>(size), '\0');
    in.read(text.data(), static_cast<std::streamsize>(size));
    if (static_cast<std::uintmax_t>(in.gcount()) != size) return false;
    settings = ParseTomlConfig(text);
    return true;
}

} // namespace RuffLootFilter
