// Revives come back (BRODIABLO/Diablo#1115, after the Revive Overhaul, #849): the pure rules of keeping a character's
// revives when it leaves a game and raising them again on its next join. Host-checked by
// plugin/tests/revive_persist_check.cpp; the engine side (capture at leave, restore at join) is skill/revive_persist.cpp.
//
// Record: one small text file per character, read once on join and removed then. Its first line is the header, then
// one line per revive, "<monstats class id> <monster level>". Any line that does not parse, a value out of range, more
// lines than MaxKept, or a missing header makes the whole record damaged: it is ignored (and removed), never fatal.
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace pd2rx::revive::persist {

inline constexpr char Header[] = "pd2rx-revives 1";
inline constexpr size_t MaxKept = 32;                 // far over any petmax Revive reaches; a bigger file is damaged
inline constexpr int32_t MaxClassId = 0xffff, MaxLevel = 255;
inline constexpr size_t MaxRecordBytes = 1024;        // Header + 32 lines of at most 12 characters

struct Kept {
	int32_t classId = -1;
	int32_t level = 0;
};

constexpr auto ValidKept(const Kept& kept) noexcept -> bool {
	return kept.classId >= 0 && kept.classId <= MaxClassId && kept.level >= 1 && kept.level <= MaxLevel;
}

// D2R character names: 2 to 15 characters, letters, '-' and '_'. Anything else gets no record (no path is built from it).
inline auto ValidCharacterName(const char* name) noexcept -> bool {
	if (name == nullptr) {
		return false;
	}
	const size_t length = std::strlen(name);
	if (length < 2 || length > 15) {
		return false;
	}
	for (size_t i = 0; i < length; ++i) {
		const char c = name[i];
		if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '-' || c == '_')) {
			return false;
		}
	}
	return true;
}

// Writes the record; returns its length, or 0 when nothing valid is kept or the buffer is too small (no record then)
inline auto Serialize(const Kept* kept, size_t count, char* out, size_t size) noexcept -> size_t {
	if (out == nullptr || size == 0 || count == 0 || count > MaxKept) {
		return 0;
	}
	int n = std::snprintf(out, size, "%s\n", Header);
	if (n <= 0 || static_cast<size_t>(n) >= size) {
		return 0;
	}
	size_t used = static_cast<size_t>(n);
	size_t written = 0;
	for (size_t i = 0; i < count; ++i) {
		if (!ValidKept(kept[i])) {
			continue;
		}
		n = std::snprintf(out + used, size - used, "%d %d\n", kept[i].classId, kept[i].level);
		if (n <= 0 || static_cast<size_t>(n) >= size - used) {
			return 0;
		}
		used += static_cast<size_t>(n);
		++written;
	}
	return written != 0 ? used : 0;
}

namespace detail {
// A decimal without sign or leading zero, at most 5 digits; advances `at`
inline auto ReadNumber(const char*& at, const char* end, int32_t* value) noexcept -> bool {
	int32_t result = 0;
	int digits = 0;
	const char* start = at;
	while (at < end && *at >= '0' && *at <= '9') {
		if (++digits > 5) {
			return false;
		}
		result = result * 10 + (*at - '0');
		++at;
	}
	if (digits == 0 || (digits > 1 && *start == '0')) {
		return false;
	}
	*value = result;
	return true;
}
}  // namespace detail

// Parses a record into `out` (room for MaxKept). Returns the count, or 0 for a damaged or empty record.
inline auto Parse(const char* text, size_t length, Kept* out) noexcept -> size_t {
	const size_t header = sizeof(Header) - 1;
	if (text == nullptr || out == nullptr || length > MaxRecordBytes || length < header + 1 || std::memcmp(text, Header, header) != 0 ||
	    text[header] != '\n') {
		return 0;
	}
	const char* at = text + header + 1;
	const char* end = text + length;
	size_t count = 0;
	while (at < end) {
		Kept kept;
		if (count == MaxKept || !detail::ReadNumber(at, end, &kept.classId) || at >= end || *at++ != ' ' ||
		    !detail::ReadNumber(at, end, &kept.level) || at >= end || *at++ != '\n' || !ValidKept(kept)) {
			return 0;
		}
		out[count++] = kept;
	}
	return count;
}

// The record's file in the mod's save folder, beside the character's .d2s: "<name>.pd2rx-revives". False (no file) for a
// name ValidCharacterName refuses or a buffer too small.
inline constexpr char RecordSuffix[] = ".pd2rx-revives";

inline auto RecordFileName(const char* name, char* out, size_t size) noexcept -> bool {
	if (out == nullptr || size == 0 || !ValidCharacterName(name)) {
		return false;
	}
	const int n = std::snprintf(out, size, "%s%s", name, RecordSuffix);
	return n > 0 && static_cast<size_t>(n) < size;
}

// Capture: the overhaul's minion step stamps each revive with the game frame it last stepped. At leave a revive still
// counts as out when it stepped within StaleFrames of the newest step seen (a revive thinks every few frames; a paused
// game steps none and moves no frame). One that stopped stepping earlier died or was removed without a death event.
inline constexpr int32_t StaleFrames = 250;  // 10 seconds at 25 frames a second

constexpr auto StillOut(int32_t seenFrame, int32_t newestFrame) noexcept -> bool {
	return seenFrame <= newestFrame && newestFrame - seenFrame <= StaleFrames;
}

// Leaving kills the player's pets: D2R sends a death with no killer for each revive, after every revive's last step and
// before GameLeft (seen in game: all three revives "died" in the same millisecond as Save and Exit). A killerless death at
// or after the newest step is that teardown and the revive is still kept; a killerless death earlier (Revive's duration
// ran out while others still stepped) is not. A death with a killer drops the revive at once (diedFrame stays NotDead).
inline constexpr int32_t NotDead = -1;

// Revive's duration (skills.txt calc2 ln34: Param3 + Param4 per level, in frames) also ends in a killerless death. The
// first step is seen a few frames after the raise, so a death within ExpiryMargin frames of the lifetime is expiry.
inline constexpr int32_t ExpiryMargin = 25;

constexpr auto Expired(int32_t bornFrame, int32_t diedFrame, int32_t lifetime) noexcept -> bool {
	return lifetime > 0 && diedFrame - bornFrame >= lifetime - ExpiryMargin;
}

constexpr auto KeptAtLeave(int32_t seenFrame, int32_t diedFrame, int32_t newestFrame) noexcept -> bool;

// Drops the entries that can no longer be kept at leave (swap-remove), so dead or stale revives never fill the table.
template <typename Entry>
constexpr auto Prune(Entry* entries, size_t count, int32_t newestFrame) noexcept -> size_t {
	for (size_t i = 0; i < count;) {
		if (KeptAtLeave(entries[i].frame, entries[i].diedFrame, newestFrame)) {
			++i;
		} else {
			entries[i] = entries[--count];
		}
	}
	return count;
}

constexpr auto KeptAtLeave(int32_t seenFrame, int32_t diedFrame, int32_t newestFrame) noexcept -> bool {
	if (diedFrame != NotDead) {
		return diedFrame >= newestFrame && StillOut(seenFrame, newestFrame);
	}
	return StillOut(seenFrame, newestFrame);
}

// How many kept revives come back: Revive's pet cap less the revives the character already has, never below 0
constexpr auto RestoreCount(size_t kept, int32_t current, int32_t petMax) noexcept -> size_t {
	if (petMax <= 0 || current >= petMax) {
		return 0;
	}
	const auto room = static_cast<size_t>(petMax - (current > 0 ? current : 0));
	return kept < room ? kept : room;
}

}  // namespace pd2rx::revive::persist
