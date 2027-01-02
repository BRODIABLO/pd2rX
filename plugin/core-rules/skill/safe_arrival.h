// Safe after a loading screen (BRODIABLO/Diablo#2057): who is protected, from when and until what. No engine and no
// service types beyond the SDK's constants, so plugin/tests/safe_arrival_check.cpp runs it on the host.
// The rules come from Skorbis' QoL Bundle (MIT, https://github.com/Skorbis/d2rl-skorbis-suite, commit 22b647f3,
// suite/qol-bundle/plugin/src/safe_loading.cpp).
#pragma once

#include <D2RLPlugin/client_commands.h>
#include <D2RLPlugin/combat.h>

#include <algorithm>
#include <cstdint>
#include <vector>

namespace pd2rx::arrival {

inline constexpr int32_t Longest = 60 * 25;  // frames of game time
inline constexpr int32_t Travel = 10 * 25;   // a move that never arrives is forgotten after this
inline constexpr int32_t Settle = 10;        // commands sent before the arrival still come in for this long
inline constexpr int32_t GuestWalk = 25;     // a guest's own input is not known: the game's walk after a door has come by then
inline constexpr int64_t Jump = 100;         // subtiles in one frame: farther than a Teleport
inline constexpr uint32_t DisableTeleport = 260;  // states.txt disable_tele, Rathma's prison

enum class Act : uint8_t { None, Walk, Other };

// What a client command does to the protection
constexpr auto ActOf(uint32_t opcode) noexcept -> Act {
	namespace cmd = D2RL::ClientCommands;
	if (opcode >= cmd::WalkXYOpcode && opcode <= cmd::RunIdOpcode) {
		return Act::Walk;
	}
	if (opcode >= cmd::LeftSkillXYOpcode && opcode <= cmd::AttackSkillIdOpcode) {
		return Act::Other;
	}
	switch (opcode) {
		case cmd::MoveInDirectionOpcode: return Act::Walk;
		case cmd::AttackSkillIdShiftOpcode:
		case cmd::OperateItemOpcode:
		case cmd::TransmuteOpcode:  // 1.13c's "use item" from the inventory has this number
		case cmd::UseItemOpcode:
		case cmd::SetSkillOpcode:
		case cmd::OperateObjectOpcode: return Act::Other;
		default: return Act::None;
	}
}

// Acts that never show in the player's mode: a skill change, an item he uses
constexpr auto Instant(uint32_t opcode) noexcept -> bool {
	namespace cmd = D2RL::ClientCommands;
	return opcode == cmd::SetSkillOpcode || opcode == cmd::UseItemOpcode || opcode == cmd::TransmuteOpcode;
}

// Picking something up. D2RLoader sends it by itself for gold near the player, standing too ([d2rcore.gold]).
constexpr auto Pickup(uint32_t opcode) noexcept -> bool { return opcode == D2RL::ClientCommands::OperateItemOpcode; }

// A state the protection keeps off. Core-rules puts its own open wounds and debuffs with the game's own state function or
// with applyTimedState, so they come as Native or Plugin and not under an item origin: who put the state decides. `enemy`
// is a source whose root owner is a monster other than the target. The prison's teleport lock hurts nobody and belongs
// to Rathma's script, so it stays.
constexpr auto Harmful(D2RL::Combat::Origin origin, uint32_t state, bool enemy) noexcept -> bool {
	using D2RL::Combat::Origin;
	switch (origin) {
		case Origin::ItemOpenWounds:
		case Origin::ItemSlow:
		case Origin::Burn:
		case Origin::Poison:
		case Origin::Chill:
		case Origin::Freeze: return true;
		case Origin::Native:
		case Origin::Plugin: return enemy && state != DisableTeleport;
		default: return false;
	}
}

// A player's modes in which nothing was started: dying, standing, walking, running, hit, standing and walking in town,
// blocking, dead, knocked back
constexpr auto Idle(uint32_t mode) noexcept -> bool {
	return mode <= 6 || mode == 9 || mode == 17 || mode == 19;
}

// Walking and running: on the way to what a command said
constexpr auto Moving(uint32_t mode) noexcept -> bool {
	return mode == 2 || mode == 3 || mode == 6;
}

// Marks the unit whose thorns are dealt while this object lives: thorns only return damage, so they are no hit of its own.
// On a missile hit they are dealt before the loader judges the missile's hit, and would end a summon's protection just
// before it. Host game thread only.
class ThornsDealt {
public:
	ThornsDealt(uint32_t type, uint32_t id) noexcept : type_(type), id_(id), outer_(current_) { current_ = this; }
	~ThornsDealt() { current_ = outer_; }
	ThornsDealt(const ThornsDealt&) = delete;
	auto operator=(const ThornsDealt&) -> ThornsDealt& = delete;

	// The unit's thorns are being dealt now; another unit's hit in between is that unit's own
	[[nodiscard]] static auto By(uint32_t type, uint32_t id) noexcept -> bool {
		return current_ != nullptr && current_->type_ == type && current_->id_ == id;
	}

private:
	uint32_t type_, id_;
	const ThornsDealt* outer_;
	static inline const ThornsDealt* current_ = nullptr;
};

struct Guard {
	uint64_t player = 0;
	bool here = false;   // false: on the way to `level`
	uint32_t level = 0;
	int32_t left = 0;    // frames
	uint32_t early = 0;  // a command of the first frames (Settle) that may be from before the arrival
	uint64_t at = 0;     // the arrival, in the caller's milliseconds
	std::vector<uint64_t> fought {};  // his summons that hit something
};

class Guards {
public:
	[[nodiscard]] auto Empty() const noexcept -> bool { return guards_.empty(); }
	[[nodiscard]] auto All() const noexcept -> const std::vector<Guard>& { return guards_; }

	// The player is on the way to an area
	[[nodiscard]] auto Pending(uint64_t player) const noexcept -> bool {
		const Guard* guard = Find(player);
		return guard != nullptr && !guard->here;
	}

	void Clear() noexcept {
		guards_.clear();
		places_.clear();
	}

	void Leave(uint64_t player) noexcept {
		End(player);
		std::erase_if(places_, [&](const Place& p) { return p.player == player; });
	}

	void Start(uint64_t player, uint32_t level, uint64_t now) {
		Of(player) = Guard {.player = player, .here = true, .level = level, .left = Longest, .at = now};
	}

	// The host is about to move the player. A portal inside one area shows no loading screen.
	void Leaving(uint64_t player, uint32_t from, uint32_t to) {
		if (from != to) {
			Of(player) = Guard {.player = player, .level = to, .left = Travel};
		}
	}

	// Where the player is, once a frame. True when this starts the protection: the announced area is reached, or another
	// area at a distance nobody walks or teleports (an NPC's ride, a map portal, a boss script).
	auto At(uint64_t player, uint32_t level, int64_t x, int64_t y, uint64_t now) -> bool {
		if (level == 0) {
			return false;  // between two areas
		}
		bool jumped = false;
		const auto place = std::find_if(places_.begin(), places_.end(), [&](const Place& p) { return p.player == player; });
		if (place == places_.end()) {
			places_.push_back({player, level, x, y});
		} else {
			const int64_t dx = x - place->x, dy = y - place->y;
			jumped = place->level != level && dx * dx + dy * dy > Jump * Jump;
			*place = {player, level, x, y};
		}
		const Guard* guard = Find(player);
		const bool arrived = guard != nullptr && !guard->here && guard->level == level;
		if (!arrived && (!jumped || (guard != nullptr && guard->here && guard->level == level))) {
			return false;
		}
		Start(player, level, now);
		return true;
	}

	// A command of the player. `local`: his input is known, and `pressed` says whether he pressed something for it: some walks
	// and pickups come by themselves, and a command of the first frames may be from before the arrival. For a guest's
	// pickup, `pressed` says whether it can only be his own click; for his other commands it is not read. A guest's skill
	// change or used item counts at once; what else he sends in the first frames counts when it shows in his mode (Frame).
	// True when it ends the protection.
	auto Command(uint64_t player, uint32_t opcode, bool local, bool pressed) noexcept -> bool {
		Guard* guard = Find(player);
		const Act act = ActOf(opcode);
		if (guard == nullptr || !guard->here || act == Act::None) {
			return false;
		}
		const int32_t since = Longest - guard->left;
		bool counts = false;
		if (act == Act::Walk) {
			counts = local ? pressed : since > GuestWalk;
		} else if (Pickup(opcode) || (local && opcode == D2RL::ClientCommands::OperateObjectOpcode)) {
			counts = pressed;
		} else {
			counts = since > Settle || (local ? pressed : Instant(opcode));
		}
		if (counts) {
			End(player);
		} else if (act == Act::Other && !Pickup(opcode)) {
			guard->early = opcode;
		}
		return counts;
	}

	// `frames` of game time passed. `mode` gives a player's mode, read only for one who sent an early command: it counts
	// when he starts what it said, within the first frames or after the walk to the target. Then `acted` gets the player
	// and the command.
	template <typename Mode, typename Acted>
	void Frame(int32_t frames, Mode&& mode, Acted&& acted) {
		std::erase_if(guards_, [&](Guard& guard) {
			guard.left -= frames;
			if (guard.left <= 0) {
				return true;
			}
			if (!guard.here || guard.early == 0) {
				return false;
			}
			const uint32_t now = mode(guard.player);
			if (!Idle(now)) {
				acted(guard.player, guard.early);
				return true;
			}
			if (Longest - guard.left > Settle && !Moving(now)) {
				guard.early = 0;  // it came to nothing
			}
			return false;
		});
	}

	// `unit` is `player` himself, his mercenary or his summon
	[[nodiscard]] auto Safe(uint64_t unit, uint64_t player) const noexcept -> bool {
		const Guard* guard = Find(player);
		return guard != nullptr && guard->here && std::find(guard->fought.begin(), guard->fought.end(), unit) == guard->fought.end();
	}

	// His mercenary or summon hit something
	void Fought(uint64_t unit, uint64_t player) {
		if (unit != player && Safe(unit, player)) {
			Find(player)->fought.push_back(unit);
		}
	}

private:
	struct Place {
		uint64_t player;
		uint32_t level;
		int64_t x, y;
	};

	[[nodiscard]] auto Find(uint64_t player) const noexcept -> const Guard* {
		const auto it = std::find_if(guards_.begin(), guards_.end(), [&](const Guard& g) { return g.player == player; });
		return it != guards_.end() ? &*it : nullptr;
	}
	[[nodiscard]] auto Find(uint64_t player) noexcept -> Guard* {
		return const_cast<Guard*>(static_cast<const Guards*>(this)->Find(player));
	}
	auto Of(uint64_t player) -> Guard& {
		Guard* guard = Find(player);
		return guard != nullptr ? *guard : guards_.emplace_back();
	}
	void End(uint64_t player) noexcept {
		std::erase_if(guards_, [&](const Guard& g) { return g.player == player; });
	}

	std::vector<Guard> guards_;
	std::vector<Place> places_;
};

}  // namespace pd2rx::arrival
