// pd2rX: what hotkeys.cpp calls in other parts, for the checks that include it (hotkey_config, left_game_jobs, padlock_charm).
#pragma once

#include "../core-ui/binds/identify.h"
#include "../core-ui/binds/item_moves.h"
#include "../core-ui/binds/shard_corrupt.h"
#include "../core-ui/binds/transfer.h"
#include "../core-ui/stash_affinity.h"
#include "../core-ui/stash_tabs.h"

int g_identified = 0;

namespace stash_affinity {
auto ViewPage() noexcept -> uint32_t { return 0; }
auto WantedBase() noexcept -> uint32_t { return 0; }
auto StackCount(D2RL::ItemHandle) noexcept -> int32_t { return 1; }
auto CutToCube(D2RL::PlayerHandle, const D2RL::Items::ItemInfo&, int32_t, int32_t) noexcept -> D2RL::Items::Result { return D2RL::Items::Result::Conflict; }
auto SendGuestDeposit(uint32_t, uint32_t, int32_t, int32_t) noexcept -> bool { return false; }
}  // namespace stash_affinity

uint64_t stash_tabs::OrdinaryView(bool, uint32_t) noexcept { return 0; }
void stash_tabs::PresentMapMove() noexcept {}

namespace item_moves {
bool Install(const D2RL::PluginContext*) noexcept { return true; }
bool Guest() noexcept { return false; }
bool Busy() noexcept { return false; }
bool Start(const items::ItemInfo&, Container, uint32_t, Arrived) noexcept { return false; }
bool Drop(const items::ItemInfo&) noexcept { return false; }
bool TabItem(D2RL::ItemHandle) noexcept { return false; }
items::Result Deposit(D2RL::PlayerHandle, const items::ItemInfo&, int32_t) noexcept { return items::Result::Unavailable; }
bool MayDropLocked(const items::ItemInfo&) noexcept { return false; }
bool MayLog() noexcept { return false; }
}  // namespace item_moves

namespace hotkeys::identify {
bool Install(const D2RL::PluginContext*) noexcept { return true; }
bool HasSource(D2RL::PlayerHandle) noexcept { return true; }
bool Run(D2RL::PlayerHandle, uint32_t, uint32_t) noexcept { ++g_identified; return true; }
bool ShowHint(const D2RL::PluginContext*, std::string, bool) noexcept { return true; }
}  // namespace hotkeys::identify

namespace hotkeys::shard {
auto RightClick(uint32_t) noexcept -> bool { return false; }
auto Armed() noexcept -> bool { return false; }
void PutAway() noexcept {}
auto LeftClick(const D2RL::Items::ItemInfo&, uint32_t) noexcept -> bool { return false; }
}  // namespace hotkeys::shard

namespace hotkeys::binds {
bool Install(const D2RL::PluginContext*, const D2RL::ThreadService*) noexcept { return true; }
bool Send(const items::ItemInfo&) noexcept { return false; }
bool SendIdentify(const items::ItemInfo&) noexcept { return false; }
}  // namespace hotkeys::binds
