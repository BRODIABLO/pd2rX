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

// D2R's identify, which also enters the item in the Chronicle and tells the client.
inline void One(const D2RL::PluginContext* context, D2RL::Native::Game* nativeGame, D2RL::Native::Unit* unit, void* user) noexcept {
	auto& batch = *static_cast<Batch*>(user);
	auto* game = reinterpret_cast<d2r::Game*>(nativeGame);
	auto* item = reinterpret_cast<d2r::Unit*>(unit);
	d2r::Engine<void (*)(d2r::Game*, d2r::Unit*, d2r::Unit*, int32_t) noexcept>(d2r::sig::IdentifyItem)(game, batch.player, item, 1);
	D2RL::UnitHandle handle = D2RL::InvalidUnitHandle;
	D2RL::Items::ItemInfo info {.structSize = D2RL::Items::ItemInfoSize};
	if (batch.units->handleFromNative(context, unit, &handle) == D2RL::Units::Result::Success &&
	    batch.items->getItemInfoForUnit(context, handle, &info) == D2RL::Items::Result::Success &&
	    (info.stateFlags & D2RL::Items::ItemStateIdentified) != 0) {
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
