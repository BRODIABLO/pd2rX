// Revives come back (BRODIABLO/Diablo#1115, after the Revive Overhaul, #849): the pure rules of keeping a character's
// revives when it leaves a game and raising them again on its next join. Host-checked by
// plugin/tests/revive_persist_check.cpp; the engine side (capture at leave, restore at join) is skill/revive_persist.cpp.
//
// Record: one small text file per character, read once on join and removed then. Its first line is the header, then
// one line per revive, "<monstats class id> <monster level>". Any line that does not parse, a value out of range, more
// lines than MaxKept, or a missing header makes the whole record damaged: it is ignored (and removed), never fatal.
//
// Elite revives (BRODIABLO/Diablo#1116): version 2 adds an optional elite part to a line,
// "<class> <level> e <type flags> <name seed> <superunique> <umods> <aura skill> <aura level>", umods dash-joined
// ("5-9-30", "0" for none). A version 1 record still loads (its lines have no elite part); a damaged elite part damages
// the record like any other line.
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace pd2rx::revive::persist {

inline constexpr char Header[] = "pd2rx-revives 2";
inline constexpr char HeaderV1[] = "pd2rx-revives 1";  // #1115's records: plain lines only
inline constexpr size_t MaxKept = 32;                 // far over any petmax Revive reaches; a bigger file is damaged
inline constexpr int32_t MaxClassId = 0xffff, MaxLevel = 255;
inline constexpr size_t MaxRecordBytes = 4096;        // Header + 32 lines of at most 100 characters

// The elite identity a revive keeps: monster data's type flags (+0x1a; superunique 2, champion 4, unique 8), name seed
// (+0x18), superunique row (+0x2a), umod list (+0x20, 0-terminated, at most 9), and for Aura Enchanted (umod 30) the
// aura it runs (its right skill) and that skill's level.
inline constexpr uint16_t EliteTypeMask = 0x000e;
inline constexpr size_t MaxUMods = 9;
inline constexpr uint8_t AuraEnchanted = 30;
inline constexpr int32_t MaxAuraSkill = 0xffff;

struct Elite {
	uint16_t typeFlags = 0;  // 0: not an elite
	uint16_t nameSeed = 0;
	uint16_t superUnique = 0;
	uint8_t umods[MaxUMods] {};
	int32_t auraSkill = 0;  // 0: no aura kept
	int32_t auraLevel = 0;
};

struct Kept {
	int32_t classId = -1;
	int32_t level = 0;
	Elite elite {};
};

constexpr auto IsElite(const Elite& elite) noexcept -> bool {
	return (elite.typeFlags & EliteTypeMask) != 0;
}

constexpr auto UModCount(const Elite& elite) noexcept -> size_t {
	size_t n = 0;
	while (n < MaxUMods && elite.umods[n] != 0) {
		++n;
	}
	return n;
}

constexpr auto HasUMod(const Elite& elite, uint8_t umod) noexcept -> bool {
	for (size_t i = 0; i < UModCount(elite); ++i) {
		if (elite.umods[i] == umod) {
			return true;
		}
	}
	return false;
}

// D2R's Revive appends umod 21 (killself) to the monster it raises, so a kept revive's list ends with it. The remake
// leaves that last 21 off: the Revive that raises the remade monster appends it again (live check r2: X-21 came back as
// X-21-21 when the remake kept it).
inline constexpr uint8_t ReviveUMod = 21;

constexpr auto RemadeUModCount(const Elite& elite) noexcept -> size_t {
	const size_t n = UModCount(elite);
	return n > 0 && elite.umods[n - 1] == ReviveUMod ? n - 1 : n;
}

// Not an elite: every elite field is 0. An elite: a type flag in EliteTypeMask, the umod list 0-terminated (nothing after
// the first 0), and an aura only with Aura Enchanted, with a level of 1 to MaxLevel.
constexpr auto ValidElite(const Elite& elite) noexcept -> bool {
	if (!IsElite(elite)) {
		if (elite.typeFlags != 0 || elite.nameSeed != 0 || elite.superUnique != 0 || elite.auraSkill != 0 || elite.auraLevel != 0) {
			return false;
		}
		for (uint8_t umod : elite.umods) {
			if (umod != 0) {
				return false;
			}
		}
		return true;
	}
	for (size_t i = UModCount(elite); i < MaxUMods; ++i) {
		if (elite.umods[i] != 0) {
			return false;
		}
	}
	if (elite.auraSkill == 0) {
		return elite.auraLevel == 0;
	}
	return elite.auraSkill > 0 && elite.auraSkill <= MaxAuraSkill && elite.auraLevel >= 1 && elite.auraLevel <= MaxLevel &&
	       HasUMod(elite, AuraEnchanted);
}

constexpr auto ValidKept(const Kept& kept) noexcept -> bool {
	return kept.classId >= 0 && kept.classId <= MaxClassId && kept.level >= 1 && kept.level <= MaxLevel && ValidElite(kept.elite);
}

// "5-9-30", or "0" with no umod; the log lines and the record write it the same way. Returns the length (0: no room).
inline auto FormatUMods(const Elite& elite, char* out, size_t size) noexcept -> size_t {
	if (out == nullptr || size == 0) {
		return 0;
	}
	const size_t count = UModCount(elite);
	int n = count == 0 ? std::snprintf(out, size, "0") : 0;
	size_t used = n > 0 ? static_cast<size_t>(n) : 0;
	for (size_t i = 0; i < count; ++i) {
		n = std::snprintf(out + used, size - used, i == 0 ? "%u" : "-%u", static_cast<unsigned>(elite.umods[i]));
		if (n <= 0 || static_cast<size_t>(n) >= size - used) {
			out[0] = '\0';
			return 0;
		}
		used += static_cast<size_t>(n);
	}
	return used;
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
		const Elite& elite = kept[i].elite;
		if (IsElite(elite)) {
			char umods[MaxUMods * 4 + 1] {};
			if (FormatUMods(elite, umods, sizeof(umods)) == 0) {
				return 0;
			}
			n = std::snprintf(out + used, size - used, "%d %d e %u %u %u %s %d %d\n", kept[i].classId, kept[i].level,
			                  static_cast<unsigned>(elite.typeFlags), static_cast<unsigned>(elite.nameSeed),
			                  static_cast<unsigned>(elite.superUnique), umods, elite.auraSkill, elite.auraLevel);
		} else {
			n = std::snprintf(out + used, size - used, "%d %d\n", kept[i].classId, kept[i].level);
		}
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

// " <number>" with the number at most `max`
inline auto ReadField(const char*& at, const char* end, int32_t max, int32_t* value) noexcept -> bool {
	return at < end && *at++ == ' ' && ReadNumber(at, end, value) && *value <= max;
}

// The elite part after "<class> <level>": " e <flags> <seed> <superunique> <umods> <aura> <aura level>"
inline auto ReadElite(const char*& at, const char* end, Elite* elite) noexcept -> bool {
	if (end - at < 2 || at[0] != ' ' || at[1] != 'e') {
		return false;
	}
	at += 2;
	int32_t flags = 0, seed = 0, superUnique = 0;
	if (!ReadField(at, end, 0xffff, &flags) || !ReadField(at, end, 0xffff, &seed) || !ReadField(at, end, 0xffff, &superUnique) ||
	    at >= end || *at++ != ' ') {
		return false;
	}
	elite->typeFlags = static_cast<uint16_t>(flags);
	elite->nameSeed = static_cast<uint16_t>(seed);
	elite->superUnique = static_cast<uint16_t>(superUnique);
	for (size_t i = 0;; ++i) {
		int32_t umod = 0;
		if (i == MaxUMods || !ReadNumber(at, end, &umod) || umod > 255 || (umod == 0 && i != 0)) {
			return false;
		}
		elite->umods[i] = static_cast<uint8_t>(umod);
		if (umod == 0 || at >= end || *at != '-') {
			break;
		}
		++at;
	}
	return ReadField(at, end, MaxAuraSkill, &elite->auraSkill) && ReadField(at, end, MaxLevel, &elite->auraLevel) &&
	       IsElite(*elite);
}
}  // namespace detail

// Parses a record into `out` (room for MaxKept). Returns the count, or 0 for a damaged or empty record. A version 1
// record (HeaderV1) holds plain lines only.
inline auto Parse(const char* text, size_t length, Kept* out) noexcept -> size_t {
	const size_t header = sizeof(Header) - 1;
	static_assert(sizeof(Header) == sizeof(HeaderV1));
	if (text == nullptr || out == nullptr || length > MaxRecordBytes || length < header + 1 || text[header] != '\n') {
		return 0;
	}
	const bool v2 = std::memcmp(text, Header, header) == 0;
	if (!v2 && std::memcmp(text, HeaderV1, header) != 0) {
		return 0;
	}
	const char* at = text + header + 1;
	const char* end = text + length;
	size_t count = 0;
	while (at < end) {
		Kept kept;
		if (count == MaxKept || !detail::ReadNumber(at, end, &kept.classId) || at >= end || *at++ != ' ' ||
		    !detail::ReadNumber(at, end, &kept.level) || at >= end) {
			return 0;
		}
		if (*at == ' ' && (!v2 || !detail::ReadElite(at, end, &kept.elite))) {
			return 0;
		}
		if (at >= end || *at++ != '\n' || !ValidKept(kept)) {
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

// Capture: the overhaul's minion step stamps each revive with the game frame it last stepped, and SeeAlive those still in the
// game. At leave a revive still counts as out when it was seen within StaleFrames of the newest step (a paused game steps
// none and moves no frame). One not seen that long was removed without a death event.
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

// A revive with no way through a crowd takes no step for longer than StaleFrames, and it is still out (BRODIABLO/Diablo#1687):
// alive(entry) finds it in the game. The newest step stays as it is, so KeptAtLeave still tells the leave's teardown.
template <typename Entry, typename AliveFn>
constexpr void SeeAlive(Entry* entries, size_t count, int32_t newestFrame, AliveFn alive) noexcept {
	for (size_t i = 0; i < count; ++i) {
		if (entries[i].diedFrame == NotDead && entries[i].frame < newestFrame && alive(entries[i])) {
			entries[i].frame = newestFrame;
		}
	}
}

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

// A TCP/IP guest's revives are asked for while it plays (BRODIABLO/Diablo#1336), so a killerless death is the leave's
// teardown only while it is fresh: a player still in the game GoneAfter frames later did not leave, and the revive is gone.
inline constexpr int32_t GoneAfter = 50;  // 2 seconds

constexpr auto OutNow(int32_t seenFrame, int32_t diedFrame, int32_t newestFrame, int32_t gameFrame) noexcept -> bool {
	return KeptAtLeave(seenFrame, diedFrame, newestFrame) && (diedFrame == NotDead || gameFrame - diedFrame <= GoneAfter);
}

// How many kept revives come back: Revive's pet cap less the revives the character already has, never below 0
constexpr auto RestoreCount(size_t kept, int32_t current, int32_t petMax) noexcept -> size_t {
	if (petMax <= 0 || current >= petMax) {
		return 0;
	}
	const auto room = static_cast<size_t>(petMax - (current > 0 ? current : 0));
	return kept < room ? kept : room;
}

// --- No free spot at the join (BRODIABLO/Diablo#1687; bind_and_summon.cpp uses the same retry) ---
// A kept revive that finds no free spot is held: it stays in the record and is tried again while its owner plays.

// The highest cap the owner had since the join. Gear on the other weapon can lower the cap for a moment, and that drops
// nothing: the held ones are cut to this, and placed under the cap of now.
constexpr auto HighestCap(int32_t seen, int32_t petMax) noexcept -> int32_t {
	return petMax > seen ? petMax : seen;
}

// How many held revives still have a place under the highest cap; the revives out come first. A cap of 0 says nothing: the
// skill can be on the other weapon.
constexpr auto HeldStay(size_t held, int32_t out, int32_t highestCap) noexcept -> size_t {
	return highestCap <= 0 ? held : RestoreCount(held, out, highestCap);
}

// One search every RetryFrames, MaxRetries failed ones in a game (3 minutes); after that the held ones wait for the next join
inline constexpr int32_t RetryFrames = 50;
inline constexpr int MaxRetries = 90;

struct Retry {
	int32_t last = 0;  // game frame of the last search
	int failed = 0;
};

constexpr auto RetryDue(const Retry& retry, int32_t now) noexcept -> bool {
	return retry.failed < MaxRetries && now - retry.last >= RetryFrames;
}

// After a search; true once, when it was the last one of this game
constexpr auto RetryEnds(Retry& retry, int32_t now, bool found) noexcept -> bool {
	retry.last = now;
	return !found && ++retry.failed == MaxRetries;
}

}  // namespace pd2rx::revive::persist
