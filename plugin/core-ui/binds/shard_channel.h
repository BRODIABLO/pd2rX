// pd2rX: right-click corruption's guest -> host message (channel 5), map orbs too (their code goes in `shardCode`). The
// guest names the shard and the item; the host resolves the sender, checks both and rolls. There is no epoch or serial: a repeated request names an item that is by
// then corrupted or gone, so the host refuses it.
//
// A guest also asks what its game does not know of an unidentified item (hidden_facts.h) and gets a Reply. An older host drops
// the question.
#pragma once

#include <D2RLPlugin/api.h>
#include <D2RLPlugin/threads.h>

#include <cstdint>

namespace hotkeys::shard {

struct Request {
	uint32_t shardId, shardCode, targetId, targetCode;
	int32_t x, y;  // the item's inventory cell
};
static_assert(sizeof(Request) == 24);

struct Question {
	uint32_t serial;  // sent back in the Reply
	Request request;
};
struct Reply {
	uint32_t serial, facts;  // pd2rx::hidden::Fact
};
static_assert(sizeof(Question) == 28 && sizeof(Reply) == 8);

constexpr auto Valid(const Request& r) noexcept -> bool {
	return r.shardId != 0 && r.shardCode != 0 && r.targetId != 0 && r.targetCode != 0 && r.shardId != r.targetId && r.x >= 0 && r.y >= 0;
}

enum class Role : uint8_t { None, Host, Guest };  // None: no game, or a guest whose host does not have this feature

// shard_corrupt.cpp. Game thread, on the host.
void Execute(D2RL::PlayerHandle player, const Request& request, bool guest) noexcept;
// Game thread, on the host. False: the player does not have both items, and gets no reply.
auto ReadFacts(D2RL::PlayerHandle player, const Request& request, uint32_t* facts) noexcept -> bool;
// Any thread, on the asking player's side
void Learn(const Reply& reply) noexcept;

auto InstallChannel(const D2RL::PluginContext* context, const D2RL::ThreadService* threads) noexcept -> bool;
auto CurrentRole() noexcept -> Role;
auto Session() noexcept -> uintptr_t;  // changes with every game entered or left
auto SendToHost(const Request& request) noexcept -> bool;
auto AskHost(const Question& question) noexcept -> bool;
void AskSelf(D2RL::PlayerHandle player, const Question& question) noexcept;  // the host's own question

}  // namespace hotkeys::shard
