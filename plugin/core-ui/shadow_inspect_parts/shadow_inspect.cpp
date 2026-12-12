// Shadow Inspect (BRODIABLO/Diablo#858), ported as it is from the Suite's reimagined-core-ui (#307, #661): key 9 reads the
// Shadow Warrior or Shadow Master nearest the local player and opens a paper doll of the gear it wears, each slot with the
// item's inventory art and the game's own preview tooltip. A client never receives a Shadow's items (they are not
// hirelings), so the server unit is read: in process on single player and a TCP/IP host, and over a core-ui network
// channel for a TCP/IP joiner.
// Engine entries: the toolkit's fixed 93847 RVAs (d2r::rva), behind core-ui's image gate (ADR 0004); the few the toolkit
// has no name for are below. The target is the client monster table's nearest Shadow (the game gives no hover for a
// player's own pets); client and server units share their ids, so the id found is the server unit's too.
// D2RCore's export CopyWideBaseStats copies a stat list's 16-byte entries; its first bytes are witnessed (CopyWideEntry),
// and another Core body leaves Inspect off. The server creates a Shadow's items identified with full affixes, so the stats
// read from its lists are exact. The affix stats come from the magic and runeword lists; the item's rolled defense and
// durability sit in its own base list. The preview takes no affix ids, so a magic or rare row shows the base name; set and
// unique rows name their row.
// Nothing is created in the player's inventory and no custom player page is registered. The read-only list overlay is the
// fallback when the paper doll panel cannot register or open.
#include "shadow_inspect.h"

#include "part_registry.h"

#include "log.h"
#include "pd2_engine.h"
#include "doll_layout.h"
#include "item_art.h"
#include "tooltip_text.h"

#include <D2RLPlugin/core_exports.h>
#include <D2RLPlugin/input.h>
#include <D2RLPlugin/lifecycle.h>
#include <D2RLPlugin/lifecycle_events.h>
#include <D2RLPlugin/overlay.h>
#include <D2RLPlugin/panels.h>
#include <D2RLPlugin/resources.h>
#include <D2RLPlugin/threads.h>
#include <D2RLPlugin/widgets.h>

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <new>
#include <string>
#include <vector>

namespace shadow_inspect {

namespace {

using d2r::At;
using d2r::Engine;
using d2r::Unit;

// --- Engine ---------------------------------------------------------------------------------------------------------
// The toolkit's names for the rest (rvas_93847): ClientPlayer, LocalPlayerSlot, ClientUnits, UnitClassOf, UnitStat, FindUnit,
// UnitInventory, InventoryBodyItem, ItemCode, ItemQuality, ItemLevel, UnitListByFlags, UnitListNext, and pd2_engine.h's
// UnitItemData and ItemDataFlags.
constexpr size_t UnitBuckets = 128, UnitTypeStride = 0x400;  // ClientUnits: per unit type 128 bucket heads
constexpr uint32_t ScanCap = 4096;                  // units walked per press, against a corrupt chain
constexpr uint64_t ServerGame = 0x405790;           // () -> the in-process server game, or null
constexpr uint64_t ItemFileIndex = 0x36ce70;        // (item) -> SetItems/UniqueItems row
constexpr uint64_t StatListEx = 0x34b870;           // (unit) -> its StatListEx, whose own array is the base list
// The stat block (WireStats), read as the native mercenary panel reads a hireling (image 0x69a774a9, its fill at RVA
// 0x14f3940-0x14f4700): life from UnitMaxLife and stat 6, defense from the engine's defense total below, resistances
// through DisplayedResist with the difficulty's ResistPenalty (difficultylevels.txt, record +0; +4 is the classic
// column the panel takes outside the expansion, which pd2rX never runs).
constexpr uint64_t UnitDefense = 0x347b10;  // (unit) -> defense with its bonuses; the panel's ArmorClass value
constexpr int DiffResistPenalty = 0x00;
constexpr int32_t StatLife = 6, StatFireResist = 39, StatLightResist = 41, StatColdResist = 43, StatPoisonResist = 45;
constexpr int UnitIdField = 0x08;
constexpr uint32_t FlagEthereal = 0x400000, FlagRuneword = 0x4000000;
constexpr uint32_t UnitMonster = 1;
constexpr int32_t StatLevel = 12, StatSockets = 194;
constexpr int32_t RunewordState = 171;
constexpr uint32_t ListMagic = 0x40, ListMagicAll = 0x2040;

// CopyWideBaseStats(list, out, capacity) -> n = min(the list's count at +0x38, capacity), after copying n 16-byte entries
// from the list's own array at +0x30; 0 for a null list or output, or a capacity of 0 or less. Its first 67 bytes in the
// 1.4.0 capture (d2rloader-1.4.0-20261202, D2RCore-mapped.dll, export at +0xa2ac20, unique there), up to the memcpy
// call: they include the count read at +0x38, the cap, the array read at +0x30 and the `shl r8,4` that fixes the 16-byte
// entry, so a Core with another entry size refuses. No relative operand but short jcc.
constexpr const char* CopyWideExport = "CopyWideBaseStats";
constexpr uint8_t CopyWideEntry[67] = {
    0x56, 0x48, 0x83, 0xec, 0x20, 0x45, 0x85, 0xc0, 0x41, 0x0f, 0x9e, 0xc1, 0x48, 0x85, 0xc9, 0x41, 0x0f, 0x94, 0xc2, 0x31,
    0xc0, 0x45, 0x08, 0xca, 0x75, 0x34, 0x48, 0x85, 0xd2, 0x74, 0x2f, 0x44, 0x89, 0xc0, 0x4c, 0x8b, 0x41, 0x38, 0x49, 0x39,
    0xc0, 0x49, 0x0f, 0x42, 0xc0, 0x4d, 0x85, 0xc0, 0x74, 0x1c, 0x4c, 0x8b, 0x49, 0x30, 0x49, 0x89, 0xc0, 0x49, 0xc1, 0xe0,
    0x04, 0x48, 0x89, 0xd1, 0x4c, 0x89, 0xca};
struct WideStatRecord {
	uint64_t key;  // WideStatKey: stat << 32 | layer
	int32_t value;
	uint32_t reserved;
};
static_assert(sizeof(WideStatRecord) == 16);
using CopyWideFn = int32_t (*)(void* list, WideStatRecord* out, int32_t capacity) noexcept;
constexpr int32_t CopyCapacity = 256;

// --- State ----------------------------------------------------------------------------------------------------------
const D2RL::PluginContext* g_context = nullptr;
const D2RL::ThreadService* g_threads = nullptr;
const D2RL::ItemService* g_items = nullptr;
const D2RL::InputService* g_input = nullptr;
const D2RL::OverlayService* g_overlay = nullptr;
const D2RL::NetworkService* g_network = nullptr;
const D2RL::PanelService* g_panels = nullptr;
const D2RL::WidgetService* g_widgets = nullptr;
D2RL::Panels::RegistrationHandle g_doll = D2RL::Panels::InvalidHandle;  // the paper doll panel, once registered
D2RL::Network::ChannelHandle g_channel = D2RL::Network::InvalidChannelHandle;
CopyWideFn g_copyWide = nullptr;

std::atomic<bool> g_open{false};
std::atomic<bool> g_dollShown{false};  // the paper doll, not the list overlay, shows this press's rows
std::atomic<uint32_t> g_seq{0};
std::atomic<uint32_t> g_pendingId{0};  // a joiner's request waiting for the channel to connect
std::atomic<bool> g_drawFailureLogged{false};
std::atomic<bool> g_orderLogged{false};
// No per-event disk logging (pd2rX AGENTS.md): the press and verdict lines a live check reads stop after MaxInspectLogs
// each per process; the per-item art and panel lines need PD2R_SHADOW_INSPECT_TRACE=1 at load, as legacy_cel_cache's trace.
constexpr uint32_t MaxInspectLogs = 16;
std::atomic<uint32_t> g_pressLogs{0};
std::atomic<uint32_t> g_verdictLogs{0};
bool g_trace = false;  // set once in Install

struct Row {
	uint8_t bodyLoc = 0;
	char code = '0';       // the quality's color code
	uint32_t itemCode = 0;  // the base's item code, four characters, first in the low byte
	int32_t quality = 0;    // the native quality
	std::string name;
	std::vector<tooltip_text::Line> lines;  // the tooltip in the game's order (the 1.4.0 preview writes it bottom-up)
};

std::mutex g_mutex;  // guards everything below
std::string g_title;
std::vector<Row> g_rows;
uint8_t g_received[MaxBlob];
uint32_t g_receivedSize = 0;
uint32_t g_receivedSeq = 0;

auto Now() noexcept -> uint64_t {
	return GetTickCount64();
}

void Console(const char* text) noexcept {
	g_context->WriteConsoleMessage(text);
}

// --- Target ---------------------------------------------------------------------------------------------------------
auto UnitTile(Unit* unit, int32_t& x, int32_t& y) noexcept -> bool {
	return unit != nullptr && d2r::UnitXY(unit, &x, &y);
}

// The id of the Shadow nearest the local player in the client monster table, or InvalidUnit. Plain data only, so the
// table walk can sit under SEH: a unit freed mid-walk ends the press, not the game.
constexpr uint32_t InvalidUnit = UINT32_MAX;
auto NearestShadow() noexcept -> uint32_t {
	__try {
		Unit* player = Engine<Unit* (*)(uint32_t) noexcept>(d2r::rva::ClientPlayer)(
			Engine<uint32_t (*)() noexcept>(d2r::rva::LocalPlayerSlot)());
		int32_t px = 0, py = 0;
		if (!UnitTile(player, px, py)) {
			return InvalidUnit;
		}
		auto* const buckets = reinterpret_cast<Unit* const*>(d2r::imageBase + d2r::rva::ClientUnits + UnitTypeStride * UnitMonster);
		uint32_t best = InvalidUnit, walked = 0;
		int64_t bestDistance = -1;
		for (size_t i = 0; i < UnitBuckets; ++i) {
			for (Unit* unit = buckets[i]; unit != nullptr && walked < ScanCap; ++walked) {
				Unit* const next = At<Unit*>(unit, d2r::rva::UnitListNext);
				int32_t x = 0, y = 0;
				if (UnitTile(unit, x, y)) {
					const int32_t monsterClass =
					    Engine<int32_t (*)(Unit*, const char*, int32_t) noexcept>(d2r::rva::UnitClassOf)(unit, __FILE__, __LINE__);
					const int64_t distance = ShadowDistance2(monsterClass, x, y, px, py);
					if (distance >= 0 && (bestDistance < 0 || distance < bestDistance)) {
						best = At<uint32_t>(unit, UnitIdField);
						bestDistance = distance;
					}
				}
				unit = next != unit ? next : nullptr;
			}
		}
		return best;
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		return InvalidUnit;
	}
}

// --- Reading (game thread) ------------------------------------------------------------------------------------------
// Adds a list's stats into `stats`, up to `capacity` distinct ones. False when anything was dropped: the copy fills
// at most CopyCapacity records, so a full buffer counts as cut.
auto AddList(void* list, WireStat* stats, uint32_t& count, uint32_t capacity) noexcept -> bool {
	if (list == nullptr) {
		return true;
	}
	WideStatRecord records[CopyCapacity];
	const int32_t copied = g_copyWide(list, records, CopyCapacity);
	bool complete = copied < CopyCapacity;
	for (int32_t i = 0; i < std::clamp(copied, 0, CopyCapacity); ++i) {
		uint16_t statId = 0, layer = 0;
		complete &= SplitWideKey(records[i].key, statId, layer) &&
		            AddStat(stats, count, capacity, statId, layer, records[i].value);
	}
	return complete;
}

// Writes one item's WireItem and stats at `out` (room for MaxStatsPerItem + MaxBaseStatsPerItem stats) and returns
// the bytes written. Every Shadow item, on the host and for a joiner's reply,
// goes through this one reader.
auto ReadItem(Unit* item, uint8_t loc, uint8_t* out) noexcept -> uint32_t {
	auto* wire = reinterpret_cast<WireItem*>(out);
	auto* stats = reinterpret_cast<WireStat*>(out + sizeof(WireItem));
	const auto statList = Engine<void* (*)(Unit*, int32_t, uint32_t) noexcept>(d2r::rva::UnitListByFlags);
	const auto stat = Engine<int32_t (*)(Unit*, int32_t, int32_t) noexcept>(d2r::rva::UnitStat);
	const int32_t quality = Engine<int32_t (*)(Unit*) noexcept>(d2r::rva::ItemQuality)(item);
	const void* data = Engine<void* (*)(Unit*) noexcept>(d2r::rva::UnitItemData)(item);
	const uint32_t flags = data != nullptr ? At<uint32_t>(data, d2r::rva::ItemDataFlags) : 0;
	uint32_t count = 0;
	void* magic = statList(item, 0, ListMagicAll);
	if (magic == nullptr) {
		magic = statList(item, 0, ListMagic);
	}
	bool complete = AddList(magic, stats, count, MaxStatsPerItem);
	const bool runeword = (flags & FlagRuneword) != 0;
	if (runeword) {
		void* words = statList(item, RunewordState, ListMagic);
		if (words != magic) {
			complete &= AddList(words, stats, count, MaxStatsPerItem);
		}
	}
	uint32_t baseCount = 0;
	void* base = Engine<void* (*)(Unit*) noexcept>(StatListEx)(item);
	complete &= AddList(base, stats + count, baseCount, MaxBaseStatsPerItem);
	if (!complete) {
		plog::Info("core-ui: inspect cut the stat list of the %s item (caps %u affix, %u base).", SlotName(loc),
		           MaxStatsPerItem, MaxBaseStatsPerItem);
	}
	*wire = {loc,
	         static_cast<uint8_t>(quality),
	         static_cast<uint8_t>(WireStateIdentified | ((flags & FlagEthereal) != 0 ? WireStateEthereal : 0)),
	         static_cast<uint8_t>(count),
	         Engine<uint32_t (*)(Unit*) noexcept>(d2r::rva::ItemCode)(item),
	         QualityRecord(PreviewQuality(quality), Engine<uint32_t (*)(Unit*) noexcept>(ItemFileIndex)(item)),
	         Engine<uint32_t (*)(Unit*) noexcept>(d2r::rva::ItemLevel)(item),
	         static_cast<uint32_t>(std::max(0, stat(item, StatSockets, 0))),
	         static_cast<uint8_t>(baseCount),
	         static_cast<uint8_t>((complete ? 0 : WireStatsCut) | (runeword ? WireRuneword : 0))};
	return sizeof(WireItem) + (count + baseCount) * sizeof(WireStat);
}

// Writes the Shadow's WireStats at `out` and returns its size. Each resistance: the stat, its max-resist stat (the next
// id) and the difficulty's penalty.
auto ReadStats(d2r::Game* game, Unit* unit, uint8_t* out) noexcept -> uint32_t {
	const auto stat = Engine<int32_t (*)(Unit*, int32_t, int32_t) noexcept>(d2r::rva::UnitStat);
	const auto* difficulty = Engine<const uint8_t* (*)(uint32_t, int32_t) noexcept>(d2r::rva::DifficultyRecord)(
	    d2r::DataFlag(game), At<uint8_t>(game, d2r::rva::GameDifficulty));
	const int32_t penalty = difficulty != nullptr ? At<int32_t>(difficulty, DiffResistPenalty) : 0;
	const auto resist = [&](int32_t id) { return DisplayedResist(stat(unit, id, 0), stat(unit, id + 1, 0), penalty); };
	const WireStats stats{stat(unit, StatLife, 0) >> 8,
	                      Engine<int32_t (*)(Unit*) noexcept>(d2r::rva::UnitMaxLife)(unit) >> 8,
	                      Engine<int32_t (*)(Unit*) noexcept>(UnitDefense)(unit),
	                      resist(StatFireResist),
	                      resist(StatColdResist),
	                      resist(StatLightResist),
	                      resist(StatPoisonResist)};
	std::memcpy(out, &stats, sizeof(stats));
	return sizeof(stats);
}

// Writes the reading of server unit `id` into `out` and returns its size.
auto ReadShadow(uint32_t id, uint8_t* out) noexcept -> uint32_t {
	auto* header = reinterpret_cast<WireHeader*>(out);
	*header = {WireVersion, ReadStatus::Ok, 0, 0, -1, 0, id};
	uint32_t size = sizeof(WireHeader);
	void* game = Engine<void* (*)() noexcept>(ServerGame)();
	if (game == nullptr) {
		header->status = ReadStatus::NoGame;
		return size;
	}
	Unit* unit = Engine<Unit* (*)(void*, uint32_t, uint32_t) noexcept>(d2r::rva::FindUnit)(game, UnitMonster, id);
	if (unit == nullptr) {
		header->status = ReadStatus::NoUnit;
		return size;
	}
	header->monsterClass = Engine<int32_t (*)(Unit*, const char*, int32_t) noexcept>(d2r::rva::UnitClassOf)(unit, __FILE__, __LINE__);
	if (!IsShadow(header->monsterClass)) {
		header->status = ReadStatus::NotShadow;
		return size;
	}
	const auto stat = Engine<int32_t (*)(Unit*, int32_t, int32_t) noexcept>(d2r::rva::UnitStat);
	header->level = stat(unit, StatLevel, 0);
	size += ReadStats(static_cast<d2r::Game*>(game), unit, out + size);
	void* inventory = Engine<void* (*)(Unit*, const char*, int32_t) noexcept>(d2r::rva::UnitInventory)(unit, __FILE__, __LINE__);
	if (inventory == nullptr) {
		return size;
	}
	for (const uint8_t loc : SlotOrder) {
		Unit* item = Engine<Unit* (*)(void*, int32_t) noexcept>(d2r::rva::InventoryBodyItem)(inventory, loc);
		if (item != nullptr) {
			size += ReadItem(item, loc, out + size);
			++header->itemCount;
		}
	}
	return size;
}

// --- Tooltips (UI thread) -------------------------------------------------------------------------------------------
// The tooltip's text reading (color escapes, bottom-up order) is tooltip_text.h.

// Hex of the first bytes of a text, for the one-time tooltip format line in the log.
auto HexHead(const char* text, size_t count) -> std::string {
	std::string out;
	char byte[4];
	for (size_t i = 0; i < count && text[i] != '\0'; ++i) {
		std::snprintf(byte, sizeof(byte), "%02x", static_cast<unsigned char>(text[i]));
		out += out.empty() ? "" : " ";
		out += byte;
	}
	return out;
}

// The preview takes the affix stats only: it supplies the base's own defense and durability itself.
auto PreviewText(const ItemSnapshot& item, char* text, uint32_t size) noexcept -> D2RL::Items::Result {
	D2RL::Items::ItemPreviewStat preview[MaxStatsPerItem];
	uint32_t count = 0;
	for (const Stat& stat : item.stats) {
		if (!stat.base && count < MaxStatsPerItem) {
			preview[count++] = {stat.statId, stat.layer, stat.value};
		}
	}
	D2RL::Items::ItemPreviewSpec spec{};
	spec.structSize = D2RL::Items::ItemPreviewSpecSize;
	spec.code = item.code;
	spec.quality = PreviewQuality(item.quality);
	spec.qualityRecordId = item.qualityRecordId;
	spec.runewordRecordId = UINT32_MAX;
	spec.itemLevel = item.itemLevel;
	spec.stateFlags = WireStateIdentified | (item.ethereal ? WireStateEthereal : 0);
	spec.socketCount = item.sockets;
	spec.statCount = count;
	spec.stats = preview;
	uint32_t required = 0;
	return g_items->getItemPreviewTooltip(g_context, &spec, text, size, &required);
}

auto CodeText(uint32_t code) -> std::string {
	std::string text;
	for (int i = 0; i < 4; ++i) {
		const char c = static_cast<char>((code >> (8 * i)) & 0xff);
		if (c != ' ' && c != '\0') {
			text.push_back(c);
		}
	}
	return text;
}

auto MonsterName(int32_t monsterClass) noexcept -> const char* {
	return monsterClass == static_cast<int32_t>(ShadowMaster) ? "Shadow Master" : "Shadow Warrior";
}

// --- The paper doll (UI thread) -------------------------------------------------------------------------------------
auto ChildOf(D2RL::Widgets::WidgetHandle parent, const std::string& name) noexcept -> D2RL::Widgets::WidgetHandle {
	D2RL::Widgets::WidgetHandle handle = D2RL::Widgets::InvalidHandle;
	return g_widgets->findWidget(g_context, parent, name.c_str(), &handle) == D2RL::Widgets::Result::Success
	           ? handle
	           : D2RL::Widgets::InvalidHandle;
}

auto DollOpen() noexcept -> bool {
	D2RL::Panels::PanelInfo info{};
	info.structSize = D2RL::Panels::PanelInfoSize;
	return g_doll != D2RL::Panels::InvalidHandle && g_panels->getPanelInfo(g_context, g_doll, &info) == D2RL::Panels::Result::Success &&
	       info.presentationState == D2RL::Panels::PresentationState::Open;
}

void CloseDoll() noexcept {
	if (g_doll != D2RL::Panels::InvalidHandle && DollOpen()) {
		g_panels->closePanel(g_context, g_doll);
	}
	g_dollShown.store(false);
}

// Opens the doll and puts each row's art and tooltip on its slot. False when the panel cannot open (the list overlay then
// shows the rows). The log line it writes is the check's verdict: items placed and items with art.
// One stat row's value text, as the mercenary panel writes it ("%d / %d" for life, "%d" for the rest).
auto StatText(doll::StatRow row, const UnitStats& stats) -> std::string {
	char text[32];
	switch (row) {
	case doll::StatRow::Life: std::snprintf(text, sizeof(text), "%d / %d", stats.life, stats.maxLife); break;
	case doll::StatRow::Defense: std::snprintf(text, sizeof(text), "%d", stats.defense); break;
	case doll::StatRow::Fire: std::snprintf(text, sizeof(text), "%d", stats.fire); break;
	case doll::StatRow::Cold: std::snprintf(text, sizeof(text), "%d", stats.cold); break;
	case doll::StatRow::Lightning: std::snprintf(text, sizeof(text), "%d", stats.lightning); break;
	case doll::StatRow::Poison: std::snprintf(text, sizeof(text), "%d", stats.poison); break;
	}
	return text;
}

auto ShowDoll(const char* title, const std::vector<Row>& rows, const UnitStats& stats) noexcept -> bool {
	if (g_doll == D2RL::Panels::InvalidHandle || g_widgets == nullptr) {
		return false;
	}
	const auto opened = g_panels->openPanel(g_context, g_doll);
	if (g_trace) {
		plog::Info("core-ui: inspect openPanel returned %u.", static_cast<uint32_t>(opened));
	}
	D2RL::Widgets::WidgetHandle panel = D2RL::Widgets::InvalidHandle;
	const auto found = opened == D2RL::Panels::Result::Success ? g_widgets->findPanel(g_context, doll::PanelName, &panel)
	                                                              : D2RL::Widgets::Result::NotFound;
	if (opened != D2RL::Panels::Result::Success || found != D2RL::Widgets::Result::Success) {
		plog::Info("core-ui: inspect could not open the paper doll (panel result %u, widget result %u); the list shows the gear.",
		           static_cast<uint32_t>(opened), static_cast<uint32_t>(found));
		CloseDoll();
		return false;
	}
	if (const auto heading = ChildOf(panel, "Title"); heading != D2RL::Widgets::InvalidHandle) {
		g_widgets->setText(g_context, heading, title);
	}
	for (const doll::StatLine& line : doll::StatLines) {
		if (const auto value = ChildOf(panel, line.valueName); value != D2RL::Widgets::InvalidHandle) {
			g_widgets->setText(g_context, value, StatText(line.row, stats).c_str());
		}
	}
	for (const doll::Slot& slot : doll::Slots) {  // an earlier press's art and tooltips go first
		const D2RL::Widgets::Rect box{slot.x, slot.y, slot.w, slot.h};
		if (const auto art = ChildOf(panel, doll::ArtName(slot)); art != D2RL::Widgets::InvalidHandle) {
			g_widgets->setImageSprite(g_context, art, "", &box);
		}
		if (const auto hit = ChildOf(panel, doll::HitName(slot)); hit != D2RL::Widgets::InvalidHandle) {
			g_widgets->setTooltipText(g_context, hit, "");
		}
	}
	uint32_t placed = 0, withArt = 0;
	for (const Row& row : rows) {
		const doll::Slot* slot = doll::SlotOf(row.bodyLoc);
		if (slot == nullptr) {
			continue;
		}
		++placed;
		const item_art::Choice choice = item_art::Choose(row.itemCode, row.quality, row.name);
		const auto art = ChildOf(panel, doll::ArtName(*slot));
		const auto hit = ChildOf(panel, doll::HitName(*slot));
		auto sprite = D2RL::Widgets::Result::NotFound;
		std::string path;
		if (choice.asset != nullptr && art != D2RL::Widgets::InvalidHandle) {
			path = item_art::SpritePath(choice);
			const D2RL::Widgets::Rect box{slot->x, slot->y, slot->w, slot->h};
			sprite = g_widgets->setImageSprite(g_context, art, path.c_str(), &box);
			withArt += sprite == D2RL::Widgets::Result::Success ? 1 : 0;
		}
		auto tip = D2RL::Widgets::Result::NotFound;
		if (hit != D2RL::Widgets::InvalidHandle) {
			tip = g_widgets->setTooltipText(g_context, hit, tooltip_text::JoinRaw(row.lines).c_str());
		}
		if (g_trace) {
			plog::Info("core-ui: inspect art %s: %s \"%s\", %s %s (sprite result %u, tooltip result %u).",
			           SlotName(row.bodyLoc), CodeText(row.itemCode).c_str(), row.name.c_str(),
			           item_art::SourceName(choice.source), path.empty() ? "-" : path.c_str(), static_cast<uint32_t>(sprite),
			           static_cast<uint32_t>(tip));
		}
	}
	if (g_verdictLogs.fetch_add(1) < MaxInspectLogs) {
		plog::Info("core-ui: inspect opened the paper doll for %s: %u items placed, %u with art.", title, placed, withArt);
	}
	return true;
}

void BuildRows(const uint8_t* blob, uint32_t size) {
	WireHeader header{};
	Snapshot snapshot;
	if (!DecodeReading(blob, size, header, snapshot)) {
		Console("core-ui: Inspect got a reading it cannot read (another format, or cut short).");
		g_open.store(false);
		return;
	}
	if (header.status != ReadStatus::Ok) {
		Console(header.status == ReadStatus::NotShadow ? "core-ui: Inspect shows Shadow Warriors and Shadow Masters only."
		        : header.status == ReadStatus::NoUnit  ? "core-ui: Inspect could not find that monster on the server."
		                                               : "core-ui: Inspect has no server game to read.");
		g_open.store(false);
		return;
	}
	std::vector<Row> rows;
	static char text[16384];
	for (const ItemSnapshot& item : snapshot.items) {
		Row row;
		row.bodyLoc = static_cast<uint8_t>(item.location);
		row.code = QualityCode(item.quality);
		row.itemCode = item.code;
		row.quality = static_cast<int32_t>(item.quality);
		const D2RL::Items::Result result = PreviewText(item, text, sizeof(text));
		if (result == D2RL::Items::Result::Success) {
			row.lines = tooltip_text::Split(text);  // kept in the game's order: setTooltipText renders it as the game does
			if (!g_orderLogged.exchange(true) && !row.lines.empty()) {
				const size_t length = std::strlen(text);
				plog::Info("core-ui: inspect tooltip read %s; first line \"%s\" (code %c), last line \"%s\" (code %c), "
				           "quality code %c; first bytes %s; last bytes %s.",
				           tooltip_text::BottomUp(row.lines, row.code) ? "bottom-up" : "top-down", row.lines.front().text.c_str(),
				           row.lines.front().code != 0 ? row.lines.front().code : '-', row.lines.back().text.c_str(),
				           row.lines.back().code != 0 ? row.lines.back().code : '-', row.code, HexHead(text, 24).c_str(),
				           HexHead(text + (length > 32 ? length - 32 : 0), 32).c_str());
			}
		}
		if (row.lines.empty()) {
			char fallback[96];
			std::snprintf(fallback, sizeof(fallback), "%s (quality %u, %u stats; preview result %u)", CodeText(item.code).c_str(),
			              item.quality, static_cast<uint32_t>(item.stats.size()), static_cast<uint32_t>(result));
			row.lines.push_back({row.code, fallback, fallback});
		}
		row.name = row.lines[tooltip_text::NameIndex(row.lines, row.code)].text;
		rows.push_back(std::move(row));
	}

	char title[96];
	std::snprintf(title, sizeof(title), "%s, level %d", MonsterName(header.monsterClass), header.level);
	char line[300];
	std::snprintf(line, sizeof(line), "Inspect: %s, %zu item%s.", title, rows.size(), rows.size() == 1 ? "" : "s");
	Console(line);
	const UnitStats& stats = snapshot.stats;
	std::snprintf(line, sizeof(line), "  Life %d / %d, defense %d, resists fire %d, cold %d, lightning %d, poison %d.",
	              stats.life, stats.maxLife, stats.defense, stats.fire, stats.cold, stats.lightning, stats.poison);
	Console(line);
	for (const Row& row : rows) {
		std::string joined;
		for (const tooltip_text::Line& part : tooltip_text::TopDown(row.lines, row.code)) {  // a display copy, name first
			joined += joined.empty() ? "" : " | ";
			joined += part.text;
		}
		std::snprintf(line, sizeof(line), "  %s: %s", SlotName(row.bodyLoc), joined.c_str());
		Console(line);
	}
	if (ShowDoll(title, rows, stats)) {
		g_dollShown.store(true);
		g_open.store(false);  // the panel is the open state now; the list overlay stays closed
		return;
	}
	g_dollShown.store(false);
	if (g_verdictLogs.fetch_add(1) < MaxInspectLogs) {
		plog::Info("core-ui: inspect opened the list for %s: %zu item%s.", title, rows.size(), rows.size() == 1 ? "" : "s");
	}
	std::lock_guard lock(g_mutex);
	g_title = title;
	g_rows = std::move(rows);
}

void __cdecl BuildOnUi(const D2RL::PluginContext*, void*) noexcept {
	uint8_t blob[MaxBlob];
	uint32_t size = 0;
	{
		std::lock_guard lock(g_mutex);
		if (g_receivedSeq != g_seq.load()) {
			return;  // an older press's reading
		}
		size = g_receivedSize;
		std::memcpy(blob, g_received, size);
	}
	if (g_open.load()) {
		BuildRows(blob, size);
	}
}

void Deliver(uint32_t seq, const uint8_t* blob, uint32_t size) noexcept {
	{
		std::lock_guard lock(g_mutex);
		g_receivedSeq = seq;
		g_receivedSize = std::min(size, MaxBlob);
		std::memcpy(g_received, blob, g_receivedSize);
	}
	if (g_threads->runOnUiThread(g_context, BuildOnUi, nullptr) != D2RL::Threads::Result::Success) {
		plog::Info("core-ui: inspect could not queue the tooltips.");
	}
}

// --- Local read (single player, TCP/IP host) ------------------------------------------------------------------------
void __cdecl ReadOnGame(const D2RL::PluginContext*, void* userData) noexcept {
	static uint8_t blob[MaxBlob];
	const auto id = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(userData));
	Deliver(g_seq.load(), blob, ReadShadow(id, blob));
}

// --- Network (TCP/IP joiner -> host) --------------------------------------------------------------------------------
struct HostJob {
	D2RL::Network::PeerHandle peer;
	Request request;
};

void __cdecl ServeOnGame(const D2RL::PluginContext* context, void* userData) noexcept {
	auto* job = static_cast<HostJob*>(userData);
	static uint8_t blob[MaxBlob];
	const uint32_t total = ReadShadow(job->request.unitId, blob);
	uint8_t packet[D2RL::Network::MaxPayloadSize];
	for (uint32_t offset = 0; offset < total; offset += ChunkData) {
		const uint32_t part = std::min(ChunkData, total - offset);
		const ChunkHeader chunk{job->request.seq, static_cast<uint16_t>(offset), static_cast<uint16_t>(total)};
		std::memcpy(packet, &chunk, sizeof(chunk));
		std::memcpy(packet + sizeof(chunk), blob + offset, part);
		const auto sent = g_network->sendToClient(context, g_channel, job->peer, MessageChunk, packet,
		                                          static_cast<uint32_t>(sizeof(chunk) + part));
		if (sent != D2RL::Network::Result::Success) {
			plog::Info("core-ui: inspect reply stopped at byte %u of %u (network result %u).", offset, total,
			           static_cast<uint32_t>(sent));
			break;
		}
	}
	delete job;
}

void __cdecl OnHostMessage(const D2RL::PluginContext* context, D2RL::Network::ChannelHandle, D2RL::Network::PeerHandle peer,
                           uint16_t messageId, const void* data, uint32_t size, void*) noexcept {
	if (messageId != MessageRequest || data == nullptr || size < sizeof(Request)) {
		return;
	}
	auto* job = new (std::nothrow) HostJob{peer, {}};
	if (job == nullptr) {
		return;
	}
	std::memcpy(&job->request, data, sizeof(Request));
	if (g_threads->runOnGameThread(context, ServeOnGame, job) != D2RL::Threads::Result::Success) {
		delete job;
	}
}

void __cdecl OnClientMessage(const D2RL::PluginContext*, D2RL::Network::ChannelHandle, uint16_t messageId, const void* data,
                             uint32_t size, void*) noexcept {
	if (messageId != MessageChunk || data == nullptr || size < sizeof(ChunkHeader)) {
		return;
	}
	ChunkHeader chunk;
	std::memcpy(&chunk, data, sizeof(chunk));
	const uint32_t part = size - static_cast<uint32_t>(sizeof(chunk));
	static uint8_t assembly[MaxBlob];
	static uint32_t assembled = 0;
	if (chunk.seq != g_seq.load() || chunk.total > MaxBlob || chunk.offset + part > chunk.total) {
		return;
	}
	if (chunk.offset == 0) {
		assembled = 0;
	}
	if (chunk.offset != assembled) {
		return;  // a chunk went missing; this reading is dropped
	}
	std::memcpy(assembly + chunk.offset, static_cast<const uint8_t*>(data) + sizeof(chunk), part);
	assembled += part;
	if (assembled == chunk.total) {
		Deliver(chunk.seq, assembly, assembled);
	}
}

void SendRequest(uint32_t seq, uint32_t id) noexcept {
	const Request request{seq, id};
	const auto sent = g_network->sendToHost(g_context, g_channel, MessageRequest, &request, sizeof(request));
	if (sent != D2RL::Network::Result::Success) {
		char line[128];
		std::snprintf(line, sizeof(line), "core-ui: Inspect could not ask the host (network result %u).",
		              static_cast<uint32_t>(sent));
		Console(line);
		g_open.store(false);
	}
}

void __cdecl OnConnection(const D2RL::PluginContext*, const D2RL::Network::ConnectionEvent* event, void*) noexcept {
	if (event == nullptr || g_pendingId.load() == 0) {
		return;
	}
	if (event->state == D2RL::Network::ConnectionState::Connected) {
		SendRequest(g_seq.load(), g_pendingId.exchange(0));
	} else if (event->state == D2RL::Network::ConnectionState::Rejected) {
		g_pendingId.store(0);
		g_open.store(false);
		Console("core-ui: Inspect is unavailable here: the host has no matching core-ui Core UI.");
	}
}

void AskHost(uint32_t seq, uint32_t id) noexcept {
	if (g_network == nullptr || g_channel == D2RL::Network::InvalidChannelHandle) {
		Console("core-ui: Inspect needs the host to read the Shadow, and the network channel is unavailable.");
		g_open.store(false);
		return;
	}
	D2RL::Network::ChannelInfo info{};
	info.structSize = D2RL::Network::ChannelInfoSize;
	if (g_network->getChannelInfo(g_context, g_channel, &info) == D2RL::Network::Result::Success &&
	    info.connectionState == D2RL::Network::ConnectionState::Connected) {
		SendRequest(seq, id);
		return;
	}
	g_pendingId.store(id);
	const auto connect = g_network->connectToHost(g_context, g_channel);
	if (connect == D2RL::Network::Result::Busy) {
		// The client has not processed the host's transport packet yet; nothing was sent.
		g_pendingId.store(0);
		g_open.store(false);
		Console("core-ui: Inspect is still connecting to the host; press it again in a moment.");
	} else if (connect != D2RL::Network::Result::Success) {
		g_pendingId.store(0);
		g_open.store(false);
		char line[128];
		std::snprintf(line, sizeof(line), "core-ui: Inspect could not reach the host (network result %u).",
		              static_cast<uint32_t>(connect));
		Console(line);
	}
}

template <class Service>
auto Query(const Service*& service, bool (*has)(const Service*, uint32_t), uint32_t required) noexcept -> bool {
	if (g_context->QueryService(&service) != D2RL::ServiceQueryResult::Success || !has(service, required)) {
		service = nullptr;
	}
	return service != nullptr;
}

// --- Action ---------------------------------------------------------------------------------------------------------
// UI thread: the panel calls need it, and the press reads the panel's state. A close by Escape or the close button leaves
// no signal, so the panel is asked.
void __cdecl PressOnUi(const D2RL::PluginContext*, void*) noexcept {
	if (DollOpen()) {
		CloseDoll();
		g_open.store(false);
		return;
	}
	g_dollShown.store(false);
	if (g_open.exchange(false)) {
		return;
	}
	const uint32_t id = NearestShadow();
	if (id == InvalidUnit) {
		Console("core-ui: no Shadow Warrior or Shadow Master near you to inspect.");
		if (g_pressLogs.fetch_add(1) < MaxInspectLogs) {
			plog::Info("core-ui: inspect found no Shadow near the player.");
		}
		return;
	}
	if (g_pressLogs.fetch_add(1) < MaxInspectLogs) {
		plog::Info("core-ui: inspect picked Shadow unit %u, the nearest to the player.", id);
	}
	const uint32_t seq = g_seq.fetch_add(1) + 1;
	{
		std::lock_guard lock(g_mutex);
		g_title = "Reading...";
		g_rows.clear();
	}
	g_open.store(true);
	const auto local = g_threads->runOnGameThread(g_context, ReadOnGame, reinterpret_cast<void*>(static_cast<uintptr_t>(id)));
	if (local == D2RL::Threads::Result::Unavailable) {
		AskHost(seq, id);  // a TCP/IP joiner: no server game here
	} else if (local != D2RL::Threads::Result::Success) {
		g_open.store(false);
		Console("core-ui: Inspect could not queue the read.");
	}
}

auto __cdecl OnInspect(const D2RL::PluginContext* context, const D2RL::Input::ActionEvent* event, void*) noexcept
	-> D2RL::Input::ActionResult {
	if (!D2RL::Input::HasActionEventField(event, D2RL::Input::ActionEventRequiredSize) ||
	    event->kind != D2RL::Input::ActionEventKind::Pressed) {
		return D2RL::Input::ActionResult::Ignored;
	}
	if (const auto queued = g_threads->runOnUiThread(context, PressOnUi, nullptr); queued != D2RL::Threads::Result::Success) {
		plog::Info("core-ui: inspect could not queue the press on the UI thread (result %u); nothing opened.",
		           static_cast<uint32_t>(queued));  // the panel and widget calls belong to the UI thread
	}
	return D2RL::Input::ActionResult::Handled;
}

// --- Panel ----------------------------------------------------------------------------------------------------------
auto ColorOf(char code, float alpha = 1.0f) noexcept -> D2RL::Overlay::Color {
	const Rgb rgb = CodeColor(code);
	return {rgb.r, rgb.g, rgb.b, alpha};
}

void LogDraw(D2RL::Overlay::Result result) noexcept {
	if (result != D2RL::Overlay::Result::Success && !g_drawFailureLogged.exchange(true)) {
		plog::Info("core-ui: inspect panel draw failed (overlay result %u); the console lists the gear.",
		           static_cast<uint32_t>(result));
	}
}

auto Measure(const D2RL::Overlay::Frame* frame, const std::string& text, float size) noexcept -> float {
	D2RL::Overlay::MeasureTextRequest request{D2RL::Overlay::MeasureTextRequestSize, 0, frame->canvas, size, 0,
	                                          text.data(), static_cast<uint32_t>(text.size()), 0};
	D2RL::Overlay::TextMetrics metrics{D2RL::Overlay::TextMetricsSize, 0, 0.0f, 0.0f};
	if (g_overlay->measureText(g_context, &request, &metrics) == D2RL::Overlay::Result::Success) {
		return metrics.width;
	}
	return static_cast<float>(text.size()) * size * 0.55f;
}

void Text(const D2RL::Overlay::Frame* frame, float x, float y, const std::string& text, D2RL::Overlay::Color color,
          float size) noexcept {
	const D2RL::Overlay::TextRequest request{D2RL::Overlay::TextRequestSize, 0, frame->canvas, {x, y}, color, size, 0,
	                                         text.data(), static_cast<uint32_t>(std::min<size_t>(text.size(), D2RL::Overlay::MaxTextBytes)), 0};
	LogDraw(g_overlay->drawText(g_context, &request));
}

void Box(const D2RL::Overlay::Frame* frame, D2RL::Overlay::Rect rect) noexcept {
	const D2RL::Overlay::FilledRectangleRequest fill{D2RL::Overlay::FilledRectangleRequestSize, 0, frame->canvas, rect,
	                                                 {0.04f, 0.03f, 0.02f, 0.88f}, 4.0f, 0};
	LogDraw(g_overlay->drawFilledRectangle(g_context, &fill));
	const D2RL::Overlay::RectangleRequest border{D2RL::Overlay::RectangleRequestSize, 0, frame->canvas, rect,
	                                             {0.55f, 0.47f, 0.3f, 1.0f}, 4.0f, 1.5f};
	LogDraw(g_overlay->drawRectangle(g_context, &border));
}

// The cursor in canvas coordinates, when the foreground window is this game's
auto Cursor(const D2RL::Overlay::Frame* frame, float& x, float& y) noexcept -> bool {
	HWND window = GetForegroundWindow();
	DWORD process = 0;
	POINT point{};
	RECT client{};
	if (window == nullptr || GetWindowThreadProcessId(window, &process) == 0 || process != GetCurrentProcessId() ||
	    !GetCursorPos(&point) || !ScreenToClient(window, &point) || !GetClientRect(window, &client) || client.right <= 0 ||
	    client.bottom <= 0) {
		return false;
	}
	x = static_cast<float>(point.x) * frame->screenWidth / static_cast<float>(client.right);
	y = static_cast<float>(point.y) * frame->screenHeight / static_cast<float>(client.bottom);
	return true;
}

void __cdecl DrawPanel(const D2RL::PluginContext*, const D2RL::Overlay::Frame* frame, void*) noexcept {
	if (frame == nullptr || !g_open.load()) {
		return;
	}
	std::lock_guard lock(g_mutex);
	const float size = frame->defaultTextSize > 0.0f ? frame->defaultTextSize : 18.0f;
	const float rowHeight = size * 1.35f, pad = size * 0.6f;
	const float left = frame->screenWidth * 0.03f, top = frame->screenHeight * 0.12f;
	std::vector<std::string> labels;
	float width = Measure(frame, g_title, size);
	for (const Row& row : g_rows) {
		labels.push_back(std::string(SlotName(row.bodyLoc)) + ": " + row.name);
		width = std::max(width, Measure(frame, labels.back(), size));
	}
	const float right = left + width + 2 * pad;
	const float bottom = top + pad * 2 + rowHeight * static_cast<float>(1 + g_rows.size());
	Box(frame, {left, top, right, bottom});
	Text(frame, left + pad, top + pad, g_title, ColorOf('4'), size);

	float cursorX = 0.0f, cursorY = 0.0f;
	const bool cursor = Cursor(frame, cursorX, cursorY);
	const Row* hovered = nullptr;
	for (size_t i = 0; i < g_rows.size(); ++i) {
		const float y = top + pad + rowHeight * static_cast<float>(i + 1);
		if (cursor && cursorX >= left && cursorX <= right && cursorY >= y && cursorY < y + rowHeight) {
			hovered = &g_rows[i];
			const D2RL::Overlay::FilledRectangleRequest highlight{D2RL::Overlay::FilledRectangleRequestSize, 0, frame->canvas,
			                                                      {left + 2, y, right - 2, y + rowHeight}, {1, 1, 1, 0.08f}, 0, 0};
			LogDraw(g_overlay->drawFilledRectangle(g_context, &highlight));
		}
		Text(frame, left + pad, y, labels[i], ColorOf(g_rows[i].code), size);
	}
	if (hovered == nullptr) {
		return;
	}
	float tipWidth = 0.0f;
	for (const tooltip_text::Line& line : hovered->lines) {
		tipWidth = std::max(tipWidth, Measure(frame, line.text, size));
	}
	const float tipLeft = right + pad, tipTop = top;
	const float tipRight = tipLeft + tipWidth + 2 * pad;
	Box(frame, {tipLeft, tipTop, tipRight, tipTop + pad * 2 + rowHeight * static_cast<float>(hovered->lines.size())});
	// The overlay draws its own lines, so it takes the display copy, name first; the doll's native tooltip keeps the
	// game's order (JoinRaw in ShowDoll), which setTooltipText renders as the game does.
	const std::vector<tooltip_text::Line> shown = tooltip_text::TopDown(hovered->lines, hovered->code);
	for (size_t i = 0; i < shown.size(); ++i) {
		const tooltip_text::Line& line = shown[i];
		const float x = tipLeft + pad + (tipWidth - Measure(frame, line.text, size)) / 2;  // centered, as D2R draws them
		Text(frame, x, tipTop + pad + rowHeight * static_cast<float>(i), line.text, ColorOf(line.code), size);
	}
}

auto RegisterAction() noexcept -> const char* {
	D2RL::Input::ActionRegistration action{};
	action.structSize = D2RL::Input::ActionRegistrationSize;
	action.logicalId = "inspect-pet";
	action.displayName = "Inspect pet";
	action.category = "core-ui";
	action.defaultPrimary = {D2RL::Input::Key::Number9, D2RL::Input::Modifier::None};
	action.defaultSecondary = {D2RL::Input::Key::None, D2RL::Input::Modifier::None};
	action.callback = OnInspect;
	D2RL::Input::ActionHandle handle = D2RL::Input::InvalidHandle;
	const auto result = g_input->registerAction(g_context, &action, &handle);
	if (result == D2RL::Input::Result::Success) {
		return "bound to 9";
	}
	if (result != D2RL::Input::Result::Conflict) {
		return nullptr;
	}
	action.defaultPrimary = {D2RL::Input::Key::None, D2RL::Input::Modifier::None};
	return g_input->registerAction(g_context, &action, &handle) == D2RL::Input::Result::Success
	           ? "unbound (9 is taken; bind it in the keyboard settings)"
	           : nullptr;
}

auto RegisterChannel() noexcept -> bool {
	D2RL::Network::ChannelRegistration channel{};
	channel.structSize = D2RL::Network::ChannelRegistrationSize;
	channel.localChannelId = 307;
	channel.compatibilityToken = 0x5243'5549'0307'0000ULL | WireVersion;  // "RCUI", #307, wire version (the Suite plugin's token: ids differ by plugin)
	channel.hostMessage = OnHostMessage;
	channel.clientMessage = OnClientMessage;
	channel.connectionState = OnConnection;
	return g_network->registerChannel(g_context, &channel, &g_channel) == D2RL::Network::Result::Success;
}

auto RegisterPanel() noexcept -> bool {
	D2RL::Overlay::CallbackRegistration callback{D2RL::Overlay::CallbackRegistrationSize, 0, D2RL::Overlay::Phase::AfterGameUi,
	                                             0, DrawPanel, nullptr};
	D2RL::Overlay::CallbackHandle handle{};
	return g_overlay->registerFrameCallback(g_context, &callback, &handle) == D2RL::Overlay::Result::Success;
}

// Registers the paper doll's layout and panel during plugin load. False leaves the list overlay as the only surface.
auto RegisterDoll() noexcept -> bool {
	const D2RL::ResourceService* resources = nullptr;
	if (!Query(resources, D2RL::HasResourceServiceField, D2RL::ResourceServiceRequiredSize) ||
	    !Query(g_panels, D2RL::HasPanelServiceField, D2RL::PanelServiceRequiredSize) ||
	    !Query(g_widgets, D2RL::HasWidgetServiceField, D2RL::WidgetServiceRequiredSize) ||
	    !D2RL::HasWidgetServiceField(g_widgets, D2RL::WidgetServiceSetImageSpriteFieldEnd) ||
	    !D2RL::HasWidgetServiceField(g_widgets, D2RL::WidgetServiceSetTooltipTextFieldEnd) ||
	    !D2RL::HasWidgetServiceField(g_widgets, D2RL::WidgetServiceSetTextFieldEnd)) {
		g_panels = nullptr;
		g_widgets = nullptr;
		return false;
	}
	static const std::string layout = doll::Layout();
	const D2RL::Resources::ResourceRegistration resource{D2RL::Resources::ResourceRegistrationSize, 0, doll::ResourcePath,
	                                                     layout.data(), layout.size()};
	D2RL::Resources::RegistrationHandle resourceHandle = D2RL::Resources::InvalidHandle;
	const D2RL::Panels::PanelRegistration registration{D2RL::Panels::PanelRegistrationSize, D2RL::Panels::PanelFlags::CloseOnEscape,
	                                                   doll::LocalId};
	if (resources->registerResource(g_context, &resource, &resourceHandle) != D2RL::Resources::Result::Success ||
	    g_panels->registerPanel(g_context, &registration, &g_doll) != D2RL::Panels::Result::Success) {
		g_doll = D2RL::Panels::InvalidHandle;
		g_panels = nullptr;
		g_widgets = nullptr;
		return false;
	}
	return true;
}

// UI thread. A game that ends or begins drops the open state: a reading still on its way is stale, and the doll closes.
void __cdecl OnGame(const D2RL::PluginContext*, const D2RL::Lifecycle::GameplayEvent*, void*) noexcept {
	g_seq.fetch_add(1);
	g_pendingId.store(0);
	g_open.store(false);
	CloseDoll();
	std::lock_guard lock(g_mutex);
	g_title.clear();
	g_rows.clear();
}

auto ListenGames() noexcept -> bool {
	const D2RL::LifecycleService* lifecycle = nullptr;
	if (!Query(lifecycle, D2RL::HasLifecycleServiceField, D2RL::LifecycleServiceRequiredSize)) {
		return false;
	}
	for (const auto kind : {D2RL::Lifecycle::GameplayEventKind::GameJoined, D2RL::Lifecycle::GameplayEventKind::GameLeft}) {
		const D2RL::Lifecycle::GameplayEventListener listener{
			.structSize = D2RL::Lifecycle::GameplayEventListenerSize, .kind = kind, .callback = OnGame};
		D2RL::Lifecycle::ListenerHandle handle = D2RL::Lifecycle::InvalidHandle;
		if (lifecycle->registerGameplayEventListener(g_context, &listener, &handle) != D2RL::Lifecycle::Result::Success) {
			return false;
		}
	}
	return true;
}

// Core's stat copy, when D2RCore exports it with the witnessed body; another Core layout leaves Inspect off.
auto ResolveCopyWide() noexcept -> CopyWideFn {
	HMODULE core = GetModuleHandleA(D2RL::CoreExports::CoreDllName);
	const auto export_ = core != nullptr ? reinterpret_cast<const uint8_t*>(GetProcAddress(core, CopyWideExport)) : nullptr;
	uint8_t actual[sizeof(CopyWideEntry)]{};
	SIZE_T copied = 0;
	if (export_ == nullptr ||
	    !ReadProcessMemory(GetCurrentProcess(), export_, actual, sizeof(actual), &copied) || copied != sizeof(actual) ||
	    std::memcmp(actual, CopyWideEntry, sizeof(actual)) != 0) {
		return nullptr;
	}
	return reinterpret_cast<CopyWideFn>(const_cast<uint8_t*>(export_));
}

}  // namespace

void Install(const D2RL::PluginContext* context, char* report, size_t size) noexcept {
	g_context = context;
	const bool services = Query(g_threads, D2RL::HasThreadServiceField, D2RL::ThreadServiceRequiredSize) &
	                      Query(g_items, D2RL::HasItemServiceField, D2RL::ItemServicePreviewTooltipFieldEnd) &
	                      Query(g_input, D2RL::HasInputServiceField, D2RL::InputServiceRequiredSize);
	if (!services) {
		std::snprintf(report, size, "inspect disabled (the thread, item preview or input service is missing).");
		return;
	}
	g_copyWide = ResolveCopyWide();
	if (g_copyWide == nullptr) {
		std::snprintf(report, size, "inspect disabled (D2RCore's %s export is missing or its body differs).",
		              CopyWideExport);
		return;
	}
	const char* binding = RegisterAction();
	if (binding == nullptr) {
		std::snprintf(report, size, "inspect disabled (the Inspect pet action was refused).");
		return;
	}
	const bool paperDoll = RegisterDoll();
	const bool panel = Query(g_overlay, D2RL::HasOverlayServiceField, D2RL::OverlayServiceRequiredSize) && RegisterPanel();
	const bool channel = Query(g_network, D2RL::HasNetworkServiceField, D2RL::NetworkServiceRequiredSize) && RegisterChannel();
	if (!channel) {
		g_channel = D2RL::Network::InvalidChannelHandle;
	}
	const bool games = ListenGames();
	char traceOptIn[2];
	size_t traceLength = 0;
	g_trace = getenv_s(&traceLength, traceOptIn, sizeof traceOptIn, "PD2R_SHADOW_INSPECT_TRACE") == 0 &&
	          traceLength == sizeof traceOptIn && traceOptIn[0] == '1';
	std::snprintf(report, size, "inspect on, %s; no custom page registered, paper doll %s, list fallback %s, joiner channel %s%s%s.",
	              binding, paperDoll ? "on" : "off", panel ? "on" : "off (console list only)", channel ? "on" : "off",
	              games ? "" : ", game-leave reset off", g_trace ? ", trace on" : "");
}

}  // namespace shadow_inspect

namespace {

parts::PartReg g_part(50, "inspect", shadow_inspect::Install);  // Shadow Inspect (BRODIABLO/Diablo#858): key 9 shows the nearest Shadow's gear on a paper doll

}  // namespace
