// Which Amazon Souls the trace reports, and its two lines (BRODIABLO/Diablo#917). No engine types: soul_trace_part.cpp feeds it
// and plugin/tests/soul_trace_check.cpp checks it.
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <optional>

namespace pd2rx::soul_trace {

inline constexpr uint32_t FirstClass = 1340;  // monstats amamon1; amamon10 is 1349 (pd2rx/identities.toml)
inline constexpr uint32_t Tiers = 10;
inline constexpr uint32_t Penetrate = 23;         // skills.txt
inline constexpr uint32_t PenetrateState = 67;    // states.txt `penetrate`, the skill's passivestate
inline constexpr uint32_t AttackRatingPercent = 119;  // itemstatcost.txt `item_tohit_percent`, its passivestat1
inline constexpr uint32_t InnerSightState = 17;  // states.txt `innersight`, Inner Sight's auratargetstate

// The tier of an Amazon Soul's monster class, 0 for any other monster.
constexpr auto TierOf(uint32_t classId) noexcept -> int {
	return classId >= FirstClass && classId < FirstClass + Tiers ? static_cast<int>(classId - FirstClass) + 1 : 0;
}

// The trace is off unless PD2RX_SOUL_TRACE is exactly "1".
constexpr auto Enabled(const wchar_t* value) noexcept -> bool {
	return value != nullptr && value[0] == L'1' && value[1] == L'\0';
}

// What the live unit answered; an empty value is a read that failed or found nothing.
struct Reading {
	uint32_t classId = 0, unit = 0;
	const char* owner = nullptr;  // the owner's character name
	std::optional<int32_t> level, baseLevel;  // her Penetrate entry
	std::optional<int32_t> passive;           // the attack rating % her `penetrate` state adds
	std::optional<int32_t> total;             // her whole attack rating %

	constexpr auto Complete() const noexcept -> bool { return owner != nullptr && level && baseLevel && passive && total; }
};

// A Soul gets one line. A summon may still be missing a value when she is first seen, so an incomplete reading is retried
// until the last try, which reports what it has. Unit ids are reused, so a Soul that a scan no longer meets is forgotten.
class Reported {
public:
	static constexpr int Tries = 5;

	void BeginScan() noexcept {
		for (Entry& e : entries_) {
			e.met = false;
		}
	}

	// True when this reading of `unit` is the one to write.
	auto Due(uint64_t unit, bool complete) noexcept -> bool {
		Entry* entry = nullptr;
		for (Entry& e : entries_) {
			if (e.used && e.unit == unit) {
				entry = &e;
				break;
			}
			if (!e.used && entry == nullptr) {
				entry = &e;
			}
		}
		if (entry == nullptr) {
			return false;  // more Souls than eight players can have
		}
		if (!entry->used) {
			*entry = {.unit = unit, .used = true};
		}
		entry->met = true;
		if (entry->written) {
			return false;
		}
		entry->written = complete || ++entry->tries >= Tries;
		return entry->written;
	}

	void EndScan() noexcept {
		for (Entry& e : entries_) {
			e.used = e.used && e.met;
		}
	}

private:
	struct Entry {
		uint64_t unit = 0;
		int tries = 0;
		bool used = false, met = false, written = false;
	};
	Entry entries_[32];
};

inline void Format(const Reading& r, char* out, size_t size) noexcept {
	const auto text = [](const std::optional<int32_t>& value, const char* format, char (&buffer)[24]) noexcept -> const char* {
		if (!value) {
			return "unread";
		}
		std::snprintf(buffer, sizeof(buffer), format, *value);
		return buffer;
	};
	char level[24], base[24], passive[24], total[24];
	std::snprintf(out, size,
	              "soul-trace: Amazon Soul tier %d (class %u, unit %u) of %s: Penetrate level %s (base %s), "
	              "attack rating %s from Penetrate, %s in all",
	              TierOf(r.classId), r.classId, r.unit, r.owner != nullptr ? r.owner : "an unread owner", text(r.level, "%d", level),
	              text(r.baseLevel, "%d", base), text(r.passive, "%+d%%", passive), text(r.total, "%+d%%", total));
}

// One monster a Soul's Inner Sight reaches. The skill has no missile and does no damage, so the state it puts on each monster
// in its radius is what shows the cast. The line is written before the game's rule for a state already there, so it does not say the state
// landed: a higher-level Inner Sight on the monster stays.
struct Mark {
	uint32_t soulClass = 0, soul = 0;
	const char* owner = nullptr;
	uint32_t skill = 0;
	int32_t level = 0;
	uint32_t targetClass = 0, target = 0;
	int32_t stat = 0, value = 0, frames = 0;
};

// True when this timed state is an Amazon Soul's Inner Sight on a monster, not a player's or another monster's.
constexpr auto IsMark(uint32_t state, bool monsterSource, uint32_t sourceClass, bool monsterTarget) noexcept -> bool {
	return state == InnerSightState && monsterSource && TierOf(sourceClass) != 0 && monsterTarget;
}

inline void Format(const Mark& m, char* out, size_t size) noexcept {
	std::snprintf(out, size,
	              "soul-trace: Amazon Soul tier %d (class %u, unit %u) of %s: Inner Sight (skill %u, level %d) reached monster %u "
	              "(unit %u), carrying stat %d %+d for %d frames",
	              TierOf(m.soulClass), m.soulClass, m.soul, m.owner != nullptr ? m.owner : "an unread owner", m.skill, m.level,
	              m.targetClass, m.target, m.stat, m.value, m.frames);
}

}  // namespace pd2rx::soul_trace
