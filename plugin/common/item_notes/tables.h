// core-ui: item notes: what the notes read of pd2rX's own tables, as text at load, so they follow table changes.
#pragma once

#include "../corruption_lines.h"
#include "facts.h"

#include <algorithm>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace pd2rx::item_notes {

namespace lines = pd2::corruption_lines;

struct Base {
	std::string type, type2;
	int level = 0, magicLevel = 0, gemSockets = 0, width = 0, height = 0;
	int levelReq = 0;
};

struct ItemType {
	std::string name, equiv1, equiv2;
	int maxSockets[3] {}, threshold[2] {};
};

struct Tables {
	std::map<std::string, Base, std::less<>> bases;    // armor.txt, weapons.txt and misc.txt, by code
	std::map<std::string, ItemType, std::less<>> types;  // itemtypes.txt, by code
	std::map<std::string, std::string, std::less<>> names;  // item types' and items' table names, by code
	std::array<int, BlockClasses> blockFactor {};           // charstats.txt BlockFactor by class id
};

// A table cell's tokens: "weap,exc,uni" -> weap, exc, uni, quotes dropped
inline auto Tokens(std::string_view cell) -> std::vector<std::string_view> {
	std::vector<std::string_view> out;
	while (!cell.empty() && cell.front() == '"') {
		cell.remove_prefix(1);
	}
	while (!cell.empty() && cell.back() == '"') {
		cell.remove_suffix(1);
	}
	for (size_t at = 0; at <= cell.size();) {
		const size_t comma = cell.find(',', at);
		const std::string_view t = cell.substr(at, comma == std::string_view::npos ? std::string_view::npos : comma - at);
		if (!t.empty()) {
			out.push_back(t);
		}
		if (comma == std::string_view::npos) {
			break;
		}
		at = comma + 1;
	}
	return out;
}

// `code`'s item types with every type they are equivalent to
inline auto TypesOf(const Tables& tables, std::string_view code) -> std::set<std::string, std::less<>> {
	std::set<std::string, std::less<>> out;
	const auto base = tables.bases.find(code);
	if (base == tables.bases.end()) {
		return out;
	}
	std::vector<std::string> open = {base->second.type, base->second.type2};
	while (!open.empty()) {
		const std::string t = std::move(open.back());
		open.pop_back();
		if (t.empty() || !out.insert(t).second) {
			continue;
		}
		if (const auto it = tables.types.find(t); it != tables.types.end()) {
			open.push_back(it->second.equiv1);
			open.push_back(it->second.equiv2);
		}
	}
	return out;
}

inline auto ParseTables(std::string_view itemtypes, std::string_view armor, std::string_view weapons, std::string_view misc,
                        std::string_view charstats) -> Tables {
	Tables out;
	{
		const lines::Table t = lines::ParseTable(itemtypes);
		const int code = t.Column("Code"), name = t.Column("ItemType"), e1 = t.Column("Equiv1"), e2 = t.Column("Equiv2");
		const int s1 = t.Column("MaxSockets1"), t1 = t.Column("MaxSocketsLevelThreshold1"), s2 = t.Column("MaxSockets2"),
		          t2 = t.Column("MaxSocketsLevelThreshold2"), s3 = t.Column("MaxSockets3");
		for (const auto& row : t.rows) {
			const std::string c(lines::Table::Cell(row, code));
			if (c.empty()) {
				continue;
			}
			ItemType type {std::string(lines::Table::Cell(row, name)), std::string(lines::Table::Cell(row, e1)),
			               std::string(lines::Table::Cell(row, e2))};
			type.maxSockets[0] = lines::Number(lines::Table::Cell(row, s1));
			type.maxSockets[1] = lines::Number(lines::Table::Cell(row, s2));
			type.maxSockets[2] = lines::Number(lines::Table::Cell(row, s3));
			type.threshold[0] = lines::Number(lines::Table::Cell(row, t1));
			type.threshold[1] = lines::Number(lines::Table::Cell(row, t2));
			out.names.emplace(c, type.name);
			out.types.emplace(c, std::move(type));
		}
	}
	for (const std::string_view text : {armor, weapons, misc}) {
		const lines::Table t = lines::ParseTable(text);
		const int code = t.Column("code"), name = t.Column("name"), type = t.Column("type"), type2 = t.Column("type2"),
		          level = t.Column("level"), magic = t.Column("magic lvl"), sockets = t.Column("gemsockets"), width = t.Column("invwidth"), height = t.Column("invheight"),
		          required = t.Column("levelreq");
		for (const auto& row : t.rows) {
			const std::string c(lines::Table::Cell(row, code));
			if (c.empty()) {
				continue;
			}
			const auto number = [&](int column) { return lines::Number(lines::Table::Cell(row, column)); };
			out.names.emplace(c, std::string(lines::Table::Cell(row, name)));
			out.bases.emplace(c, Base {std::string(lines::Table::Cell(row, type)), std::string(lines::Table::Cell(row, type2)),
			                           number(level), number(magic), number(sockets), number(width),
			                           number(height), number(required)});
		}
	}
	{
		// charstats lists the classes in class id order; its "Expansion" separator is not a class
		const lines::Table t = lines::ParseTable(charstats);
		const int name = t.Column("class"), factor = t.Column("BlockFactor");
		size_t id = 0;
		for (const auto& row : t.rows) {
			if (lines::Table::Cell(row, name) != "Expansion" && id < out.blockFactor.size()) {
				out.blockFactor[id++] = lines::Number(lines::Table::Cell(row, factor));
			}
		}
	}
	return out;
}

}  // namespace pd2rx::item_notes
