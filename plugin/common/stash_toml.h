// The integer keys of a d2rloader.toml's `[d2rcore.stash]` section (add_shared_tabs #1808, set_materials_limit #1767), with no
// engine types so it builds on the host: read one line or a file's key, find a section header, and set a key (toml_edit.h).
#pragma once

#include "toml_edit.h"

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <utility>

namespace pd2::stash_toml {

// Where a line's key ends when it is `key`, bare or TOML-quoted ("key" or 'key', #2618), past leading blanks and followed by a blank
// or `=`; 0 for any other line
constexpr auto KeyEnd(const char* line, const char* key) noexcept -> size_t {
	size_t i = 0;
	while (line[i] == ' ' || line[i] == '\t') {
		++i;
	}
	const char quote = line[i] == '"' || line[i] == '\'' ? line[i++] : '\0';
	for (size_t k = 0; key[k] != '\0'; ++k) {
		if (line[i++] != key[k]) {
			return 0;
		}
	}
	if (quote != '\0' && line[i++] != quote) {
		return 0;
	}
	return line[i] == ' ' || line[i] == '\t' || line[i] == '=' ? i : 0;
}

// The value of a `<key> = N` line; -1 for any other line (a commented one included)
constexpr auto IntOf(const char* line, const char* key) noexcept -> int32_t {
	size_t i = KeyEnd(line, key);
	if (i == 0) {
		return -1;
	}
	while (line[i] == ' ' || line[i] == '\t' || line[i] == '=') {
		++i;
	}
	int32_t n = 0;
	bool any = false;
	for (; line[i] >= '0' && line[i] <= '9'; ++i) {
		n = n * 10 + (line[i] - '0');
		any = true;
	}
	return any ? n : -1;
}
static_assert(IntOf("add_shared_tabs = 15", "add_shared_tabs") == 15);
static_assert(IntOf("  add_shared_tabs=0 # none", "add_shared_tabs") == 0);
static_assert(IntOf("# add_shared_tabs = 15", "add_shared_tabs") == -1);
static_assert(IntOf("set_materials_limit = 99", "add_shared_tabs") == -1);
static_assert(IntOf("set_materials_limit = 255", "set_materials_limit") == 255);
static_assert(IntOf("\"add_shared_tabs\" = 19", "add_shared_tabs") == 19);
static_assert(IntOf("  'set_materials_limit'=255", "set_materials_limit") == 255);
static_assert(IntOf("\"add_shared_tabs' = 19", "add_shared_tabs") == -1);
static_assert(IntOf("add_shared_tabs2 = 19", "add_shared_tabs") == -1);

// 1 for the `[d2rcore.stash]` header, 0 for any other `[section]` header, -1 for any other line
constexpr auto SectionOf(const char* line) noexcept -> int32_t {
	constexpr char Name[] = "[d2rcore.stash]";
	size_t i = 0;
	while (line[i] == ' ' || line[i] == '\t') {
		++i;
	}
	if (line[i] != '[') {
		return -1;
	}
	for (const char c : Name) {
		if (c == '\0') {
			return 1;
		}
		if (line[i++] != c) {
			return 0;
		}
	}
	return 1;
}
static_assert(SectionOf("[d2rcore.stash]") == 1);
static_assert(SectionOf("  [d2rcore.stash] # x") == 1);
static_assert(SectionOf("[d2rcore.other]") == 0);
static_assert(SectionOf("add_shared_tabs = 3") == -1);

// A line that sets or (after a `#`) comments the key, bare or quoted, whatever its value (a string, a sign, hex: all of them are that key's line)
constexpr auto IsKeyLine(const char* line, const char* key) noexcept -> bool {
	return KeyEnd(line, key) != 0;
}

// `text` with `<key> = value` live in `[d2rcore.stash]`, as toml_edit::WithKey describes
inline auto WithStashKey(const std::string& whole, const char* key, int32_t value) -> std::string {
	return toml_edit::WithKey(whole, "d2rcore.stash", key, std::to_string(value));
}

inline auto WithExtraTabs(const std::string& whole, int32_t value) -> std::string {
	return WithStashKey(whole, "add_shared_tabs", value);
}

// The `key` of the `[d2rcore.stash]` section of `path`: -1 when the file has no live key, -2 when it cannot be read
inline auto ReadKey(const std::wstring& path, const char* key) noexcept -> int32_t {
	FILE* file = nullptr;
	if (_wfopen_s(&file, path.c_str(), L"rb") != 0 || file == nullptr) {
		return -2;
	}
	int32_t value = -1;
	bool inStash = false, first = true;
	char line[256];
	while (std::fgets(line, sizeof line, file) != nullptr) {
		const char* text = line;
		if (std::exchange(first, false) && std::strncmp(line, "\xEF\xBB\xBF", 3) == 0) {
			text += 3;  // a UTF-8 BOM
		}
		if (const int32_t section = SectionOf(text); section >= 0) {
			inStash = section == 1;
		} else if (const int32_t n = IntOf(text, key); inStash && n >= 0) {
			value = n;
		}
	}
	std::fclose(file);
	return value;
}

enum class Source { Mod, Game, None, Unreadable };

// The mod's value, else the game-wide one. `configPath` is a file in <game>/mods/<mod>/d2rloader/config/ (the plugin's config).
inline auto Resolve(const wchar_t* configPath, const char* key, int32_t* value) noexcept -> Source {
	std::wstring dir = configPath != nullptr ? configPath : L"";
	const size_t slash = dir.find_last_of(L"\\/");
	dir = slash == std::wstring::npos ? L"" : dir.substr(0, slash + 1);
	std::wstring game = dir;  // up four folders: <game>/
	for (int i = 0; i < 4 && !game.empty(); ++i) {
		game.pop_back();
		const size_t cut = game.find_last_of(L"\\/");
		game = cut == std::wstring::npos ? L"" : game.substr(0, cut + 1);
	}
	const int32_t mod = ReadKey(dir + L"d2rloader.toml", key);
	const int32_t all = mod >= 0 ? -1 : ReadKey(game + L"d2rloader/config/d2rloader.toml", key);
	*value = mod >= 0 ? mod : all >= 0 ? all : -1;
	if (mod >= 0) {
		return Source::Mod;
	}
	if (all >= 0) {
		return Source::Game;
	}
	return mod == -2 && all == -2 ? Source::Unreadable : Source::None;
}

}  // namespace pd2::stash_toml
