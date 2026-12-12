#pragma once

#include <cstdint>

namespace d2r {
struct Game;
struct Unit;
}
namespace native_dungeon {

auto Preset(d2r::Game* game, void* room, const uint8_t* preset) noexcept -> bool;
void PopulateRoom(d2r::Game* game, void* room, int32_t level) noexcept;
void BossDeath(d2r::Game* game, d2r::Unit* monster) noexcept;
auto KeepsRoom(d2r::Unit* unit, void* room) noexcept -> bool;

}
