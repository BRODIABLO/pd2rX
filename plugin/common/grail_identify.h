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

// A unique or set item: its runtime unit ID, its UniqueItems or SetItems row, and what stays the same when an area unload
// gives it a new unit (BRODIABLO/Diablo#1938). The game's itemSeed does not stay.
struct ReadItem {
	uint32_t item, quality, record, generationSeed, code;
	bool identified;
};

// Who identified which unique or set item: the player's runtime unit ID and the item.
struct IdentifiedItem {
	uint32_t player;
	ReadItem item;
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

// The host's copy of a unique or set item. NotTracked: any other quality, or no valid row.
inline auto Read(const D2RL::PluginContext* context, const IdentifyServices& services, D2RL::UnitHandle item, ReadItem* out) noexcept -> NoticeRead {
	namespace items = D2RL::Items;
	items::ItemInfo info {.structSize = items::ItemInfoSize};
	if (services.items->getItemInfoForUnit(context, item, &info) != items::Result::Success) {
		return NoticeRead::NoItem;
	}
	if ((info.quality != items::Quality::Unique && info.quality != items::Quality::Set) || info.qualityRecordId < 0 || info.qualityRecordId >= 65536) {
		return NoticeRead::NotTracked;
	}
	*out = {info.runtimeId, static_cast<uint32_t>(info.quality), static_cast<uint32_t>(info.qualityRecordId), info.generationSeed, info.code,
	        (info.stateFlags & items::ItemStateIdentified) != 0};
	return NoticeRead::Ok;
}

// A unique or set item that a vendor just made for a gamble. Drops, Cube results, console items and items that a player
// sold do not pass. No notice comes for map Gheed's stock: gheed_store.cpp registers it.
inline auto IsGambleOffer(const D2RL::PluginContext* context, const IdentifyServices& services,
                          const D2RL::ItemInteractions::ItemChangeEvent& event, ReadItem* out) noexcept -> bool {
	namespace changes = D2RL::ItemInteractions;
	return event.side == changes::ItemSide::Host && event.kind == changes::ItemChangeKind::Created &&
	       event.source == changes::ItemSource::Gamble && Read(context, services, event.item, out) == NoticeRead::Ok;
}

inline auto ReadNotice(const D2RL::PluginContext* context, const IdentifyServices& services, const D2RL::ItemInteractions::ItemChangeEvent& event,
                       IdentifiedItem* out) noexcept -> NoticeRead {
	namespace changes = D2RL::ItemInteractions;
	if (event.side != changes::ItemSide::Host || event.kind != changes::ItemChangeKind::Identified) {
		return NoticeRead::NotTracked;
	}
	ReadItem item {};
	const auto read = Read(context, services, event.item, &item);
	if (read != NoticeRead::Ok) {
		return read;
	}
	if (!item.identified) {
		return NoticeRead::NotTracked;
	}
	D2RL::Units::UnitInfo player {.structSize = D2RL::Units::UnitInfoSize};
	if (event.player == D2RL::InvalidUnitHandle || services.units->getUnitInfo(context, event.player, &player) != D2RL::Units::Result::Success ||
	    player.identity.type != D2RL::Lifecycle::UnitType::Player) {
		return NoticeRead::NoPlayer;
	}
	*out = {player.identity.id, item};
	return NoticeRead::Ok;
}

// Who finished which Runeword: runtime unit IDs, and prefix slot 0, where the SDK documents the Runeword's name ID.
struct RunewordNotice {
	uint32_t maker, item, name;
};

// Each rune gives one Socketed notice, and otherItem is the item it went into. Only the last one shows a finished Runeword.
// An item made as a Runeword sends no such notice, and one that no player made has no player.
inline auto ReadRuneword(const D2RL::PluginContext* context, const IdentifyServices& services, const D2RL::ItemInteractions::ItemChangeEvent& event,
                         RunewordNotice* out) noexcept -> NoticeRead {
	namespace items = D2RL::Items;
	namespace changes = D2RL::ItemInteractions;
	if (event.side != changes::ItemSide::Host || event.kind != changes::ItemChangeKind::Socketed || event.player == D2RL::InvalidUnitHandle) {
		return NoticeRead::NotTracked;
	}
	items::ItemInfo info {.structSize = items::ItemInfoSize};
	if (event.otherItem == D2RL::InvalidUnitHandle || services.items->getItemInfoForUnit(context, event.otherItem, &info) != items::Result::Success) {
		return NoticeRead::NoItem;
	}
	if ((info.nativeFlags & items::ItemFlagRuneword) == 0) {
		return NoticeRead::NotTracked;
	}
	D2RL::Units::UnitInfo maker {.structSize = D2RL::Units::UnitInfoSize};
	if (services.units->getUnitInfo(context, event.player, &maker) != D2RL::Units::Result::Success ||
	    maker.identity.type != D2RL::Lifecycle::UnitType::Player) {
		return NoticeRead::NoPlayer;
	}
	*out = {maker.identity.id, info.runtimeId, info.prefixIds[0]};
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
	                                                        1U << static_cast<uint32_t>(changes::ItemChangeKind::Created) |
	                                                        1U << static_cast<uint32_t>(changes::ItemChangeKind::Socketed),
	                                            .sideMask = 1U << static_cast<uint32_t>(changes::ItemSide::Host)};
	changes::ListenerHandle handle = changes::InvalidHandle;
	return interactions->registerItemChangeListener(context, &listener, &handle) == changes::Result::Success ? nullptr : "listener refused";
}

}  // namespace grail
