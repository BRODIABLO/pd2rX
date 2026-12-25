// core-ui: set one key of one table in a player's TOML text without losing anything of it (BRODIABLO/Diablo#1470): comments, order,
// line endings, a UTF-8 BOM and unknown keys stay. No engine types, so it builds on the host.
#pragma once

#include <cstddef>
#include <string>
#include <vector>

namespace pd2::toml_edit {

struct Line {
	std::string text;  // without its '\n' (a '\r' stays, so a CRLF file round-trips)
	std::string table;  // the table a key line is in, or the one a header opens; dotted, without quotes or blanks
	std::string path;  // the full dotted path of a live `key =` line, else empty
	bool header = false;
	bool inValue = false;  // continues a value that runs over several lines
};

inline auto SkipBlank(const std::string& s, size_t i) noexcept -> size_t {
	while (i < s.size() && (s[i] == ' ' || s[i] == '\t')) {
		++i;
	}
	return i;
}

// A dotted TOML key from `i` ("a . 'b'.c" is a.b.c); empty when there is none. `i` ends past it and its blanks.
inline auto DottedKey(const std::string& s, size_t& i) -> std::string {
	std::string out;
	for (;;) {
		i = SkipBlank(s, i);
		std::string part;
		if (i < s.size() && (s[i] == '"' || s[i] == '\'')) {
			const size_t end = s.find(s[i], i + 1);
			if (end == std::string::npos) {
				return {};
			}
			part = s.substr(i + 1, end - i - 1);
			i = end + 1;
		} else {
			while (i < s.size() && (std::string("_-").find(s[i]) != std::string::npos || (s[i] >= '0' && s[i] <= '9') ||
			                        (s[i] >= 'a' && s[i] <= 'z') || (s[i] >= 'A' && s[i] <= 'Z'))) {
				part += s[i++];
			}
			if (part.empty()) {
				return {};
			}
		}
		out += part;
		i = SkipBlank(s, i);
		if (i >= s.size() || s[i] != '.') {
			return out;
		}
		out += '.';
		++i;
	}
}

// Adds the brackets a value leaves open from `i` to `depth`; the position of its trailing comment, or npos
inline auto Brackets(const std::string& s, size_t i, int& depth) noexcept -> size_t {
	for (char quote = '\0'; i < s.size(); ++i) {
		const char c = s[i];
		if (quote != '\0') {
			if (c == '\\' && quote == '"') {
				++i;
			} else if (c == quote) {
				quote = '\0';
			}
		} else if (c == '"' || c == '\'') {
			quote = c;
		} else if (c == '#') {
			return i;
		} else if (c == '[' || c == '{') {
			++depth;
		} else if (c == ']' || c == '}') {
			--depth;
		}
	}
	return std::string::npos;
}

inline auto Parse(const std::string& text) -> std::vector<Line> {
	std::vector<Line> lines;
	std::string table;
	int depth = 0;  // inside a value that runs over several lines
	for (size_t at = 0; at < text.size();) {
		const size_t nl = text.find('\n', at);
		Line line {.text = text.substr(at, nl == std::string::npos ? std::string::npos : nl - at), .table = table, .path = {}};
		at = nl == std::string::npos ? text.size() : nl + 1;
		size_t i = SkipBlank(line.text, 0);
		if (depth > 0) {
			line.inValue = true;
			Brackets(line.text, i, depth);
		} else if (i < line.text.size() && line.text[i] == '[') {
			i += line.text.compare(i, 2, "[[") == 0 ? 2 : 1;
			table = line.table = DottedKey(line.text, i);
			line.header = true;
		} else if (const std::string key = DottedKey(line.text, i); !key.empty() && i < line.text.size() && line.text[i] == '=') {
			line.path = table.empty() ? key : table + "." + key;
			Brackets(line.text, i + 1, depth);
		}
		lines.push_back(std::move(line));
	}
	return lines;
}

inline auto WithoutBom(const std::string& text) -> std::string {
	return text.compare(0, 3, "\xEF\xBB\xBF") == 0 ? text.substr(3) : text;
}

// Whether a live line of `text` sets `section`.`key`, or sets the whole table with one value (an inline table)
inline auto IsSet(const std::string& text, const std::string& section, const std::string& key) -> bool {
	const std::string full = section + "." + key;
	for (const Line& line : Parse(WithoutBom(text))) {
		if (!line.path.empty() && (line.path == full || full.compare(0, line.path.size() + 1, line.path + ".") == 0)) {
			return true;
		}
	}
	return false;
}

// `text` with `key = value` (a TOML literal) live in `[section]`: a live key line there gets the value and keeps its trailing
// comment, else the line goes after the first commented `# key = ...` line there (which stays), else under the header, else the
// section is appended. The result ends in a newline. Empty when the text is to be fixed by hand: the table or the key is written
// another way (a spaced or quoted header, dotted keys, an inline table, a multi-line string, a key with a backslash), where a new line could make the
// file invalid TOML.
inline auto WithKey(const std::string& whole, const std::string& section, const std::string& key, const std::string& value) -> std::string {
	const std::string text = WithoutBom(whole);
	if (text.find("\"\"\"") != std::string::npos || text.find("'''") != std::string::npos) {
		return {};
	}
	std::vector<Line> lines = Parse(text);
	const std::string full = section + "." + key, plain = "[" + section + "]";
	size_t header = SIZE_MAX, liveAt = SIZE_MAX, commentedAt = SIZE_MAX;
	bool inSection = false, otherForm = false;
	for (size_t i = 0; i < lines.size(); ++i) {
		const Line& line = lines[i];
		const size_t first = SkipBlank(line.text, 0);
		// an escaped key is not decoded here, so it could be the very key to add
		if (line.table.find('\\') != std::string::npos || line.path.find('\\') != std::string::npos) {
			return {};
		}
		if (line.header) {
			inSection = line.table == section && line.text.compare(first, plain.size(), plain) == 0;
			header = inSection && header == SIZE_MAX ? i : header;
			otherForm = otherForm || (line.table == section && !inSection);
			continue;
		}
		if (!line.path.empty()) {
			if (line.path == full) {
				if (!inSection) {
					return {};
				}
				liveAt = i;
			} else if (full.compare(0, line.path.size() + 1, line.path + ".") == 0) {
				return {};
			}
			otherForm = otherForm || (!inSection && line.path.compare(0, section.size() + 1, section + ".") == 0);
		} else if (inSection && !line.inValue && commentedAt == SIZE_MAX && first < line.text.size() && line.text[first] == '#') {
			size_t i2 = first;
			while (i2 < line.text.size() && (line.text[i2] == '#' || line.text[i2] == ' ' || line.text[i2] == '\t')) {
				++i2;
			}
			if (DottedKey(line.text, i2) == key && i2 < line.text.size() && line.text[i2] == '=') {
				commentedAt = i;
			}
		}
	}
	if (header == SIZE_MAX && otherForm) {
		return {};
	}
	const auto crOf = [&](size_t i) -> std::string { return !lines[i].text.empty() && lines[i].text.back() == '\r' ? "\r" : ""; };
	const std::string live = key + " = " + value;
	if (liveAt != SIZE_MAX) {
		int depth = 0;
		const size_t comment = Brackets(lines[liveAt].text, lines[liveAt].text.find('=') + 1, depth);
		if (depth != 0) {
			return {};
		}
		std::string tail = comment == std::string::npos ? crOf(liveAt) : " " + lines[liveAt].text.substr(comment);
		lines[liveAt].text = live + tail;
	} else if (header != SIZE_MAX) {
		const size_t after = commentedAt != SIZE_MAX ? commentedAt : header;
		lines.insert(lines.begin() + static_cast<std::ptrdiff_t>(after) + 1, Line {.text = live + crOf(after), .table = section, .path = full});
	} else {
		const std::string cr = text.find("\r\n") != std::string::npos ? "\r" : "";
		if (!lines.empty()) {
			lines.push_back({.text = cr, .table = {}, .path = {}});
		}
		lines.push_back({.text = plain + cr, .table = section, .path = {}, .header = true});
		lines.push_back({.text = live + cr, .table = section, .path = full});
	}
	std::string out = text.size() != whole.size() ? "\xEF\xBB\xBF" : "";
	for (const Line& line : lines) {
		out += line.text + "\n";
	}
	return out;
}

}  // namespace pd2::toml_edit
