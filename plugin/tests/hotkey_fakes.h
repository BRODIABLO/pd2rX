// pd2rX: what hotkeys.cpp calls in other parts, for the checks that include it (hotkey_config, left_game_jobs, padlock_charm, cube_clicks).
#pragma once

#include "../core-ui/binds/identify.h"
#include "../core-ui/binds/item_moves.h"
#include "../core-ui/binds/shard_corrupt.h"
#include "../core-ui/binds/transfer.h"
#include "../core-ui/stash_affinity.h"
#include "../core-ui/stash_tabs.h"
// the real ones: they only need the services and the fakes below
#include "../core-ui/binds/stash_upgrade.cpp"
#include "../core-ui/binds/cube_clicks.cpp"

int g_identified = 0;
bool g_guest = false;                       // a joined TCP/IP client
uint32_t g_started = 0, g_sentEmpty = 0, g_sentUpgrade = 0;  // the item of a guest's request to the Cube, the Cube of one to empty it, the class of an upgrade
bool (*g_fits)(const D2RL::Items::ItemInfo&, D2RL::Items::ItemContainer) = nullptr;  // null: everything fits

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
bool Guest() noexcept { return g_guest; }
bool Busy() noexcept { return false; }
bool Start(const items::ItemInfo& item, Container target, uint32_t, Arrived) noexcept {
	if (target == Container::Cube) g_started = item.runtimeId;
	return g_guest;
}
bool Fits(const items::ItemInfo& item, Container target, items::ItemPlace*) noexcept { return g_fits == nullptr || g_fits(item, target); }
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
bool SendEmpty(const items::ItemInfo& cube) noexcept {
	g_sentEmpty = cube.runtimeId;
	return true;
}
bool SendUpgrade(uint32_t classId) noexcept {
	g_sentUpgrade = classId;
	return true;
}
}  // namespace hotkeys::binds
