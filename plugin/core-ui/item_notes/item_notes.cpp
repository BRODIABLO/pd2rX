// pd2rX item notes (BRODIABLO/Diablo#1535, #1536, #1538): extra tooltip lines on magic, rare, crafted and non-magic items
// and on maps, where the description line of a dangerous roll also turns red or purple. The rules are
// common/item_notes/ (no engine types, host tests); this file reads the item and the character through PluginSDK
// services, adds the lines with the SDK's item tooltip listener, colours the lines of highlighted stats and map rolls
// with its tooltip edit listener and keeps the Item Notes setting.
//
// One engine call has no SDK service: whether a cubemain row takes the item is the cube's own input match
// (common/cube_input_match.h), so the notes and the cube cannot disagree. No hook, no patch.
//
// The setting is a dropdown of the settings host (aa-settings-host, Options > Gameplay), saved in
// config\core-ui-item-notes.toml. Held keys are read, never consumed, so Ctrl keeps doing what it does.
#include "item_notes.h"

#include "part_registry.h"

#include "cube_input_match.h"
#include "cube_recipes.h"
#include "log.h"
#include "property_ids.h"

#include "item_notes/highlights.h"
#include "item_notes/map_character.h"
#include "item_notes/notes.h"
#include "item_notes/stats_read.h"

#include <D2RLPlugin/input.h>
#include <D2RLPlugin/inventory.h>
#include <D2RLPlugin/item.h>
#include <D2RLPlugin/localization.h>
#include <D2RLPlugin/plugin_communication.h>
#include <D2RLPlugin/shared_events.h>
#include <D2RLPlugin/skills.h>
#include <D2RLPlugin/stats.h>
#include <D2RLPlugin/units.h>

#include <atomic>
#include <cstdio>
#include <cstring>
#include <string>

namespace {

namespace notes = pd2rx::item_notes;
namespace shared = D2RL::SharedEvents;
namespace comm = D2RL::PluginCommunication;
using d2r::At;
using d2r::Unit;

// settings-host's row ABI (settings-host/plugin.cpp `abi`): the calls this file makes
namespace settings_abi {
enum class Result : uint32_t { Success = 0 };
using RowHandle = uint64_t;
struct DropdownSpec {
	uint32_t structSize;
	uint32_t section;
	const char* pluginId;
	const char* key;
	const char* label;
	const char* tooltip;
	const char* const* options;
	uint32_t optionCount;
	int32_t selectedIndex;
	int32_t defaultIndex;
	void(__cdecl* onApplied)(int32_t value, void* userData) noexcept;
	void* userData;
	int32_t(__cdecl* onRefresh)(void* userData) noexcept;
};
struct ServiceV1 {
	uint32_t serviceSize;
	uint32_t serviceVersion;
	void* addToggle;
	void* removeRow;
	void* addSlider;
	void* setToggle;
	void* setSlider;
	Result(__cdecl* addDropdown)(const DropdownSpec*, RowHandle*) noexcept;
};
static_assert(sizeof(DropdownSpec) == 88);
}  // namespace settings_abi

constexpr const char* OptionLabels[] = {"Off", "Hold key", "Always"};  // Mode's order
constexpr int LocationRightArm = 4, LocationLeftArm = 5;  // the current weapon set's hands

const D2RL::PluginContext* g_context = nullptr;
const D2RL::ItemService* g_items = nullptr;
const D2RL::UnitService* g_units = nullptr;
const D2RL::StatService* g_stats = nullptr;
const D2RL::SkillService* g_skills = nullptr;
const D2RL::InputService* g_input = nullptr;
const D2RL::InventoryService* g_inventory = nullptr;
const D2RL::PluginCommunicationService* g_comms = nullptr;
const D2RL::LocalizationService* g_strings = nullptr;

notes::Data g_data;
notes::StatIds g_statIds;
notes::ProcSkills g_procs;
notes::StatLines g_statLines;
std::atomic<int> g_mode {static_cast<int>(notes::DefaultMode)};
std::wstring g_file;
bool g_rowAdded = false;
bool g_ready = false;  // the tables are read and every service is there
std::atomic<uint32_t> g_tooltips {0}, g_noted {0};
bool g_maps = false, g_body = false;  // the map tables are read; the body editor is in
// the last map text recoloured, for the status command: no log line per hover (docs/features/core-rules/hot-path-log-lines.md)
std::atomic<uint32_t> g_mapTexts {0}, g_mapRed {0}, g_mapPurple {0}, g_mapMissing {0};
char g_mapCode[8] {};  // written and read on the UI thread
// The last hovered map's character, for the status command; written and read on the UI thread
notes::maps::Character g_judged, g_fromMap;
int g_judgedLevel = 0;
// the same for the last highlighted text
std::atomic<uint32_t> g_marks {0}, g_markLines {0}, g_markMissing {0};
char g_markCode[8] {};

auto Mode() noexcept -> notes::Mode { return notes::ModeOf(g_mode.load(std::memory_order_relaxed)); }

void ReadMode() {
	FILE* file = _wfopen(g_file.c_str(), L"rb");
	if (file == nullptr) {
		return;  // a new install: hold
	}
	char text[1024];
	const size_t n = std::fread(text, 1, sizeof(text), file);
	std::fclose(file);
	g_mode = static_cast<int>(notes::ParseMode(std::string_view(text, n)));
}

void __cdecl OnPicked(int32_t index, void*) noexcept {
	const notes::Mode mode = notes::ModeOf(index);
	g_mode = static_cast<int>(mode);
	try {
		const std::string text = notes::FileText(mode);
		FILE* file = _wfopen(g_file.c_str(), L"wb");
		const bool saved = file != nullptr && std::fwrite(text.data(), 1, text.size(), file) == text.size();
		if (file != nullptr) {
			std::fclose(file);
		}
		plog::Info("item notes: %s%s", notes::ModeNames[static_cast<int>(mode)], saved ? "" : " (not saved)");
	} catch (...) {
	}
}

auto __cdecl OnRefresh(void*) noexcept -> int32_t { return g_mode.load(); }

// One line per new outcome: a late host is tried again on each tooltip.
void LogRow(const char* what, uint32_t result) noexcept {
	static const char* s_what = nullptr;
	static uint32_t s_result = 0;
	if (what != s_what || result != s_result) {
		s_what = what;
		s_result = result;
		plog::Info("item notes: Options row %s (result %u)", what, result);
	}
}

// The Options > Gameplay row, once the settings host is there. The log says whether it was added and why not; the host
// logs whether D2R then shows it.
void AddRow() noexcept {
	if (g_rowAdded || g_comms == nullptr) {
		return;
	}
	const comm::AcquireServiceRequest request {.structSize = comm::AcquireServiceRequestSize,
	                                           .providerPluginId = "aa-settings-host",
	                                           .name = "settings",
	                                           .minimumVersion = 1,
	                                           .minimumTableSize = sizeof(settings_abi::ServiceV1)};
	comm::AcquiredService acquired {};
	acquired.structSize = comm::AcquiredServiceSize;
	const comm::Result got = g_comms->acquireService(g_context, &request, &acquired);
	if (got != comm::Result::Success || acquired.table == nullptr) {
		LogRow("NOT added yet: no settings service from aa-settings-host", static_cast<uint32_t>(got));
		return;
	}
	const auto* service = static_cast<const settings_abi::ServiceV1*>(acquired.table);
	const settings_abi::DropdownSpec spec {.structSize = sizeof(settings_abi::DropdownSpec),
	                                       .pluginId = "core-ui",
	                                       .key = "item_notes",
	                                       .label = "Item Notes",
	                                       .tooltip = "Extra lines on items: recipes, runewords that fit and more.",
	                                       .options = OptionLabels,
	                                       .optionCount = 3,
	                                       .selectedIndex = g_mode.load(),
	                                       .defaultIndex = static_cast<int32_t>(notes::DefaultMode),
	                                       .onApplied = OnPicked,
	                                       .onRefresh = OnRefresh};
	settings_abi::RowHandle handle = 0;
	const settings_abi::Result added = service->addDropdown(&spec, &handle);
	g_rowAdded = added == settings_abi::Result::Success;
	LogRow(g_rowAdded ? "added" : "NOT added: aa-settings-host refused it", static_cast<uint32_t>(added));
}

void __cdecl OnHostReady(const D2RL::PluginContext*, const comm::EventView*, void*) noexcept { AddRow(); }

auto CtrlHeld() noexcept -> bool {
	D2RL::Input::InputState keys {};
	keys.structSize = D2RL::Input::InputStateSize;
	return g_input->getInputState(g_context, &keys) == D2RL::Input::Result::Success && D2RL::Input::IsKeyHeld(keys, 0x11);
}

struct Entries {
	notes::Facts* facts;
	const notes::StatIds* ids;
};

auto __cdecl OnStat(const D2RL::PluginContext*, const D2RL::Stats::StatEntry* entry, void* user) noexcept -> D2RL::Units::Visit {
	const auto* e = static_cast<const Entries*>(user);
	try {
		notes::AddStat(*e->ids, *e->facts, static_cast<int>(entry->statId), static_cast<int>(entry->layer), entry->value);
	} catch (...) {
	}
	return D2RL::Units::Visit::Continue;
}

void ReadStats(D2RL::UnitHandle unit, notes::Facts* facts) noexcept {
	Entries entries {facts, &g_statIds};
	uint32_t count = 0;
	(void)g_stats->forEachStat(g_context, unit, D2RL::Stats::ValueKind::Effective, OnStat, &entries, &count);
}

struct ListSum {
	uint32_t stat;
	int total;
};

auto __cdecl SumList(const D2RL::PluginContext* context, const D2RL::Stats::StatListInfo*, D2RL::Stats::StatListRef list, void* user) noexcept
    -> D2RL::Units::Visit {
	auto* sum = static_cast<ListSum*>(user);
	int32_t value = 0;
	if (g_stats->readListStat(context, list, sum->stat, 0, &value) == D2RL::Stats::Result::Success) {
		sum->total += value;
	}
	return D2RL::Units::Visit::Continue;
}

// One stat added up over the unit's stat lists
auto ReadListSum(D2RL::UnitHandle unit, int stat) noexcept -> int {
	if (stat < 0) {
		return 0;
	}
	ListSum sum {static_cast<uint32_t>(stat), 0};
	uint32_t count = 0;
	(void)g_stats->forEachStatList(g_context, unit, D2RL::Stats::AllStatLists, SumList, &sum, &count);
	return sum.total;
}

// What the map the player is in gives them: the stat in the list of state `map`, which core-events' map stats hold on the
// player (plugin/core-events/maps/native_stats.cpp); 0 outside a map
auto ReadMapValue(D2RL::UnitHandle player, int stat) noexcept -> int {
	constexpr uint32_t MapState = 244;
	int32_t value = 0;
	return g_stats->readStateStat(g_context, player, MapState, static_cast<uint32_t>(stat), 0, &value) == D2RL::Stats::Result::Success
	           ? value
	           : 0;
}

auto ReadValue(D2RL::UnitHandle unit, int stat) noexcept -> int {
	int32_t value = 0;
	return stat >= 0 && g_stats->readStat(g_context, unit, static_cast<uint32_t>(stat), 0, D2RL::Stats::ValueKind::Effective,
	                                      &value) == D2RL::Stats::Result::Success
	           ? value
	           : 0;
}

// The shields in the local player's hands, a grimoire included
template <typename Visit>
void ForHeldShields(Visit&& visit) {
	D2RL::PlayerHandle owner = D2RL::InvalidPlayerHandle;
	if (g_inventory->getLocalPlayer(g_context, &owner) != D2RL::Inventory::Result::Success) {
		return;
	}
	for (const int location : {LocationRightArm, LocationLeftArm}) {
		D2RL::ItemHandle held = D2RL::InvalidItemHandle;
		D2RL::Items::ItemInfo heldInfo {};
		heldInfo.structSize = D2RL::Items::ItemInfoSize;
		D2RL::UnitHandle unit = D2RL::InvalidUnitHandle;
		if (g_inventory->getEquippedItem(g_context, owner, location, &held) != D2RL::Inventory::Result::Success ||
		    g_items->getItemInfo(g_context, held, &heldInfo) != D2RL::Items::Result::Success ||
		    g_units->handleFromItem(g_context, held, &unit) != D2RL::Units::Result::Success) {
			continue;
		}
		notes::Facts shield;
		shield.types = notes::TypesOf(g_data.tables, pd2rx::upgrade_note::CodeText(heldInfo.code));
		if (shield.Is("shld")) {
			visit(unit, shield);
		}
	}
}

// The character's class, level, own +% experience and +to block, without the block of a shield it holds (the shield in the
// tooltip replaces it)
auto ReadWearer() noexcept -> notes::Wearer {
	notes::Wearer out;
	D2RL::UnitHandle player = D2RL::InvalidUnitHandle;
	D2RL::Units::PlayerInfo info {};
	info.structSize = D2RL::Units::PlayerInfoSize;
	if (g_units->getLocalPlayer(g_context, &player) != D2RL::Units::Result::Success ||
	    g_units->getPlayerInfo(g_context, player, &info) != D2RL::Units::Result::Success) {
		return out;
	}
	out.classId = static_cast<int>(info.classId);
	out.level = static_cast<int>(info.level);
	out.otherToBlock = ReadValue(player, g_statIds.toBlock);
	// the current map's own experience roll is on the player too
	out.ownXp = ReadValue(player, notes::maps::AddExperienceStat) - ReadMapValue(player, notes::maps::AddExperienceStat);
	ForHeldShields([&out](D2RL::UnitHandle unit, notes::Facts& shield) {
		ReadStats(unit, &shield);
		out.otherToBlock -= shield.stats.toBlock;
	});
	return out;
}

auto CubeRow(const notes::Row& row, void* user) -> bool {
	using namespace d2r::rva;
	Unit* item = static_cast<Unit*>(user);
	const uint32_t dataFlag = d2r::Engine<uint8_t (*)(Unit*) noexcept>(d2r::sig::UnitDataFlag)(item);
	const auto recipes = pd2::cuberecipes::Get(dataFlag);
	if (row.index >= static_cast<size_t>(recipes->Count())) {
		return false;
	}
	const uint8_t* r = recipes->Row(static_cast<int32_t>(row.index));
	// the text row and the engine record must be the same row: enabled, with the same input count
	return r != nullptr && r[CubeEnabled] != 0 && r[CubeNumInputs] == row.numInputs && pd2::CubeInputMatches(r + CubeInputs, item);
}

// A string in the game's language, empty without one
auto StringOf(const std::string& key) -> std::string {
	char text[256] {};
	const std::string full = "d2r:" + key;
	return g_strings->getStringByKey(g_context, full.c_str(), text, sizeof(text), nullptr) == D2RL::Localization::Result::Success
	           ? std::string(text)
	           : std::string {};
}

auto SkillString(const std::string& key, void*) -> std::string { return notes::Trimmed(StringOf(key).c_str()); }

// The runeword's string in the game's language, the table's English name without one
auto RunewordName(const notes::Runeword& word, void*) -> std::string {
	char text[128] {};
	const std::string key = "d2r:" + word.key;
	return g_strings->getStringByKey(g_context, key.c_str(), text, sizeof(text), nullptr) == D2RL::Localization::Result::Success &&
	               text[0] != '\0'
	           ? notes::Trimmed(text)
	           : word.fallback;
}

auto __cdecl OnSocketed(const D2RL::PluginContext*, const D2RL::Items::ItemInfo*, uint32_t, void*) noexcept -> D2RL::Units::Visit {
	return D2RL::Units::Visit::Stop;
}

// Whether a socket holds something, and whether the item is a completed runeword. ItemInfo.socketedItemCount reads 0 for
// a reloaded runeword, so the sockets are listed. True when either read fails: no list beats a wrong one.
void ReadSockets(D2RL::ItemHandle item, D2RL::UnitHandle unit, notes::Facts* facts) noexcept {
	uint32_t count = 0;
	facts->filled = facts->sockets > 0 &&
	                (g_items->forEachSocketedItem(g_context, unit, OnSocketed, nullptr, &count) != D2RL::Items::Result::Success ||
	                 count > 0);
	D2RL::Items::ItemDetails details {};
	details.structSize = D2RL::Items::ItemDetailsSize;
	facts->runeword = g_items->getItemDetails(g_context, item, &details, nullptr, 0) != D2RL::Items::Result::Success ||
	                  (details.flags & D2RL::Items::ItemDetailRuneword) != 0;
}

struct CraftRead {
	notes::Context* context;
	int level;
	int affixLevel;
};

void __cdecl ReadCraft(const D2RL::PluginContext*, D2RL::Native::Game*, D2RL::Native::Unit* native, void* user) noexcept {
	auto* read = static_cast<CraftRead*>(user);
	try {
		notes::Context& c = *read->context;
		c.match = {CubeRow, reinterpret_cast<Unit*>(native)};
		const auto crafts = notes::CraftsFor(c);
		const auto base = g_data.tables.bases.find(c.facts.code);
		if (crafts.empty() || base == g_data.tables.bases.end()) {
			return;
		}
		const notes::Row& row = crafts.front()->row;
		read->affixLevel = notes::AffixLevel(notes::OutputItemLevel(row.lvl, row.plvl, row.ilvl, read->level, c.facts.itemLevel),
		                                     base->second.level, base->second.magicLevel);
	} catch (...) {
		read->affixLevel = 0;
	}
}

}  // namespace

namespace pd2rx::item_notes {

auto Ready() noexcept -> bool { return g_ready; }

auto ReadFacts(const D2RL::PluginContext*, D2RL::ItemHandle item, D2RL::UnitHandle unit, const D2RL::Items::ItemInfo& info) -> Facts {
	Facts f;
	f.code = pd2rx::upgrade_note::CodeText(info.code);
	f.types = TypesOf(g_data.tables, f.code);
	f.quality = static_cast<int>(info.quality);
	f.itemLevel = static_cast<int>(info.itemLevel);
	f.identified = (info.stateFlags & D2RL::Items::ItemStateIdentified) != 0;
	f.ethereal = (info.stateFlags & D2RL::Items::ItemStateEthereal) != 0;
	f.inCube = info.container == D2RL::Items::ItemContainer::Cube;
	f.sockets = static_cast<int>(info.socketCount);
	ReadStats(unit, &f);
	if (f.Is("weap")) {  // the game leaves enhanced damage out of a weapon's totals (measured, BRODIABLO/Diablo#1629)
		f.stats.damagePercent = ReadListSum(unit, g_statIds.enhancedDamage);
	}
	if (f.quality >= LowQuality && f.quality <= Superior) {
		ReadSockets(item, unit, &f);
	}
	return f;
}

auto CraftedAffixLevel(const D2RL::PluginContext* context, D2RL::UnitHandle unit, const Facts& facts, int level) noexcept -> int {
	if (!g_ready || level < 1 || facts.itemLevel <= UnknownLevel) {
		return 0;
	}
	try {
		Context c {.data = g_data, .facts = facts};
		CraftRead read {&c, level, 0};
		return g_units->withNativeUnit(context, unit, ReadCraft, &read) == D2RL::Units::Result::Success ? read.affixLevel : 0;
	} catch (...) {
		return 0;
	}
}

}  // namespace pd2rx::item_notes

namespace {

struct Build {
	notes::Context* context;
	notes::Lines lines;
};

void __cdecl CollectLines(const D2RL::PluginContext*, D2RL::Native::Game*, D2RL::Native::Unit* native, void* user) noexcept {
	auto* build = static_cast<Build*>(user);
	try {
		build->context->match = {CubeRow, reinterpret_cast<Unit*>(native)};
		build->lines = notes::Collect(*build->context);
	} catch (...) {
		build->lines.clear();
	}
}

struct SkillOfState {
	int32_t skill = 0, level = 0;
};

auto __cdecl KeepSkill(const D2RL::PluginContext* context, const D2RL::Stats::StatListInfo*, D2RL::Stats::StatListRef list, void* user) noexcept
    -> D2RL::Units::Visit {
	constexpr uint32_t ModifierSkill = 350, ModifierLevel = 351;
	auto* out = static_cast<SkillOfState*>(user);
	(void)g_stats->readListStat(context, list, ModifierSkill, 0, &out->skill);
	(void)g_stats->readListStat(context, list, ModifierLevel, 0, &out->level);
	return D2RL::Units::Visit::Stop;  // the game reads the state's first list
}

// Holy Shield's defense percent, as the game's defense adds it (0x347ba2 to 0x347c75, D2RLoader 1.4.2): the calc1 of the
// skill that gave the state, only while a shield is held
auto HolyShieldPercent(D2RL::UnitHandle player) noexcept -> int {
	constexpr uint32_t HolyShieldState = 101;
	SkillOfState by;
	uint32_t count = 0;
	(void)g_stats->forEachStatList(g_context, player, HolyShieldState, KeepSkill, &by, &count);
	if (by.skill <= 0 || by.level <= 0) {
		return 0;
	}
	bool shielded = false;
	ForHeldShields([&shielded](D2RL::UnitHandle, notes::Facts&) { shielded = true; });
	int32_t percent = 0;
	return shielded && g_skills->evaluateSkillCalc(g_context, player, static_cast<uint32_t>(by.skill), by.level,
	                                               D2RL::Skills::SkillCalcField::Calc1, &percent) == D2RL::Units::Result::Success
	           ? percent
	           : 0;
}

// The values the map limits depend on, by itemstatcost.txt row; maximum life and replenish life are in 1/256 as the game
// stores them
template <typename Read>
auto CharacterStats(Read&& read) noexcept -> notes::maps::Character {
	constexpr int Dexterity = 2, MaxLife = 7, ItemDefensePercent = 16, Defense = 31, FireRes = 39, MaxFireRes = 40, LightRes = 41,
	              MaxLightRes = 42, ColdRes = 43, MaxColdRes = 44, Replenish = 74, HitRecovery = 99, SkillDefensePercent = 171,
	              DefenseOverride = 182;
	notes::maps::Character out;
	out.maxLife256 = read(MaxLife);
	out.replenish = read(Replenish);
	out.hitRecovery = read(HitRecovery);
	out.fireRes = read(FireRes);
	out.coldRes = read(ColdRes);
	out.lightRes = read(LightRes);
	out.maxFireRes = read(MaxFireRes);
	out.maxColdRes = read(MaxColdRes);
	out.maxLightRes = read(MaxLightRes);
	out.baseDefense = read(Defense) + read(Dexterity) / 4;
	out.defensePercent = read(SkillDefensePercent) + read(ItemDefensePercent);
	out.defenseOverride = read(DefenseOverride);
	return out;
}

// The local player without the map they are in, resistances as the character screen shows them in Hell
auto ReadCharacter() noexcept -> notes::maps::Character {
	notes::maps::Character out;
	g_fromMap = {};
	D2RL::UnitHandle player = D2RL::InvalidUnitHandle;
	D2RL::Units::PlayerInfo info {};
	info.structSize = D2RL::Units::PlayerInfoSize;
	if (g_units->getLocalPlayer(g_context, &player) != D2RL::Units::Result::Success ||
	    g_units->getPlayerInfo(g_context, player, &info) != D2RL::Units::Result::Success) {
		return out;
	}
	out = CharacterStats([player](int stat) noexcept { return ReadValue(player, stat); });
	out.classId = static_cast<int>(info.classId);
	out.level = static_cast<int>(info.level);
	out.fireRes += notes::maps::HellResistPenalty;
	out.coldRes += notes::maps::HellResistPenalty;
	out.lightRes += notes::maps::HellResistPenalty;
	out.defensePercent += HolyShieldPercent(player);
	g_fromMap = CharacterStats([player](int stat) noexcept { return ReadMapValue(player, stat); });
	return notes::maps::WithoutMap(out, g_fromMap);
}

// The map's coloured rolls; none for an item that is not a map, or whose rolls are not shown yet
auto MapColours(const std::string& code, const notes::Facts& facts) -> notes::maps::Colours {
	const auto map = g_data.maps.tables.maps.find(code);
	if (map == g_data.maps.tables.maps.end() || (!facts.identified && facts.quality >= notes::Magic)) {
		return {};
	}
	const notes::maps::Character c = ReadCharacter();
	const int level = notes::maps::MonsterLevel(map->second, facts.rolls);
	g_judged = c;
	g_judgedLevel = level;
	return notes::maps::MapColoursFor(code, map->second, g_data.maps.tables, facts.rolls, &c);
}

void __cdecl OnTooltip(const D2RL::PluginContext* context, shared::ItemTooltipEvent* event, void*) noexcept {
	const notes::Mode mode = Mode();
	AddRow();  // a host that came late
	if (event == nullptr || mode == notes::Mode::Off) {
		return;
	}
	D2RL::Items::ItemInfo info {};
	info.structSize = D2RL::Items::ItemInfoSize;
	D2RL::UnitHandle unit = D2RL::InvalidUnitHandle;
	if (g_items->getItemInfo(context, event->item, &info) != D2RL::Items::Result::Success ||
	    g_units->handleFromItem(context, event->item, &unit) != D2RL::Units::Result::Success) {
		return;
	}
	try {
		if (!notes::Noted(static_cast<int>(info.quality))) {
			return;
		}
		g_tooltips.fetch_add(1, std::memory_order_relaxed);
		notes::Context c {.data = g_data};
		notes::Facts& f = c.facts;
		f = notes::ReadFacts(context, event->item, unit, info);
		c.wearer = ReadWearer();
		c.namer = {RunewordName, nullptr};
		c.strings = {SkillString, nullptr};
		Build build {&c, {}};
		if (g_units->withNativeUnit(context, unit, CollectLines, &build) != D2RL::Units::Result::Success) {
			return;
		}
		const bool coloured = g_body && g_maps && MapColours(f.code, f) != notes::maps::Colours {};
		const std::string text = notes::Compose(mode, CtrlHeld(), build.lines, coloured);
		if (text.empty() || text.size() + 1 > event->capacity) {
			return;
		}
		std::memcpy(event->text, text.c_str(), text.size() + 1);
		event->length = static_cast<uint32_t>(text.size());
		g_noted.fetch_add(1, std::memory_order_relaxed);
	} catch (...) {
	}
}

// The upgrade note's strength, dexterity and next base (BRODIABLO/Diablo#1540), whatever the Item Notes setting; empty
// when the text has no upgrade note
auto UpgradeText(const D2RL::PluginContext* context, const D2RL::Items::ItemInfo& info, D2RL::ItemHandle item, std::string_view body)
    -> std::string {
	namespace upgrade = pd2rx::upgrade_note;
	if (body.find(upgrade::HeaderStart) == std::string_view::npos) {
		return {};
	}
	const std::string code = upgrade::CodeText(info.code);
	upgrade::Tier tier = upgrade::Tier::None;
	upgrade::Target(g_data.bases, code, &tier, upgrade::Tier::Elite);
	D2RL::UnitHandle unit = D2RL::InvalidUnitHandle;
	if ((tier != upgrade::Tier::Normal && tier != upgrade::Tier::Exceptional) ||
	    g_units->handleFromItem(context, item, &unit) != D2RL::Units::Result::Success) {
		return {};
	}
	const upgrade::Base* next = upgrade::Target(g_data.bases, code, &tier,
	                                            tier == upgrade::Tier::Normal ? upgrade::Tier::Exceptional : upgrade::Tier::Elite);
	if (next == nullptr) {
		return {};
	}
	notes::Facts facts;
	ReadStats(unit, &facts);
	const bool ethereal = (info.stateFlags & D2RL::Items::ItemStateEthereal) != 0;
	std::string name = notes::Trimmed(StringOf(next->namestr).c_str());
	return upgrade::Extend(body, upgrade::Requirement(next->reqstr, facts.stats.requirementPercent, ethereal),
	                       upgrade::Requirement(next->reqdex, facts.stats.requirementPercent, ethereal), name.empty() ? next->name : name);
}

// A map's description lines of dangerous rolls in their colour; empty when nothing changes
auto PaintMap(const D2RL::PluginContext* context, const D2RL::Items::ItemInfo& info, D2RL::ItemHandle item, const std::string& code,
              std::string_view body) -> std::string {
	D2RL::UnitHandle unit = D2RL::InvalidUnitHandle;
	if (!g_maps || g_units->handleFromItem(context, item, &unit) != D2RL::Units::Result::Success) {
		return {};
	}
	notes::Facts f;
	f.code = code;
	f.quality = static_cast<int>(info.quality);
	f.identified = (info.stateFlags & D2RL::Items::ItemStateIdentified) != 0;
	ReadStats(unit, &f);
	const notes::maps::Colours colours = MapColours(f.code, f);
	if (colours == notes::maps::Colours {}) {
		return {};
	}
	const auto out = notes::maps::Recolour(body, colours, f.rolls, g_data.maps.keys, StringOf);
	g_mapTexts.fetch_add(1, std::memory_order_relaxed);
	g_mapRed = static_cast<uint32_t>(out.red);
	g_mapPurple = static_cast<uint32_t>(out.purple);
	g_mapMissing = static_cast<uint32_t>(out.missing);
	std::snprintf(g_mapCode, sizeof(g_mapCode), "%s", f.code.c_str());
	return out.red == 0 && out.purple == 0 ? std::string {} : out.text;
}

// The lines of an identified item's highlighted stats in orange (BRODIABLO/Diablo#1905); empty when nothing changes
auto PaintHighlights(const D2RL::PluginContext* context, const D2RL::Items::ItemInfo& info, D2RL::ItemHandle item,
                     std::string_view body) -> std::string {
	D2RL::UnitHandle unit = D2RL::InvalidUnitHandle;
	const int quality = static_cast<int>(info.quality);
	if (quality < notes::Magic || (info.stateFlags & D2RL::Items::ItemStateIdentified) == 0 ||
	    g_units->handleFromItem(context, item, &unit) != D2RL::Units::Result::Success) {
		return {};
	}
	notes::Context c {.data = g_data};
	c.facts = notes::ReadFacts(context, item, unit, info);
	c.wearer = ReadWearer();
	const notes::Marks marks = notes::Highlights(c, g_procs);
	if (marks.empty()) {
		return {};
	}
	const auto out = notes::Paint(body, marks, g_statLines, StringOf);
	g_marks.fetch_add(1, std::memory_order_relaxed);
	g_markLines = static_cast<uint32_t>(out.lines);
	g_markMissing = static_cast<uint32_t>(out.missing);
	std::snprintf(g_markCode, sizeof(g_markCode), "%s", c.facts.code.c_str());
	return out.lines == 0 ? std::string {} : out.text;
}

// The complete item text: the upgrade note's requirements, then the colours of a map's dangerous rolls or of an item's
// highlighted stats. An item can have both an upgrade note and a highlight, so one replacement carries both.
void __cdecl OnBody(const D2RL::PluginContext* context, shared::ItemTooltipEditEvent* event, void*) noexcept {
	const notes::Mode mode = Mode();
	if (event == nullptr || event->part != shared::ItemTooltipEditPart::Body) {
		return;
	}
	const auto replace = [event](const std::string& text) {
		if (!text.empty() && text.size() + 1 <= event->replacementCapacity) {
			std::memcpy(event->replacement, text.c_str(), text.size() + 1);
			event->replacementLength = static_cast<uint32_t>(text.size());
		}
	};
	try {
		D2RL::Items::ItemInfo info {};
		info.structSize = D2RL::Items::ItemInfoSize;
		if (g_items->getItemInfo(context, event->item, &info) != D2RL::Items::Result::Success) {
			return;
		}
		const std::string_view body {event->text, event->length};
		const std::string upgraded = UpgradeText(context, info, event->item, body);
		replace(upgraded);
		if (mode == notes::Mode::Off) {
			return;
		}
		const std::string_view text = upgraded.empty() ? body : std::string_view(upgraded);
		const std::string code = pd2rx::upgrade_note::CodeText(info.code);
		if (g_data.maps.tables.maps.find(code) == g_data.maps.tables.maps.end()) {
			replace(PaintHighlights(context, info, event->item, text));
		} else if (notes::Shows(mode, CtrlHeld())) {
			replace(PaintMap(context, info, event->item, code, text));
		}
	} catch (...) {
	}
}

// Null when the map tables are read, else why not. The other notes do not depend on them
auto LoadMaps(const D2RL::PluginContext* context, const std::string& misc, const std::string& stats) -> const char* {
	std::string levels, monstats, monlvl, experience;
	if (!propids::ReadExcel(context, "levels.txt", &levels) || !propids::ReadExcel(context, "monstats.txt", &monstats) ||
	    !propids::ReadExcel(context, "monlvl.txt", &monlvl) || !propids::ReadExcel(context, "experience.txt", &experience)) {
		return "a table was not read";
	}
	g_data.maps.tables = notes::maps::ParseMapTables(misc, levels, monstats, monlvl, experience);
	g_data.maps.keys = notes::maps::ParseLineKeys(stats);
	if (g_data.maps.tables.maps.empty() || g_statIds.mapStats.size() != notes::maps::MapStats + std::size(notes::maps::WideStatNames)) {
		g_data.maps = {};
		return "a map or a map stat is missing";
	}
	return nullptr;
}

auto LoadData(const D2RL::PluginContext* context) -> const char* {
	for (const sigscan::Entry* entry : pd2::CubeInputEntries) {
		if (entry->state != sigscan::State::Ok) {
			return "a cube input entry is unresolved";
		}
	}
	for (const sigscan::Entry* entry : {&d2r::sig::UnitDataFlag}) {
		if (entry->state != sigscan::State::Ok) {
			return "a cube entry is unresolved";
		}
	}
	std::string cube, types, misc, armor, weapons, stats, chars, runes, properties, skills, skilldesc;
	if (!propids::ReadExcel(context, "cubemain.txt", &cube) || !propids::ReadExcel(context, "itemtypes.txt", &types) ||
	    !propids::ReadExcel(context, "misc.txt", &misc) || !propids::ReadExcel(context, "armor.txt", &armor) ||
	    !propids::ReadExcel(context, "weapons.txt", &weapons) || !propids::ReadExcel(context, "itemstatcost.txt", &stats) ||
	    !propids::ReadExcel(context, "charstats.txt", &chars) || !propids::ReadExcel(context, "runes.txt", &runes) ||
	    !propids::ReadExcel(context, "properties.txt", &properties) || !propids::ReadExcel(context, "skills.txt", &skills) ||
	    !propids::ReadExcel(context, "skilldesc.txt", &skilldesc)) {
		return "a table was not read";
	}
	g_data.tables = notes::ParseTables(types, armor, weapons, misc, chars);
	g_data.recipes = notes::ParseRecipes(cube, g_data.tables);
	g_data.bases = pd2rx::upgrade_note::Parse(cube, types, misc, armor, weapons);
	g_data.runewords = notes::ParseRunewords(runes, misc, properties, skills);
	g_statIds = notes::ParseStatIds(stats);
	g_procs = notes::ParseProcSkills(skills, skilldesc);
	g_statLines = notes::ParseStatLines(stats);
	g_data.skills = notes::ParseSkillData(skills, skilldesc, chars);
	const char* noMaps = LoadMaps(context, misc, stats);
	g_maps = noMaps == nullptr;
	if (noMaps != nullptr) {
		plog::Error("item notes: no map notes (%s)", noMaps);
	}
	return g_data.tables.bases.empty() || g_statIds.fields.empty() || g_data.runewords.words.empty() ? "a table is empty" : nullptr;
}

auto Listen(const D2RL::PluginContext* context) -> const char* {
	const D2RL::SharedEventService* events = nullptr;
	if (context->QueryService(&events) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasSharedEventServiceField(events, D2RL::SharedEventServiceRequiredSize) ||
	    context->QueryService(&g_items) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasItemServiceField(g_items, D2RL::ItemServiceRequiredSize) ||
	    !D2RL::HasItemServiceField(g_items, offsetof(D2RL::ItemService, forEachSocketedItem) + sizeof(g_items->forEachSocketedItem)) ||
	    context->QueryService(&g_strings) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasLocalizationServiceField(g_strings, D2RL::LocalizationServiceRequiredSize) ||
	    context->QueryService(&g_units) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasUnitServiceField(g_units, D2RL::UnitServiceWithNativeUnitFieldEnd) ||
	    context->QueryService(&g_stats) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasStatServiceField(g_stats, D2RL::StatServiceReadListStatFieldEnd) ||
	    context->QueryService(&g_skills) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasSkillServiceField(g_skills, D2RL::SkillServiceEvaluateSkillCalcFieldEnd) ||
	    context->QueryService(&g_input) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasInputServiceField(g_input, D2RL::InputServiceGetInputStateFieldEnd) ||
	    context->QueryService(&g_inventory) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasInventoryServiceField(g_inventory, D2RL::InventoryServiceRequiredSize)) {
		return "an SDK service is missing";
	}
	const shared::ItemTooltipListener listener {.structSize = shared::ItemTooltipListenerSize,
	                                            .region = shared::ItemTooltipRegion::Attributes,
	                                            .position = shared::ItemTooltipPosition::Bottom,
	                                            .callback = OnTooltip};
	shared::ListenerHandle handle = shared::InvalidHandle;
	if (events->registerItemTooltipListener(context, &listener, &handle) != shared::Result::Success) {
		return "listener refused";
	}
	if (D2RL::HasSharedEventServiceField(events, D2RL::SharedEventServiceItemTooltipEditFieldEnd)) {
		const shared::ItemTooltipEditListener body {.structSize = shared::ItemTooltipEditListenerSize, .callback = OnBody};
		shared::ListenerHandle edit = shared::InvalidHandle;
		g_body = events->registerItemTooltipEditListener(context, &body, &edit) == shared::Result::Success;
	}
	if (!g_body) {
		plog::Error("item notes: no tooltip editor (no highlights, map danger colours, upgrade strength, dexterity or next base)");
	}
	return nullptr;
}

void Install(const D2RL::PluginContext* context, char* report, size_t size) noexcept {
	g_context = context;
	try {
		const std::wstring config = context->pluginConfigPath != nullptr ? context->pluginConfigPath : L"";
		const size_t slash = config.find_last_of(L"\\/");
		g_file = (slash == std::wstring::npos ? L"" : config.substr(0, slash + 1)) + L"core-ui-item-notes.toml";
		ReadMode();
		const char* why = LoadData(context);
		if (why == nullptr) {
			why = Listen(context);
		}
		if (why != nullptr) {
			std::snprintf(report, size, "FAILED (%s; no item notes)", why);
			return;
		}
	} catch (...) {
		std::snprintf(report, size, "FAILED (out of memory; no item notes)");
		return;
	}
	g_ready = true;
	const bool comms = context->QueryService(&g_comms) == D2RL::ServiceQueryResult::Success &&
	                   D2RL::HasPluginCommunicationServiceField(g_comms, D2RL::PluginCommunicationServiceRequiredSize);
	if (!comms) {
		g_comms = nullptr;
	} else {
		const comm::EventSubscription ready {.structSize = comm::EventSubscriptionSize,
		                                     .publisherPluginId = "aa-settings-host",
		                                     .name = "ready",
		                                     .minimumVersion = 1,
		                                     .callback = OnHostReady};
		comm::SubscriptionHandle handle {};
		(void)g_comms->subscribeEvent(context, &ready, &handle);
		AddRow();
	}
	std::snprintf(report, size, "item notes (%s; %zu craft, %zu reroll, %zu upgrade, %zu socket, %zu shard rows, %zu runewords)%s",
	              notes::ModeNames[static_cast<int>(Mode())], g_data.recipes.crafts.size(), g_data.recipes.rerolls.size(),
	              g_data.recipes.upgrades.size(), g_data.recipes.sockets.size(), g_data.recipes.shards.size(),
	              g_data.runewords.words.size(), comms ? "" : "; no Options row (no communication service)");
	plog::Info("item notes: %zu craft, %zu reroll, %zu upgrade, %zu socket, %zu shard rows, %zu runewords",
	           g_data.recipes.crafts.size(), g_data.recipes.rerolls.size(), g_data.recipes.upgrades.size(),
	           g_data.recipes.sockets.size(), g_data.recipes.shards.size(), g_data.runewords.words.size());
}

void Counters(char* out, size_t size) noexcept {
	std::snprintf(out, size,
	              "item notes: mode %s, %u tooltips of noted items, %u with lines, Options row %s; map texts %u, last %s: "
	              "%u red, %u purple, %u rolls with no line; highlighted texts %u, last %s: %u orange, %u stats with no line",
	              notes::ModeNames[static_cast<int>(Mode())], g_tooltips.load(), g_noted.load(), g_rowAdded ? "added" : "not added",
	              g_mapTexts.load(), g_mapCode[0] != '\0' ? g_mapCode : "none", g_mapRed.load(), g_mapPurple.load(),
	              g_mapMissing.load(), g_marks.load(), g_markCode[0] != '\0' ? g_markCode : "none", g_markLines.load(), g_markMissing.load());
}

// The character the last hovered map was judged against; with `current map` added it is the character screen's
void MapCounters(char* out, size_t size) noexcept {
	const notes::maps::Character &c = g_judged, &m = g_fromMap;
	std::snprintf(out, size,
	              "item notes: map character class %d level %d life256 %lld replenish %d fhr %d res %d/%d/%d max %d/%d/%d "
	              "defense %d (base %d percent %d override %d); current map, left out: replenish %d fhr %d res %d/%d/%d "
	              "max %d/%d/%d defense percent %d; monster level %d attack rating %d",
	              c.classId, c.level, static_cast<long long>(c.maxLife256), c.replenish, c.hitRecovery, c.fireRes, c.coldRes,
	              c.lightRes, c.maxFireRes, c.maxColdRes, c.maxLightRes, notes::maps::Defense(c, 0), c.baseDefense,
	              c.defensePercent, c.defenseOverride, m.replenish, m.hitRecovery, m.fireRes, m.coldRes, m.lightRes, m.maxFireRes,
	              m.maxColdRes, m.maxLightRes, m.defensePercent, g_judgedLevel,
	              notes::maps::MonsterToHit(g_data.maps.tables, g_judgedLevel));
}

parts::PartReg g_part(180, "itemnotes", Install);
parts::CountersReg g_counters(180, Counters);
parts::CountersReg g_mapCounters(181, MapCounters);

}  // namespace
