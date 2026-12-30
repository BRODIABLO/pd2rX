#pragma once
// The /filter chat command: what the player typed, and the lines it answers. The subcommands are Pyre Loot Filter's (see
// LICENSE), without its `perf` timing numbers.

#include "settings.h"

#include <cstddef>
#include <string>
#include <string_view>

namespace RuffLootFilter::Commands {

inline constexpr char Usage[] =
    "Usage: /filter [status | reload | on | off | toggle], or /filter [minimap | sound | sound3d | alt | autoreload] [on | off]";

enum class Action { Usage, Status, Reload, On, Off, Toggle, Setting };
enum class Want { Flip, On, Off };

struct Command {
    Action action{Action::Usage};
    const char* key{};  // of loot-filter.toml, for Setting
    Want want{Want::Flip};
};

[[nodiscard]] inline Command Parse(std::string_view typed) {
    std::string text(Trim(typed));
    for (char& c : text) c = c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
    if (text.empty() || text == "toggle") return {Action::Toggle};
    if (text == "status") return {Action::Status};
    if (text == "reload") return {Action::Reload};
    if (text == "on") return {Action::On};
    if (text == "off") return {Action::Off};

    const std::string_view all = text;
    const auto space = all.find_first_of(" \t");
    const auto word = all.substr(0, space);
    const auto rest = space == all.npos ? std::string_view{} : Trim(all.substr(space));
    Command out{Action::Setting};
    if (rest == "on") out.want = Want::On;
    else if (rest == "off") out.want = Want::Off;
    else if (!rest.empty()) return {};
    if (word == "minimap") out.key = "minimap_icons";
    else if (word == "sound") out.key = "drop_sounds";
    else if (word == "sound3d" || word == "attenuation") out.key = "drop_sound_3d_attenuation";
    else if (word == "alt" || word == "ctrl") out.key = "alt_pickup_override";
    else if (word == "autoreload") out.key = "auto_reload";
    else return {};
    return out;
}

[[nodiscard]] constexpr bool Wanted(Want want, bool now) noexcept { return want == Want::Flip ? !now : want == Want::On; }

// What the game shows of one chat line. The loader refuses a longer text, and text that is not UTF-8.
inline constexpr std::size_t MaxLine = 255;

[[nodiscard]] inline std::string Line(std::string text) {
    if (text.size() > MaxLine) text.replace(MaxLine - 3, std::string::npos, "...");
    for (char& c : text) {
        if (c < ' ' || c > '~') c = '?';
    }
    return text;
}

struct State {
    bool enabled{};
    std::string filter;  // empty: none is chosen
    bool loaded{};
    std::size_t rules{};
    std::size_t hiding{};
};

[[nodiscard]] inline std::string StateLine(const State& s) {
    if (s.filter.empty()) return "Loot filter: off. No filter is in use. Choose one in Esc > Loot Filter.";
    if (!s.enabled) return Line("Loot filter: off. Filter: " + s.filter + ". Type /filter on to turn it on.");
    if (!s.loaded) return Line("Loot filter: on. Filter: " + s.filter + ", not loaded.");
    return Line("Loot filter: on. Filter: " + s.filter + ", " + std::to_string(s.rules) + " rules, " + std::to_string(s.hiding) +
                " of them hide items.");
}

} // namespace RuffLootFilter::Commands
