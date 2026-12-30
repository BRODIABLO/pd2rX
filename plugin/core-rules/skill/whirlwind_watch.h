// What the other players see of a held Whirlwind (BRODIABLO/Diablo#1430). The game tells them only the cast: they would draw
// the first line and a spin on the spot where it ends. The host sends them each turn it accepts and the spin's end.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace D2RL {
struct PluginContext;
struct NetworkService;
}  // namespace D2RL

namespace pd2r::whirlwind_watch {

// One message: the player `unit` turned toward x,y, or ended its spin there
struct Turn {
	uint32_t unit = 0;
	uint16_t x = 0;
	uint16_t y = 0;
	uint32_t ended = 0;
	auto operator==(const Turn&) const noexcept -> bool = default;
};
static_assert(sizeof(Turn) == 12);

inline constexpr size_t MaxPlayers = 8;
inline constexpr uint64_t HelloMs = 5000;        // the host forgets a peer whose send failed until its next hello
// Without a turn for this long, the spin is the game's again: longer than the second of silence the host accepts from the player
// (HostSilenceFrames), or a drawn spin would stop while the real one goes on (BRODIABLO/Diablo#1887)
inline constexpr uint64_t WatchGraceMs = 1500;
inline constexpr uint64_t WatchForgetMs = 2000;

// Turns on their way to the client update: the latest of each player
struct Inbox {
	std::array<Turn, MaxPlayers> turns {};
	size_t count = 0;

	void Put(const Turn& turn) noexcept {
		for (size_t i = 0; i < count; ++i) {
			if (turns[i].unit == turn.unit) {
				turns[i] = turn;
				return;
			}
		}
		if (count < turns.size()) {
			turns[count++] = turn;
		}
	}
	auto Take(Turn& out) noexcept -> bool {
		if (count == 0) {
			return false;
		}
		out = turns[--count];
		return true;
	}
};

// The clients that asked the host for turns
struct Peers {
	std::array<uint64_t, MaxPlayers> peers {};

	void Join(uint64_t peer) noexcept {
		uint64_t* free = nullptr;
		for (uint64_t& entry : peers) {
			if (entry == peer) {
				return;
			}
			if (entry == 0 && free == nullptr) {
				free = &entry;
			}
		}
		if (peer != 0 && free != nullptr) {
			*free = peer;
		}
	}
	void Leave(uint64_t peer) noexcept {
		for (uint64_t& entry : peers) {
			if (entry == peer) {
				entry = 0;
			}
		}
	}
};

// Another player's spin on this client
struct Watched {
	uint32_t unit = 0;  // 0: free
	uint64_t at = 0;    // the last turn
	bool ended = false;

	[[nodiscard]] auto Held(uint64_t now) const noexcept -> bool { return unit != 0 && !ended && now - at <= WatchGraceMs; }
};

struct WatchList {
	std::array<Watched, MaxPlayers> spins {};

	void Turned(const Turn& turn, uint64_t now) noexcept {
		Watched* slot = spins.data();
		for (Watched& spin : spins) {
			if (spin.unit == turn.unit) {
				slot = &spin;
				break;
			}
			if (spin.at < slot->at) {
				slot = &spin;
			}
		}
		*slot = {.unit = turn.unit, .at = now, .ended = turn.ended != 0};
	}
	[[nodiscard]] auto Held(uint32_t unit, uint64_t now) const noexcept -> bool {
		for (const Watched& spin : spins) {
			if (spin.unit == unit) {
				return spin.Held(now);
			}
		}
		return false;
	}
	void Forget(uint64_t now) noexcept {
		for (Watched& spin : spins) {
			if (spin.unit != 0 && now - spin.at > WatchForgetMs) {
				spin = {};
			}
		}
	}
};

// While the plugin loads
auto Install(const D2RL::PluginContext* context, const D2RL::NetworkService* network) noexcept -> bool;
// Client, UI thread, each update: keeps this client known to the host
void Connect(bool inGame, uint64_t now) noexcept;
// Client, UI thread: whether this game's host answers on the channel, so it has the rule and takes aims
auto HostSteers() noexcept -> bool;
// Host: tells every client that asked
void Send(const Turn& turn) noexcept;
// Client: the next turn that arrived
auto Take(Turn& turn) noexcept -> bool;

}  // namespace pd2r::whirlwind_watch
