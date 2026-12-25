// A small record that lives on a TCP/IP guest's machine (BRODIABLO/Diablo#1336): the guest sends it to the host at join,
// and the host sends it back whenever it changes. A feature gives its callbacks to Register while the plugin loads;
// connecting, retries, checks, rate limit and lifetime are in guest_record.cpp. The host's own player and single player
// never use it.
//
// The SDK's Character plugin data also travels with a guest, but only with a save of the character, and D2RLoader does not
// save a player whose connection drops. Here the guest's copy is at most a second old.
#pragma once

#include <cstddef>
#include <cstdint>

namespace D2RL {
struct PluginContext;
}

namespace pd2rx::guest_record {

inline constexpr uint32_t MaxSize = 4088;  // bytes of one record: one SDK message less the header
inline constexpr size_t WhySize = 96;
inline constexpr uint32_t NotNow = 0xffffffffu;  // from `load`: there is a record, but it cannot be read at the moment

// Sent in every message: never renumber
enum class Kind : uint16_t { Revives = 1, Waypoints = 2, BoundPets = 3, Progress = 4 };

enum class Answer : uint8_t {
	Taken,    // the host uses the record
	Refused,  // nothing was changed; `why` goes to both logs and the guest keeps its record
	NotYet,   // the player cannot take it now: nothing was changed, the guest sends it again
};

struct Feature {
	Kind kind;
	uint16_t version;  // of the record's bytes: a record of another version is refused
	const char* name;  // in log lines

	// Guest. Copies this machine's record for the character (its file) to `out` and returns its size, 0 for none. After
	// NotNow it is asked again; while it says so the host hears nothing and no host's record replaces the file. UI thread.
	uint32_t (*load)(const char* character, void* out, uint32_t capacity) noexcept;
	// Guest. The host's newer record replaces this machine's one; size 0 removes it. Check the bytes: the host is another
	// machine. False when it could not be kept: it is tried again until a newer one comes. UI or game thread; a last one can
	// come just after the character left.
	bool (*store)(const char* character, const void* data, uint32_t size) noexcept;

	// Host, game thread. The guest's record, once per join of a player (size 0: it has none). The bytes are the guest's own
	// claim: check all of them before anything changes. `player` is the unit ID of the sender, from its connection.
	Answer (*joined)(uint32_t player, const void* data, uint32_t size, char (&why)[WhySize]) noexcept;
	// Host, game thread. The player's record as it is now, asked once a second after `joined` answered and a last time while
	// the player leaves. It is sent only when it differs from what the guest has. False: nothing to say now.
	bool (*current)(uint32_t player, void* out, uint32_t capacity, uint32_t* size) noexcept;
	// Host, game thread. A player `joined` answered has left: forget it. A new game does not call it: forget all then.
	void (*left)(uint32_t player) noexcept;
	// Guest, optional. The host refused the record (its reason), or null: no answer came for a minute. Any thread.
	void (*unanswered)(const char* why) noexcept = nullptr;
};

// Only while the plugin loads, once per kind; every callback is needed. Null, or why the feature has no guest records.
auto Register(const D2RL::PluginContext* context, const Feature& feature) noexcept -> const char*;

}  // namespace pd2rx::guest_record
