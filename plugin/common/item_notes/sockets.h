// core-ui: item notes: whether the cube upgrade of an uncorrupted item would let the + sockets corruption give more sockets.
#pragma once

#include "recipes.h"

#include <algorithm>
#include <climits>

namespace pd2rx::item_notes {

// The most sockets the game gives this base at this item level: its own gemsockets, its item type's limit for the level
// and its inventory size
inline auto MaxSockets(const Tables& tables, std::string_view code, int itemLevel) -> int {
	const auto base = tables.bases.find(code);
	if (base == tables.bases.end() || base->second.gemSockets <= 0) {
		return 0;
	}
	const auto type = tables.types.find(base->second.type);
	if (type == tables.types.end()) {
		return 0;
	}
	const ItemType& t = type->second;
	const int limit = itemLevel <= t.threshold[0] ? t.maxSockets[0] : itemLevel <= t.threshold[1] ? t.maxSockets[1] : t.maxSockets[2];
	return std::min({base->second.gemSockets, limit, base->second.width * base->second.height});
}

// The most the corruption's + sockets rows give an item of these types and this quality
inline auto CorruptionSockets(const Recipes& recipes, const Facts& facts) -> int {
	int most = 0;
	for (const SocketRow& row : recipes.corruptSockets) {
		if ((row.quality == 0 || row.quality == facts.quality) && (row.type == facts.code || facts.Is(row.type))) {
			most = std::max(most, row.most);
		}
	}
	return most;
}

// The base `code` upgrades to, or empty
inline auto UpgradedCode(const upgrade::Data& bases, std::string_view code, upgrade::Tier from, upgrade::Tier to) -> std::string {
	upgrade::Tier tier = upgrade::Tier::None;
	if (upgrade::Target(bases, code, &tier, to) == nullptr || tier != from) {
		return {};
	}
	const upgrade::Base& b = bases.bases.find(code)->second;
	return to == upgrade::Tier::Exceptional ? b.exceptional : b.elite;
}

// True when the item is uncorrupted, has no sockets, and an upgrade recipe that takes it raises the corruption's limit
inline auto UpgradeAddsSockets(const Tables& tables, const Recipes& recipes, const upgrade::Data& bases, const Facts& facts,
                               const Matcher& match) -> bool {
	if (facts.corruption != 0 || facts.sockets != 0) {
		return false;
	}
	const int corrupt = CorruptionSockets(recipes, facts);
	if (corrupt == 0) {
		return false;
	}
	const int now = std::min(corrupt, MaxSockets(tables, facts.code, facts.itemLevel));
	for (const Upgrade& u : recipes.upgrades) {
		const std::string next = UpgradedCode(bases, facts.code, u.from, u.to);
		if (!next.empty() && std::min(corrupt, MaxSockets(tables, next, facts.itemLevel)) > now && match(u.row)) {
			return true;
		}
	}
	return false;
}

}  // namespace pd2rx::item_notes
