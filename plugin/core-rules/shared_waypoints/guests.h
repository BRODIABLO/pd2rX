// Shared Waypoints for TCP/IP guests (BRODIABLO/Diablo#1340): a guest keeps its own ledger in its own save folder. It
// offers the host the pool of its character mode and the game's difficulty (sdk_functions/guest_record.h carries it); the
// host keeps that pool in memory for that player only, uses it on that player's operates and sends it back when it grows.
// The host's ledger file is the local player's alone. No engine types: the host check builds it.
#pragma once

#include "policy.h"
#include "store.h"

#include <array>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <optional>

namespace pd2::waypoints {

// The record both ways: one pool.
struct PoolMessage {
	uint8_t mode;
	uint8_t difficulty;
	uint8_t reserved[6];
	WaypointMask pool;
};
static_assert(sizeof(PoolMessage) == 16);
inline constexpr uint16_t PoolVersion = 1;

constexpr auto MakePoolMessage(CharacterMode mode, Difficulty difficulty, WaypointMask pool) noexcept -> PoolMessage {
	return {static_cast<uint8_t>(mode), static_cast<uint8_t>(difficulty), {}, pool};
}

// nullopt for any other size, a mode or difficulty out of range, a set reserved byte or a bit outside the 39 slots.
inline auto ParsePoolMessage(const void* data, uint32_t size) noexcept -> std::optional<PoolMessage> {
	PoolMessage message {};
	if (data == nullptr || size != sizeof(message)) {
		return std::nullopt;
	}
	std::memcpy(&message, data, sizeof(message));
	for (const uint8_t byte : message.reserved) {
		if (byte != 0) {
			return std::nullopt;
		}
	}
	if (message.mode > 1 || message.difficulty > 2 || (message.pool & ~Slots) != 0) {
		return std::nullopt;
	}
	return message;
}

// Guest: this machine's pool of (mode, difficulty), empty or not. 0 when the ledger is refused.
inline auto LoadPool(const std::filesystem::path& folder, CharacterMode mode, Difficulty difficulty, void* out,
                     uint32_t capacity) -> uint32_t {
	WaypointMask pool = 0;
	if (capacity < sizeof(PoolMessage) || !MergeLedger(folder, mode, difficulty, 0, 0, &pool)) {
		return 0;
	}
	const PoolMessage message = MakePoolMessage(mode, difficulty, pool);
	std::memcpy(out, &message, sizeof(message));
	return sizeof(message);
}

// Guest: adds the host's pool to this machine's ledger; nothing is ever removed from it. False when the bytes or the
// ledger are refused.
inline auto StorePool(const std::filesystem::path& folder, const void* data, uint32_t size) -> bool {
	const auto message = ParsePoolMessage(data, size);
	return message && MergeLedger(folder, static_cast<CharacterMode>(message->mode), static_cast<Difficulty>(message->difficulty),
	                              message->pool, 0)
	                      .has_value();
}

// Guest: guest_record asks for a record again every 2 s until the store callback answers true, without limit. This answers
// false only while the ledger write may still succeed (a file in use, a full disk). Bytes that are no pool, or
// StoreTries failures in a row, are dropped with true and *dropped set; the ledger then stays as it was. The host's pool
// only grows, so a later record still brings what a dropped one held. Calls come one at a time (guest_record's lock).
class GuestStore {
public:
	static constexpr uint32_t StoreTries = 30;  // about a minute

	auto Store(const std::filesystem::path& folder, const void* data, uint32_t size, const char** dropped) -> bool {
		*dropped = nullptr;
		if (!ParsePoolMessage(data, size)) {
			*dropped = "not a waypoint pool";
			return true;
		}
		if (StorePool(folder, data, size)) {
			failures_ = 0;
			return true;
		}
		if (failures_ < StoreTries) {
			++failures_;
		}
		if (failures_ < StoreTries) {
			return false;
		}
		*dropped = "the ledger could not be written";
		return true;
	}

private:
	uint32_t failures_ = 0;
};

// Host, game thread only: the pools the guests of this game offered, by the guest's player unit.
class GuestPools {
public:
	// Takes the record a guest sent at join for a game of (mode, difficulty). An empty record (the guest's ledger was
	// refused) is taken and gives the guest no pool. False, with *why, changes nothing.
	auto Join(uint32_t unit, const void* data, uint32_t size, CharacterMode mode, Difficulty difficulty, const char** why) noexcept
	    -> bool {
		if (size == 0) {
			Forget(unit);
			return true;
		}
		const auto message = ParsePoolMessage(data, size);
		if (!message) {
			*why = "not a waypoint pool";
			return false;
		}
		if (message->mode != static_cast<uint8_t>(mode) || message->difficulty != static_cast<uint8_t>(difficulty)) {
			*why = "a pool of another character mode or difficulty";
			return false;
		}
		Forget(unit);
		for (auto& entry : entries_) {
			if (!entry.used) {
				entry = {true, unit, *message};
				return true;
			}
		}
		*why = "no room for another guest";
		return false;
	}

	auto Find(uint32_t unit) noexcept -> PoolMessage* {
		for (auto& entry : entries_) {
			if (entry.used && entry.unit == unit) {
				return &entry.held;
			}
		}
		return nullptr;
	}

	void Forget(uint32_t unit) noexcept {
		for (auto& entry : entries_) {
			if (entry.used && entry.unit == unit) {
				entry = {};
			}
		}
	}
	void Clear() noexcept { entries_ = {}; }

private:
	struct Entry {
		bool used = false;
		uint32_t unit = 0;
		PoolMessage held {};
	};
	std::array<Entry, 8> entries_ {};
};

// What one operate merges: a guest against the pool it offered and never the file, the local player against the ledger
// file in `folder`, anyone else against nothing. Returns the player's record after the merge; nullopt: no sharing.
inline auto ShareOperate(GuestPools& guests, const std::filesystem::path& folder, uint32_t unit, uint32_t localUnit, CharacterMode mode,
                         Difficulty difficulty, WaypointMask discoveries, WaypointMask eligible) -> std::optional<WaypointMask> {
	if (auto* held = guests.Find(unit)) {
		if (held->mode != static_cast<uint8_t>(mode) || held->difficulty != static_cast<uint8_t>(difficulty)) {
			return std::nullopt;
		}
		held->pool |= discoveries & Slots;
		return discoveries | (held->pool & eligible & Slots);
	}
	if (unit != localUnit) {
		return std::nullopt;
	}
	return MergeLedger(folder, mode, difficulty, discoveries, eligible);
}

}  // namespace pd2::waypoints
