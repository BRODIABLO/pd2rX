#pragma once
// Where filter files are found, and when an edited one is read again. From Pyre Loot Filter (see LICENSE).

#include "filter_schema.h"

namespace RuffLootFilter::Schema {

struct FileStamp {
    bool exists{};
    std::uintmax_t size{};
    std::filesystem::file_time_type modified{};
    constexpr bool operator==(const FileStamp&) const noexcept = default;
};

[[nodiscard]] inline FileStamp ReadFilterFileStamp(const std::filesystem::path& path) noexcept {
    if (path.empty()) return {};
    std::error_code ec;
    const auto status = std::filesystem::status(path, ec);
    if (ec || !std::filesystem::is_regular_file(status)) return {};
    const auto size = std::filesystem::file_size(path, ec);
    if (ec) return {};
    const auto modified = std::filesystem::last_write_time(path, ec);
    if (ec) return {};
    return {true, size, modified};
}

struct LiveReloadWatcher {
    FileStamp applied{};
    FileStamp candidate{};
    std::uint64_t changedAtMs{};
    bool pending{};

    constexpr void Resync(const FileStamp& current) noexcept {
        applied = current;
        candidate = current;
        changedAtMs = 0;
        pending = false;
    }

    [[nodiscard]] constexpr bool Observe(const FileStamp& current, std::uint64_t nowMs,
                                         std::uint64_t quietMs) noexcept {
        if (current == applied) {
            pending = false;
            return false;
        }
        if (!pending || current != candidate) {
            candidate = current;
            changedAtMs = nowMs;
            pending = true;
            return false;
        }
        if (nowMs < changedAtMs || nowMs - changedAtMs < quietMs) return false;
        applied = current;
        pending = false;
        return true;
    }
};

struct FilterPathInputs {
    std::filesystem::path modDirectory;
    std::filesystem::path modSupportDirectory;
    std::filesystem::path pluginConfigPath;
    std::filesystem::path scopeRootDirectory;
    std::filesystem::path gameDirectory;
    std::string activeMod;
};

[[nodiscard]] inline std::filesystem::path NormalizeDirectoryPath(
    const std::filesystem::path& p) {
    if (p.empty()) return {};
    auto norm = p.lexically_normal();
    if (norm.filename().empty() && norm.has_parent_path()) {
        norm = norm.parent_path();
    }
    return norm;
}

[[nodiscard]] inline std::filesystem::path InferGameDirectoryFromSubpath(
    const std::filesystem::path& start) {
    for (auto cur = NormalizeDirectoryPath(start); !cur.empty();) {
        const auto parent = cur.parent_path();
        if (parent.empty() || parent == cur) break;
        if (Tables::EqualsIgnoreCase(parent.filename().wstring(), L"mods")) {
            return NormalizeDirectoryPath(parent.parent_path());
        }
        if (Tables::EqualsIgnoreCase(cur.filename().wstring(), L"d2rloader") &&
            !Tables::EqualsIgnoreCase(parent.parent_path().filename().wstring(), L"mods")) {
            return NormalizeDirectoryPath(parent);
        }
        cur = parent;
    }
    return {};
}

[[nodiscard]] inline std::filesystem::path InferGameDirectory(const FilterPathInputs& in) {
    if (!in.gameDirectory.empty()) {
        return NormalizeDirectoryPath(in.gameDirectory);
    }
    for (const auto* candidate : {&in.modDirectory, &in.modSupportDirectory,
                                  &in.scopeRootDirectory, &in.pluginConfigPath}) {
        const auto inferred = InferGameDirectoryFromSubpath(*candidate);
        if (!inferred.empty()) return inferred;
    }
    return {};
}

[[nodiscard]] inline std::filesystem::path ResolveActiveModRoot(const FilterPathInputs& in) {
    if (!in.modDirectory.empty()) {
        auto d = NormalizeDirectoryPath(in.modDirectory);
        if (Tables::EqualsIgnoreCase(d.extension().wstring(), L".mpq")) {
            d = NormalizeDirectoryPath(d.parent_path());
        }
        if (!d.empty()) return d;
    }
    if (!in.modSupportDirectory.empty()) {
        auto d = NormalizeDirectoryPath(in.modSupportDirectory);
        if (Tables::EqualsIgnoreCase(d.filename().wstring(), L"d2rloader")) {
            d = NormalizeDirectoryPath(d.parent_path());
        }
        if (!d.empty()) return d;
    }
    if (!in.activeMod.empty()) {
        const auto gameDir = InferGameDirectory(in);
        if (!gameDir.empty()) {
            return NormalizeDirectoryPath(gameDir / L"mods" / std::filesystem::path(in.activeMod));
        }
    }
    for (const auto* candidate : {&in.scopeRootDirectory, &in.pluginConfigPath}) {
        for (auto cur = NormalizeDirectoryPath(*candidate); !cur.empty();) {
            const auto parent = cur.parent_path();
            if (parent.empty() || parent == cur) break;
            if (Tables::EqualsIgnoreCase(parent.filename().wstring(), L"mods")) {
                return cur;
            }
            cur = parent;
        }
    }
    return {};
}

[[nodiscard]] inline std::vector<std::filesystem::path> BuildFilterDirectoryCandidates(
    const FilterPathInputs& in) {
    std::vector<std::filesystem::path> out;
    const auto addUnique = [&](const std::filesystem::path& raw) {
        if (raw.empty()) return;
        const auto norm = NormalizeDirectoryPath(raw);
        if (norm.empty()) return;
        const auto normW = norm.wstring();
        for (const auto& existing : out) {
            if (Tables::EqualsIgnoreCase(existing.wstring(), normW)) return;
        }
        out.push_back(norm);
    };

    // 1. Active mod's d2rloader/config/filter/
    if (!in.modSupportDirectory.empty()) {
        addUnique(NormalizeDirectoryPath(in.modSupportDirectory) / L"config" / L"filter");
    }
    const auto modRoot = ResolveActiveModRoot(in);
    if (!modRoot.empty()) {
        addUnique(modRoot / L"d2rloader" / L"config" / L"filter");
    }

    // 2. Plugin's own scope config/filter/
    if (!in.pluginConfigPath.empty()) {
        addUnique(in.pluginConfigPath.parent_path() / L"filter");
    }
    if (!in.scopeRootDirectory.empty()) {
        addUnique(NormalizeDirectoryPath(in.scopeRootDirectory) / L"config" / L"filter");
    }

    // 3. Global <GameDir>/d2rloader/config/filter/
    const auto gameDir = InferGameDirectory(in);
    if (!gameDir.empty()) {
        addUnique(gameDir / L"d2rloader" / L"config" / L"filter");
    }

    return out;
}

inline void EnsureFilterDirectoriesExist(const FilterPathInputs& in) noexcept {
    try {
        for (const auto& filterDir : BuildFilterDirectoryCandidates(in)) {
            const auto parentConfigDir = filterDir.parent_path();
            if (parentConfigDir.empty()) continue;
            std::error_code ec;
            if (std::filesystem::is_directory(parentConfigDir, ec) && !ec) {
                std::filesystem::create_directories(filterDir, ec);
            }
        }
    } catch (...) {
    }
}

struct FilterProfileDescriptor {
    std::filesystem::path path;
    std::string displayName;
    std::string shortPath;
    bool isGlobalScope{};
    bool isLegacySingleFile{};
};

[[nodiscard]] inline bool PathEquivalent(const std::filesystem::path& a,
                                         const std::filesystem::path& b) noexcept {
    if (a.empty() || b.empty()) return false;
    return Tables::EqualsIgnoreCase(a.lexically_normal().wstring(),
                                    b.lexically_normal().wstring());
}

[[nodiscard]] inline std::string SanitizeDisplayAscii(std::string_view raw,
                                                      std::size_t maxLen = 48U) {
    std::string out;
    out.reserve(std::min(raw.size(), maxLen));
    for (const unsigned char ch : raw) {
        if (ch >= 0x20U && ch <= 0x7EU) {
            out.push_back(static_cast<char>(ch));
            if (out.size() >= maxLen) break;
        }
    }
    while (!out.empty() && out.front() == ' ') out.erase(out.begin());
    while (!out.empty() && out.back() == ' ') out.pop_back();
    return out;
}

// Scans a JSON prefix (up to 4 KiB) for a top-level `"name": "..."` property at object depth 1.
[[nodiscard]] inline bool TryExtractTopLevelJsonNamePrefix(std::string_view text,
                                                           std::string& outName) noexcept {
    outName.clear();
    std::size_t i = 0;
    if (text.size() >= 3 &&
        static_cast<unsigned char>(text[0]) == 0xEFU &&
        static_cast<unsigned char>(text[1]) == 0xBBU &&
        static_cast<unsigned char>(text[2]) == 0xBFU) {
        i = 3;
    }

    const auto skipWsAndComments = [&]() noexcept {
        while (i < text.size()) {
            const char c = text[i];
            if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
                ++i;
            } else if (c == '/' && i + 1 < text.size() && text[i + 1] == '/') {
                i += 2;
                while (i < text.size() && text[i] != '\n') ++i;
            } else if (c == '/' && i + 1 < text.size() && text[i + 1] == '*') {
                i += 2;
                while (i + 1 < text.size() && !(text[i] == '*' && text[i + 1] == '/')) ++i;
                if (i + 1 < text.size()) i += 2;
                else i = text.size();
            } else {
                break;
            }
        }
    };

    const auto parseStringLiteral = [&](std::string& decoded) noexcept -> bool {
        decoded.clear();
        if (i >= text.size() || text[i] != '"') return false;
        const std::size_t startQuote = i;
        ++i;
        while (i < text.size()) {
            const char c = text[i++];
            if (c == '\\') {
                if (i >= text.size()) return false;
                ++i;
            } else if (c == '"') {
                Json::Value strVal;
                if (Json::Parse(text.substr(startQuote, i - startQuote), strVal) &&
                    strVal.is_string()) {
                    decoded = strVal.as_string();
                    return true;
                }
                return false;
            }
        }
        return false;
    };

    skipWsAndComments();
    if (i >= text.size() || text[i] != '{') return false;
    int depth = 0;
    bool expectingKey = false;
    while (i < text.size()) {
        skipWsAndComments();
        if (i >= text.size()) break;
        const char c = text[i];
        if (c == '{') {
            ++depth;
            expectingKey = (depth == 1);
            ++i;
        } else if (c == '}') {
            --depth;
            expectingKey = false;
            ++i;
            if (depth <= 0) break;
        } else if (c == '[') {
            ++depth;
            expectingKey = false;
            ++i;
        } else if (c == ']') {
            --depth;
            expectingKey = false;
            ++i;
        } else if (c == ',') {
            expectingKey = (depth == 1);
            ++i;
        } else if (c == '"') {
            std::string str;
            if (!parseStringLiteral(str)) return false;
            if (depth == 1 && expectingKey) {
                expectingKey = false;
                skipWsAndComments();
                if (i < text.size() && text[i] == ':') {
                    ++i;
                    skipWsAndComments();
                    if (str == "name") {
                        std::string valStr;
                        if (i < text.size() && text[i] == '"' && parseStringLiteral(valStr)) {
                            outName = SanitizeDisplayAscii(valStr);
                            return true;
                        }
                        return false;
                    }
                }
            }
        } else {
            expectingKey = false;
            ++i;
        }
    }
    return false;
}

[[nodiscard]] inline std::wstring NormalizePathCacheKey(const std::filesystem::path& path) {
    std::wstring key = path.lexically_normal().wstring();
    for (auto& ch : key) {
        if (ch >= L'A' && ch <= L'Z') {
            ch = static_cast<wchar_t>(ch - L'A' + L'a');
        } else if (ch == L'\\') {
            ch = L'/';
        }
    }
    return key;
}

[[nodiscard]] inline std::string PeekFilterJsonDisplayName(
    const std::filesystem::path& path,
    const FileStamp& precomputedStamp = {}) noexcept {
    try {
        const FileStamp stamp =
            precomputedStamp.exists ? precomputedStamp : ReadFilterFileStamp(path);
        if (!stamp.exists || stamp.size == 0 || stamp.size > MaximumFilterFileBytes) {
            return {};
        }

        struct CachedDisplayName {
            FileStamp stamp{};
            std::string displayName{};
        };
        static std::mutex s_cacheMutex;
        static std::unordered_map<std::wstring, CachedDisplayName> s_cache;

        const std::wstring cacheKey = NormalizePathCacheKey(path);
        {
            std::lock_guard lock(s_cacheMutex);
            const auto it = s_cache.find(cacheKey);
            if (it != s_cache.end() &&
                it->second.stamp.exists &&
                it->second.stamp.size == stamp.size &&
                it->second.stamp.modified == stamp.modified) {
                return it->second.displayName;
            }
        }

        std::ifstream f(path, std::ios::binary);
        if (!f) return {};

        // Scan only the first 4 KiB for a top-level "name" string; fall back to full parse
        // only when "name" was not found in the prefix and the file is larger than 4 KiB.
        constexpr std::size_t kPrefixBytes = 4096U;
        const std::size_t prefixLen = static_cast<std::size_t>(
            std::min<std::uintmax_t>(stamp.size, kPrefixBytes));
        std::string buf(prefixLen, '\0');
        f.read(buf.data(), static_cast<std::streamsize>(prefixLen));
        const auto got = static_cast<std::size_t>(f.gcount());
        if (got == 0) return {};
        buf.resize(got);

        std::string extracted;
        if (!TryExtractTopLevelJsonNamePrefix(buf, extracted)) {
            if (stamp.size > kPrefixBytes) {
                const auto fullLen = static_cast<std::size_t>(stamp.size);
                buf.resize(fullLen, '\0');
                f.read(buf.data() + got, static_cast<std::streamsize>(fullLen - got));
                const auto extra = static_cast<std::size_t>(f.gcount());
                buf.resize(got + extra);
            }
            Json::Value val;
            if (Json::Parse(buf, val) && val.is_object() && val.contains("name") &&
                val["name"].is_string()) {
                extracted = SanitizeDisplayAscii(val["name"].as_string());
            }
        }

        {
            std::lock_guard lock(s_cacheMutex);
            s_cache[cacheKey] = CachedDisplayName{
                .stamp = stamp,
                .displayName = extracted,
            };
        }
        return extracted;
    } catch (...) {
    }
    return {};
}

[[nodiscard]] inline std::string FormatFilterShortPath(const std::filesystem::path& path,
                                                       const FilterPathInputs& in) {
    try {
        const auto gameDir = InferGameDirectory(in);
        if (!gameDir.empty()) {
            std::error_code ec;
            const auto rel = std::filesystem::proximate(path, gameDir, ec);
            if (!ec && !rel.empty()) {
                auto s = rel.generic_string();
                if (!s.starts_with("..")) return s;
            }
        }
        return path.filename().generic_string();
    } catch (...) {
        return {};
    }
}

[[nodiscard]] inline std::vector<FilterProfileDescriptor> DiscoverFilterProfiles(
    const FilterPathInputs& in) {
    std::vector<FilterProfileDescriptor> out;
    const auto gameDir = InferGameDirectory(in);
    const auto globalLoaderDir =
        gameDir.empty() ? std::filesystem::path{} : NormalizeDirectoryPath(gameDir / L"d2rloader");

    const auto isUnderGlobal = [&](const std::filesystem::path& p) {
        if (globalLoaderDir.empty()) return false;
        const auto pw = p.lexically_normal().wstring();
        const auto gw = globalLoaderDir.wstring();
        return pw.size() > gw.size() &&
               Tables::EqualsIgnoreCase(std::wstring_view(pw).substr(0, gw.size()), gw);
    };

    const auto addFile = [&](const std::filesystem::path& rawPath, bool isLegacySingle) {
        if (rawPath.empty()) return;
        const FileStamp stamp = ReadFilterFileStamp(rawPath);
        if (!stamp.exists) return;
        const auto norm = rawPath.lexically_normal();
        const auto normW = norm.wstring();
        const bool globalScope = isUnderGlobal(norm);
        for (const auto& existing : out) {
            if (Tables::EqualsIgnoreCase(existing.path.wstring(), normW)) return;
            // If a legacy single-file filter.json has the exact same filename and byte size as an
            // already-discovered config/filter/filter.json in the same scope, skip the redundant copy.
            if (isLegacySingle && !existing.isLegacySingleFile &&
                existing.isGlobalScope == globalScope &&
                Tables::EqualsIgnoreCase(existing.path.filename().wstring(),
                                         norm.filename().wstring())) {
                std::error_code szEc1;
                const auto sz1 = std::filesystem::file_size(existing.path, szEc1);
                if (!szEc1 && sz1 == stamp.size) {
                    return;
                }
            }
        }
        std::string label = PeekFilterJsonDisplayName(norm, stamp);
        if (label.empty()) {
            label = SanitizeDisplayAscii(norm.stem().string(), 24);
        } else {
            label = SanitizeDisplayAscii(label, 24);
        }
        if (label.empty()) {
            label = "filter";
        }
        out.push_back(FilterProfileDescriptor{
            .path = norm,
            .displayName = std::move(label),
            .shortPath = FormatFilterShortPath(norm, in),
            .isGlobalScope = globalScope,
            .isLegacySingleFile = isLegacySingle,
        });
    };

    // 1. Scan dedicated config/filter/*.json folders (Mod first, then Global)
    for (const auto& dir : BuildFilterDirectoryCandidates(in)) {
        std::error_code ec;
        if (!std::filesystem::is_directory(dir, ec) || ec) continue;
        std::vector<std::filesystem::path> dirJsonFiles;
        for (const auto& entry : std::filesystem::directory_iterator(dir, ec)) {
            if (ec) break;
            std::error_code fEc;
            if (!entry.is_regular_file(fEc) || fEc) continue;
            const auto& p = entry.path();
            if (Tables::EqualsIgnoreCase(p.extension().wstring(), L".json")) {
                dirJsonFiles.push_back(p);
            }
        }
        std::sort(dirJsonFiles.begin(), dirJsonFiles.end(),
                  [](const std::filesystem::path& a, const std::filesystem::path& b) {
                      return a.filename().wstring() < b.filename().wstring();
                  });
        for (const auto& f : dirJsonFiles) {
            addFile(f, false);
        }
    }

    // 2. Scan backwards-compatible config/filter.json locations (Mod, PluginScope, Global)
    if (!in.modSupportDirectory.empty()) {
        addFile(NormalizeDirectoryPath(in.modSupportDirectory) / L"config" / L"filter.json", true);
    }
    const auto modRoot = ResolveActiveModRoot(in);
    if (!modRoot.empty()) {
        addFile(modRoot / L"d2rloader" / L"config" / L"filter.json", true);
    }
    if (!in.pluginConfigPath.empty()) {
        addFile(in.pluginConfigPath.parent_path() / L"filter.json", true);
    }
    if (!in.scopeRootDirectory.empty()) {
        addFile(NormalizeDirectoryPath(in.scopeRootDirectory) / L"config" / L"filter.json", true);
    }
    if (!gameDir.empty()) {
        addFile(gameDir / L"d2rloader" / L"config" / L"filter.json", true);
    }

    // 3. Misplaced user fallback: d2rloader/plugins/filter.json
    if (!modRoot.empty()) {
        addFile(modRoot / L"d2rloader" / L"plugins" / L"filter.json", true);
    }
    if (!gameDir.empty()) {
        addFile(gameDir / L"d2rloader" / L"plugins" / L"filter.json", true);
    }

    // Disambiguate duplicate display names in a single non-repeating pass
    std::vector<bool> visited(out.size(), false);
    for (std::size_t i = 0; i < out.size(); ++i) {
        if (visited[i]) continue;
        std::vector<std::size_t> group = {i};
        for (std::size_t j = i + 1; j < out.size(); ++j) {
            if (!visited[j] && out[j].displayName == out[i].displayName) {
                group.push_back(j);
            }
        }
        for (const auto idx : group) {
            visited[idx] = true;
        }
        if (group.size() <= 1) continue;

        bool hasModNonLegacy = false;
        bool hasGlobalNonLegacy = false;
        std::size_t modCount = 0;
        std::size_t globalCount = 0;
        for (const auto idx : group) {
            if (out[idx].isGlobalScope) {
                ++globalCount;
                if (!out[idx].isLegacySingleFile) hasGlobalNonLegacy = true;
            } else {
                ++modCount;
                if (!out[idx].isLegacySingleFile) hasModNonLegacy = true;
            }
        }

        for (const auto idx : group) {
            auto& d = out[idx];
            if (d.isLegacySingleFile &&
                ((d.isGlobalScope && hasGlobalNonLegacy) || (!d.isGlobalScope && hasModNonLegacy))) {
                d.displayName += d.isGlobalScope ? " (Global Legacy)" : " (Legacy)";
            } else if (d.isGlobalScope) {
                if (globalCount > 1 && !hasGlobalNonLegacy) {
                    d.displayName += " (Global " + SanitizeDisplayAscii(d.path.stem().string(), 12) + ")";
                } else {
                    d.displayName += " (Global)";
                }
            } else if (modCount > 1 && (!hasModNonLegacy || !d.isLegacySingleFile)) {
                // Two non-legacy Mod files share the same JSON "name" field
                const auto stem = SanitizeDisplayAscii(d.path.stem().string(), 14);
                if (!stem.empty() && stem != d.displayName) {
                    d.displayName += " (" + stem + ")";
                }
            }
        }
    }

    return out;
}

[[nodiscard]] inline std::vector<std::filesystem::path> BuildFilterJsonCandidates(
    const FilterPathInputs& in,
    const std::vector<FilterProfileDescriptor>* prediscoveredProfiles = nullptr) {
    std::vector<FilterProfileDescriptor> localDiscovered;
    if (!prediscoveredProfiles) {
        localDiscovered = DiscoverFilterProfiles(in);
        prediscoveredProfiles = &localDiscovered;
    }

    std::vector<std::filesystem::path> out;
    const auto addUnique = [&](const std::filesystem::path& raw) {
        if (raw.empty()) return;
        const auto norm = raw.lexically_normal();
        const auto normW = norm.wstring();
        for (const auto& existing : out) {
            if (Tables::EqualsIgnoreCase(existing.wstring(), normW)) return;
        }
        out.push_back(norm);
    };

    // 0. Any existing .json files in dedicated config/filter/ directories
    for (const auto& prof : *prediscoveredProfiles) {
        if (!prof.isLegacySingleFile) {
            addUnique(prof.path);
        }
    }

    // 1. Active mod's d2rloader/config/filter.json
    if (!in.modSupportDirectory.empty()) {
        addUnique(NormalizeDirectoryPath(in.modSupportDirectory) / L"config" / L"filter.json");
    }
    const auto modRoot = ResolveActiveModRoot(in);
    if (!modRoot.empty()) {
        addUnique(modRoot / L"d2rloader" / L"config" / L"filter.json");
    }

    // 2. Plugin's own scope config/filter.json
    if (!in.pluginConfigPath.empty()) {
        addUnique(in.pluginConfigPath.parent_path() / L"filter.json");
    }
    if (!in.scopeRootDirectory.empty()) {
        addUnique(NormalizeDirectoryPath(in.scopeRootDirectory) / L"config" / L"filter.json");
    }

    // 3. Global <GameDir>/d2rloader/config/filter.json
    const auto gameDir = InferGameDirectory(in);
    if (!gameDir.empty()) {
        addUnique(gameDir / L"d2rloader" / L"config" / L"filter.json");
    }

    // 4. Any remaining discovered profiles (including misplaced plugins/filter.json)
    for (const auto& prof : *prediscoveredProfiles) {
        addUnique(prof.path);
    }

    return out;
}

[[nodiscard]] inline std::filesystem::path ResolveConfiguredProfilePath(
    std::string_view selectedFilter,
    const std::vector<FilterProfileDescriptor>& discoveredProfiles) {
    if (selectedFilter.empty()) return {};
    for (const auto& prof : discoveredProfiles) {
        if (prof.shortPath == selectedFilter ||
            prof.path.filename().generic_string() == selectedFilter ||
            prof.path.generic_string() == selectedFilter) {
            return prof.path;
        }
    }
    const auto selectedFilename =
        std::filesystem::path(selectedFilter).filename().wstring();
    if (!selectedFilename.empty() &&
        std::filesystem::path(selectedFilter).filename().generic_string() != selectedFilter) {
        for (const auto& prof : discoveredProfiles) {
            if (Tables::EqualsIgnoreCase(prof.path.filename().wstring(),
                                         selectedFilename)) {
                return prof.path;
            }
        }
    }
    return {};
}

[[nodiscard]] inline std::vector<std::filesystem::path> OrderFilterCandidatesForLoad(
    const std::vector<std::filesystem::path>& candidates,
    const std::filesystem::path& preferredPath = {}) {
    std::vector<std::filesystem::path> ordered;
    ordered.reserve(candidates.size());

    const auto normPref = preferredPath.empty() ? std::wstring{} : preferredPath.lexically_normal().wstring();
    if (!normPref.empty()) {
        for (const auto& c : candidates) {
            if (Tables::EqualsIgnoreCase(c.wstring(), normPref) && ReadFilterFileStamp(c).exists) {
                ordered.push_back(c);
                break;
            }
        }
    }

    struct ExistingCandidate {
        std::filesystem::path path;
        FileStamp stamp;
        std::size_t priorityIndex{};
    };
    std::vector<ExistingCandidate> existing;
    std::vector<std::filesystem::path> missing;
    for (std::size_t i = 0; i < candidates.size(); ++i) {
        const auto& c = candidates[i];
        if (!normPref.empty() && !ordered.empty() &&
            Tables::EqualsIgnoreCase(c.wstring(), normPref)) {
            continue;
        }
        const auto stamp = ReadFilterFileStamp(c);
        if (stamp.exists) {
            existing.push_back({c, stamp, i});
        } else {
            missing.push_back(c);
        }
    }

    // When filter.json exists in both Mod and Global folders, prefer the more recently
    // modified file; break ties using the original candidate priority (Mod before Global).
    std::stable_sort(existing.begin(), existing.end(),
                     [](const ExistingCandidate& a, const ExistingCandidate& b) {
                         if (a.stamp.modified != b.stamp.modified) {
                             return a.stamp.modified > b.stamp.modified;
                         }
                         return a.priorityIndex < b.priorityIndex;
                     });

    for (auto& e : existing) ordered.push_back(std::move(e.path));
    for (auto& m : missing) ordered.push_back(std::move(m));
    return ordered;
}

// Determines which filter candidate(s) a reload should attempt.
// When a specific profile is requested (`preferredPath`), configured (`selectedFilter`),
// or already active (`lastSelectedProfilePath` / `activeFilterPath`), only that single
// profile is returned so a syntax error in the active filter preserves previous rules
// and surfaces the error instead of silently swapping to another candidate file.
// Falling back across all discovered candidates occurs only when no profile is selected yet.
[[nodiscard]] inline std::vector<std::filesystem::path> SelectReloadTargetCandidates(
    const FilterPathInputs& in,
    const std::vector<FilterProfileDescriptor>& discoveredProfiles,
    std::string_view selectedFilter,
    const std::filesystem::path& lastSelectedProfilePath,
    const std::filesystem::path& activeFilterPath,
    const std::filesystem::path& preferredPath = {}) {
    if (!preferredPath.empty()) {
        return {preferredPath.lexically_normal()};
    }
    if (const auto configured = ResolveConfiguredProfilePath(selectedFilter, discoveredProfiles);
        !configured.empty()) {
        return {configured.lexically_normal()};
    }
    if (!lastSelectedProfilePath.empty()) {
        return {lastSelectedProfilePath.lexically_normal()};
    }
    if (!activeFilterPath.empty()) {
        return {activeFilterPath.lexically_normal()};
    }
    return OrderFilterCandidatesForLoad(BuildFilterJsonCandidates(in, &discoveredProfiles));
}

} // namespace RuffLootFilter::Schema
