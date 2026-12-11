// Which save folder a Shared Waypoints ledger belongs to (BRODIABLO/Diablo#853), as the Suite's public plugin decides it
// (plugin.cpp resolveProfile, waypoint_profile.hpp resolveSaveFolder): the mod's modinfo.json `savepath` folder under
// Saved Games\Diablo II Resurrected\mods, the folder pd2rX's characters and player database use. Sharing stays off when
// the savepath is missing or not a plain folder name, or when a `-save...` argument on the command line or in
// d2rloader.toml's [d2rloader] launch_arguments could redirect the saves. Pure text helpers: the host check builds them.
#pragma once

#include <cstddef>
#include <cstring>
#include <cwchar>
#include <optional>
#include <string>
#include <string_view>

namespace pd2::waypoints {

// modinfo.json's savepath ("pd2rX/") as a single folder name ("pd2rX"); nullopt for an empty value, a path with more than
// one part, a name Windows would alter, or a reserved name.
inline auto SaveFolderName(std::string_view savepath) -> std::optional<std::string> {
	std::string name(savepath);
	if (!name.empty() && (name.back() == '/' || name.back() == '\\')) {
		name.pop_back();
	}
	if (name.empty() || name == "." || name == ".." || name.find_first_of("/\\:*?\"<>|") != std::string::npos ||
	    name.find('\0') != std::string::npos || name.back() == '.' || name.back() == ' ') {
		return std::nullopt;
	}
	for (const char c : name) {
		if (static_cast<unsigned char>(c) < 0x20) {
			return std::nullopt;
		}
	}
	return name;
}

// True when no argument starts with -save or /save (any case); `arguments` holds the arguments only, blank separated,
// double quotes grouping.
inline auto PermitsSaveArguments(std::wstring_view arguments) noexcept -> bool {
	size_t i = 0;
	while (i < arguments.size()) {
		while (i < arguments.size() && (arguments[i] == L' ' || arguments[i] == L'\t')) {
			++i;
		}
		std::wstring token;
		bool quoted = false;
		for (; i < arguments.size() && (quoted || (arguments[i] != L' ' && arguments[i] != L'\t')); ++i) {
			if (arguments[i] == L'"') {
				quoted = !quoted;
			} else {
				token.push_back(arguments[i]);
			}
		}
		if (token.size() >= 5 && (token[0] == L'-' || token[0] == L'/') && _wcsnicmp(token.c_str() + 1, L"save", 4) == 0) {
			return false;
		}
	}
	return true;
}

inline auto TrimBlanks(std::string_view text) noexcept -> std::string_view {
	while (!text.empty() && (text.front() == ' ' || text.front() == '\t')) {
		text.remove_prefix(1);
	}
	while (!text.empty() && (text.back() == '\r' || text.back() == ' ' || text.back() == '\t')) {
		text.remove_suffix(1);
	}
	return text;
}

// The value of `launch_arguments` in the [d2rloader] table of a d2rloader.toml text: "" when the key is missing, nullopt
// when the text cannot be read reliably (sharing then stays off rather than guess): a value that is not a one-line basic
// or literal string, a multi-line string anywhere, a quoted or malformed table header, a quoted key with an escape, or a
// root-level `d2rloader` dotted key or inline table.
inline auto ConfiguredLaunchArguments(std::string_view toml) -> std::optional<std::string> {
	constexpr std::string_view key = "launch_arguments";
	if (toml.find("\"\"\"") != std::string_view::npos || toml.find("'''") != std::string_view::npos) {
		return std::nullopt;  // a multi-line string could hide or fake a table header
	}
	bool atRoot = true;
	bool inLoader = false;
	size_t start = 0;
	while (start <= toml.size()) {
		size_t end = toml.find('\n', start);
		if (end == std::string_view::npos) {
			end = toml.size();
		}
		std::string_view line = TrimBlanks(toml.substr(start, end - start));
		start = end + 1;
		if (line.empty() || line.front() == '#') {
			continue;
		}
		if (line.front() == '[') {
			atRoot = false;
			const bool array = line.substr(0, 2) == "[[";
			const size_t close = line.find(array ? "]]" : "]");
			if (close == std::string_view::npos) {
				return std::nullopt;
			}
			const std::string_view name = TrimBlanks(line.substr(array ? 2 : 1, close - (array ? 2 : 1)));
			const std::string_view rest = TrimBlanks(line.substr(close + (array ? 2 : 1)));
			if (name.find_first_of("\"'") != std::string_view::npos || (!rest.empty() && rest.front() != '#')) {
				return std::nullopt;  // a quoted table name is not compared here
			}
			inLoader = !array && name == "d2rloader";
			continue;
		}
		const size_t equals = line.find('=');
		if (equals == std::string_view::npos) {
			continue;  // a continuation line of a multi-line array
		}
		std::string_view name = TrimBlanks(line.substr(0, equals));
		if (name.size() >= 2 && (name.front() == '"' || name.front() == '\'') && name.back() == name.front()) {
			if (name.find('\\') != std::string_view::npos) {
				return std::nullopt;  // escapes: not read here
			}
			name = name.substr(1, name.size() - 2);
		}
		if (atRoot) {
			const std::string_view root = name.substr(0, name.find_first_of(". \t"));
			if (TrimBlanks(root).find("d2rloader") != std::string_view::npos) {
				return std::nullopt;  // d2rloader.launch_arguments = ..., or d2rloader = { ... }
			}
			continue;
		}
		if (!inLoader || name != key) {
			continue;
		}
		line = TrimBlanks(line.substr(equals + 1));
		if (line.size() < 2 || (line.front() != '"' && line.front() != '\'')) {
			return std::nullopt;
		}
		const char quote = line.front();
		const size_t close = line.find(quote, 1);
		if (close == std::string_view::npos) {
			return std::nullopt;
		}
		const std::string_view value = line.substr(1, close - 1);
		if (quote == '"' && value.find('\\') != std::string_view::npos) {
			return std::nullopt;  // escapes: not read here
		}
		const std::string_view rest = TrimBlanks(line.substr(close + 1));
		if (!rest.empty() && rest.front() != '#') {
			return std::nullopt;
		}
		return std::string(value);
	}
	return std::string();
}

}  // namespace pd2::waypoints
