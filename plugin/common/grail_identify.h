// core-events: the Holy Grail's view of D2RLoader's "item identified" notice (BRODIABLO/Diablo#1419). The host reports a
// scroll, Cain and a gamble. It reports nothing when a plugin calls the game's identify function itself, so the Almanac
// and map Gheed's purchase (gheed_store.cpp) report their items through core-events' Pd2rXSeason14ItemIdentified.
#pragma once

#include <D2RLPlugin/api.h>
#include <D2RLPlugin/item.h>
#include <D2RLPlugin/item_interactions.h>
#include <D2RLPlugin/units.h>
#include <cstdint>

namespace grail {

struct IdentifyServices {
	const D2RL::ItemService* items = nullptr;
	const D2RL::UnitService* units = nullptr;
};

// Who identified which unique or set item: runtime unit IDs and the item's UniqueItems or SetItems row.
struct IdentifiedItem {
	uint32_t player, item, quality, record;
};

enum class NoticeRead { Ok, NotTracked, NoItem, NoPlayer };

inline auto Name(NoticeRead read) noexcept -> const char* {
	switch (read) {
		case NoticeRead::Ok: return "ok";
		case NoticeRead::NotTracked: return "not-tracked";
		case NoticeRead::NoItem: return "item-unreadable";
		case NoticeRead::NoPlayer: return "player-unreadable";
	}
	return "unknown";
}

// A unique or set item that a vendor just made for a gamble. Drops, Cube results, console items and items that a player
// sold do not pass. No notice comes for map Gheed's stock: gheed_store.cpp registers it.
inline auto IsGambleOffer(const D2RL::PluginContext* context, const IdentifyServices& services,
                          const D2RL::ItemInteractions::ItemChangeEvent& event) noexcept -> bool {
	namespace items = D2RL::Items;
	namespace changes = D2RL::ItemInteractions;
	if (event.side != changes::ItemSide::Host || event.kind != changes::ItemChangeKind::Created ||
	    event.source != changes::ItemSource::Gamble) {
		return false;
	}
	items::ItemInfo info {.structSize = items::ItemInfoSize};
	return services.items->getItemInfoForUnit(context, event.item, &info) == items::Result::Success &&
	       (info.quality == items::Quality::Unique || info.quality == items::Quality::Set);
}

inline auto ReadNotice(const D2RL::PluginContext* context, const IdentifyServices& services, const D2RL::ItemInteractions::ItemChangeEvent& event,
                       IdentifiedItem* out) noexcept -> NoticeRead {
	namespace items = D2RL::Items;
	namespace changes = D2RL::ItemInteractions;
	if (event.side != changes::ItemSide::Host || event.kind != changes::ItemChangeKind::Identified) {
		return NoticeRead::NotTracked;
	}
	items::ItemInfo info {.structSize = items::ItemInfoSize};
	if (services.items->getItemInfoForUnit(context, event.item, &info) != items::Result::Success) {
		return NoticeRead::NoItem;
	}
	if ((info.quality != items::Quality::Unique && info.quality != items::Quality::Set) || info.qualityRecordId < 0 || info.qualityRecordId >= 65536 ||
	    (info.stateFlags & items::ItemStateIdentified) == 0) {
		return NoticeRead::NotTracked;
	}
	D2RL::Units::UnitInfo player {.structSize = D2RL::Units::UnitInfoSize};
	if (event.player == D2RL::InvalidUnitHandle || services.units->getUnitInfo(context, event.player, &player) != D2RL::Units::Result::Success ||
	    player.identity.type != D2RL::Lifecycle::UnitType::Player) {
		return NoticeRead::NoPlayer;
	}
	*out = {player.identity.id, info.runtimeId, static_cast<uint32_t>(info.quality), static_cast<uint32_t>(info.qualityRecordId)};
	return NoticeRead::Ok;
}

// Null when the listener is on, else why not.
inline auto ListenForIdentify(const D2RL::PluginContext* context, IdentifyServices* services, D2RL::ItemInteractions::ItemChangeCallback callback) noexcept
	-> const char* {
	namespace changes = D2RL::ItemInteractions;
	if (context->QueryService(&services->items) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasItemServiceField(services->items, D2RL::ItemServiceUnitReadsFieldEnd)) {
		return "no item service";
	}
	if (context->QueryService(&services->units) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasUnitServiceField(services->units, D2RL::UnitServiceWithNativeUnitFieldEnd)) {
		return "no unit service";
	}
	const D2RL::ItemInteractionService* interactions = nullptr;
	if (context->QueryService(&interactions) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasItemInteractionServiceField(interactions, D2RL::ItemInteractionServiceItemChangeFieldEnd)) {
		return "no item change service";
	}
	const changes::ItemChangeListener listener {.structSize = changes::ItemChangeListenerSize,
	                                            .callback = callback,
	                                            .kindMask = 1U << static_cast<uint32_t>(changes::ItemChangeKind::Identified) |
	                                                        1U << static_cast<uint32_t>(changes::ItemChangeKind::Created),
	                                            .sideMask = 1U << static_cast<uint32_t>(changes::ItemSide::Host)};
	changes::ListenerHandle handle = changes::InvalidHandle;
	return interactions->registerItemChangeListener(context, &listener, &handle) == changes::Result::Success ? nullptr : "listener refused";
}

}  // namespace grail
