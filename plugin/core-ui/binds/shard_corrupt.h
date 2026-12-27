// pd2rX: right-click a Worldstone Shard, then click an inventory item to corrupt it (docs/features/right-click-corruption.md)
#pragma once

#include <D2RLPlugin/api.h>
#include <D2RLPlugin/item.h>

#include <cstdint>

namespace hotkeys {

// hotkeys.cpp: what its install found. A null member is a signature that did not resolve.
struct GridUi {
	uint8_t (*panel)(int) noexcept;  // is panel N open
	int (*key)(int) noexcept;        // is virtual key N down
	void (*sound)(int) noexcept;     // plays a sounds.txt row on the UI thread
};
auto Ui() noexcept -> GridUi;

namespace shard {

// UI thread, from hotkeys.cpp's click handlers. True: the click was ours and D2R must not see it.
auto RightClick(uint32_t unitId) noexcept -> bool;
auto Armed() noexcept -> bool;
auto ArmedCode() noexcept -> uint32_t;  // the armed material's item code, 0 when none is (armed_icon.cpp)
auto Tracing() noexcept -> bool;         // `shard-trace on`
void CursorFrame(bool armed) noexcept;   // UI thread, each frame: the identify cursor while one is armed (armed_cursor.cpp)
void PutAway() noexcept;  // any other right click
auto LeftClick(const D2RL::Items::ItemInfo& item, uint32_t modifiers) noexcept -> bool;

}  // namespace shard
}  // namespace hotkeys
