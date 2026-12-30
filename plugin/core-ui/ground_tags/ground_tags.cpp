// pd2rX ground and vendor tags (BRODIABLO/Diablo#1539, docs/features/ground-tags.md): [GRAIL] after the ground name of a
// unique or set item the Holy Grail misses, a $ tag on items that sell well (on the ground and in the tooltip of an item the
// player has), and ($) on a magic item in a shop worth crafting. The rules and texts are common/ground_tags/tags.h; this
// file reads the game through PluginSDK services: the ground label listener, the tooltip editor and the vendor price
// listener.
//
// One engine call has no SDK service: what a vendor pays for an item that is not in a shop (the SDK reports a price only
// when the game asks for one). ItemPrice is the function the game's own shop and gold pickup call, so the price is the
// one a shop shows, price listeners included. It stops the game without the player's quest record, so there is no call
// without one (tags::CanPrice). No hook, no patch.
//
// Labels are drawn every frame. An item is read and priced when its label appears, again after its label was gone for a
// second (its sockets, durability or corruption may differ then), and an entry is checked against the item twice a second.
// An item the player has can be corrupted, repaired or socketed under the cursor, so while its tooltip shows it is read and
// priced anew twice a second.
// The Holy Grail lives in core-events: its exports give a revision, as the Compendium reads it, and the record with whether
// it is loaded. Until it is, no item is marked.
#include "part_registry.h"

#include "../../core-events/maps/catalogue_identity.h"
#include "../../core-events/maps/discovery_storage.h"
#include "../item_notes/item_notes.h"
#include "ground_tags/tags.h"
#include "log.h"
#include "pd2_engine.h"
#include "property_ids.h"

#include <D2RLPlugin/item.h>
#include <D2RLPlugin/item_interactions.h>
#include <D2RLPlugin/lifecycle.h>
#include <D2RLPlugin/shared_events.h>
#include <D2RLPlugin/stats.h>
#include <D2RLPlugin/units.h>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <atomic>
#include <cstdio>
#include <cstring>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>

namespace {

namespace tags = pd2rx::ground_tags;
namespace notes = pd2rx::item_notes;
namespace shared = D2RL::SharedEvents;
namespace trade = D2RL::ItemInteractions;
using d2r::Unit;

// 0x2c7930, the client's own sell price in the inventory grid: esi = the vendor, rdi = QuestRecord(), then the difficulty
// and the local player, `mov r9, rdi`, `mov dword [rsp+28h], 1 (sell)`, `call ItemPrice`
constexpr const char* ClientSellPrice = "8b f0 e8 ?? ?? ?? ?? 48 8b f8 e8 ?? ?? ?? ?? 0f b6 d8 e8 ?? ?? ?? ?? 8b c8 e8 ?? ?? ?? ?? "
                                        "4c 8b cf c7 44 24 28 01 00 00 00 44 8b c3 89 74 24 20 49 8b d6 48 8b c8 e8 ?? ?? ?? ??";
sigscan::Entry ItemPrice {"ItemPrice", "groundtags", sigscan::Kind::Rip, 55, 59, ClientSellPrice};
// (player, item, difficulty, that player's quest record, vendor monstats row, 0 buy / 1 sell) -> gold. The record must not be
// null: the price reads it for each quest flag of the vendor's npc.txt row, and an assertion stops the game.
using ItemPriceFn = int32_t (*)(Unit*, Unit*, int32_t, void*, int32_t, int32_t) noexcept;
// The local player's quest record for this difficulty (0x10f180: it returns a global). The client makes it when it enters a
// game, as host or guest, clears the global when it leaves, and reads it on the UI thread, where labels are drawn.
sigscan::Entry QuestRecord {"ClientQuestRecord", "groundtags", sigscan::Kind::Rip, 3, 7, ClientSellPrice};
using QuestRecordFn = void* (*)() noexcept;
constexpr int32_t AnyVendor = 0x201;  // Malah, whom the game itself prices with away from a shop. Act V: the highest limits.
                                      // Her two quest flags change what she asks, not what she pays
constexpr int32_t PriceSell = 1;

constexpr uint64_t StateMs = 250, EntryMs = 500, GoneMs = 2 * EntryMs;
constexpr size_t MaxEntries = 512;

const D2RL::PluginContext* g_context = nullptr;
const D2RL::ItemService* g_items = nullptr;
const D2RL::UnitService* g_units = nullptr;
const D2RL::StatService* g_stats = nullptr;
int g_returnsDamage = -1;  // item_attackertakesdamage

// ---- the character and the Grail, read a few times a second ----

struct State {
	uint64_t readAt = 0, generation = 0;
	D2RL::UnitHandle player = D2RL::InvalidUnitHandle;
	int difficulty = 0, level = 0;
	uint32_t playerId = 0;  // the local player's unit id
};
State g_state;

using RevisionFn = uint64_t (*)() noexcept;
using HistoryFn = bool (*)(grail::DiscoverySnapshot*, size_t) noexcept;
RevisionFn g_revision = nullptr;
HistoryFn g_history = nullptr;
uint64_t g_seenRevision = UINT64_MAX;
std::unique_ptr<grail::DiscoverySnapshot> g_found;
bool g_loaded = false;  // g_found is this character's record
tags::GrailBases g_bases[2];  // by grail::category: uniques, sets

// ---- what is known of an item ----

struct Key {
	uint32_t runtimeId, itemSeed, generationSeed, nativeFlags, quality;
	int32_t quantity;
	auto operator==(const Key&) const -> bool = default;
};
struct Entry {
	Key key {};
	uint64_t readAt = 0;
	std::string code;
	bool identified = false;
	int category = -1, ownKey = -1;  // of a unique or set item
	int price = 0;                   // 0: never tagged for its price; tags::NoPrice: not read yet
	tags::Tags tags;
	uint32_t palette = 0;
};
std::unordered_map<D2RL::ItemHandle, Entry> g_entries;  // UI thread

struct Deal {
	D2RL::ItemHandle item = D2RL::InvalidItemHandle;
	Key key {};
	int price = 0, level = 0, difficulty = 0, crafted = 0;
	bool deal = false;
};
Deal g_deal;  // the shop item last hovered. UI thread

std::string g_shopState = "no magic item seen";  // why the last magic item's tooltip was judged or not, for `ground-tags`

std::mutex g_priceLock;
// What the open shop asks, by tags::PriceKey. The game prices the stock again while a tooltip shows, in single player as
// the host: that notice has the host's handles, the tooltip the client's. The unit ids are the same.
std::unordered_map<uint64_t, int32_t> g_buyPrices;

std::atomic<uint32_t> g_labels {0}, g_reads {0}, g_prices {0}, g_grailShown {0}, g_sellShown {0}, g_dealsShown {0}, g_ownedShown {0}, g_tooLong {0};

void FindGrail() noexcept {
	HMODULE events = nullptr;
	if (g_revision != nullptr || GetModuleHandleExW(0, L"core-events.dll", &events) == 0) {  // the reference is kept
		return;
	}
	const auto revision = GetProcAddress(events, "Pd2rXDiscoveryRevision");
	const auto history = GetProcAddress(events, "Pd2rXReadLoadedDiscoveryHistory");
	if (revision != nullptr && history != nullptr) {
		std::memcpy(&g_history, &history, sizeof(g_history));
		std::memcpy(&g_revision, &revision, sizeof(g_revision));
	}
}

void ReadState(uint64_t now) noexcept {
	if (now - g_state.readAt < StateMs) {
		return;
	}
	g_state.readAt = now;
	D2RL::Units::SessionInfo session {};
	session.structSize = D2RL::Units::SessionInfoSize;
	D2RL::Units::PlayerInfo info {};
	info.structSize = D2RL::Units::PlayerInfoSize;
	if (g_units->getSessionInfo(g_context, &session) != D2RL::Units::Result::Success ||
	    g_units->getLocalPlayer(g_context, &g_state.player) != D2RL::Units::Result::Success ||
	    g_units->getPlayerInfo(g_context, g_state.player, &info) != D2RL::Units::Result::Success) {
		g_state.level = 0;  // no tags until it can be read
		return;
	}
	if (session.generation != g_state.generation) {
		g_state.generation = session.generation;
		g_entries.clear();
		g_deal = {};
	}
	g_state.difficulty = static_cast<int>(session.difficulty);
	g_state.level = static_cast<int>(info.level);
	D2RL::Units::UnitInfo self {};
	self.structSize = D2RL::Units::UnitInfoSize;
	g_state.playerId = g_units->getUnitInfo(g_context, g_state.player, &self) == D2RL::Units::Result::Success ? self.identity.id : 0;
	FindGrail();  // until core-events is there
	if (g_revision != nullptr) {
		if (const uint64_t revision = g_revision(); revision != g_seenRevision) {
			g_seenRevision = revision;
			g_loaded = g_history(g_found.get(), sizeof(*g_found));
		}
	}
}

struct PriceRead {
	D2RL::UnitHandle item;
	Unit* player;
	int difficulty;
	void* quests;
	int32_t price;
};

void __cdecl PriceItem(const D2RL::PluginContext*, D2RL::Native::Game*, D2RL::Native::Unit* native, void* user) noexcept {
	auto* read = static_cast<PriceRead*>(user);
	read->price = d2r::Engine<ItemPriceFn>(ItemPrice)(read->player, reinterpret_cast<Unit*>(native), read->difficulty, read->quests,
	                                                 AnyVendor, PriceSell);
}

void __cdecl PriceForPlayer(const D2RL::PluginContext* context, D2RL::Native::Game*, D2RL::Native::Unit* native, void* user) noexcept {
	auto* read = static_cast<PriceRead*>(user);
	read->player = reinterpret_cast<Unit*>(native);
	(void)g_units->withNativeUnit(context, read->item, PriceItem, user);
}

auto SellPrice(D2RL::UnitHandle item) noexcept -> int {
	void* const quests = d2r::Engine<QuestRecordFn>(QuestRecord)();
	if (!tags::CanPrice(g_state.player != D2RL::InvalidUnitHandle, quests != nullptr, g_state.difficulty)) {
		return tags::NoPrice;
	}
	PriceRead read {item, nullptr, g_state.difficulty, quests, tags::NoPrice};
	g_prices.fetch_add(1, std::memory_order_relaxed);
	(void)g_units->withNativeUnit(g_context, g_state.player, PriceForPlayer, &read);
	if (read.price == tags::NoPrice) {
		return tags::NoPrice;  // not called
	}
	return read.price > 0 && read.price < INT32_MAX ? read.price : 0;  // INT32_MAX: the game could not price it
}

auto KeyOf(const D2RL::Items::ItemInfo& info) noexcept -> Key {
	return {info.runtimeId, info.itemSeed, info.generationSeed, info.nativeFlags, static_cast<uint32_t>(info.quality), info.quantity};
}

// Reads a new or changed item. `quality` is the label's: the item's quality as its colour already shows it
void ReadEntry(D2RL::ItemHandle item, const D2RL::Items::ItemInfo& info, uint32_t quality, Entry* entry) {
	g_reads.fetch_add(1, std::memory_order_relaxed);
	*entry = {.key = KeyOf(info), .code = pd2rx::upgrade_note::CodeText(info.code)};
	entry->identified = (info.stateFlags & D2RL::Items::ItemStateIdentified) != 0;
	entry->category = quality == grail::uniqueQuality || quality == grail::setQuality ? grail::category(quality) : -1;
	if (entry->category >= 0) {
		// only an identified item's record is read
		entry->ownKey = entry->identified ? catalogue_identity::discoveryKey(entry->category, info.qualityRecordId) : -1;
		return;
	}
	D2RL::UnitHandle unit = D2RL::InvalidUnitHandle;
	if (entry->identified && g_units->handleFromItem(g_context, item, &unit) == D2RL::Units::Result::Success &&
	    tags::Sellable(notes::ReadFacts(g_context, item, unit, info))) {
		entry->price = SellPrice(unit);
	}
}

// `fresh`: read and price it anew at each check, not only when its key changed
auto EntryOf(D2RL::ItemHandle item, uint32_t quality, uint64_t now, bool fresh) -> Entry* {
	if (const auto known = g_entries.find(item); known != g_entries.end() && now - known->second.readAt < EntryMs) {
		return &known->second;
	}
	D2RL::Items::ItemInfo info {};
	info.structSize = D2RL::Items::ItemInfoSize;
	if (g_items->getItemInfo(g_context, item, &info) != D2RL::Items::Result::Success) {
		return nullptr;
	}
	if (g_entries.size() >= MaxEntries) {
		g_entries.clear();
	}
	Entry& entry = g_entries[item];
	if (fresh || entry.readAt == 0 || now - entry.readAt >= GoneMs || entry.price == tags::NoPrice || !(entry.key == KeyOf(info))) {
		ReadEntry(item, info, quality, &entry);
	}
	entry.readAt = now;
	entry.tags = {.sell = tags::SellTag(g_state.difficulty, g_state.level, entry.price), .price = entry.price};
	if (entry.category >= 0 && g_revision != nullptr) {
		const auto& found = (*g_found)[static_cast<size_t>(entry.category)];
		entry.tags.grail = tags::GrailMissing(g_loaded, g_bases[entry.category], entry.code, entry.identified, entry.ownKey,
		                                      [&](int key) { return found.contains(key); });
	}
	return &entry;
}

void __cdecl OnLabel(const D2RL::PluginContext*, shared::GroundItemLabelEvent* event, void*) noexcept {
	if (event == nullptr || event->item == D2RL::InvalidItemHandle || event->hidden != 0) {
		return;
	}
	g_labels.fetch_add(1, std::memory_order_relaxed);
	const uint64_t now = GetTickCount64();
	try {
		ReadState(now);
		if (g_state.level == 0) {
			return;
		}
		Entry* entry = EntryOf(event->item, event->quality, now, false);
		if (entry == nullptr || (entry->tags.sell == tags::Sell::None && !entry->tags.grail)) {
			return;
		}
		const tags::LabelEdit edit = tags::Label(entry->tags, {event->text, event->length}, event->palette);
		entry->palette = event->palette;
		// a label that cannot hold its tags stays as it is
		if (edit.prefix.size() + event->length + event->suffixLength + edit.suffix.size() + 1 > event->replacementCapacity ||
		    event->suffixLength + edit.suffix.size() + 1 > event->suffixCapacity) {
			g_tooLong.fetch_add(1, std::memory_order_relaxed);
			return;
		}
		if (!edit.prefix.empty()) {
			const std::string label = tags::WithPrefix({event->text, event->length}, edit.prefix);
			std::memcpy(event->replacement, label.c_str(), label.size() + 1);
			event->replacementLength = static_cast<uint32_t>(label.size());
			g_sellShown.fetch_add(1, std::memory_order_relaxed);
		}
		if (!edit.suffix.empty()) {
			std::memcpy(event->suffix + event->suffixLength, edit.suffix.c_str(), edit.suffix.size() + 1);
			event->suffixLength += static_cast<uint32_t>(edit.suffix.size());
			g_grailShown.fetch_add(1, std::memory_order_relaxed);
		}
	} catch (...) {
	}
}

// ---- shops ----

void __cdecl OnVendorPrice(const D2RL::PluginContext*, trade::VendorPriceEvent* event, void*) noexcept {
	if (event == nullptr || event->kind != trade::VendorPriceKind::Buy) {
		return;
	}
	D2RL::Units::UnitInfo info {}, player {};
	info.structSize = player.structSize = D2RL::Units::UnitInfoSize;
	if (g_units->getUnitInfo(g_context, event->item, &info) != D2RL::Units::Result::Success ||
	    g_units->getUnitInfo(g_context, event->player, &player) != D2RL::Units::Result::Success) {
		return;
	}
	try {
		const std::lock_guard lock(g_priceLock);
		if (g_buyPrices.size() >= MaxEntries) {
			g_buyPrices.clear();
		}
		g_buyPrices[tags::PriceKey(player.identity.id, info.identity.id)] = event->price;
	} catch (...) {
	}
}

auto BuyPrice(uint32_t item) noexcept -> int {
	const std::lock_guard lock(g_priceLock);
	const auto price = g_buyPrices.find(tags::PriceKey(g_state.playerId, item));
	return price == g_buyPrices.end() ? 0 : price->second;
}

// Prices are of one game. Not cleared where ReadState notices a new one: a shop can open, and price its stock, before that.
void __cdecl OnGameLeft(const D2RL::PluginContext*, const D2RL::Lifecycle::GameplayEvent*, void*) noexcept {
	const std::lock_guard lock(g_priceLock);
	g_buyPrices.clear();
}

void ReadDeal(D2RL::ItemHandle item, D2RL::UnitHandle unit, const D2RL::Items::ItemInfo& info, int price) {
	Deal deal {.item = item, .key = KeyOf(info), .price = price, .level = g_state.level, .difficulty = g_state.difficulty};
	if (g_deal.item == deal.item && g_deal.key == deal.key && g_deal.price == deal.price && g_deal.level == deal.level &&
	    g_deal.difficulty == deal.difficulty) {
		return;
	}
	const notes::Facts facts = notes::ReadFacts(g_context, item, unit, info);
	int32_t returned = 0;
	const bool returnsDamage = g_returnsDamage >= 0 &&
	                           g_stats->readStat(g_context, unit, static_cast<uint32_t>(g_returnsDamage), 0,
	                                             D2RL::Stats::ValueKind::Effective, &returned) == D2RL::Stats::Result::Success &&
	                           returned > 0;
	deal.crafted = notes::CraftedAffixLevel(g_context, unit, facts, deal.level);
	deal.deal = tags::IsVendorDeal(facts, returnsDamage, deal.difficulty, deal.level, price, deal.crafted);
	g_deal = deal;
}

void Replace(shared::ItemTooltipEditEvent* event, const std::string& text) noexcept {
	std::memcpy(event->replacement, text.c_str(), text.size() + 1);
	event->replacementLength = static_cast<uint32_t>(text.size());
}

// The sell tag of an item outside a shop, as its ground label has it
void TagOwned(const D2RL::PluginContext* context, D2RL::ItemHandle item, const D2RL::Items::ItemInfo& info, shared::ItemTooltipEditEvent* event) noexcept {
	try {
		const uint64_t now = GetTickCount64();
		ReadState(now);
		// the other player's side of a trade, and an item the SDK cannot place
		if (info.container == D2RL::Items::ItemContainer::Unknown ||
		    (info.container == D2RL::Items::ItemContainer::Trade && info.owner != g_state.player)) {
			return;
		}
		const Entry* entry = g_state.level == 0 ? nullptr : EntryOf(item, static_cast<uint32_t>(info.quality), now, true);
		D2RL::UnitHandle unit = D2RL::InvalidUnitHandle;
		char name[256] {};
		if (entry == nullptr || entry->tags.sell == tags::Sell::None ||
		    g_units->handleFromItem(context, item, &unit) != D2RL::Units::Result::Success ||
		    g_items->getItemName(context, unit, name, sizeof(name), nullptr) != D2RL::Items::Result::Success) {
			return;
		}
		const std::string text = tags::TagOwnedName({event->text, event->length}, name, entry->tags.sell, entry->tags.price);
		if (text.size() + 1 > event->replacementCapacity) {
			g_tooLong.fetch_add(1, std::memory_order_relaxed);
		} else if (!text.empty()) {
			Replace(event, text);
			g_ownedShown.fetch_add(1, std::memory_order_relaxed);
		}
	} catch (...) {
	}
}

void __cdecl OnBody(const D2RL::PluginContext* context, shared::ItemTooltipEditEvent* event, void*) noexcept {
	if (event == nullptr || event->part != shared::ItemTooltipEditPart::Body || event->item == D2RL::InvalidItemHandle) {
		return;
	}
	D2RL::Items::ItemInfo info {};
	info.structSize = D2RL::Items::ItemInfoSize;
	D2RL::UnitHandle unit = D2RL::InvalidUnitHandle;
	if (g_items->getItemInfo(context, event->item, &info) != D2RL::Items::Result::Success) {
		return;
	}
	if (info.container != D2RL::Items::ItemContainer::Vendor) {
		TagOwned(context, event->item, info, event);
	}
	if (info.quality != D2RL::Items::Quality::Magic) {
		return;
	}
	const auto container = static_cast<unsigned>(info.container);
	if (info.container != D2RL::Items::ItemContainer::Vendor ||
	    g_units->handleFromItem(context, event->item, &unit) != D2RL::Units::Result::Success) {
		try { g_shopState = "item " + std::to_string(info.runtimeId) + " in container " + std::to_string(container); } catch (...) {}
		return;
	}
	try {
		ReadState(GetTickCount64());
		const int price = BuyPrice(info.runtimeId);
		g_shopState = "item " + std::to_string(info.runtimeId) + " in container " + std::to_string(container) + ", price " + std::to_string(price);
		if (price <= 0 || g_state.level == 0) {
			return;
		}
		ReadDeal(event->item, unit, info, price);
		char name[256] {};
		if (!g_deal.deal || g_items->getItemName(context, unit, name, sizeof(name), nullptr) != D2RL::Items::Result::Success) {
			return;
		}
		const std::string text = tags::TagVendorName({event->text, event->length}, name);
		if (text.empty() || text.size() + 1 > event->replacementCapacity) {
			g_shopState += text.empty() ? ", a deal, but its name is not in the text" : ", a deal, but the text is full";
			return;
		}
		Replace(event, text);
		g_dealsShown.fetch_add(1, std::memory_order_relaxed);
	} catch (...) {
	}
}

// ---- `ground-tags`: what the labels on screen and the last shop item were judged by ----

auto Command(D2R::Game::Client*, const D2RL::ConsoleCommandContext* command, void*) noexcept -> D2RL::ConsoleCommandResult {
	if (command == nullptr || command->plugin == nullptr) {
		return D2RL::ConsoleCommandResult::Failed;
	}
	constexpr const char* forms[] = {"none", "$Nk", "gray ($)", "orange ($)"};
	const uint64_t now = GetTickCount64();
	char line[300];
	const auto write = [&] {
		command->plugin->WriteConsoleMessage(line);
		plog::Info("%s", line);
	};
	std::snprintf(line, sizeof(line), "ground tags: difficulty %d, level %d, grail %s (revision %llu)", g_state.difficulty, g_state.level,
	              g_revision == nullptr ? "not there" : g_loaded ? "read" : "not loaded",
	              static_cast<unsigned long long>(g_seenRevision));
	write();
	for (const auto& [handle, e] : g_entries) {
		if (now - e.readAt > 2 * EntryMs) {
			continue;  // no longer drawn
		}
		std::snprintf(line, sizeof(line), "ground tags: item %u %s quality %u %s, sells for %d, tag %s, grail %s (key %d), palette %u",
		              e.key.runtimeId, e.code.c_str(), e.key.quality, e.identified ? "identified" : "unidentified", e.price,
		              forms[static_cast<int>(e.tags.sell)], e.category < 0 ? "-" : !g_loaded ? "not loaded" : e.tags.grail ? "missing" : "recorded",
		              e.ownKey, e.palette);
		write();
	}
	std::snprintf(line, sizeof(line), "ground tags: shop: %s", g_shopState.c_str());
	write();
	if (g_deal.item != D2RL::InvalidItemHandle) {
		std::snprintf(line, sizeof(line), "ground tags: last shop item %u, price %d, level %d, difficulty %d, crafted affix level %d: %s",
		              g_deal.key.runtimeId, g_deal.price, g_deal.level, g_deal.difficulty, g_deal.crafted, g_deal.deal ? "deal" : "no deal");
		write();
	}
	return D2RL::ConsoleCommandResult::Handled;
}

// Null when everything is there, else why not
auto Start(const D2RL::PluginContext* context) -> const char* {
	if (!notes::Ready()) {
		return "no item notes tables";
	}
	sigscan::Entry* const own[] = {&ItemPrice, &QuestRecord};
	sigscan::Resolve(own, std::size(own), context->exeBase, nullptr, 0);
	if (ItemPrice.state != sigscan::State::Ok || QuestRecord.state != sigscan::State::Ok) {
		return "the price function or the quest record was not found";
	}
	const D2RL::SharedEventService* events = nullptr;
	const D2RL::ItemInteractionService* trades = nullptr;
	const D2RL::LifecycleService* lifecycle = nullptr;
	if (context->QueryService(&events) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasSharedEventServiceField(events, D2RL::SharedEventServiceGroundItemLabelFieldEnd) ||
	    !D2RL::HasSharedEventServiceField(events, D2RL::SharedEventServiceItemTooltipEditFieldEnd) ||
	    context->QueryService(&trades) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasItemInteractionServiceField(trades, D2RL::ItemInteractionServiceVendorPriceFieldEnd) ||
	    context->QueryService(&lifecycle) != D2RL::ServiceQueryResult::Success ||
	    context->QueryService(&g_items) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasItemServiceField(g_items, offsetof(D2RL::ItemService, getItemName) + sizeof(g_items->getItemName)) ||
	    context->QueryService(&g_units) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasUnitServiceField(g_units, D2RL::UnitServiceWithNativeUnitFieldEnd) ||
	    !D2RL::HasUnitServiceField(g_units, D2RL::UnitServiceGetSessionInfoFieldEnd) ||
	    context->QueryService(&g_stats) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasStatServiceField(g_stats, D2RL::StatServiceForEachStatFieldEnd)) {
		return "an SDK service is missing";
	}
	std::string uniques, sets, stats;
	if (!propids::ReadExcel(context, "uniqueitems.txt", &uniques) || !propids::ReadExcel(context, "setitems.txt", &sets) ||
	    !propids::ReadExcel(context, "itemstatcost.txt", &stats)) {
		return "a table was not read";
	}
	const auto keyOf = [](int category) {
		return [category](int record) {
			const auto* row = catalogue_identity::lookup(category, record);
			return row != nullptr && row->has(catalogue_identity::Discoverable) && row->has(catalogue_identity::Counted) ? row->identity : -1;
		};
	};
	g_bases[0] = tags::ParseGrailBases(uniques, "code", keyOf(0));
	g_bases[1] = tags::ParseGrailBases(sets, "item", keyOf(1));
	g_returnsDamage = tags::StatId(stats, "item_attackertakesdamage");
	g_found = std::make_unique<grail::DiscoverySnapshot>();
	FindGrail();
	const shared::GroundItemLabelListener label {.structSize = shared::GroundItemLabelListenerSize, .callback = OnLabel};
	const shared::ItemTooltipEditListener body {.structSize = shared::ItemTooltipEditListenerSize, .callback = OnBody};
	// after every listener that sets a price: the shop shows the last one
	const trade::VendorPriceListener price {.structSize = trade::VendorPriceListenerSize, .priority = INT32_MIN, .callback = OnVendorPrice};
	const D2RL::Lifecycle::GameplayEventListener left {.structSize = D2RL::Lifecycle::GameplayEventListenerSize,
	                                                   .kind = D2RL::Lifecycle::GameplayEventKind::GameLeft,
	                                                   .callback = OnGameLeft};
	D2RL::Lifecycle::ListenerHandle leftHandle = D2RL::Lifecycle::InvalidHandle;
	shared::ListenerHandle handle = shared::InvalidHandle;
	trade::ListenerHandle priceHandle = trade::InvalidHandle;
	return events->registerGroundItemLabelListener(context, &label, &handle) != shared::Result::Success ||
	               events->registerItemTooltipEditListener(context, &body, &handle) != shared::Result::Success ||
	               trades->registerVendorPriceListener(context, &price, &priceHandle) != trade::Result::Success ||
	               lifecycle->registerGameplayEventListener(context, &left, &leftHandle) != D2RL::Lifecycle::Result::Success
	           ? "a listener was refused"
	           : nullptr;
}

void Install(const D2RL::PluginContext* context, char* report, size_t size) noexcept {
	g_context = context;
	const char* why = nullptr;
	try {
		why = Start(context);
	} catch (...) {
		why = "out of memory";
	}
	if (why != nullptr) {
		std::snprintf(report, size, "FAILED (%s; no ground or vendor tags)", why);
		return;
	}
	(void)context->RegisterConsoleCommand("ground-tags", Command, "`ground-tags` (dev) lists the items on the ground or hovered with price, tag and Grail state.");
	std::snprintf(report, size, "ground tags (%zu unique, %zu set bases; Grail %s)", g_bases[0].keys.size(), g_bases[1].keys.size(),
	              g_revision != nullptr ? "read" : "not there: no marker");
}

void Counters(char* out, size_t size) noexcept {
	std::snprintf(out, size, "ground tags: %u labels, %u items read, %u priced; shown: %u sell, %u grail, %u vendor, %u tooltip; %u too long",
	              g_labels.load(), g_reads.load(), g_prices.load(), g_sellShown.load(), g_grailShown.load(), g_dealsShown.load(),
	              g_ownedShown.load(), g_tooLong.load());
}

parts::PartReg g_part(190, "groundtags", Install);  // after itemnotes (180), whose tables it reads
parts::CountersReg g_counters(190, Counters);

}  // namespace
