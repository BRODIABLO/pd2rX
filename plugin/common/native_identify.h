// core-rules, core-ui: the Horadric Almanac's and the identify shortcut's call into D2R's own identify. ItemService.editItem only sets the
// flag: the item stays out of D2R's Chronicle and D2RLoader sends no Identified notice (D2RLoader/D2RLoader#264), so the call
// stays and each item is reported to the Holy Grail here (BRODIABLO/Diablo#1419, #1564).
#pragma once

#include "pd2_engine.h"

#include <D2RLPlugin/api.h>
#include <D2RLPlugin/item.h>
#include <D2RLPlugin/units.h>

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace native_identify {

// The Holy Grail lives in core-events. Without core-events nothing is reported.
class GrailReport {
public:
	GrailReport() noexcept {
		if (GetModuleHandleExW(0, L"core-events.dll", &events_) == 0) {
			events_ = nullptr;
			return;
		}
		const auto address = GetProcAddress(events_, "Pd2rXSeason14ItemIdentified");
		static_assert(sizeof notify_ == sizeof address);
		std::memcpy(&notify_, &address, sizeof notify_);
	}
	~GrailReport() {
		if (events_ != nullptr) {
			FreeLibrary(events_);
		}
	}
	GrailReport(const GrailReport&) = delete;
	auto operator=(const GrailReport&) -> GrailReport& = delete;

	void Identified(d2r::Game* game, d2r::Unit* player, d2r::Unit* item) const noexcept {
		if (notify_ != nullptr) {
			notify_(game, player, item);
		}
	}

private:
	HMODULE events_ = nullptr;  // held while the report is in use
	void (*notify_)(d2r::Game*, d2r::Unit*, d2r::Unit*) noexcept = nullptr;
};

struct Batch {
	const D2RL::UnitService* units;
	const D2RL::ItemService* items;
	const std::vector<D2RL::UnitHandle>* targets;
	d2r::Unit* player = nullptr;
	size_t done = 0;
	GrailReport grail {};
};

// The unit whose inventory holds the item. D2R names it in the item update (0x9d), and the client takes the item out of that
// unit's inventory. A shared stash page is the inventory of its own proxy unit, so an update that names the player asserts on
// the client (Item.cpp:3052, hRemove == hGridItem). Null when the page's unit is not found: the item then stays as it is.
inline auto Holder(const D2RL::PluginContext* context, const Batch& batch, const D2RL::Items::ItemInfo& item) noexcept -> d2r::Unit* {
	if (item.container != D2RL::Items::ItemContainer::SharedStash) {
		return batch.player;
	}
	d2r::Unit* holder = nullptr;
	batch.units->withNativeUnit(context, item.owner, [](const D2RL::PluginContext*, D2RL::Native::Game*, D2RL::Native::Unit* unit, void* user) noexcept {
		*static_cast<d2r::Unit**>(user) = reinterpret_cast<d2r::Unit*>(unit);
	}, &holder);
	return holder == batch.player ? nullptr : holder;
}

// D2R's identify, which also enters the item in the Chronicle and tells the client.
inline void One(const D2RL::PluginContext* context, D2RL::Native::Game* nativeGame, D2RL::Native::Unit* unit, void* user) noexcept {
	auto& batch = *static_cast<Batch*>(user);
	auto* game = reinterpret_cast<d2r::Game*>(nativeGame);
	auto* item = reinterpret_cast<d2r::Unit*>(unit);
	D2RL::UnitHandle handle = D2RL::InvalidUnitHandle;
	D2RL::Items::ItemInfo info {.structSize = D2RL::Items::ItemInfoSize};
	const auto read = [&] { return batch.items->getItemInfoForUnit(context, handle, &info) == D2RL::Items::Result::Success; };
	if (batch.units->handleFromNative(context, unit, &handle) != D2RL::Units::Result::Success || !read()) {
		return;
	}
	d2r::Unit* const holder = Holder(context, batch, info);
	if (holder == nullptr) {
		return;
	}
	d2r::Engine<void (*)(d2r::Game*, d2r::Unit*, d2r::Unit*, int32_t) noexcept>(d2r::sig::IdentifyItem)(game, holder, item, 1);
	if (read() && (info.stateFlags & D2RL::Items::ItemStateIdentified) != 0) {
		++batch.done;
		batch.grail.Identified(game, batch.player, item);
	}
}

// Host game thread. Identifies the player's items and returns how many now read as identified.
inline auto Identify(const D2RL::PluginContext* context, const D2RL::UnitService* units, const D2RL::ItemService* items,
                     D2RL::PlayerHandle player, const std::vector<D2RL::UnitHandle>& targets) noexcept -> size_t {
	if (targets.empty() || d2r::sig::IdentifyItem.state != sigscan::State::Ok) {
		return 0;
	}
	Batch batch {.units = units, .items = items, .targets = &targets};
	units->withNativePlayer(context, player, [](const D2RL::PluginContext* ctx, D2RL::Native::Game*, D2RL::Native::Unit* unit, void* user) noexcept {
		auto& each = *static_cast<Batch*>(user);
		each.player = reinterpret_cast<d2r::Unit*>(unit);
		for (const D2RL::UnitHandle target : *each.targets) {
			each.units->withNativeUnit(ctx, target, One, &each);
		}
	}, &batch);
	return batch.done;
}

}  // namespace native_identify
