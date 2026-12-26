// pd2rX: right-click corruption's guest -> host message (channel 5), map orbs too (their code goes in `shardCode`). The
// guest names the shard and the item; the host resolves the sender, checks both and rolls. There is no epoch or serial: a repeated request names an item that is by
// then corrupted or gone, so the host refuses it.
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

constexpr auto Valid(const Request& r) noexcept -> bool {
	return r.shardId != 0 && r.shardCode != 0 && r.targetId != 0 && r.targetCode != 0 && r.shardId != r.targetId && r.x >= 0 && r.y >= 0;
}

enum class Role : uint8_t { None, Host, Guest };  // None: no game, or a guest whose host does not have this feature

// shard_corrupt.cpp. Game thread, on the host.
void Execute(D2RL::PlayerHandle player, const Request& request, bool guest) noexcept;

auto InstallChannel(const D2RL::PluginContext* context, const D2RL::ThreadService* threads) noexcept -> bool;
auto CurrentRole() noexcept -> Role;
auto Session() noexcept -> uintptr_t;  // changes with every game entered or left
auto SendToHost(const Request& request) noexcept -> bool;

}  // namespace hotkeys::shard
