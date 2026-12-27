// core-ui: pd2rX, what a player's game does not know about an unidentified item, and what it asks its host (right-click
// corruption, map orbs and sockets; BRODIABLO/Diablo#1495). The game sends a client neither the stats nor the sockets of such an
// item, in single player too. No engine types, so plugin/tests/hidden_facts_check.cpp covers it.
#pragma once

#include "craft_infusion.h"
#include "demonic_reroll.h"
#include "larzuk_sockets.h"
#include "map_orb.h"

#include <cstdint>
#include <map>
#include <string>

namespace pd2rx::hidden {

enum Fact : uint32_t { Sockets = 1, Mirrored = 2, Corrupted = 4, Fortified = 8, Event = 16, Filled = 32 };  // Filled: items in its sockets

// Beside the facts, for an infusion: the item's level. The game sends a client no level for a quiver, identified or not.
inline constexpr uint32_t LevelShift = 8, LevelMask = 0xffu << LevelShift;
constexpr auto LevelIn(uint32_t facts) noexcept -> int { return static_cast<int>((facts & LevelMask) >> LevelShift); }
constexpr auto WithLevel(uint32_t facts, uint32_t level) noexcept -> uint32_t { return facts | (level > 0xff ? 0xffu : level) << LevelShift; }
constexpr auto LevelMissing(uint32_t clientLevel) noexcept -> bool { return clientLevel <= 1; }  // a real level 1 is asked too

// The facts the material's own refusals and odds need. The host tells no other.
constexpr auto Needed(uint32_t material) noexcept -> uint32_t {
	return sockets::IsMaterial(material)     ? Sockets | Mirrored
	       : craft::IsInfusion(material)     ? Mirrored | Filled | LevelMask
	       : material == reroll::DemonicCube ? Sockets | Mirrored | Corrupted | Filled
	       : orb::IsMapItem(material)        ? Mirrored | Corrupted | Fortified | Event
	                                         : Sockets | Mirrored | Corrupted;
}

struct Item {
	uint32_t id = 0, code = 0;
	int32_t x = 0, y = 0;
	auto operator==(const Item&) const noexcept -> bool = default;
};

enum class State : uint8_t { Waiting, Unanswered, Known };

struct View {
	State state = State::Waiting;
	uint32_t facts = 0;
	uint32_t ask = 0;  // not 0: send the question now, under this serial
};

inline constexpr uint64_t RetryMs = 700;
inline constexpr int Tries = 3;

// The host's answers while one material is armed. One question an item; a lost one is asked again, `Tries` times in all.
class Answers {
public:
	// The item under the mouse, each time its tooltip is drawn
	auto Look(const Item& item, uint64_t now) -> View {
		Entry& e = items_[item.id];
		if (e.item != item) {
			e = {.item = item};  // new, or it moved or changed
		}
		View view;
		if (e.known) {
			view = {State::Known, e.facts};
		} else if (e.tries == 0 || now - e.asked >= RetryMs) {
			if (e.tries == Tries) {
				view.state = State::Unanswered;
			} else {
				++e.tries;
				e.asked = now;
				view.ask = e.serial = ++serial_;
			}
		}
		return view;
	}
	// A serial that is not an item's latest question belongs to an older state of it, or to another game
	auto Learn(uint32_t serial, uint32_t facts) -> bool {
		for (auto& [id, e] : items_) {
			if (e.serial == serial && serial != 0 && !e.known) {
				e.known = true;
				e.facts = facts;
				return true;
			}
		}
		return false;
	}
	void Forget(uint32_t id) { items_.erase(id); }  // a click on it is on its way: it can change the item
	void Clear() { items_.clear(); }

private:
	struct Entry {
		Item item;
		bool known = false;
		int tries = 0;
		uint32_t serial = 0, facts = 0;
		uint64_t asked = 0;
	};
	std::map<uint32_t, Entry> items_;
	uint32_t serial_ = 0;
};

// No answer: a host with an older pd2rX, or a lost connection
inline auto UnansweredText() -> std::string { return pd2rx::shard::Coloured(pd2rx::shard::White, "Unidentified - the click may be refused"); }

}  // namespace pd2rx::hidden
