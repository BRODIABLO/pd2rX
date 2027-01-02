#pragma once
// A player's changes to the seven strictness levels (BRODIABLO/Diablo#2095). The category data
// (loot-filter-categories.json) names the groups; the changes file (loot-filter-changes.json) says which group or item
// has another level or look. Each change becomes a rule ahead of the profile's own rules, which stay as they are.

#include "filter_schema.h"
#include "utf8_path.h"

#include <windows.h>

#include <algorithm>
#include <array>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace RuffLootFilter::Changes {

inline constexpr char DataFile[] = "loot-filter-categories.json";
inline constexpr char ChangesFile[] = "loot-filter-changes.json";
inline constexpr std::size_t Strictness = 7;
inline constexpr std::string_view Levels[] = {"chase", "high", "notable", "good", "show", "hide"};

// --- JSON text ---------------------------------------------------------------------------------

inline void DumpString(std::string_view text, std::string& out) {
    out += '"';
    for (const char c : text) {
        if (c == '"' || c == '\\') {
            out += '\\';
            out += c;
        } else if (static_cast<unsigned char>(c) < 0x20) {
            char code[8]{};
            std::snprintf(code, sizeof(code), "\\u%04x", static_cast<unsigned>(c));
            out += code;
        } else {
            out += c;
        }
    }
    out += '"';
}

inline void Dump(const Json::Value& v, std::string& out) {
    if (v.is_object()) {
        out += '{';
        for (const auto& [key, value] : v.objectValues) {
            if (out.back() != '{') out += ',';
            DumpString(key, out);
            out += ':';
            Dump(value, out);
        }
        out += '}';
    } else if (v.is_array()) {
        out += '[';
        for (const auto& value : v.arrayValues) {
            if (out.back() != '[') out += ',';
            Dump(value, out);
        }
        out += ']';
    } else if (v.is_string()) {
        DumpString(v.as_string(), out);
    } else if (v.is_boolean()) {
        out += v.as_bool() ? "true" : "false";
    } else if (v.is_number_unsigned()) {
        out += std::to_string(v.as_uint64());
    } else if (v.is_number_integer()) {
        out += std::to_string(v.as_int64());
    } else if (v.is_number()) {
        char number[32]{};
        std::snprintf(number, sizeof(number), "%.9g", v.as_double());
        out += number;
    } else {
        out += "null";
    }
}

[[nodiscard]] inline std::string Dump(const Json::Value& v) {
    std::string out;
    Dump(v, out);
    return out;
}

// --- The category data -------------------------------------------------------------------------

struct Group {
    std::string id;
    std::string name;
    std::size_t category{};
    Json::Value conditions;
    std::vector<std::string> items;
    std::array<std::string, Strictness> levels;
};

struct Category {
    std::string id;
    std::string name;
    Json::Value looks;  // level -> the look fields of a rule
};

struct Catalog {
    std::vector<std::string> profiles;  // the shipped profile of each strictness, loosest first
    std::vector<Category> categories;
    std::vector<Group> groups;  // in priority order: an item belongs to the first group whose conditions match it
    std::vector<Json::Value> kept;  // items no change touches: quest items
    std::array<std::uint64_t, Strictness> goldMin{};  // the smallest pile of gold each profile shows

    // The strictness of a shipped profile, or -1: a player's own filter is used exactly as it is.
    [[nodiscard]] int StrictnessOf(std::string_view fileName) const noexcept {
        for (std::size_t i = 0; i < profiles.size(); ++i) {
            if (profiles[i] == fileName) return static_cast<int>(i);
        }
        return -1;
    }
    [[nodiscard]] const Group* Find(std::string_view id) const noexcept {
        for (const auto& group : groups) {
            if (group.id == id) return &group;
        }
        return nullptr;
    }
};

[[nodiscard]] inline bool ParseCatalog(const std::string& text, Catalog& out, std::string& error) {
    out = {};
    Json::Value data;
    std::size_t line{};
    if (!Json::Parse(text, data, &line, &error)) {
        error += " (line " + std::to_string(line) + ")";
        return false;
    }
    error = "not loot filter category data";
    if (data["version"].as_int64() != 1 || data["profiles"].size() != Strictness || data["goldMin"].size() != Strictness)
        return false;
    for (std::size_t i = 0; i < Strictness; ++i) out.goldMin[i] = data["goldMin"][i].as_uint64();
    for (const auto& name : data["profiles"].arrayValues) out.profiles.push_back(name.as_string());
    out.kept = data["kept"].arrayValues;
    for (const auto& category : data["categories"].arrayValues) {
        out.categories.push_back({category["id"].as_string(), category["name"].as_string(), category["looks"]});
        for (const auto& group : category["groups"].arrayValues) {
            Group g{group["id"].as_string(), group["name"].as_string(), out.categories.size() - 1, group["conditions"], {}, {}};
            if (g.id.empty() || !g.conditions.is_object() || group["levels"].size() != Strictness) return false;
            for (const auto& item : group["items"].arrayValues) g.items.push_back(item.as_string());
            for (std::size_t i = 0; i < Strictness; ++i) g.levels[i] = group["levels"][i].as_string();
            out.groups.push_back(std::move(g));
        }
    }
    if (out.groups.empty()) return false;
    error.clear();
    return true;
}

// --- A player's changes ------------------------------------------------------------------------

struct Entry {
    std::string level;  // empty: the strictness decides
    Json::Value look;   // null, or the look fields that differ
    [[nodiscard]] bool Empty() const noexcept { return level.empty() && look.empty(); }
};

struct Changes {
    std::map<std::string, Entry> groups;  // by group id
    std::map<std::string, Entry> items;   // by "group id/item code"

    [[nodiscard]] bool Empty() const noexcept { return groups.empty() && items.empty(); }
    [[nodiscard]] static std::string Key(std::string_view group, std::string_view code) {
        return std::string(group) + "/" + std::string(code);
    }
    // An entry that changes nothing is a reset.
    static void Put(std::map<std::string, Entry>& map, const std::string& key, Entry entry) {
        if (entry.Empty()) map.erase(key);
        else map[key] = std::move(entry);
    }
    void SetGroup(const std::string& group, Entry entry) { Put(groups, group, std::move(entry)); }
    void SetItem(const std::string& group, const std::string& code, Entry entry) { Put(items, Key(group, code), std::move(entry)); }
    void ResetItem(const std::string& group, const std::string& code) { items.erase(Key(group, code)); }
    // The group's own change and its items' changes.
    void ResetGroup(const std::string& group) {
        groups.erase(group);
        const auto prefix = group + "/";
        std::erase_if(items, [&](const auto& item) { return item.first.starts_with(prefix); });
    }
    void ResetAll() {
        groups.clear();
        items.clear();
    }
};

[[nodiscard]] inline bool ParseEntries(const Json::Value& value, std::map<std::string, Entry>& out, std::string& error) {
    if (value.is_null()) return true;
    error = "\"groups\" and \"items\" must be objects of changes";
    if (!value.is_object()) return false;
    for (const auto& [key, change] : value.objectValues) {
        error = "the change of \"" + key + "\" is not valid";
        if (!change.is_object()) return false;
        Entry entry;
        for (const auto& [field, v] : change.objectValues) {
            if (field == "level") {
                if (!v.is_string() || std::find(std::begin(Levels), std::end(Levels), v.as_string()) == std::end(Levels)) return false;
                entry.level = v.as_string();
            } else if (field == "look") {
                if (!v.is_object()) return false;
                for (const auto& [part, ignored] : v.objectValues) {
                    if (part != "tooltip" && part != "dropSound" && part != "minimapIcon" && part != "lightBeam" && part != "lightGlow")
                        return false;
                }
                entry.look = v;
            } else {
                return false;
            }
        }
        Changes::Put(out, key, std::move(entry));
    }
    return true;
}

[[nodiscard]] inline bool ParseChanges(const std::string& text, Changes& out, std::string& error) {
    out = {};
    Json::Value file;
    std::size_t line{};
    if (!Json::Parse(text, file, &line, &error)) {
        error += " (line " + std::to_string(line) + ")";
        return false;
    }
    error = "\"version\": 1 is missing";
    if (!file.is_object() || file["version"].as_int64() != 1) return false;
    if (!ParseEntries(file["groups"], out.groups, error) || !ParseEntries(file["items"], out.items, error)) {
        out = {};
        return false;
    }
    error.clear();
    return true;
}

[[nodiscard]] inline std::string Serialize(const Changes& changes) {
    const auto entries = [](const std::map<std::string, Entry>& map, std::string& out) {
        out += '{';
        for (const auto& [key, entry] : map) {
            out += out.back() == '{' ? "\n    " : ",\n    ";
            DumpString(key, out);
            out += ": {";
            if (!entry.level.empty()) {
                out += "\"level\": ";
                DumpString(entry.level, out);
            }
            if (!entry.look.empty()) {
                if (!entry.level.empty()) out += ", ";
                out += "\"look\": " + Dump(entry.look);
            }
            out += '}';
        }
        out += map.empty() ? "}" : "\n  }";
    };
    std::string out = "{\n  \"version\": 1,\n  \"groups\": ";
    entries(changes.groups, out);
    out += ",\n  \"items\": ";
    entries(changes.items, out);
    out += "\n}\n";
    return out;
}

// --- Files -------------------------------------------------------------------------------------

[[nodiscard]] inline bool ReadText(const std::filesystem::path& file, std::string& out) {
    std::error_code ec;
    const auto size = std::filesystem::file_size(file, ec);
    std::ifstream in(file, std::ios::binary);
    if (ec || size > Schema::MaximumFilterFileBytes || !in) return false;
    out.assign(static_cast<std::size_t>(size), '\0');
    return size == 0 || static_cast<bool>(in.read(out.data(), static_cast<std::streamsize>(size)));
}

// Writes a second file, then puts it in place of the first in one step: an interrupted save leaves the previous file.
[[nodiscard]] inline bool Save(const std::filesystem::path& file, const Changes& changes, std::string& error) {
    const auto text = Serialize(changes);
    auto next = file;
    next += L".tmp";
    const HANDLE out = CreateFileW(next.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (out == INVALID_HANDLE_VALUE) {
        error = "cannot create the new file, error " + std::to_string(GetLastError());
        return false;
    }
    DWORD written = 0;
    const bool wrote = WriteFile(out, text.data(), static_cast<DWORD>(text.size()), &written, nullptr) &&
                       written == text.size() && FlushFileBuffers(out);
    CloseHandle(out);
    if (wrote && MoveFileExW(next.c_str(), file.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return true;
    error = "cannot write the file, error " + std::to_string(GetLastError());
    DeleteFileW(next.c_str());
    return false;
}

// Renames a damaged file to a name no file has. Returns the new name, or an empty path when it stays where it is.
[[nodiscard]] inline std::filesystem::path SetAside(const std::filesystem::path& file) {
    for (int n = 1; n <= 100; ++n) {
        auto aside = file;
        aside.replace_extension(n == 1 ? std::wstring(L".damaged.json") : L".damaged-" + std::to_wstring(n) + L".json");
        if (MoveFileExW(file.c_str(), aside.c_str(), 0)) return aside;
        if (GetLastError() != ERROR_ALREADY_EXISTS && GetLastError() != ERROR_FILE_EXISTS) break;
    }
    return {};
}

// --- Rules -------------------------------------------------------------------------------------

enum class Applied : std::uint8_t { Ok, BadData, BadChanges };

// An object's fields, with those of `over` in place of its own.
inline void Merge(Json::Value& look, const Json::Value& over) {
    look.kind = Json::Kind::Object;
    for (const auto& [key, value] : over.objectValues) {
        const auto found = std::find_if(look.objectValues.begin(), look.objectValues.end(),
                                        [&](const auto& field) { return field.first == key; });
        if (found == look.objectValues.end()) look.objectValues.emplace_back(key, value);
        else found->second = value;
    }
}

// Lays one look over another. A look object (tooltip, minimapIcon, lightBeam, lightGlow) is merged field by field, so a
// change that names one field keeps the others. Anything else, null included, takes the place of what was there.
inline void MergeLook(Json::Value& look, const Json::Value& over) {
    look.kind = Json::Kind::Object;
    for (const auto& [key, value] : over.objectValues) {
        const auto found = std::find_if(look.objectValues.begin(), look.objectValues.end(),
                                        [&](const auto& field) { return field.first == key; });
        if (found == look.objectValues.end()) look.objectValues.emplace_back(key, value);
        else if (found->second.is_object() && value.is_object()) Merge(found->second, value);
        else found->second = value;
    }
}

// The rule of one change. `parts` are the looks laid over the level's look, the strongest last.
[[nodiscard]] inline std::string RuleText(const Catalog& catalog, const Group& group, const std::string& conditions,
                                          const std::string& level, std::initializer_list<const Json::Value*> parts) {
    if (level == "hide") return "{\"hide\":{\"conditions\":" + conditions + "}}";
    Json::Value look;
    MergeLook(look, catalog.categories[group.category].looks[level]);
    for (const auto* part : parts) MergeLook(look, *part);
    // A change may name only some keys of a look object. What the level does not complete is left out, not refused: the
    // same changes file has to load at every strictness.
    std::erase_if(look.objectValues, [](const auto& field) {
        const auto& [part, value] = field;
        if (!value.is_object()) return false;
        if (part == "tooltip") return value.empty();
        if (part == "lightGlow") return !value.contains("enabled");
        return part == "minimapIcon" &&
               !(value.contains("shape") && value.contains("borderColor") && value.contains("fillColor"));
    });
    const auto fields = Dump(look);
    return "{\"show\":{\"conditions\":" + conditions + (look.empty() ? "" : "," + fields.substr(1, fields.size() - 2)) + "}}";
}

// A rule's "code" array holds at most this many.
inline constexpr std::size_t MaximumCodes = 64;

// The group's conditions, or one item's: as several texts when the group names more codes than one rule takes.
// A gold pile smaller than `minimum` does not match.
[[nodiscard]] inline std::vector<std::string> ConditionsTexts(const Group& group, const std::string& code,
                                                              std::uint64_t minimum = 0) {
    auto conditions = group.conditions;
    if (minimum > 0) {
        Json::Value from;
        from.kind = Json::Kind::Object;
        std::string error;
        std::size_t line{};
        if (Json::Parse("{\"quantity\":{\"gte\":" + std::to_string(minimum) + "}}", from, &line, &error)) Merge(conditions, from);
    }
    if (!code.empty()) {
        Json::Value item;
        item.kind = Json::Kind::String;
        item.stringValue = code;
        Json::Value over;
        over.kind = Json::Kind::Object;
        over.objectValues.emplace_back("code", item);
        Merge(conditions, over);
    }
    const auto& codes = conditions["code"];
    if (!codes.is_array() || codes.size() <= MaximumCodes) return {Dump(conditions)};
    const auto all = codes.arrayValues;
    std::vector<std::string> out;
    for (std::size_t from = 0; from < all.size(); from += MaximumCodes) {
        Json::Value part;
        part.kind = Json::Kind::Array;
        part.arrayValues.assign(all.begin() + from, all.begin() + std::min(from + MaximumCodes, all.size()));
        Json::Value over;
        over.kind = Json::Kind::Object;
        over.objectValues.emplace_back("code", std::move(part));
        Merge(conditions, over);
        out.push_back(Dump(conditions));
    }
    return out;
}

// Puts the rules of the changes ahead of the table's own: single items first, then groups. A change of looks alone
// adds no rule where the strictness hides the group, so that the profile still decides what is shown. An entry for a
// group or an item the data does not have is skipped with a warning. Without changes the table stays as it is.
[[nodiscard]] inline Applied Apply(Schema::FilterRuleTable& table, const Catalog& catalog, const Changes& changes,
                                   int strictness, const std::filesystem::path& profile, const std::filesystem::path& modRoot,
                                   const Schema::LogFn& warn, std::string& error) {
    if (changes.Empty() || strictness < 0 || static_cast<std::size_t>(strictness) >= Strictness) return Applied::Ok;
    std::vector<std::string> rules;
    std::vector<std::size_t> owners;  // the group of each rule

    // The rules of one entry. `level` is what the player set, or empty; `listed` is then the strictness's own level.
    const auto add = [&](std::size_t g, const std::string& code, const std::string& level,
                         std::initializer_list<const Json::Value*> parts) {
        const auto& group = catalog.groups[g];
        const auto& listed = group.levels[static_cast<std::size_t>(strictness)];
        if (level.empty() && listed == "hide") return;
        const auto& used = level.empty() ? listed : level;
        const bool gold = group.items.size() == 1 && group.items.front() == "gld";
        const auto minimum = gold && used != "hide" ? catalog.goldMin[static_cast<std::size_t>(strictness)] : 0;
        for (const auto& conditions : ConditionsTexts(group, code, minimum)) {
            rules.push_back(RuleText(catalog, group, conditions, used, parts));
            owners.push_back(g);
        }
    };

    const auto index = [&](std::string_view id) {
        const auto* group = catalog.Find(id);
        return group ? static_cast<std::size_t>(group - catalog.groups.data()) : catalog.groups.size();
    };
    for (const auto& [key, entry] : changes.items) {
        const auto slash = key.find('/');
        const auto g = index(std::string_view(key).substr(0, slash));
        const auto code = slash == key.npos ? std::string{} : key.substr(slash + 1);
        if (g == catalog.groups.size() ||
            std::find(catalog.groups[g].items.begin(), catalog.groups[g].items.end(), code) == catalog.groups[g].items.end()) {
            if (warn) warn(("No such item in the category data, its change is skipped: " + key).c_str());
            continue;
        }
        const auto& group = catalog.groups[g];
        const auto parent = changes.groups.find(group.id);
        const Json::Value none;
        const auto& groupLook = parent == changes.groups.end() ? none : parent->second.look;
        const auto& level = !entry.level.empty() || parent == changes.groups.end() ? entry.level : parent->second.level;
        add(g, code, level, {&groupLook, &entry.look});
    }
    for (std::size_t g = 0; g < catalog.groups.size(); ++g) {
        const auto& group = catalog.groups[g];
        const auto found = changes.groups.find(group.id);
        if (found == changes.groups.end()) continue;
        add(g, {}, found->second.level, {&found->second.look});
    }
    for (const auto& [id, entry] : changes.groups) {
        if (!catalog.Find(id) && warn) warn(("No such group in the category data, its change is skipped: " + id).c_str());
    }
    if (rules.empty()) return Applied::Ok;

    const auto parse = [&](const std::vector<std::string>& texts) {
        std::string file = "{\"version\":3,\"rules\":[";
        for (const auto& text : texts) file += (file.back() == '[' ? "" : ",") + text;
        return Schema::ParseFilterRuleTable(file + "]}", profile, table.generation, warn, modRoot, &error);
    };
    // The conditions of every group up to the last changed one: a change leaves what an earlier group claims.
    std::vector<std::string> earlier;
    std::vector<std::size_t> before;  // how many of them come before group g
    const auto last = *std::max_element(owners.begin(), owners.end());
    for (const auto& kept : catalog.kept) earlier.push_back("{\"show\":{\"conditions\":" + Dump(kept) + "}}");
    for (std::size_t g = 0; g <= last; ++g) {
        before.push_back(earlier.size());
        if (g == last) break;
        for (const auto& conditions : ConditionsTexts(catalog.groups[g], {}))
            earlier.push_back("{\"show\":{\"conditions\":" + conditions + "}}");
    }
    const auto claimed = parse(earlier);
    if (!claimed) return Applied::BadData;
    const auto added = parse(rules);
    if (!added) return Applied::BadChanges;

    for (std::size_t i = 0; i < added->rules.size(); ++i) {
        auto& rule = added->rules[i];
        for (std::size_t k = 0; k < before[owners[i]]; ++k) rule.except.push_back(claimed->rules[k].conditions);
    }
    for (const auto* from : {added.get(), claimed.get()}) {
        table.usesQuantity |= from->usesQuantity;
        table.usesQuality |= from->usesQuality;
        table.usesItemLevel |= from->usesItemLevel;
        table.usesSockets |= from->usesSockets;
        table.usesEthereal |= from->usesEthereal;
        table.usesIdentified |= from->usesIdentified;
        table.usesSellPrice |= from->usesSellPrice;
        table.usesItemType |= from->usesItemType;
        table.usesStats |= from->usesStats;
        table.usesEnhancedStats |= from->usesEnhancedStats;
    }
    table.backgroundRules += added->backgroundRules;
    table.textColorRules += added->textColorRules;
    table.borderColorRules += added->borderColorRules;
    table.hiddenRules += added->hiddenRules;
    table.soundRules += added->soundRules;
    table.minimapIconRules += added->minimapIconRules;
    table.lightBeamRules += added->lightBeamRules;
    table.lightGlowRules += added->lightGlowRules;
    table.statRules += added->statRules;
    table.rules.insert(table.rules.begin(), std::make_move_iterator(added->rules.begin()),
                       std::make_move_iterator(added->rules.end()));
    return Applied::Ok;
}

} // namespace RuffLootFilter::Changes
