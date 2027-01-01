// Which unidentified unique or set drops announce themselves (BRODIABLO/Diablo#2052). Pure, so a host check runs it on
// the committed tables. A drop stays silent when its base would give the item away: the base can be two or more Grail
// items of the same quality and only the dropped one is still missing.
#pragma once

#include "catalogue_identity.h"

#include <cstdint>

namespace grail {

// The two cells of a uniqueitems or setitems row the rule reads. rarity 0 never drops at random.
struct BaseRow {
	uint32_t code;
	uint32_t rarity;
};

// category 0 is unique, 1 is set. rowOf(record) gives that table's row, found(identity) the player's Grail.
template <class RowOf, class Found>
bool announcesDrop(int category, int record, RowOf rowOf, Found found) {
	const int identity = catalogue_identity::discoveryKey(category, record);
	if (identity < 0 || found(identity)) return false;
	const uint32_t base = rowOf(record).code;
	int first = -1;
	bool several = false, own = false, otherMissing = false;
	for (const auto& entry : catalogue_identity::records(category)) {
		if (!entry.has(catalogue_identity::Discoverable) || !entry.has(catalogue_identity::Counted)) continue;
		const BaseRow row = rowOf(entry.record);
		if (row.code != base || !row.rarity) continue;
		if (first < 0) first = entry.identity;
		else if (entry.identity != first) several = true;
		if (entry.identity == identity) own = true;
		else if (!found(entry.identity)) otherMissing = true;
	}
	return !(own && several && !otherMissing);
}

}  // namespace grail
