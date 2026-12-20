// Ragdoll Launch policy: which killing missiles launch fresh kills upward, and the TOML table that sets them.
// No Windows or native dependency, so the tests run offline.
#pragma once

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iterator>

namespace ragdoll_launch {

inline constexpr float MaxMultiplier = 10.0f;
inline constexpr size_t MaxName = 32;

// The skills the table may name, with their missiles.txt rows (pd2rX, same rows as vanilla D2R 3.4).
// D2R Ragdoll records, per kill, the killing missile, or for a hero kill the missile nearest the body.
struct Skill {
    const char* name;
    int32_t missiles[6];
    size_t missileCount;
};
inline constexpr Skill Skills[] = {
    {"apocalypse", {722}, 1},
    {"meteor", {100, 101, 102, 103, 240, 790}, 6},  // 790 firesmallmeteor: Meteor's burning ground
    {"corpse explosion", {115}, 1},
    {"fissure", {457, 458, 461, 462, 463}, 5},  // pd2rX's Fissure is the Firestorm row (457, 458)
    {"volcano", {479, 480, 481, 482, 483, 619}, 6},
    {"leap attack", {758, 685}, 2},
};
inline constexpr size_t SkillCount = std::size(Skills);

struct Rule {
    bool set;
    float side;
    float up;
};

// One optional rule per known skill, in Skills order
struct Table {
    Rule rules[SkillCount];
};

inline constexpr const char* DefaultToml =
    "# Ragdoll Launch: how bodies killed by each skill are thrown.\n"
    "# side = sideways push, up = upward push, both times D2R Ragdoll's own throw (1.0 = unchanged, 0 to 10).\n"
    "# Skills: apocalypse, meteor, corpse explosion, fissure, volcano, leap attack. Remove a line to leave a skill as it is.\n"
    "\n"
    "[launch]\n"
    "\"apocalypse\" = { side = 0.1, up = 3.0 }\n"
    "\"fissure\" = { side = 0.1, up = 3.0 }\n"
    "\"leap attack\" = { side = 0.1, up = 3.0 }\n"
    "\"meteor\" = { side = 0.5, up = 2.0 }\n"
    "\"volcano\" = { side = 0.5, up = 2.0 }\n"
    "\"corpse explosion\" = { side = 0.5, up = 2.0 }\n";

inline auto SkillIndex(const char* name) noexcept -> int {
    for (size_t i = 0; i < SkillCount; ++i) {
        if (std::strcmp(Skills[i].name, name) == 0) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

inline auto SkillOfMissile(int32_t missile) noexcept -> int {
    for (size_t i = 0; i < SkillCount; ++i) {
        for (size_t m = 0; m < Skills[i].missileCount; ++m) {
            if (Skills[i].missiles[m] == missile) {
                return static_cast<int>(i);
            }
        }
    }
    return -1;
}

// The rule for a kill by this missile, or null to leave the throw unchanged
inline auto Find(const Table& table, int32_t missile) noexcept -> const Rule* {
    const int skill = SkillOfMissile(missile);
    return skill >= 0 && table.rules[skill].set ? &table.rules[skill] : nullptr;
}

// D2R Ragdoll's per-frame skill dispatcher names a blast for some skills as they are cast. A null name is a Leap or
// Leap Attack landing. Returns the skill the blast belongs to, or -1.
inline auto SkillOfBlast(const char* name) noexcept -> int {
    if (name == nullptr) {
        return SkillIndex("leap attack");
    }
    if (std::strcmp(name, "apocalypse burning") == 0 || std::strcmp(name, "apocalypse") == 0) {
        return SkillIndex("apocalypse");
    }
    if (std::strcmp(name, "meteor") == 0 || std::strcmp(name, "corpse explosion") == 0) {
        return SkillIndex(name);
    }
    return -1;
}

// How long after a named blast a hero kill with no chosen missile still counts as that blast's skill
inline constexpr uint64_t BlastWindowMs = 600;
inline constexpr int32_t HeroKiller = 0;  // the kill record's killer type for a player

// The skill a kill belongs to: its missile's skill, or for a hero kill whose missile names no skill (often none was
// within D2R Ragdoll's 1.5 m), the skill of a blast at most BlastWindowMs old. -1: no skill.
inline auto SkillOfKill(int32_t missile, int32_t killerType, int blastSkill, uint64_t blastAgeMs) noexcept -> int {
    const int skill = SkillOfMissile(missile);
    if (skill >= 0) {
        return skill;
    }
    if (killerType == HeroKiller && blastSkill >= 0 && static_cast<size_t>(blastSkill) < SkillCount &&
        blastAgeMs <= BlastWindowMs) {
        return blastSkill;
    }
    return -1;
}

inline auto RuleOf(const Table& table, int skill) noexcept -> const Rule* {
    return skill >= 0 && static_cast<size_t>(skill) < SkillCount && table.rules[skill].set ? &table.rules[skill] : nullptr;
}

namespace detail {

inline auto SkipSpace(const char*& p, const char* end) noexcept -> void {
    while (p < end && (*p == ' ' || *p == '\t')) {
        ++p;
    }
}

inline auto Expect(const char*& p, const char* end, char c) noexcept -> bool {
    SkipSpace(p, end);
    if (p < end && *p == c) {
        ++p;
        return true;
    }
    return false;
}

// A quoted "name" or a bare key of letters, digits, '_' and '-'
inline auto Key(const char*& p, const char* end, char* out, size_t size) noexcept -> bool {
    SkipSpace(p, end);
    size_t n = 0;
    if (p < end && *p == '"') {
        ++p;
        while (p < end && *p != '"') {
            if (*p == '\\' || n + 1 >= size) {
                return false;
            }
            out[n++] = *p++;
        }
        if (p >= end) {
            return false;
        }
        ++p;
    } else {
        while (p < end && ((*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') || (*p >= '0' && *p <= '9') || *p == '_' ||
                           *p == '-')) {
            if (n + 1 >= size) {
                return false;
            }
            out[n++] = *p++;
        }
    }
    out[n] = '\0';
    return n > 0;
}

inline auto Number(const char*& p, const char* end, float& out) noexcept -> bool {
    SkipSpace(p, end);
    char text[32];
    size_t n = 0;
    while (p < end && n + 1 < sizeof(text) && ((*p >= '0' && *p <= '9') || *p == '.' || *p == '+' || *p == '-')) {
        text[n++] = *p++;
    }
    text[n] = '\0';
    if (n == 0) {
        return false;
    }
    char* stop = nullptr;
    const double value = std::strtod(text, &stop);
    if (stop != text + n || !(value >= 0.0 && value <= MaxMultiplier)) {
        return false;
    }
    out = static_cast<float>(value);
    return true;
}

// { side = <n>, up = <n> } in either order, both required
inline auto InlineTable(const char*& p, const char* end, float& side, float& up) noexcept -> bool {
    if (!Expect(p, end, '{')) {
        return false;
    }
    bool hasSide = false, hasUp = false;
    for (int field = 0; field < 2; ++field) {
        char key[8];
        if (field == 1 && !Expect(p, end, ',')) {
            return false;
        }
        if (!Key(p, end, key, sizeof(key)) || !Expect(p, end, '=')) {
            return false;
        }
        const bool isSide = std::strcmp(key, "side") == 0;
        if (!isSide && std::strcmp(key, "up") != 0) {
            return false;
        }
        bool& has = isSide ? hasSide : hasUp;
        if (has || !Number(p, end, isSide ? side : up)) {
            return false;
        }
        has = true;
    }
    return Expect(p, end, '}');
}

}  // namespace detail

// Parses the [launch] table. Any other line, table or skill name is an error: a present but invalid file is refused.
// On failure, error names the line and the table is left empty.
inline auto Parse(const char* text, Table& table, char* error, size_t errorSize) noexcept -> bool {
    table = Table {};
    bool sawLaunch = false, inLaunch = false;
    int line = 0;
    const char* p = text;
    auto fail = [&](const char* why) noexcept {
        std::snprintf(error, errorSize, "line %d: %s", line, why);
        table = Table {};
        return false;
    };
    if (std::strncmp(p, "\xEF\xBB\xBF", 3) == 0) {
        p += 3;  // a UTF-8 byte order mark
    }
    while (*p != '\0') {
        ++line;
        const char* end = p;
        while (*end != '\0' && *end != '\n') {
            ++end;
        }
        const char* next = *end == '\n' ? end + 1 : end;
        const char* stop = end;
        if (stop > p && stop[-1] == '\r') {
            --stop;
        }
        // Drop a trailing comment outside quotes
        bool quoted = false;
        for (const char* q = p; q < stop; ++q) {
            if (*q == '"') {
                quoted = !quoted;
            } else if (*q == '#' && !quoted) {
                stop = q;
                break;
            }
        }
        const char* c = p;
        detail::SkipSpace(c, stop);
        if (c == stop) {
            p = next;
            continue;
        }
        if (*c == '[') {
            ++c;
            char name[16];
            if (!detail::Key(c, stop, name, sizeof(name)) || !detail::Expect(c, stop, ']')) {
                return fail("a table header must be [launch]");
            }
            detail::SkipSpace(c, stop);
            if (c != stop || std::strcmp(name, "launch") != 0) {
                return fail("the only table is [launch]");
            }
            if (sawLaunch) {
                return fail("[launch] appears twice");
            }
            sawLaunch = inLaunch = true;
            p = next;
            continue;
        }
        if (!inLaunch) {
            return fail("a skill line must follow [launch]");
        }
        char name[MaxName];
        float side = 0.0f, up = 0.0f;
        if (!detail::Key(c, stop, name, sizeof(name)) || !detail::Expect(c, stop, '=') ||
            !detail::InlineTable(c, stop, side, up)) {
            return fail("expected \"skill\" = { side = <0 to 10>, up = <0 to 10> }");
        }
        detail::SkipSpace(c, stop);
        if (c != stop) {
            return fail("unexpected text after the skill's values");
        }
        const int skill = SkillIndex(name);
        if (skill < 0) {
            return fail("unknown skill (apocalypse, meteor, corpse explosion, fissure, volcano, leap attack)");
        }
        if (table.rules[skill].set) {
            return fail("this skill is listed twice");
        }
        table.rules[skill] = Rule {true, side, up};
        p = next;
    }
    return true;
}

}  // namespace ragdoll_launch
