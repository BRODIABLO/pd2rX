#pragma once

#include "stash_home.h"
#include <D2RLPlugin/item.h>
#include <cstdint>

namespace guest_stash {

using Container = D2RL::Items::ItemContainer;

constexpr bool Ordinary(Container source, uint32_t code, uint32_t reservedPage) noexcept {
	return !reservedPage && code &&
	       (source == Container::Inventory || source == Container::PersonalStash || source == Container::SharedStash) &&
	       pd2::affinity::HomeOf(code).category == pd2::affinity::Category::None;
}

}  // namespace guest_stash
