// The map event's Gheed (#1842; PD2 ProjectDiablo.dll, PD2.gpr addresses; docs/features/map-system.md).
//
// Stock: PD2 0x103846d0 replaces 1.13c's gamble fill (D2Game +0xbe2a0) for NPC 147 in a map level whose event is Gheed.
// Once per game (game +0x2628, the event's state, set to 2) it makes a store of its own (act index -1, so not the act's
// store) holding: 1 in 200 Kadala's Heirloom (0x10388cd0, below), then random unique items (below), 5 items in all at
// most, item level 99, unidentified, and none of the plain stock. Here the stock goes in a trade store of his own (next
// paragraph): D2R's trade fill (0x53c9f0 in build 93847) is wrapped, and there its plain stock is not made; each unique is
// made through D2R's own store item maker (0x540ea0: makes, checks and places an item in the NPC's store), whose item
// creation (0x43d530) is wrapped so that, during this call only, the drop request also names the unique row.
//
// No refresh (BRODIABLO/Diablo#1956): D2RLoader's Refresh Stock would replace his stock, which PD2 has no button for. The
// host refuses its command (NetworkService::wrapClientCommand, no hook) for NPC 147 in a map level; town Gheed and every
// other vendor keep it. A refused press gets no reply.
//
// Standing still: PD2's Npc think (0x10357340, monai row 32) idles Gheed for 25 frames (0x103a1910) in a map level; D2R's
// Npc think lets him walk. His think is registered on row 32 (ai_registry), every other NPC keeps D2R's.
//
// Bought once (#1923): D2R's restock-on-buy check (0x38c7d0, called five times by the buy handler) says "keep a copy in
// stock" for an item whose base has PermStoreItem 1 and a vendor Min, so a unique quiver would be sold without limit.
// During a buy of the map Gheed's stock it is hooked to say no, and the buy takes the store's own unit as for any item.
//
// A store of his own (#4094), as in PD2: D2R keeps one store record per NPC class, so the Act I Gheed's would be his too.
// It also makes one for monstats `unused`, PD2's second Gheed, which nothing spawns and npc.txt does not name: D2R never
// restocks that record and frees it with the game. It holds the event's stock. While D2R opens a trade with the map's
// Gheed, runs a buy from him or asks whether a player sees an item of his, the two records change places (EventStore).
//
// Bought identified (#1962): D2R's server buy handler (0x53d850) is wrapped; once it returns, a buy of his stock whose
// item now sits in the buyer's inventory is identified by D2R's own identify (0x46e8c0, the one its gamble buy calls).
//
// Price: PluginSDK's vendor price listener gives his stock PD2's price on both sides (OnVendorPrice below).
//
// No PluginSDK service fills an NPC's store (createItem only reaches the player's containers), keeps a second store for
// one NPC class (refreshVendorStock only makes new plain stock) or runs a monster's AI, so the rest are native hooks; every address is
// found by signature at load, and nothing changes when one is not found.
#include "gheed_store.h"

#include "ai_registry.h"
#include "dropped_unique.h"
#include "gheed_restock.h"
#include "log.h"
#include "map_events.h"
#include "pd2_engine.h"
#include "property_ids.h"
#include "sig_hook.h"

#include <D2RLPlugin/data_tables.h>
#include <D2RLPlugin/item_interactions.h>
#include <D2RLPlugin/network.h>
#include <D2RLPlugin/stats.h>
#include <D2RLPlugin/units.h>

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <intrin.h>
#include <iterator>

// The Holy Grail (discovery.inc): an item this store made for sale, and an item it identified itself
void GrailVendorStock(d2r::Game* game, d2r::Unit* item) noexcept;
D2RL_PLUGIN_EXPORT void Pd2rXSeason14ItemIdentified(d2r::Game* game, d2r::Unit* player, d2r::Unit* item) noexcept;

namespace {

using d2r::At;
using d2r::Game;
using d2r::Unit;
using pd2::gheed::StockBuilt;
using pd2::gheed::StoreFilled;
using pd2::gheed::StoreStamp;

constexpr int32_t GheedClass = 147;
constexpr int32_t GheedEvent = 18;   // map_events.cpp Gheed (PD2 game +0x1df4 == 0x12)
constexpr int32_t NpcAiRow = 32;     // monai Npc
constexpr int32_t IdleFrames = 25;   // PD2 0x103a1910(game, unit, 0x19)
constexpr int32_t ItemLevel = 99;
constexpr int32_t QualityUnique = 7;
constexpr int32_t MaxUniques = 5;    // PD2 stops once 5 are made (the Heirloom counts as one)
constexpr int32_t MakeTries = 20;    // PD2's 0x14 item attempts
constexpr int32_t PickTries = 10;    // rows drawn for one pick
constexpr uint32_t ItemFlagIdentified = 0x10;

// D2R's compiled uniqueitems record (build 93847: the loader's column table at 0x31f1d0; `index` is text at +0x02)
constexpr int UqName = 0x02, UqNameSize = 0x1f, UqCode = 0x28, UqFlags = 0x2c, UqRarity = 0x34, UqLvl = 0x38, UqLvlReq = 0x3a;
constexpr uint32_t UqSpawnable = 1u << 0, UqDisabled = 1u << 2;
constexpr uint32_t JewelCode = 0x2077656a;  // 'jew '

// PD2's row test (0x103846d0), one draw: `percent` is the rand() % 100 PD2 draws for a row with lvl req 60+. The 1.13c
// record's flags word (+0x2c) must be non-zero; its enabled column became D2R's spawnable (disabled clear).
struct UniqueRow {
	uint32_t code, flags;
	uint16_t rarity, lvl, lvlReq;
};
constexpr auto HighLevelPasses(uint16_t lvlReq, int32_t percent) noexcept -> bool {
	return lvlReq < 60 || lvlReq - 49 <= percent;
}
constexpr auto Sellable(const UniqueRow& r) noexcept -> bool {
	return r.code != JewelCode && (r.flags & (UqSpawnable | UqDisabled)) == UqSpawnable && r.rarity != 0 && r.lvl != 0 &&
	       r.lvl < 100;
}
static_assert(HighLevelPasses(59, 0) && !HighLevelPasses(60, 10) && HighLevelPasses(60, 11) && !HighLevelPasses(99, 49) &&
              HighLevelPasses(99, 50));
static_assert(Sellable({0x206e6972, 1, 1, 50, 40}) && !Sellable({JewelCode, 1, 1, 50, 40}) &&
              !Sellable({0x206e6972, 5, 1, 50, 40}) && !Sellable({0x206e6972, 0, 1, 50, 40}) &&
              !Sellable({0x206e6972, 1, 0, 50, 40}) && !Sellable({0x206e6972, 1, 1, 100, 40}) &&
              !Sellable({0x206e6972, 1, 1, 0, 40}));

// D2R's trade fill (game, player, npc): runs on an NPC's first trade (and on a restock)
constexpr char FillPattern[] = "48 89 5c 24 10 4c 89 44 24 18 48 89 4c 24 08 55 56 57 41 54 41 55 41 56 41 57 48 8d 6c 24 f0 48";
constexpr uint8_t FillEntry[] = {0x48, 0x89, 0x5c, 0x24, 0x10, 0x4c, 0x89, 0x44, 0x24, 0x18, 0x48, 0x89, 0x4c, 0x24, 0x08};
// D2R's store item maker (npc, item code, game, send, quality, item level, player level) -> the item placed in the
// store, or null; a player level above 25 may swap the base for its exceptional or elite, so 0 is passed
constexpr char MakerPattern[] = "48 8b c4 44 89 48 20 53 55 56 57 41 54 41 55 41";
// its item creation (unit, items row, game, mode, quality, f6, f7, item level, a9, a10, a11) -> item: fills a drop
// request and calls ItemSpawn, then marks the item identified
constexpr char CreatePattern[] = "40 55 53 56 57 48 8d 6c 24 f8 48 81 ec 08 01 00 00 48";
constexpr uint8_t CreateEntry[] = {0x40, 0x55, 0x53, 0x56, 0x57, 0x48, 0x8d, 0x6c, 0x24, 0xf8, 0x48, 0x81, 0xec, 0x08, 0x01, 0x00, 0x00};
// D2R's Npc think, monai row 32's slot in the AI table
constexpr char NpcThinkPattern[] = "48 89 5c 24 10 48 89 74 24 18 57 48 83 ec 40 49 8b f0";
// Calls read from those bodies (checked bytes around each call): the fill's prologue gets the NPC's store record
// (0x502b70: game, npc, out) and stamps its +0x38 with the time (0x120d720), which D2R's restock check (0x503290) reads;
// the maker frees an item whose base is not the one asked (0x43ec10: game, item)
struct CallSite {
	int offset;  // of the e8
	uint8_t before[6], after[6];
};
constexpr CallSite FillRecord {0x43, {0x49, 0x8b, 0xd6, 0x49, 0x8b, 0xcc}, {0x48, 0x8b, 0xf8, 0x48, 0x89, 0x44}};
constexpr CallSite FillNow {0x50, {0xf8, 0x48, 0x89, 0x44, 0x24, 0x58}, {0x33, 0xf6, 0x48, 0x89, 0x47, 0x38}};
constexpr CallSite MakerFree {0x2f4, {0x48, 0x8b, 0xd7, 0x49, 0x8b, 0xcf}, {0x41, 0xff, 0xc6, 0x33, 0xc0, 0x41}};
// The drop request 0x43d530 fills for ItemSpawn (d2r::rva Drop* offsets: +0x00 unit, +0x18 item level, +0xc0 flags)
constexpr int ReqGame = 0x10, ReqItemLevel = 0x18, ReqRow = 0x20, ReqMode = 0x24, ReqOne = 0x38, ReqGameWord = 0x3a,
              ReqForce = 0x3c, ReqQuality = 0x40, ReqUnique = 0x50, ReqA10 = 0x58, ReqA11 = 0x5c, ReqFlags = 0xc0, ReqSize = 0xc8;
constexpr int GameWord = 0x128;  // the game's u16 0x43d530 copies into the request

using FillFn = void (*)(Game* game, Unit* player, Unit* npc) noexcept;
using MakerFn = Unit* (*)(Unit* npc, uint32_t code, Game* game, int32_t send, int32_t quality, int32_t ilvl, int32_t plvl) noexcept;
using RecordFn = uint8_t* (*)(Game* game, Unit* npc, uint64_t* out) noexcept;
using NowFn = uint64_t (*)() noexcept;
using FreeFn = void (*)(Game* game, Unit* item) noexcept;
using CreateFn = Unit* (*)(Unit* unit, int32_t row, Game* game, int32_t mode, int32_t quality, int32_t f6, int32_t f7, int32_t ilvl,
                           int32_t a9, int32_t a10, int32_t a11) noexcept;

const D2RL::PluginContext* g_context = nullptr;
FillFn g_fill = nullptr;
MakerFn g_maker = nullptr;
CreateFn g_create = nullptr;
RecordFn g_record = nullptr;
NowFn g_now = nullptr;
FreeFn g_free = nullptr;
const D2RL::ItemService* g_items = nullptr;
const D2RL::UnitService* g_units = nullptr;
const D2RL::StatService* g_stats = nullptr;
thread_local int32_t g_forceUnique = -1;  // the unique row 0x43d530 makes, only during MakeUnique
thread_local bool g_forceExact = false;    // the Heirloom: that row as a loaded item's, with no unique roll
std::atomic<uint32_t> g_stocks {0}, g_uniques {0}, g_idles {0}, g_identified {0}, g_refused {0};

// PD2 rolls with the CRT's rand() (map_events.cpp seeds each thread the same way)
auto Rand() noexcept -> int32_t {
	static thread_local const bool seeded = (std::srand(static_cast<unsigned>(__rdtsc())), true);
	(void)seeded;
	return std::rand();
}

auto LevelOf(Unit* unit) noexcept -> int32_t {
	void* room = d2r::Engine<void* (*)(Unit*) noexcept>(d2r::sig::UnitRoom)(unit);
	return room != nullptr ? d2r::Engine<int32_t (*)(void*) noexcept>(d2r::sig::RoomLevelId)(room) : -1;
}

// PD2's test: NPC 147 in a map level (and, for the store, the game's event is Gheed)
auto IsMapGheed(Unit* npc) noexcept -> bool {
	return npc != nullptr && At<int32_t>(npc, d2r::rva::UnitClassId) == GheedClass && IsMapLevel(LevelOf(npc));
}

// The event's store (#4094). D2R's records (game +0x3838, 0x78 bytes each) start with the NPC class; behind it stand the
// unit last traded with (+0x04), the inventory and its reference block (+0x08, +0x10) and the flags. D2R makes one for every
// monstats row with `interact` (0x502780); monstats `unused` is a copy of Gheed that nothing spawns. D2R's check of a town's
// stores (0x503290) skips it, as npc.txt has no such row, and the end of the game (0x5026f0) frees it with the others.
constexpr int32_t EventStoreClass = 1076;  // monstats `unused` (tools/tests/test_gheed_event_store.py)
constexpr size_t StoreSize = 0x78, StoreBody = 0x04;
// D2R's record of an NPC class 0x502bb0 (game, class, out), null when it has none; g_record ends in it
constexpr char ClassRecordPattern[] = "48 83 ec 28 4c 8b 99 38 38 00 00 33 c0 41 89 00 44 0f b7 ca";
using ClassRecordFn = uint8_t* (*)(Game* game, int32_t npcClass, uint64_t* out) noexcept;
ClassRecordFn g_classRecord = nullptr;
bool g_ownStore = false;                // all the hooks are in
thread_local bool t_eventStore = false;  // the records have changed places

// From here to its end, D2R's record of NPC class 147 is the event's store, for what D2R does with the map's Gheed `npc`.
// D2R runs a game on one thread, and nothing that runs meanwhile asks for the Act I Gheed's. Every other NPC, and a map's
// Gheed without the event, keeps D2R's record. His store stays his when another event follows in the same game.
class EventStore {
public:
	EventStore(Game* game, Unit* npc) noexcept {
		if (!g_ownStore || t_eventStore || game == nullptr || !IsMapGheed(npc)) {
			return;
		}
		uint64_t index = 0;
		uint8_t* const own = g_classRecord(game, EventStoreClass, &index);
		uint8_t* const gheed = g_classRecord(game, GheedClass, &index);
		if (own == nullptr || gheed == nullptr || (MapEvent(game) != GheedEvent && own[StoreFilled] == 0)) {
			return;
		}
		m_own = own;
		m_gheed = gheed;
		Swap();
		t_eventStore = true;
	}
	~EventStore() {
		if (m_own != nullptr) {
			Swap();
			t_eventStore = false;
		}
	}
	EventStore(const EventStore&) = delete;
	auto operator=(const EventStore&) -> EventStore& = delete;
	// the record D2R finds for him, or null when it is D2R's own
	auto Record() const noexcept -> uint8_t* { return m_gheed; }

private:
	void Swap() const noexcept {
		uint8_t body[StoreSize - StoreBody];
		std::memcpy(body, m_gheed + StoreBody, sizeof(body));
		std::memcpy(m_gheed + StoreBody, m_own + StoreBody, sizeof(body));
		std::memcpy(m_own + StoreBody, body, sizeof(body));
	}
	uint8_t* m_own = nullptr;
	uint8_t* m_gheed = nullptr;
};

auto CreateItem(Unit* unit, int32_t row, Game* game, int32_t mode, int32_t quality, int32_t f6, int32_t f7, int32_t ilvl,
                int32_t a9, int32_t a10, int32_t a11) noexcept -> Unit* {
	if (g_forceUnique < 0) {
		return g_create(unit, row, game, mode, quality, f6, f7, ilvl, a9, a10, a11);
	}
	// The maker frees an item whose base is not the one asked and, after its quality-2 retry, gives up: an item that is
	// not the forced unique is handed back on another base, so nothing but a unique reaches his store
	const auto reject = [&]() noexcept { return g_create(unit, row == 0 ? 1 : 0, game, mode, 2, f6, f7, ilvl, a9, a10, a11); };
	if (quality != QualityUnique) {
		return reject();
	}
	// 0x43d530's own request, with the unique row (+1) the TC drop 0x444680 also sets
	alignas(8) uint8_t req[ReqSize] {};
	*reinterpret_cast<Unit**>(req) = unit;
	*reinterpret_cast<Game**>(req + ReqGame) = game;
	*reinterpret_cast<int32_t*>(req + ReqItemLevel) = ilvl > 0 ? ilvl : 1;
	*reinterpret_cast<int32_t*>(req + ReqRow) = row;
	*reinterpret_cast<int32_t*>(req + ReqMode) = mode;
	*reinterpret_cast<uint16_t*>(req + ReqOne) = 1;
	*reinterpret_cast<uint16_t*>(req + ReqGameWord) = At<uint16_t>(game, GameWord);
	*reinterpret_cast<int32_t*>(req + ReqQuality) = quality;
	*reinterpret_cast<int32_t*>(req + ReqUnique) = g_forceExact ? g_forceUnique : g_forceUnique + 1;
	*reinterpret_cast<int32_t*>(req + ReqA10) = a10;
	*reinterpret_cast<int32_t*>(req + ReqA11) = a11;
	if (g_forceExact) {
		// PD2's request +0x2c (D2R +0x3c): ItemSpawn takes the row as is (0x443910) and, the row's code not being the
		// base's, puts none of its properties on. That path seeds the item from +0x58 and +0x5c; PD2 leaves them 0
		// but then seeds the item from the game's seed (D2Game +0xe0110, +0xe00c0), so random seeds here match it
		*reinterpret_cast<int32_t*>(req + ReqForce) = 1;
		*reinterpret_cast<int32_t*>(req + ReqA10) = (Rand() << 16) ^ Rand();
		*reinterpret_cast<int32_t*>(req + ReqA11) = (Rand() << 16) ^ Rand();
	}
	*reinterpret_cast<uint64_t*>(req + ReqFlags) = (f6 != 0 ? 8u : 0u) | (f7 != 0 ? 2u : 0u);
	Unit* item = d2r::Engine<Unit* (*)(Game*, void*, int32_t) noexcept>(d2r::sig::ItemSpawn)(game, req, a9);
	if (item == nullptr || d2r::Engine<int32_t (*)(Unit*) noexcept>(d2r::sig::ItemQuality)(item) != QualityUnique) {
		if (item != nullptr) {
			g_free(game, item);
		}
		return reject();
	}
	d2r::Engine<void (*)(Unit*, uint32_t, int32_t) noexcept>(d2r::sig::SetItemFlag)(item, ItemFlagIdentified, 1);
	return item;
}

// His stock, from what both sides see (#1924): an unidentified item in the store of a player in a map level. Every store
// item D2R makes is identified, the Act I Gheed is not in a map level, and the test reads no server-only state, so the
// host and every client price the same items. Not the item's quality: the client's copy of an unidentified unique read
// quality 1 in game. Not the vendor: the event has him on the host, and no vendor when the store window asks for the
// price it shows. An unidentified item a player sells him and buys back is priced as his stock too, on both sides alike.
auto IsStock(D2RL::UnitHandle player, const D2RL::Items::ItemInfo& item) noexcept -> bool {
	D2RL::Units::UnitInfo buyer {.structSize = D2RL::Units::UnitInfoSize};
	return item.container == D2RL::Items::ItemContainer::Vendor && (item.stateFlags & D2RL::Items::ItemStateIdentified) == 0 &&
	       g_units->getUnitInfo(g_context, player, &buyer) == D2RL::Units::Result::Success &&
	       IsMapLevel(static_cast<int32_t>(buyer.levelId));
}

// PD2 0x103841d0 (item level 99, mode 4, unique row forced) and 0x10314290 (into the store), unidentified (1.13c #10977
// clears flag 0x10) as PD2 leaves it. A row that already dropped this game is made too, as PD2's maker does: refused, it
// would use up the stock's tries, as BuildStock tries the same row again
auto MakeUnique(Game* game, Unit* npc, int32_t row, uint32_t code) noexcept -> Unit* {
	const DroppedUniqueHold hold {game, row};
	g_forceUnique = row;
	Unit* item = g_maker(npc, code, game, 0, QualityUnique, ItemLevel, 0);
	g_forceUnique = -1;
	if (item != nullptr) {
		d2r::Engine<void (*)(Unit*, uint32_t, int32_t) noexcept>(d2r::sig::SetItemFlag)(item, ItemFlagIdentified, 0);
		GrailVendorStock(game, item);  // the loader sends no Created notice for this store's items
	}
	return item;
}

// Kadala's Heirloom, PD2 0x10388cd0: a ring (`rin `), item level 99, quality 7, unique file index 352 (PD2's
// uniqueitems.bin row 352 is Nethercrow, the row whose name string reads "Kadala's Heirloom"; it has no code, level or
// properties), then these property sets through 1.13c #10914 (D2R's ApplyCubeMod, the same mod type 7). PD2's
// properties.bin ids by code: levelreq 264, cheap 255, gold% 58, mag% 59, then one row of six (rand() % 6): fireskill
// 103, coldskill 274, ltngskill 275, poisskill 276, magskill 277, dmg% 29, res-fire 31, res-cold 35, res-ltng 33,
// res-pois 39, red-mag 6, red-dmg 3, res-all 41. PD2 writes the negative ranges high bound first (-10, -20); the roll
// (1.13c 0x6fd964d0) swaps them, so they are written low first here. Resolved by code in our properties.txt.
struct HeirloomSet {
	const char* code;
	int32_t min, max;
};
constexpr HeirloomSet HeirloomFixed[] = {{"levelreq", 75, 75}, {"cheap", 5, 10}, {"gold%", 50, 75}, {"mag%", 20, 30}};
constexpr HeirloomSet HeirloomRolls[6][3] = {
	{{"fireskill", 1, 1}, {"res-fire", 30, 40}, {"res-cold", -20, -10}},
	{{"coldskill", 1, 1}, {"res-cold", 30, 40}, {"res-fire", -20, -10}},
	{{"ltngskill", 1, 1}, {"res-ltng", 30, 40}, {"res-pois", -20, -10}},
	{{"poisskill", 1, 1}, {"res-pois", 30, 40}, {"res-ltng", -20, -10}},
	{{"magskill", 1, 1}, {"red-mag", 6, 10}, {"res-all", -5, -3}},
	{{"dmg%", 30, 30}, {"red-dmg", 6, 10}, {"res-all", -5, -3}},
};
constexpr int32_t HeirloomOdds = 200;
constexpr uint32_t RingCode = 0x206e6972;  // 'rin '
constexpr char HeirloomRow[] = "Nethercrow";

// Its row in this bank's uniqueitems, by name; -1 when it is missing
auto FindHeirloomRow(const D2RL::DataTables::TableView& view) noexcept -> int32_t {
	for (uint32_t i = 0; i < view.rowCount; ++i) {
		const auto* rec = static_cast<const uint8_t*>(view.rows) + static_cast<size_t>(i) * view.rowSize;
		if (std::strncmp(reinterpret_cast<const char*>(rec + UqName), HeirloomRow, UqNameSize) == 0) {
			return static_cast<int32_t>(i);
		}
	}
	return -1;
}

// The ring through the same store item maker as the uniques, its row taken as a loaded item's (no unique properties,
// as PD2's), then PD2's sets; unidentified, as PD2's fill leaves it (1.13c #10977 clears 0x10). Null when a property
// code or the row is missing, or the maker fails: then there is no Heirloom.
auto MakeHeirloom(Game* game, Unit* npc, const D2RL::DataTables::TableView& view) noexcept -> Unit* {
	const HeirloomSet* roll = HeirloomRolls[Rand() % 6];
	int32_t ids[std::size(HeirloomFixed) + 3] {};
	for (size_t i = 0; i < std::size(ids); ++i) {
		ids[i] = propids::Resolve(i < std::size(HeirloomFixed) ? HeirloomFixed[i].code : roll[i - std::size(HeirloomFixed)].code);
		if (ids[i] < 0) {
			return nullptr;
		}
	}
	const int32_t row = FindHeirloomRow(view);
	if (row < 0) {
		plog::Warn("gheed store: no uniqueitems row %s, no Kadala's Heirloom", HeirloomRow);
		return nullptr;
	}
	g_forceExact = true;
	Unit* item = MakeUnique(game, npc, row, RingCode);
	g_forceExact = false;
	for (size_t i = 0; item != nullptr && i < std::size(ids); ++i) {
		const HeirloomSet& set = i < std::size(HeirloomFixed) ? HeirloomFixed[i] : roll[i - std::size(HeirloomFixed)];
		int32_t property[4] = {ids[i], 0, set.min, set.max};
		d2r::Engine<void (*)(Unit*, int32_t*) noexcept>(d2r::sig::ApplyCubeMod)(item, property);
	}
	return item;
}

// The buy (0x53d850) refuses an item whose server price differs from the price the client sent (result 7, "That item
// has just been traded."), so his stock's buy is repriced on both sides, by the one listener. PD2's price (PD2.gpr
// 0x10385020: a map level 0x1037c510, NPC 0x93, its gamble mode 2) is 0x1037c4c0(1000000, 100, 100.0 - stat 0x57):
// 1,000,000 gold less the buyer's reduced-prices percent (0x10385076 mov ecx,0xf4240; 0x10385071 mov edx,0x64).
constexpr int64_t StockPrice = 1000000;
constexpr int32_t StatReducedPrices = 0x57;
constexpr auto StockPriceFor(int32_t reduced) noexcept -> int32_t {
	const int64_t percent = reduced > 99 ? 99 : reduced;  // D2R's gamble path clamps it to 99; PD2 does not
	return static_cast<int32_t>(StockPrice * (100 - percent) / 100);
}
static_assert(StockPriceFor(0) == 1000000 && StockPriceFor(10) == 900000 && StockPriceFor(200) == 10000);

void __cdecl OnVendorPrice(const D2RL::PluginContext* context, D2RL::ItemInteractions::VendorPriceEvent* event, void*) noexcept {
	D2RL::Items::ItemInfo item {.structSize = D2RL::Items::ItemInfoSize};
	int32_t reduced = 0;
	if (event->kind == D2RL::ItemInteractions::VendorPriceKind::Buy &&
	    g_items->getItemInfoForUnit(context, event->item, &item) == D2RL::Items::Result::Success &&
	    IsStock(event->player, item) &&
	    g_stats->readStat(context, event->player, StatReducedPrices, 0, D2RL::Stats::ValueKind::Effective, &reduced) == D2RL::Stats::Result::Success) {
		event->price = StockPriceFor(reduced);
	}
}

auto ListenForPrices(const D2RL::PluginContext* context) noexcept -> bool {
	constexpr auto Ok = D2RL::ServiceQueryResult::Success;
	const D2RL::ItemInteractionService* interactions = nullptr;
	if (context->QueryService(&interactions) != Ok ||
	    !D2RL::HasItemInteractionServiceField(interactions, D2RL::ItemInteractionServiceVendorPriceFieldEnd) ||
	    context->QueryService(&g_items) != Ok || !D2RL::HasItemServiceField(g_items, D2RL::ItemServiceUnitReadsFieldEnd) ||
	    context->QueryService(&g_units) != Ok || !D2RL::HasUnitServiceField(g_units, D2RL::UnitServiceGetUnitInfoFieldEnd) ||
	    context->QueryService(&g_stats) != Ok || !D2RL::HasStatServiceField(g_stats, D2RL::StatServiceReadStatFieldEnd)) {
		return false;
	}
	const D2RL::ItemInteractions::VendorPriceListener listener {.structSize = D2RL::ItemInteractions::VendorPriceListenerSize,
	                                                            .callback = OnVendorPrice};
	D2RL::ItemInteractions::ListenerHandle handle {};
	return interactions->registerVendorPriceListener(context, &listener, &handle) == D2RL::ItemInteractions::Result::Success;
}

// D2R's server buy handler 0x53d850 (game, player, npc, item id, x, y, slot, the client's price, gamble, a10, a11), which
// returns eax. A trade buy moves the store's own unit (0x389820 takes it out of the store, same id) into the buyer's
// inventory, sends it to the buyer's client (0x535f60) and only then charges the gold (0x5416d0); a failed buy leaves it
// in the store. Its gamble branch identifies the bought item with 0x46e8c0 (game, player, item, 0) before the charge.
constexpr char BuyPattern[] =
	"4c 8b dc 55 53 56 57 48 8d 6c 24 88 48 81 ec 78 01 00 00 48 8b 05 ?? ?? ?? ?? 48 33 c4 48 89 45 38 8b 85 c0 00 00 00 49 8b d8";
constexpr uint8_t BuyEntry[] = {0x4c, 0x8b, 0xdc, 0x55, 0x53, 0x56, 0x57, 0x48, 0x8d, 0x6c,
                                0x24, 0x88, 0x48, 0x81, 0xec, 0x78, 0x01, 0x00, 0x00};
using BuyFn = uint64_t (*)(Game* game, Unit* player, Unit* npc, uint32_t itemId, uint32_t x, uint32_t y, uint64_t slot,
                           uint32_t price, uint8_t gamble, uint8_t a10, uint8_t a11) noexcept;
BuyFn g_buy = nullptr;
bool g_identify = false;  // the entries the identify below needs are found

// D2R 0x38c7d0 (difficulty, game flag, npc class, item): 1 = the vendor keeps a copy of the bought item. No SDK service
// reaches it, so it is a hook (by signature); it only differs from D2R while Buy below runs a buy of the map Gheed's stock.
constexpr char KeepPattern[] =
	"48 89 5c 24 08 48 89 74 24 10 57 48 83 ec 20 49 8b d9 41 8b f0 0f b6 f9 84 d2 74 27 48 8b cb e8 ?? ?? ?? ?? 48 8d 15 ?? ?? ?? ?? 48 8d 0d";
constexpr uint8_t KeepEntry[] = {0x48, 0x89, 0x5c, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x57, 0x48, 0x83, 0xec, 0x20};
using KeepFn = uint64_t (*)(uint8_t, uint8_t, uint32_t, Unit*) noexcept;
KeepFn g_keep = nullptr;
thread_local bool t_mapGheedBuy = false;  // the server's buy runs on one thread per call
auto Keep(uint8_t difficulty, uint8_t gameFlag, uint32_t npcClass, Unit* item) noexcept -> uint64_t {
	return t_mapGheedBuy ? 0 : g_keep(difficulty, gameFlag, npcClass, item);
}
constexpr int32_t UnitItem = 4;
constexpr int ItemDataFlags = 0x18;       // u32 in the item's UnitData (SetItemFlag's word)
constexpr int ItemOwnerInventory = 0xa0;  // the inventory holding the item, in its UnitData (0x389820 reads it)

// After the buy: the price was agreed and the gold charged, so his stock's item, now the buyer's (its inventory is his,
// not the store's), is identified the way the gamble buy does it: 0x46e8c0 sets flag 0x10 and sends the item again to
// the buyer's client (0x535f60), host or TCP/IP client alike. The rest of the store is not touched. An unidentified
// item a player sold him and buys back is identified too. No SDK service fits: editItem takes a PlayerHandle, and the
// server has none for a remote buyer (getPeerPlayer needs a message from that client).
auto Buy(Game* game, Unit* player, Unit* npc, uint32_t itemId, uint32_t x, uint32_t y, uint64_t slot, uint32_t price,
         uint8_t gamble, uint8_t a10, uint8_t a11) noexcept -> uint64_t {
	const EventStore store {game, npc};
	t_mapGheedBuy = gamble == 0 && IsMapGheed(npc);
	const uint64_t result = g_buy(game, player, npc, itemId, x, y, slot, price, gamble, a10, a11);
	t_mapGheedBuy = false;
	if (!g_identify || gamble != 0 || game == nullptr || player == nullptr || npc == nullptr ||
	    At<int32_t>(npc, d2r::rva::UnitClassId) != GheedClass) {
		return result;
	}
	Unit* item = d2r::Engine<Unit* (*)(Game*, int32_t, uint32_t) noexcept>(d2r::sig::FindUnit)(game, UnitItem, itemId);
	const auto* data = item != nullptr ? At<const uint8_t*>(item, d2r::rva::UnitData) : nullptr;
	if (data == nullptr || (At<uint32_t>(data, ItemDataFlags) & ItemFlagIdentified) != 0 || !IsMapLevel(LevelOf(player))) {
		return result;
	}
	void* inventory = d2r::Engine<void* (*)(Unit*, const char*, int32_t) noexcept>(d2r::sig::UnitInventory)(player, __FILE__, __LINE__);
	if (inventory == nullptr || At<void*>(data, ItemOwnerInventory) != inventory) {
		return result;  // the buy failed: it is still in his store
	}
	d2r::Engine<void (*)(Game*, Unit*, Unit*, int32_t) noexcept>(d2r::sig::IdentifyItem)(game, player, item, 0);
	++g_identified;
	// D2RLoader sends no notice for this direct call, so the Holy Grail hears of it here (BRODIABLO/Diablo#1419)
	Pd2rXSeason14ItemIdentified(game, player, item);
	return result;
}

// PD2's pick: up to 10 draws of rand() % rows, the first that passes wins; -1 when none does
auto Pick(const D2RL::DataTables::TableView& view, const D2RL::DataTableService* tables, D2RL::DataTables::Bank bank) noexcept
	-> int32_t {
	for (int32_t i = 0; i < PickTries && view.rowCount != 0; ++i) {
		const int32_t row = Rand() % static_cast<int32_t>(view.rowCount);
		const auto* rec = static_cast<const uint8_t*>(view.rows) + static_cast<size_t>(row) * view.rowSize;
		const UniqueRow r {At<uint32_t>(rec, UqCode), At<uint32_t>(rec, UqFlags), At<uint16_t>(rec, UqRarity),
		                   At<uint16_t>(rec, UqLvl), At<uint16_t>(rec, UqLvlReq)};
		if (!HighLevelPasses(r.lvlReq, r.lvlReq < 60 ? 0 : Rand() % 100) || !Sellable(r)) {
			continue;
		}
		// PD2 also needs the base item (0x1030dad0)
		D2RL::DataTables::RowView base {.structSize = D2RL::DataTables::RowViewSize};
		if (tables->findRowByCode(g_context, bank, D2RL::DataTables::TableId::Items, r.code, &base) == D2RL::DataTables::Result::Success) {
			return row;
		}
	}
	return -1;
}

auto BuildStock(Game* game, Unit* npc) noexcept -> bool {
	const D2RL::DataTableService* tables = nullptr;
	D2RL::DataTables::TableView view {.structSize = D2RL::DataTables::TableViewSize};
	const auto bank = static_cast<D2RL::DataTables::Bank>(d2r::DataFlag(game));
	if (g_context->QueryService(&tables) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasDataTableServiceField(tables, D2RL::DataTableServiceRequiredSize) ||
	    tables->getTable(g_context, bank, D2RL::DataTables::TableId::UniqueItems, &view) != D2RL::DataTables::Result::Success ||
	    view.rowSize <= UqLvlReq) {
		plog::Warn("gheed store: no uniqueitems table (bank %u), D2R's stock instead", static_cast<uint32_t>(bank));
		return false;
	}
	SetMapEventSpawns(game, StockBuilt);
	int32_t made = 0;
	// PD2 rolls the Heirloom first; placed, it is one of the 5 (0x103846d0 starts its count at 1)
	if (d2r::sig::ApplyCubeMod.state == sigscan::State::Ok && Rand() % HeirloomOdds == 0 && MakeHeirloom(game, npc, view) != nullptr) {
		made = 1;
	}
	int32_t row = Pick(view, tables, bank);
	for (int32_t tries = MakeTries; row >= 0 && tries > 0 && made < MaxUniques; --tries) {
		const auto* rec = static_cast<const uint8_t*>(view.rows) + static_cast<size_t>(row) * view.rowSize;
		Unit* item = MakeUnique(game, npc, row, At<uint32_t>(rec, UqCode));
		if (item == nullptr) {
			continue;  // PD2 tries the same row again
		}
		++made;
		row = Pick(view, tables, bank);
	}
	g_stocks.fetch_add(1, std::memory_order_relaxed);
	g_uniques.fetch_add(static_cast<uint32_t>(made), std::memory_order_relaxed);
	return true;
}

auto Fill(Game* game, Unit* player, Unit* npc) noexcept -> void {
	if (!t_eventStore || MapEvent(game) != GheedEvent || MapEventSpawns(game) >= StockBuilt || !BuildStock(game, npc)) {
		g_fill(game, player, npc);
		return;
	}
	// what D2R's fill does first: stamp the store record's time
	uint64_t index = 0;
	if (uint8_t* record = g_record(game, npc, &index); record != nullptr) {
		*reinterpret_cast<uint64_t*>(record + StoreStamp) = g_now();
	}
}

// The three places where D2R looks his store up by NPC class. The SDK has no service for an NPC's store or for a trade, so
// these are hooks; the buy (0x53d850) is wrapped above. A sale to him goes to the inventory his unit holds (0x53f1a0).
//
// D2R's trade open 0x540850 (game, player, npc), a gamble too: fills a record that holds no stock (0x53c9f0, Fill above)
// and sends the store's items to the player.
constexpr char TradePattern[] =
	"48 89 5c 24 20 55 56 57 41 54 41 56 48 83 ec 50 4d 8b e0 48 8b f2 49 8b d4 4c 8d 84 24 80 00 00 00";
constexpr uint8_t TradeEntry[] = {0x48, 0x89, 0x5c, 0x24, 0x20, 0x55, 0x56, 0x57, 0x41, 0x54, 0x41, 0x56, 0x48, 0x83, 0xec, 0x50};
// its call to 0x502f00 (game, record, npc), which frees a record's stock and ends in 0x540aa0 (npc, record): the unit holds
// that record's inventory from then on (+0x98, a weak reference), as D2R sets it when it spawns an NPC
constexpr CallSite TradeEmpty {0x102, {0x48, 0x8b, 0xd3, 0x48, 0x8b, 0xcf}, {0x4d, 0x8b, 0xc4, 0x48, 0x8b, 0xd6}};
constexpr CallSite EmptyAttach {0x4a, {0x48, 0x8b, 0xd7, 0x48, 0x8b, 0xce}, {0x48, 0x8b, 0x5c, 0x24, 0x30, 0x48}};
// D2R 0x540490 (game, player, npc, item, gone): 1 when the player trades with this NPC and the item is in the store. Each
// send of a store's item to a player asks it (0x536410): a trade open, a sale, and what another player buys.
constexpr char SeesPattern[] = "48 89 5c 24 08 48 89 6c 24 10 48 89 74 24 18 48 89 7c 24 20 41 56 48 83 ec 20 49 8b e8 48 8b f2 4c 8b f1 "
                               "48 8d 15 ?? ?? ?? ?? 48 8b cd 41 b8 de 07 00 00";
constexpr uint8_t SeesEntry[] = {0x48, 0x89, 0x5c, 0x24, 0x08, 0x48, 0x89, 0x6c, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18};
using TradeFn = void (*)(Game* game, Unit* player, Unit* npc) noexcept;
using EmptyFn = void (*)(Game* game, uint8_t* record, Unit* npc) noexcept;
using AttachFn = void (*)(Unit* npc, uint8_t* record) noexcept;
using SeesFn = int32_t (*)(Game* game, Unit* player, Unit* npc, Unit* item, int32_t gone) noexcept;
TradeFn g_trade = nullptr;
EmptyFn g_empty = nullptr;
AttachFn g_attach = nullptr;
SeesFn g_sees = nullptr;

// D2R gave his unit the Act I Gheed's inventory when it spawned him, so it gets the event's at every trade. A stock from an
// earlier Gheed event of the same game goes first.
auto Trade(Game* game, Unit* player, Unit* npc) noexcept -> void {
	const EventStore store {game, npc};
	if (uint8_t* record = store.Record(); record != nullptr) {
		if (record[StoreFilled] != 0 && MapEvent(game) == GheedEvent && MapEventSpawns(game) < StockBuilt) {
			g_empty(game, record, npc);
		}
		g_attach(npc, record);
	}
	g_trade(game, player, npc);
}

auto Sees(Game* game, Unit* player, Unit* npc, Unit* item, int32_t gone) noexcept -> int32_t {
	const EventStore store {game, npc};
	return g_sees(game, player, npc, item, gone);
}

auto ThinkNpc(Game* game, Unit* unit, uint8_t* tick) noexcept -> void {
	if (IsMapGheed(unit)) {
		g_idles.fetch_add(1, std::memory_order_relaxed);
		d2r::Engine<void (*)(Game*, Unit*, int32_t) noexcept>(d2r::sig::AiIdle)(game, unit, IdleFrames);
		return;
	}
	ai_registry::Vanilla(NpcAiRow)(game, unit, tick);
}

// The unit id a refresh names is map Gheed's: class 147 in a map level, in the host's game
auto IsMapGheedId(uint32_t id) noexcept -> bool {
	const auto identity = D2RL::Units::Identity(D2RL::Lifecycle::UnitType::Monster, id);
	D2RL::UnitHandle unit {};
	D2RL::Units::UnitInfo info {.structSize = D2RL::Units::UnitInfoSize};
	const bool map = g_units->handleFromIdentity(g_context, &identity, &unit) == D2RL::Units::Result::Success &&
	                 g_units->getUnitInfo(g_context, unit, &info) == D2RL::Units::Result::Success &&
	                 info.identity.classId == GheedClass && IsMapLevel(static_cast<int32_t>(info.levelId));
	if (map) {
		g_refused.fetch_add(1, std::memory_order_relaxed);
	}
	return map;
}

auto __cdecl OnVendorCommand(const D2RL::PluginContext*, const D2RL::Network::ClientCommandRequest* request, void*) noexcept
    -> D2RL::Network::ClientCommandOutcome {
	return pd2::gheed::FilterRefresh(request, IsMapGheedId);
}

// Map Gheed has no Refresh Stock (BRODIABLO/Diablo#1956): the host refuses the command, before the gold is taken. The
// loader removes the wrapper when the plugin unloads
auto BlockRefresh(const D2RL::PluginContext* context) noexcept -> bool {
	constexpr auto Ok = D2RL::ServiceQueryResult::Success;
	const D2RL::NetworkService* network = nullptr;
	const D2RL::Network::ClientCommandWrapperRegistration registration {
	    D2RL::Network::ClientCommandWrapperRegistrationSize, D2RL::ClientCommands::SubscribeToVendorOpcode, OnVendorCommand, nullptr};
	D2RL::Network::ClientCommandWrapperHandle handle {};
	const bool on = context->QueryService(&network) == Ok &&
	                D2RL::HasNetworkServiceField(network, D2RL::NetworkServiceWrapClientCommandFieldEnd) &&
	                context->QueryService(&g_units) == Ok &&
	                D2RL::HasUnitServiceField(g_units, D2RL::UnitServiceGetUnitInfoFieldEnd) &&
	                network->wrapClientCommand(context, &registration, &handle) == D2RL::Network::Result::Success;
	if (!on) {
		plog::Warn("gheed store: the client command wrapper was refused, Refresh Stock stays on at map Gheed");
	}
	return on;
}

// the target of the e8 at `base + site.offset`, or 0 when the bytes around it differ
auto CallTarget(uint64_t base, const CallSite& site) noexcept -> uint64_t {
	const auto* at = reinterpret_cast<const uint8_t*>(base + site.offset);
	if (std::memcmp(at - sizeof(site.before), site.before, sizeof(site.before)) != 0 || at[0] != 0xe8 ||
	    std::memcmp(at + 5, site.after, sizeof(site.after)) != 0) {
		return 0;
	}
	int32_t rel = 0;
	std::memcpy(&rel, at + 1, sizeof(rel));
	return base + site.offset + 5 + static_cast<int64_t>(rel);
}

// The event's own store: all of its hooks or none of its work (g_ownStore)
auto InstallOwnStore(const D2RL::PluginContext* context) noexcept -> bool {
	uint64_t trade = 0, classRecord = 0;
	if (sigscan::ScanUnique(context->exeBase, TradePattern, 0, &trade) != 1 ||
	    sigscan::ScanUnique(context->exeBase, ClassRecordPattern, 0, &classRecord) != 1) {
		return false;
	}
	const uint64_t empty = CallTarget(context->exeBase + trade, TradeEmpty);
	const uint64_t attach = empty != 0 ? CallTarget(empty, EmptyAttach) : 0;
	if (attach == 0) {
		return false;
	}
	g_empty = reinterpret_cast<EmptyFn>(empty);
	g_attach = reinterpret_cast<AttachFn>(attach);
	g_classRecord = reinterpret_cast<ClassRecordFn>(context->exeBase + classRecord);
	return sigscan::HookBySignature(context, "StoreSees", SeesPattern, 0, SeesEntry, sizeof(SeesEntry), &Sees, &g_sees) &&
	       sigscan::HookBySignature(context, "StoreBuy", BuyPattern, 0, BuyEntry, sizeof(BuyEntry), &Buy, &g_buy) &&
	       sigscan::HookBySignature(context, "TradeOpen", TradePattern, 0, TradeEntry, sizeof(TradeEntry), &Trade, &g_trade);
}

}  // namespace

auto InstallGheedStore(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> int {
	g_context = context;
	const bool blocked = BlockRefresh(context);
	uint64_t maker = 0, think = 0, fill = 0;
	const bool found = d2r::sig::UnitRoom.state == sigscan::State::Ok && d2r::sig::RoomLevelId.state == sigscan::State::Ok &&
	                   d2r::sig::ItemSpawn.state == sigscan::State::Ok && d2r::sig::SetItemFlag.state == sigscan::State::Ok &&
	                   d2r::sig::ItemQuality.state == sigscan::State::Ok && d2r::sig::AiIdle.state == sigscan::State::Ok &&
	                   sigscan::ScanUnique(context->exeBase, MakerPattern, 0, &maker) == 1 &&
	                   sigscan::ScanUnique(context->exeBase, NpcThinkPattern, 0, &think) == 1 &&
	                   sigscan::ScanUnique(context->exeBase, FillPattern, 0, &fill) == 1;
	const uint64_t record = found ? CallTarget(context->exeBase + fill, FillRecord) : 0;
	const uint64_t now = found ? CallTarget(context->exeBase + fill, FillNow) : 0;
	const uint64_t free = found ? CallTarget(context->exeBase + maker, MakerFree) : 0;
	if (!found || record == 0 || now == 0 || free == 0) {
		plog::Warn("gheed store: a signature or call site was not found (store fill, item maker, Npc think or a shared entry), off");
		std::snprintf(report, reportSize, "map Gheed FAILED (signature), Refresh Stock blocked%s", blocked ? "" : " FAILED");
		return 0;
	}
	g_maker = reinterpret_cast<MakerFn>(context->exeBase + maker);
	g_record = reinterpret_cast<RecordFn>(record);
	g_now = reinterpret_cast<NowFn>(now);
	g_free = reinterpret_cast<FreeFn>(free);
	// off on a miss: he then sells D2R's plain stock, as the Act I Gheed
	const bool own = InstallOwnStore(context);
	// the item creation hook first: the fill hook is what calls into it
	const bool store = own &&
	                   sigscan::HookBySignature(context, "StoreItemCreate", CreatePattern, 0, CreateEntry, sizeof(CreateEntry),
	                                            &CreateItem, &g_create) &&
	                   ListenForPrices(context) &&
	                   sigscan::HookBySignature(context, "TradeFill", FillPattern, 0, FillEntry, sizeof(FillEntry), &Fill, &g_fill);
	g_ownStore = store;
	const bool still = ai_registry::RegisterAt(context, NpcAiRow, context->exeBase + think, GheedClass, &ThinkNpc);
	// off on a miss: his stock is then bought unidentified, as before #1962
	g_identify = store && d2r::sig::FindUnit.state == sigscan::State::Ok && d2r::sig::UnitInventory.state == sigscan::State::Ok &&
	             d2r::sig::IdentifyItem.state == sigscan::State::Ok;
	// a miss leaves a bought unique quiver duplicable
	const bool once = store && sigscan::HookBySignature(context, "StoreKeep", KeepPattern, 0, KeepEntry, sizeof(KeepEntry), &Keep, &g_keep);
	std::snprintf(report, reportSize, "map Gheed: own store%s, unique stock%s, bought identified%s, bought once%s, stands still%s, Refresh Stock blocked%s",
	              own ? "" : " FAILED", store ? "" : " FAILED", g_identify ? "" : " FAILED", once ? "" : " FAILED",
	              still ? "" : " FAILED", blocked ? "" : " FAILED");
	return store && g_identify && once && still && blocked ? 1 : 0;
}

auto GheedStoreCounters(char* out, size_t size) noexcept -> void {
	std::snprintf(out, size, "gheed store: %u stocks, %u uniques, %u identified on buy, %u idles, %u refreshes refused",
	              g_stocks.load(), g_uniques.load(), g_identified.load(), g_idles.load(), g_refused.load());
}
