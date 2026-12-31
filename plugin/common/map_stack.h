// The map stack rule's stat compare (#1326), with no engine types so tests/map_stack_check.cpp builds it on the host.
// `entries(unit, stat, out, max)` is UnitStatEntries; returns the first stat id that differs between a and b (the
// quantity, stat 70, is skipped before anything is read), or -1 when every other stat matches layer by layer.
#pragma once

#include <cstddef>
#include <cstdint>

namespace pd2::mapstack {

// UnitStatEntries (0x2f84b0 -> 0x2fa060 -> D2RCore+0x832940) writes 16 bytes per entry (movups copy, `add r8,0x10`):
// layer, stat, value, and a fourth dword nobody knows (so it is never compared or copied on purpose). A Slot3 dump of a
// map's stat 564 read 00000000 00000234 00000057. The toolkit's older 8-byte note ({u16 layer, u16 stat, i32}) is the
// original body, not D2RCore's.
struct Entry {
	int32_t layer, stat, value, unknown;
};
static_assert(sizeof(Entry) == 16);

template <class Unit, class Entries>
auto FirstDifference(Unit* a, Unit* b, int32_t statCount, int32_t quantityStat, Entries entries) noexcept -> int32_t {
	for (int32_t stat = 0; stat < statCount; ++stat) {
		if (stat == quantityStat) {
			continue;
		}
		Entry ea[64] {}, eb[64] {};
		const int32_t na = entries(a, static_cast<uint32_t>(stat), ea, 64);
		const int32_t nb = entries(b, static_cast<uint32_t>(stat), eb, 64);
		// A count past the buffer is clamped before it is read (the engine fills at most 64)
		const int32_t k = na > 64 ? 64 : na;
		if (na != nb) {
			return stat;
		}
		for (int32_t i = 0; i < k; ++i) {
			if (ea[i].layer != eb[i].layer || ea[i].stat != eb[i].stat || ea[i].value != eb[i].value) {
				return stat;
			}
		}
	}
	return -1;
}

// The non-quantity stats of one map, read off the source before they are written onto the split's new piece (two
// native-item callbacks, so the two units are never open at once). shortcut: 64 entries, a map has a handful.
struct Saved {
	Entry entry[64];
	int32_t count = 0;
};

template <class Unit, class Entries>
auto Collect(Unit* src, int32_t statCount, int32_t quantityStat, Entries entries, Saved& saved) noexcept -> void {
	saved.count = 0;
	for (int32_t stat = 0; stat < statCount; ++stat) {
		Entry e[64] {};
		int32_t n = stat == quantityStat ? 0 : entries(src, static_cast<uint32_t>(stat), e, 64);
		n = n > 64 ? 64 : n;
		for (int32_t i = 0; i < n && saved.count < 64; ++i) {
			saved.entry[saved.count++] = e[i];
		}
	}
}

// Whether two collected stat lists match entry by entry (layer, stat, value; the unknown dword is ignored)
inline auto SameStats(const Saved& a, const Saved& b) noexcept -> bool {
	if (a.count != b.count) {
		return false;
	}
	for (int32_t i = 0; i < a.count; ++i) {
		if (a.entry[i].layer != b.entry[i].layer || a.entry[i].stat != b.entry[i].stat || a.entry[i].value != b.entry[i].value) {
			return false;
		}
	}
	return true;
}

// The first stat that is not the Area Level or the forced event, or -1. Those two stack as before (#1326); any other, as an Orb
// of Fortification's, must not stack (#3902). Stacks made before that rule still hold them: see ToProperties.
inline auto FirstExtra(const Saved& saved, int32_t mapLevelStat, int32_t forceEventStat) noexcept -> int32_t {
	for (int32_t i = 0; i < saved.count; ++i) {
		if (saved.entry[i].stat != mapLevelStat && saved.entry[i].stat != forceEventStat) {
			return saved.entry[i].stat;
		}
	}
	return -1;
}

// Sets each saved (stat, layer) on dst; SetUnitStat adds to a stat the piece already has, so callers skip 564 (#1499, #1504)
template <class Unit, class SetStat>
auto Apply(Unit* dst, const Saved& saved, SetStat set) noexcept -> int32_t {
	for (int32_t i = 0; i < saved.count; ++i) {
		set(dst, saved.entry[i].stat, saved.entry[i].value, saved.entry[i].layer);
	}
	return saved.count;
}

// A stack's saved stats as the properties.txt rows that give them to a newly made map (BRODIABLO/Diablo#1971): a stat written
// with SetUnitStat reaches neither the item's stat list, which a map's use reads, nor its tooltip and save. The Area Level is
// in neither list: the made map has its own (#1504). `resolve(code)` is propids::Resolve, -1 for no such row; what has no row
// goes to `rest`, so a stat is in exactly one list and never written twice.
struct PieceProperties {
	struct Property {
		uint32_t id;
		int32_t value, param;
	} property[64];
	int32_t count = 0;
	Saved rest;
};
template <class Resolve>
auto ToProperties(const Saved& saved, int32_t mapLevelStat, Resolve resolve) noexcept -> PieceProperties {
	// The stats a stack a player made can hold: the forced event (its row's param is the layer) and an Orb of
	// Fortification's two, on stacks made before #3902
	static constexpr struct {
		int32_t stat;
		const char* code;
		bool layered;
	} Rows[] = {{553, "map-force-event-l", true}, {546, "map-glob-skirmish-mode", false}, {510, "map-play-velocitypercent", false}};
	PieceProperties out;
	for (int32_t i = 0; i < saved.count; ++i) {
		const Entry& e = saved.entry[i];
		if (e.stat == mapLevelStat) {
			continue;
		}
		int32_t id = -1;
		for (const auto& row : Rows) {
			if (row.stat == e.stat && (row.layered || e.layer == 0)) {
				id = resolve(row.code);
			}
		}
		if (id >= 0) {
			out.property[out.count++] = {static_cast<uint32_t>(id), e.value, e.layer};
		} else {
			out.rest.entry[out.rest.count++] = e;
		}
	}
	return out;
}

// The first entry's value, 0 for none: a forced event (stat 553) is one entry on layer 1
constexpr auto FirstValue(const Saved& saved) noexcept -> int32_t {
	return saved.count > 0 ? saved.entry[0].value : 0;
}

// Gives a split's new piece the source's saved stats (the forced event, 553), but only the ones it lacks: SetUnitStat adds to
// a value that is there, and D2RLoader 1.4.2's splitStack may copy 553 itself (BRODIABLO/Diablo#1709). `read(Saved&)` reads
// the same stats off the piece and `write(const Saved&)` sets some on it; false when either failed.
struct Restored {
	bool ok = false;
	int32_t before = 0, after = 0;  // the piece's FirstValue
};
template <class Read, class Write>
auto RestoreMissing(const Saved& source, Read read, Write write) noexcept -> Restored {
	Saved piece, missing;
	if (!read(piece)) {
		return {};
	}
	const int32_t before = FirstValue(piece);
	for (int32_t i = 0; i < source.count; ++i) {
		bool has = false;
		for (int32_t j = 0; j < piece.count && !has; ++j) {
			has = piece.entry[j].stat == source.entry[i].stat && piece.entry[j].layer == source.entry[i].layer;
		}
		if (!has) {
			missing.entry[missing.count++] = source.entry[i];
		}
	}
	if (missing.count > 0 && (!write(missing) || !read(piece))) {
		return {false, before, before};
	}
	return {true, before, FirstValue(piece)};
}

// A map's item code: m01..m40 of misc.txt (little-endian "m01 "). There is no m00 item (#1707)
constexpr auto IsMapCode(uint32_t code) noexcept -> bool {
	const auto ch = [code](int i) { return static_cast<char>((code >> (8 * i)) & 0xff); };
	if (ch(0) != 'm' || ch(1) < '0' || ch(1) > '9' || ch(2) < '0' || ch(2) > '9' || (ch(3) != ' ' && ch(3) != 0)) {
		return false;
	}
	const int n = (ch(1) - '0') * 10 + (ch(2) - '0');
	return n >= 1 && n <= 40;
}

}  // namespace pd2::mapstack
