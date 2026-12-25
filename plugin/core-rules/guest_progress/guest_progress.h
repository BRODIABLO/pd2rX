// A TCP/IP guest's /set-home, cosmetic choice and kill statistics without the verified relay (BRODIABLO/Diablo#1674).
// The guest's machine keeps them; the host counts, checks and shows them for the player the connection plays. The records
// are the guest's own word and stay unranked. On a host with the relay (lan_identity.h) nothing here runs.
#pragma once

#include "../player_persistence.h"

#include <cstdint>

namespace d2r { struct Game; struct Unit; }
namespace D2RL { struct PluginContext; }

namespace pd2::guest_progress {

// Only while the plugin loads. Without the profile nothing is kept, and a guest is told so.
void Start(const D2RL::PluginContext* context, bool profileOpen) noexcept;

// --- Host ---
// A chat or display message of a guest, any thread. False: this host uses the relay, which takes the message.
auto TakeMessage(const D2RL::PluginContext* context, uint64_t channel, uint64_t peer, const char* text, uint32_t size) noexcept -> bool;
// Game thread. True when `unit` is a guest whose own machine keeps its progress; the count is then in its next report.
auto Count(d2r::Game* game, uint32_t unit, persistence::LanCounter counter, uint32_t amount) noexcept -> bool;
auto Keeps(d2r::Game* game, uint32_t unit) noexcept -> bool;
void ApplyLook(d2r::Game* game, d2r::Unit* player, uint32_t unit) noexcept;

// --- Guest ---
// The host counts for this character and its records are in use.
auto Bound() noexcept -> bool;
// Why nothing is saved on this machine or in this game, for the player; null while it is, or while the host has not
// answered yet.
auto WhyNot() noexcept -> const char*;
// Done: taken here; `line` is what to say now, or null when the answer comes once the choice is saved or refused.
// Held: the host has not reported yet. A host without the relay drops a /set-home that comes before its join record, so
// this one is sent again when the report has bound the character; the caller sends it too, for a host with the relay.
// Relay: the relay verified this guest; the caller's path alone.
enum class HomeRoute { Done, Held, Relay };
// /set-home on a guest, UI thread.
auto SetHome(int act, const char*& line) noexcept -> HomeRoute;
void HomeWritten(int act, bool committed) noexcept;
void CosmeticNotSaved() noexcept;
void ProgressNotSaved() noexcept;
// Any thread, four times a second.
void Tick() noexcept;
void GameLeft() noexcept;

}  // namespace pd2::guest_progress
