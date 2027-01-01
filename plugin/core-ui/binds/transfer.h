#pragma once

#include "hotkey_gate.h"
#include <D2RLPlugin/api.h>
#include <D2RLPlugin/item.h>
#include <D2RLPlugin/threads.h>

namespace hotkeys::binds {
namespace items = D2RL::Items;
using C = items::ItemContainer;
constexpr auto Box = items::MakeItemCode('b', 'o', 'x', ' ');

// Channel 4 v3 has four intents: a Cube move, an identify, emptying the Cube, whose item is the Cube itself, and a stash upgrade. The sender supplies no player, destination, handle or debit.
struct Request {
	uint64_t session, serial;
	uint32_t id, code;
	C from;
	int32_t x, y, quantity;
};
static_assert(sizeof(Request) == 40);

constexpr bool Valid(const Request& r) noexcept {
	return r.session && r.serial && r.id && r.code && r.code != Box && (r.from == C::Inventory || r.from == C::Cube);
}

constexpr bool Matches(const Request& r, const items::ItemInfo& item) noexcept {
	return Valid(r) && item.runtimeId == r.id && item.code == r.code && item.container == r.from &&
	       item.x == r.x && item.y == r.y && item.quantity == r.quantity;
}

// An identify target can also lie in the stash. The host finds it among that player's items by id and code.
constexpr bool ValidIdentify(const Request& r) noexcept {
	return r.session && r.serial && r.id && r.code &&
	       (r.from == C::Inventory || r.from == C::Cube || r.from == C::PersonalStash || r.from == C::SharedStash || r.from == C::CustomPage);
}

// The Cube to empty lies where a right click opens it. Its contents are not named: the host reads them.
constexpr bool ValidEmpty(const Request& r) noexcept {
	return r.session && r.serial && r.id && r.code == Box && (r.from == C::Inventory || r.from == C::PersonalStash);
}

// A stash tab's upgrade names the item class only, in id. The host reads the recipe and the counts.
constexpr bool ValidUpgrade(const Request& r) noexcept {
	return r.session && r.serial && r.id && !r.code && r.from == C::AdvancedStash;
}

void Execute(D2RL::PlayerHandle player, const Request& request) noexcept;
void ExecuteIdentify(D2RL::PlayerHandle player, const Request& request) noexcept;
void ExecuteEmpty(D2RL::PlayerHandle player, const Request& request) noexcept;
void ExecuteUpgrade(D2RL::PlayerHandle player, const Request& request) noexcept;
bool Install(const D2RL::PluginContext* context, const D2RL::ThreadService* threads) noexcept;
bool Send(const items::ItemInfo& item) noexcept;
bool SendIdentify(const items::ItemInfo& item) noexcept;
bool SendEmpty(const items::ItemInfo& cube) noexcept;
bool SendUpgrade(uint32_t classId) noexcept;
struct ConnectionId {
	uintptr_t generation;
	uint64_t epoch;
	bool operator==(const ConnectionId&) const = default;
};
ConnectionId CurrentGuest() noexcept;
bool Send(const items::ItemInfo& item, ConnectionId expected) noexcept;
}  // namespace hotkeys::binds
