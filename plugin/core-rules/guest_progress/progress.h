// What a TCP/IP guest and its host tell each other about the guest's own progress (BRODIABLO/Diablo#1674), with no engine
// types so plugin/tests/guest_progress_check.cpp builds it. guest_progress.cpp connects it to the game.
//
// The guest keeps its records in its own profile. The host only counts for it while it is in the game: no name reaches
// the host, a player is the unit its connection plays, and nothing here is written on the host's machine.
#pragma once

#include "../cosmetics/choices.h"
#include "player_store.h"

#include <array>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <optional>
#include <type_traits>

namespace pd2::guest_progress {

using persistence::LanCounter;
using persistence::ProgressSession;

inline constexpr uint16_t Version = 1;
inline constexpr int NoAct = -1;

// Guest to host, once per join: the home act of its own record, 0 for none.
struct Claim {
	uint8_t home;
	uint8_t reserved[7];
};
static_assert(sizeof(Claim) == 8);

inline auto ParseClaim(const void* data, uint32_t size) noexcept -> std::optional<Claim> {
	Claim claim {};
	if (data == nullptr || size != sizeof(claim)) return std::nullopt;
	std::memcpy(&claim, data, sizeof(claim));
	for (const uint8_t byte : claim.reserved)
		if (byte != 0) return std::nullopt;
	return claim.home <= 5 ? std::optional(claim) : std::nullopt;
}

// Host to guest, whenever it changes. The counts and the time are the totals of this one join, so a report can come
// twice, late or not at all: the guest keeps the largest of each session.
struct Report {
	ProgressSession session;  // random, one per join
	uint32_t asked;           // /set-home requests answered; act and granted are the last one's
	uint8_t act;
	uint8_t granted;
	uint8_t reserved[2];
	std::array<uint32_t, std::tuple_size_v<persistence::CombatTotals>> counts;  // by LanCounter; 0 is unused
	uint32_t seconds;        // in the game since the join: the guest's time played
};
static_assert(sizeof(Report) == 104 && std::is_trivially_copyable_v<Report>);

inline auto ParseReport(const void* data, uint32_t size) noexcept -> std::optional<Report> {
	Report report {};
	if (data == nullptr || size != sizeof(report)) return std::nullopt;
	std::memcpy(&report, data, sizeof(report));
	if (report.session == ProgressSession {} || report.act > 5 || report.granted > 1 || report.reserved[0] != 0 ||
	    report.reserved[1] != 0 || report.counts[0] != 0) return std::nullopt;
	return report;
}

// Why this machine can keep no guest's progress in any game, or null. Set once, while the plugin loads.
inline auto OffReason(bool profileOpen, bool started) noexcept -> const char* {
	if (!profileOpen) return "Progress is not saved in this game: this machine's profile could not be opened.";
	return started ? nullptr : "Progress is not saved in this game: this part of the mod could not start on this machine.";
}

// Guest: the character that the join record named. The game rewrites an enrolled save soon after, and its digest then no
// longer matches the profile, so the save is not read again for this game.
template <typename Character>
class JoinName {
public:
	void Keep(const char* name, const Character& character) noexcept {
		std::snprintf(name_, sizeof(name_), "%s", name);
		character_ = character;
		current_ = true;
	}
	// Named in this game: a join record sent again uses it
	auto ThisGame(const char* name) const noexcept -> const Character* { return current_ ? Named(name) : nullptr; }
	// Also after the game: the first report can come then
	auto Named(const char* name) const noexcept -> const Character* {
		return name_[0] != '\0' && std::strcmp(name_, name) == 0 ? &character_ : nullptr;
	}
	struct First {
		const Character* character;  // null: another character has joined since
		bool over;
	};
	// A session first heard of now is live only while its join is current. One that comes after the game still has its
	// totals saved, and must not bind its character in the next game.
	auto FirstReport(const char* name) const noexcept -> First { return {Named(name), !current_}; }
	void GameLeft() noexcept { current_ = false; }

private:
	char name_[64] {};
	Character character_ {};
	bool current_ = false;
};

// The looks a guest asked for, from its "aura-display" message; -1: nothing asked yet.
struct Look {
	int aura = -1;
	int portal = -1;
};

// The account looks (Genesis, Angelic, Wings, Wake) need the relay's verified presentation: footsteps and wings are not
// read here, and a Wake portal shows as Blue, as on a verified guest without a presentation.
inline auto ParseLook(const char* text, uint32_t size, bool alpha, Look& look) noexcept -> bool {
	using playtime::CosmeticChoices;
	using persistence::AuraChoice;
	using persistence::PortalChoice;
	constexpr char Prefix[] = "aura-display ";
	constexpr uint32_t AuraOnly = sizeof("aura-display 0"), Full = sizeof("aura-display 0 0 0");
	if ((size != AuraOnly && size != Full && size != CosmeticChoices::FootstepsSize && size != sizeof(CosmeticChoices::Message)) ||
	    text[size - 1] != '\0' || std::strncmp(text, Prefix, sizeof(Prefix) - 1) != 0) return false;
	const int aura = text[13] - '0';
	if (!AuraChoice{AuraChoice::None, 0x150}.Allows(aura)) return false;
	if (size != AuraOnly) {
		const int portal = text[15] - '0';
		if (text[14] != ' ' || text[16] != ' ' || !playtime::AcceptGuestPortal(portal, alpha)) return false;
		look.portal = portal == PortalChoice::Wake ? PortalChoice::Blue : portal;
	}
	look.aura = aura;
	return true;
}

// Host, game thread only: the guests of the current game, by player unit.
class Guests {
public:
	struct Entry {
		bool used = false;
		uint64_t game = 0;
		uint32_t unit = 0;
		Report report {};
		uint64_t joinedMs = 0;
		Look look;
	};

	// A join; the guests of an earlier game are forgotten. Null when there is no room.
	auto Join(uint64_t game, uint32_t unit, const ProgressSession& session, uint64_t nowMs) noexcept -> Entry* {
		Entry* free = nullptr;
		for (auto& entry : entries_) {
			if (entry.used && (entry.game != game || entry.unit == unit)) entry = {};
			if (!entry.used && free == nullptr) free = &entry;
		}
		if (free != nullptr) {
			*free = {.used = true, .game = game, .unit = unit};
			free->report.session = session;
			free->joinedMs = nowMs;
		}
		return free;
	}
	auto Find(uint64_t game, uint32_t unit) noexcept -> Entry* {
		for (auto& entry : entries_)
			if (entry.used && entry.game == game && entry.unit == unit) return &entry;
		return nullptr;
	}
	auto Count(uint64_t game, uint32_t unit, LanCounter counter, uint32_t amount) noexcept -> bool {
		auto* entry = Find(game, unit);
		const auto index = static_cast<size_t>(counter);
		if (entry == nullptr || index == 0 || index >= entry->report.counts.size()) return false;
		auto& count = entry->report.counts[index];
		count = amount > UINT32_MAX - count ? UINT32_MAX : count + amount;
		return true;
	}
	static void Time(Entry& entry, uint64_t nowMs) noexcept {
		const uint64_t seconds = (nowMs - entry.joinedMs) / 1000;
		entry.report.seconds = seconds > UINT32_MAX ? UINT32_MAX : static_cast<uint32_t>(seconds);
	}
	void AnswerHome(Entry& entry, int act, bool granted) noexcept {
		++entry.report.asked;
		entry.report.act = static_cast<uint8_t>(act);
		entry.report.granted = granted;
	}
	void Forget(uint32_t unit) noexcept {
		for (auto& entry : entries_)
			if (entry.used && entry.unit == unit) entry = {};
	}

private:
	std::array<Entry, 8> entries_ {};
};

// Guest: the /set-home that waits for the host's answer. The host alone knows which acts the character reached.
struct HomeAsk {
	int act = NoAct;
	uint32_t seen = 0;  // Report::asked when it was sent

	void Ask(int wanted, uint32_t asked) noexcept { *this = {wanted, asked}; }
	// True once per request: a repeated report, or the answer to an earlier request, settles nothing.
	auto Settles(const Report& report) noexcept -> bool {
		if (act == NoAct || report.asked == seen || report.act != act) return false;
		act = NoAct;
		return true;
	}
};

}  // namespace pd2::guest_progress
