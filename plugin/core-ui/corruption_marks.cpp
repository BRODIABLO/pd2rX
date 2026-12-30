// Corruption markers (#2070). PD2 appends a red `*` to the property a corruption added or changed; here the whole line
// is red (the owner's call on #2070), and nothing else is.
//
// How a line is known to be the corruption's: a corruption puts its outcome's code (cubemain's `corrupt` mod value) in
// the item's `corrupted` stat (413). The cubemain rows with that code whose first input matches the item (PD2's own
// check, cube_input_match.h) name the properties the outcome put on, the rolls pd2rX removed included (an item keeps
// its bonus, BRODIABLO/Diablo#2061); properties.txt names their stats. D2R's property
// lines (0x2dc4b0) are built once as they are, then twice more with each of those stats lowered and raised by its row's
// minimum on the client copy (set back right after each), and a line is red only when neither of those builds has it
// (corruption_lines.h). A merged line (the item's own +200% and the corruption's +40% Enhanced Damage) is therefore red
// as a whole, and a line the corruption did not touch never is, also when the corruption split a group line such as All
// Resistances. When a value cannot be lowered (the stat is not on the item's magic or base list) its line stays blue.
// A line with no number (Cannot Be Frozen) is set to 0 both ways when the corruption is its only source. The + sockets
// outcome's `Socketed (N)` line is not a property line: the SDK's tooltip edit event reddens it (OnTooltip,
// BRODIABLO/Diablo#1596). The property lines keep their hook: the event names no stat for a grouped line.
// Client copy only, UI thread, as item_quantity's tab counts: the server's item and the save are untouched.
#include "corruption_marks.h"
#include "part_registry.h"

#include "corruption_lines.h"
#include "crafted_level_read.h"
#include "cube_input_match.h"
#include "cube_recipes.h"
#include "log.h"
#include "pd2_engine.h"
#include "property_ids.h"
#include "sig_hook.h"
#include "tooltip_separator.h"
#include "upgrade_note.h"

#include <D2RLPlugin/shared_events.h>
#include <D2RLPlugin/units.h>

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>

namespace corruption_marks {

namespace {

using d2r::At;
using d2r::Unit;
namespace lines = pd2::corruption_lines;

// D2Client mods.cpp: (item, out, size, ...) writes the item's blue property lines to `out`, one per LF, no colour codes
// (d2rAI-toolkit knowledge/d2r-93847-addresses.md, "Item property lines"; 0x2dc4b0 on 93847). The 0x2da760 it calls
// is D2RLoader's. Found by signature (AGENTS.md): its first 24 bytes match once in the 93847 dump.
constexpr const char* PropertyLinesPattern = "48 89 5c 24 20 55 56 57 41 54 41 55 41 56 41 57 48 8d ac 24 c0 fb ff ff";
constexpr uint8_t PropertyLinesEntry[] = {0x48, 0x89, 0x5c, 0x24, 0x20, 0x55, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57};
using LinesFn = void (*)(Unit* item, char* out, int32_t size, int32_t a4, uint32_t a5, int32_t a6, uint32_t a7, uint32_t a8,
                         void* a9, uint64_t* a10) noexcept;
LinesFn g_lines = nullptr;
const D2RL::UnitService* g_units = nullptr;

constexpr int32_t StatCorrupted = 413, StatCorruptor = 414;  // as corruption_roll.cpp
constexpr int32_t StatItemLevelReq = 0x5c;                    // item_levelreq (92), as crafted_level_req.cpp
constexpr int32_t PropertyFuncs = 7;

struct Property {
	std::vector<int32_t> stats;  // every stat its functions set
	bool sockets = false;        // property function 14: sets the item's sockets
};
std::vector<Property> g_props;     // by properties.txt row number (propids)
std::vector<int32_t> g_valShift;   // by itemstatcost id
int32_t g_corrupt = -1, g_corruptNum = -1;
std::vector<int32_t> g_removed;    // lines::RemovedRolls, by cubemain row

std::atomic<uint32_t> g_calls {0}, g_corrupted {0}, g_rows {0}, g_items {0}, g_marked {0}, g_sockets {0}, g_separated {0}, g_upgrades {0};
pd2rx::upgrade_note::Data g_upgrade;  // the cubemain upgrade rows (upgrade_note.h); empty leaves the note off
// D2R's tooltip level requirement wrapper (0x371aa0 on 93847, (item, player) -> i32), found by its caller and only
// called. It gives D2R's own level: a crafted unit's PD2 level comes from crafted_level_read.h. Null: the note shows
// the base's.
constexpr const char* LevelReqCall = "85 c0 74 2f 49 8b d4 48 8b cb e8 ?? ?? ?? ?? 83 f8 01 7e 1f";
constexpr int LevelReqCallAt = 10;
using LevelReqFn = int32_t (*)(Unit* item, Unit* player) noexcept;
LevelReqFn g_levelReq = nullptr;
const D2RL::PluginContext* g_context = nullptr;
bool g_craftedRead = false;

// The stats a property function sets with no stat column of its own (D2R's property functions 5, 6 and 7)
auto FixedStats(int32_t func, std::vector<int32_t>* out) -> void {
	if (func == 5) {
		out->insert(out->end(), {21, 23, 159});  // mindamage, secondary_mindamage, item_throw_mindamage
	} else if (func == 6) {
		out->insert(out->end(), {22, 24, 160});  // maxdamage, secondary_maxdamage, item_throw_maxdamage
	} else if (func == 7) {
		out->insert(out->end(), {17, 18});  // item_maxdamage_percent, item_mindamage_percent
	}
}

auto Load(const D2RL::PluginContext* context) -> bool {
	std::string propText, statText;
	if (!propids::ReadExcel(context, "properties.txt", &propText) || !propids::ReadExcel(context, "itemstatcost.txt", &statText)) {
		return false;
	}
	std::string cubeText;
	if (propids::ReadExcel(context, "cubemain.txt", &cubeText)) {
		g_removed = lines::RemovedRolls(cubeText);
	} else {
		plog::Warn("corruption marks: cubemain.txt not read; a removed roll's line stays blue");
	}
	const lines::Table stats = lines::ParseTable(statText);
	// D2R numbers stats by row, as properties (the *ID column is only a comment, #1355)
	const int name = stats.Column("Stat"), shift = stats.Column("ValShift");
	std::map<std::string_view, int32_t> statIds;
	for (const auto& row : stats.rows) {
		statIds[lines::Table::Cell(row, name)] = static_cast<int32_t>(g_valShift.size());
		g_valShift.push_back(lines::Number(lines::Table::Cell(row, shift)));
	}
	const lines::Table props = lines::ParseTable(propText);
	const int code = props.Column("code");
	int func[PropertyFuncs], stat[PropertyFuncs];
	for (int i = 0; i < PropertyFuncs; ++i) {
		func[i] = props.Column("func" + std::to_string(i + 1));
		stat[i] = props.Column("stat" + std::to_string(i + 1));
	}
	for (const auto& row : props.rows) {
		const std::string_view c = lines::Table::Cell(row, code);
		if (c == "Expansion") {
			continue;  // not a row to the game (propids::Parse)
		}
		Property& p = g_props.emplace_back();
		for (int i = 0; i < PropertyFuncs; ++i) {
			const std::string_view s = lines::Table::Cell(row, stat[i]);
			const auto it = s.empty() ? statIds.end() : statIds.find(s);
			if (it != statIds.end()) {
				p.stats.push_back(it->second);
			} else {
				FixedStats(lines::Number(lines::Table::Cell(row, func[i])), &p.stats);
			}
			p.sockets = p.sockets || lines::Number(lines::Table::Cell(row, func[i])) == 14;
		}
		if (c == "corrupt") {
			g_corrupt = static_cast<int32_t>(g_props.size()) - 1;
		} else if (c == "corruptnum") {
			g_corruptNum = static_cast<int32_t>(g_props.size()) - 1;
		}
	}
	return g_corrupt >= 0 && g_corruptNum >= 0;
}

// One stat moved by `by` for the comparison builds: on the magic list (list != null) or the base list
struct Lowered {
	int32_t stat, by, was;
	void* list;
};

// The corruption's stats on `item`, each with its row's minimum (shifted by the stat's ValShift). Empty when the
// item is not corrupted, or its outcome has no property that is on the item. *sockets: the outcome added sockets.
auto Collect(Unit* item, std::vector<Lowered>* out, bool* sockets, bool count = true) noexcept -> void {
	using namespace d2r::rva;
	const int32_t outcome = d2r::Engine<int32_t (*)(Unit*, int32_t, int32_t) noexcept>(d2r::sig::UnitStat)(item, StatCorrupted, 0);
	if (outcome == 0) {
		return;
	}
	if (count) {
		g_corrupted.fetch_add(1, std::memory_order_relaxed);
	}
	const uint32_t dataFlag = d2r::Engine<uint8_t (*)(Unit*) noexcept>(d2r::sig::UnitDataFlag)(item);
	const auto recipes = pd2::cuberecipes::Get(dataFlag);
	const int32_t rows = recipes->Count();
	std::map<int32_t, int32_t> by;  // stat -> the smallest minimum among the matching rows
	for (int32_t i = 0; i < rows; ++i) {
		const uint8_t* r = recipes->Row(i);
		if (r == nullptr || (r[CubeOp] != 16 && r[CubeOp] != 18) || At<int32_t>(r, CubeParam) != StatCorruptor ||
		    At<int32_t>(r, CubeValue) == 0 ||
		    !lines::NamesOutcome(r[CubeEnabled], At<int32_t>(r, CubeValue), g_removed, static_cast<size_t>(i))) {
			continue;
		}
		bool ours = false;
		for (int m = 0; m < 5 && !ours; ++m) {
			const uint8_t* mod = r + CubeOutMods + m * CubeModSize;
			ours = At<int32_t>(mod, 0) == g_corrupt && At<int16_t>(mod, 6) == outcome;
		}
		// sockets not tested: the + sockets outcome gives the item the sockets its row's `nos` refuses
		if (!ours || !pd2::CorruptionShardOk(dataFlag, r) || !pd2::CubeInputMatches(r + CubeInputs, item, false)) {
			continue;
		}
		if (count) {
			g_rows.fetch_add(1, std::memory_order_relaxed);
		}
		for (int m = 0; m < 5; ++m) {
			const uint8_t* mod = r + CubeOutMods + m * CubeModSize;
			const int32_t prop = At<int32_t>(mod, 0);
			if (prop == -1) {
				break;
			}
			if (prop == g_corrupt || prop == g_corruptNum || prop < 0 || static_cast<size_t>(prop) >= g_props.size()) {
				continue;
			}
			if (g_props[prop].sockets) {
				*sockets = true;  // its line is OnTooltip's
				continue;
			}
			const int32_t min = At<int16_t>(mod, 6), max = At<int16_t>(mod, 8);
			const int32_t step = min > 0 ? min : max;
			if (step <= 0) {
				continue;  // a negative or per-level value: its line stays blue
			}
			for (const int32_t stat : g_props[prop].stats) {
				const int32_t shift = static_cast<size_t>(stat) < g_valShift.size() ? g_valShift[stat] : 0;
				const int32_t v = step << shift;
				const auto it = by.find(stat);
				by[stat] = it == by.end() ? v : std::min(it->second, v);
			}
		}
	}
	if (by.empty()) {
		return;
	}
	void* magic = d2r::Engine<void* (*)(Unit*, int32_t, uint32_t) noexcept>(d2r::sig::UnitFlagList)(item, 0, ListFlagMagic);
	const auto listValue = d2r::Engine<int32_t (*)(uint32_t, void*, int32_t, int32_t) noexcept>(d2r::sig::ListStatValue);
	const auto baseValue = d2r::Engine<int32_t (*)(Unit*, int32_t, int32_t) noexcept>(d2r::sig::UnitBaseStat);
	for (const auto& [stat, step] : by) {
		const int32_t onMagic = magic != nullptr ? listValue(dataFlag, magic, stat, 0) : 0;
		if (onMagic >= step) {
			out->push_back({stat, step, onMagic, magic});
		} else if (const int32_t onBase = baseValue(item, stat, 0); onBase >= step) {
			out->push_back({stat, step, onBase, nullptr});
		}
	}
}

void Set(Unit* item, uint32_t dataFlag, const Lowered& l, int32_t value) noexcept {
	using namespace d2r::rva;
	if (l.list != nullptr) {
		d2r::Engine<void (*)(uint32_t, void*, int32_t, int32_t, int32_t) noexcept>(d2r::sig::SetListStat)(dataFlag, l.list, l.stat, value, 0);
	} else {
		d2r::Engine<void (*)(Unit*, int32_t, int32_t, int32_t) noexcept>(d2r::sig::SetUnitStat)(item, l.stat, value, 0);
	}
}

auto LoadUpgrades(const D2RL::PluginContext* context) -> bool {
	// Upgrade calls ItemRecord and CubeInputMatches' entries on every tooltip: an unresolved one leaves the note off
	for (const sigscan::Entry* entry : pd2::CubeInputEntries) {
		if (entry->state != sigscan::State::Ok) {
			plog::Warn("upgrade note: entry %s unresolved; the note is off", entry->name);
			return false;
		}
	}
	std::string cube, types, misc, armor, weapons;
	if (!propids::ReadExcel(context, "cubemain.txt", &cube) || !propids::ReadExcel(context, "itemtypes.txt", &types) ||
	    !propids::ReadExcel(context, "misc.txt", &misc) || !propids::ReadExcel(context, "armor.txt", &armor) ||
	    !propids::ReadExcel(context, "weapons.txt", &weapons)) {
		return false;
	}
	g_upgrade = pd2rx::upgrade_note::Parse(cube, types, misc, armor, weapons);
	g_context = context;
	namespace read = pd2::craftedlevel::read;
	g_craftedRead = read::Bind(context) && D2RL::HasUnitServiceField(read::g_units, D2RL::UnitServiceHandleFromNativeFieldEnd);
	if (!g_craftedRead) {
		plog::Warn("upgrade note: no crafted level read; the note states D2R's level");
	}
	uint64_t call = 0;
	if (sigscan::ScanUnique(context->exeBase, LevelReqCall, LevelReqCallAt, &call) == 1) {
		const uint64_t site = context->exeBase + call;
		const uint64_t wrapper = site + 5 + *reinterpret_cast<const int32_t*>(site + 1);
		if (*reinterpret_cast<const uint8_t*>(site) == 0xe8 && *reinterpret_cast<const uint8_t*>(wrapper) == 0xe9) {
			g_levelReq = reinterpret_cast<LevelReqFn>(wrapper);
		}
	}
	if (g_levelReq == nullptr) {
		plog::Warn("upgrade note: level requirement wrapper not found; the note shows the upgraded base's level");
	}
	return !g_upgrade.recipes.empty();
}

// `d2r` is D2R's level of the item; PD2's where the item is or holds a crafted one
auto OwnLevel(Unit* item, Unit* player, int32_t d2rLevel) noexcept -> int32_t {
	namespace read = pd2::craftedlevel::read;
	D2RL::UnitHandle itemHandle = D2RL::InvalidUnitHandle, user = D2RL::InvalidUnitHandle;
	if (!g_craftedRead ||
	    read::g_units->handleFromNative(g_context, reinterpret_cast<const D2RL::Native::Unit*>(item), &itemHandle) !=
	        D2RL::Units::Result::Success ||
	    read::g_units->handleFromNative(g_context, reinterpret_cast<const D2RL::Native::Unit*>(player), &user) !=
	        D2RL::Units::Result::Success) {
		return d2rLevel;
	}
	return read::Pd2Level(g_context, itemHandle, user, d2rLevel).value_or(d2rLevel);
}

// pd2rX: the upgrade note above the gold bar. The first enabled upgrade row whose first input takes the item (the
// cube's own match on its record, then the row's tier against the item's base) is the one the cube would run.
void Upgrade(Unit* item, char* out, int32_t size) noexcept {
	using namespace d2r::rva;
	namespace note = pd2rx::upgrade_note;
	if (g_upgrade.recipes.empty()) {
		return;
	}
	const uint32_t dataFlag = d2r::Engine<uint8_t (*)(Unit*) noexcept>(d2r::sig::UnitDataFlag)(item);
	const uint8_t* rec = d2r::Engine<const uint8_t* (*)(uint32_t, int32_t) noexcept>(d2r::sig::ItemRecord)(dataFlag, At<int32_t>(item, UnitClassId));
	if (rec == nullptr) {
		return;
	}
	const std::string code = note::CodeText(At<uint32_t>(rec, ItCode));
	const auto recipes = pd2::cuberecipes::Get(dataFlag);
	const auto rows = static_cast<size_t>(recipes->Count());
	for (const note::Recipe& recipe : g_upgrade.recipes) {
		note::Tier tier = note::Tier::None;
		const note::Base* target = note::Target(g_upgrade, code, &tier, recipe.to);
		if (target == nullptr || tier != recipe.from || recipe.row >= rows) {
			continue;
		}
		const uint8_t* r = recipes->Row(static_cast<int32_t>(recipe.row));
		// the text row and the engine record must be the same row: enabled, with the same input count
		if (r == nullptr || r[CubeEnabled] == 0 || r[CubeNumInputs] != recipe.numInputs || !pd2::CubeInputMatches(r + CubeInputs, item)) {
			continue;
		}
		// the upgraded item keeps its affixes, set or unique row, fillers and item_levelreq stat and takes the new base:
		// it requires the higher of its own requirement now and the new base's raised by that stat (as D2R adds it).
		// shortcut: the player's requirement percent (MasteryBonus) is not applied to the base's part; upgrade if a
		// mastery item shows a higher level than the upgrade gives
		int32_t req = target->levelreq + d2r::Engine<int32_t (*)(Unit*, int32_t, int32_t) noexcept>(d2r::sig::UnitStat)(item, StatItemLevelReq, 0);
		if (g_levelReq != nullptr && d2r::sig::ClientPlayer.state == sigscan::State::Ok && d2r::sig::LocalPlayerSlot.state == sigscan::State::Ok) {
			Unit* player = d2r::Engine<Unit* (*)(uint32_t) noexcept>(d2r::sig::ClientPlayer)(d2r::Engine<uint32_t (*)() noexcept>(d2r::sig::LocalPlayerSlot)());
			if (player != nullptr) {
				req = std::max(req, OwnLevel(item, player, g_levelReq(item, player)));
			}
		}
		if (note::Add(out, static_cast<size_t>(size), recipe, req)) {
			g_upgrades.fetch_add(1, std::memory_order_relaxed);
		}
		return;
	}
}

// pd2rX (BRODIABLO/Diablo#1346): the gold bar above an item's first blue line, after the build and any red marks.
// A set item's tooltip builds its lines three times: its own (a4 1, a5 0), then its green set lines and its partial
// set bonus (a4 0, a5 165; seen in game). Only the first build is the item's blue block. A gem or rune builds one
// category at a time (AddSocketable).
// pd2rX (BRODIABLO/Diablo#1385): the upgrade note goes above the bar of an item that is not a gem or rune.
void Separate(Unit* item, char* out, int32_t size, size_t from, int32_t a4) noexcept {
	if (a4 == 0 || item == nullptr || out == nullptr || size <= 0 || At<int32_t>(item, d2r::rva::UnitType) != 4) {
		return;
	}
	const auto isType = d2r::Engine<int32_t (*)(Unit*, int32_t) noexcept>(d2r::sig::ItemIsType);
	const bool socketable = d2r::sig::ItemIsType.state == sigscan::State::Ok &&
	                        (isType(item, d2r::rva::ItemTypeGem) != 0 || isType(item, d2r::rva::ItemTypeRune) != 0);
	if (!(socketable ? pd2rx::tooltip_separator::AddSocketable(out, static_cast<size_t>(size), from)
	                 : pd2rx::tooltip_separator::Add(out, static_cast<size_t>(size), from))) {
		return;  // no bar, no note: the note sits on the bar
	}
	g_separated.fetch_add(1, std::memory_order_relaxed);
	if (!socketable) {
		Upgrade(item, out, size);
	}
}

void Lines(Unit* item, char* out, int32_t size, int32_t a4, uint32_t a5, int32_t a6, uint32_t a7, uint32_t a8, void* a9,
           uint64_t* a10) noexcept {
	g_calls.fetch_add(1, std::memory_order_relaxed);
	const size_t from = out != nullptr && size > 0 ? strnlen(out, size) : 0;
	std::vector<Lowered> lowered;
	bool sockets = false;
	if (item != nullptr && out != nullptr && size > 0 && At<int32_t>(item, d2r::rva::UnitType) == 4) {
		Collect(item, &lowered, &sockets);
	}
	if (lowered.empty()) {
		g_lines(item, out, size, a4, a5, a6, a7, a8, a9, a10);
		Separate(item, out, size, from, a4);
		return;
	}
	g_items.fetch_add(1, std::memory_order_relaxed);
	// the comparison builds get what the first one got: the buffer's text so far and their own copy of a10, which a build clears
	const std::string start(out, strnlen(out, size));
	uint64_t a10Copy[2] = {};
	if (a10 != nullptr) {
		std::memcpy(a10Copy, a10, sizeof(a10Copy));
	}
	g_lines(item, out, size, a4, a5, a6, a7, a8, a9, a10);
	const uint32_t dataFlag = d2r::Engine<uint8_t (*)(Unit*) noexcept>(d2r::sig::UnitDataFlag)(item);
	const auto build = [&](int32_t sign) noexcept {
		std::string text = start;
		text.resize(size, '\0');
		uint64_t copy[2] = {a10Copy[0], a10Copy[1]};
		// the corruption as the stat's only source: 0 both ways, or a line with no number (Cannot Be Frozen) would read
		// the same raised and stay blue
		for (const Lowered& l : lowered) {
			Set(item, dataFlag, l, l.was == l.by ? 0 : l.was + sign * l.by);
		}
		g_lines(item, text.data(), size, a4, a5, a6, a7, a8, a9, a10 != nullptr ? copy : nullptr);
		for (const Lowered& l : lowered) {
			Set(item, dataFlag, l, l.was);
		}
		text.resize(strnlen(text.c_str(), size));
		return text;
	};
	const std::string lower = build(-1), higher = build(1);
	if (lines::Mark(out, static_cast<size_t>(size), lower, higher)) {
		g_marked.fetch_add(1, std::memory_order_relaxed);
	}
	Separate(item, out, size, from, a4);
}

void SocketsOf(const D2RL::PluginContext*, D2RL::Native::Game*, D2RL::Native::Unit* native, void* user) noexcept {
	std::vector<Lowered> unused;
	Collect(reinterpret_cast<Unit*>(native), &unused, static_cast<bool*>(user), false);  // the property builds count it
}

// The Sockets line. It is built from the item's socket count, not a stat, so the property builds cannot see a + sockets
// outcome.
void __cdecl OnTooltip(const D2RL::PluginContext* context, D2RL::SharedEvents::ItemTooltipEditEvent* event, void*) noexcept {
	if (event == nullptr || event->part != D2RL::SharedEvents::ItemTooltipEditPart::Sockets || event->length + 1 > event->replacementCapacity) {
		return;
	}
	D2RL::UnitHandle item = D2RL::InvalidUnitHandle;
	bool sockets = false;
	if (g_units->handleFromItem(context, event->item, &item) != D2RL::Units::Result::Success ||
	    g_units->withNativeUnit(context, item, SocketsOf, &sockets) != D2RL::Units::Result::Success || !sockets) {
		return;
	}
	std::memcpy(event->replacement, event->text, event->length + 1);
	if (lines::MarkSockets(event->replacement, event->replacementCapacity)) {
		event->replacementLength = static_cast<uint32_t>(std::strlen(event->replacement));
		g_sockets.fetch_add(1, std::memory_order_relaxed);
	}
}

auto ListenSockets(const D2RL::PluginContext* context) noexcept -> bool {
	namespace shared = D2RL::SharedEvents;
	const D2RL::SharedEventService* events = nullptr;
	const shared::ItemTooltipEditListener listener {.structSize = shared::ItemTooltipEditListenerSize,
	                                                .flags = shared::ItemTooltipEditIncludeNamedParts,
	                                                .callback = OnTooltip};
	shared::ListenerHandle handle {};
	return context->QueryService(&g_units) == D2RL::ServiceQueryResult::Success &&
	       D2RL::HasUnitServiceField(g_units, D2RL::UnitServiceWithNativeUnitFieldEnd) &&
	       context->QueryService(&events) == D2RL::ServiceQueryResult::Success &&
	       D2RL::HasSharedEventServiceField(events, D2RL::SharedEventServiceItemTooltipEditFieldEnd) &&
	       events->registerItemTooltipEditListener(context, &listener, &handle) == shared::Result::Success;
}

}  // namespace

void Install(const D2RL::PluginContext* context, char* report, size_t size) noexcept {
	// pd2rX: the tooltip separator (#1346) rides the property-line hook, so each report says whether it is on
	if (!Load(context)) {
		std::snprintf(report, size, "FAILED (properties.txt or itemstatcost.txt not read, or no corrupt property; no tooltip separator)");
		return;
	}
	const bool upgrades = LoadUpgrades(context);  // before the hooks: a tooltip reads g_upgrade
	if (!sigscan::HookBySignature(context, "ItemPropertyLines", PropertyLinesPattern, 0, PropertyLinesEntry,
	                              sizeof(PropertyLinesEntry), Lines, &g_lines)) {
		std::snprintf(report, size, "FAILED (ItemPropertyLines signature not found once, or its entry bytes differ; no red lines, no tooltip separator)");
		return;
	}
	if (!ListenSockets(context)) {
		std::snprintf(report, size, "FAILED (no unit or tooltip edit service; red property lines and the tooltip separator on, Socketed "
		                            "lines stay blue)");
		return;
	}
	std::snprintf(report, size, "corrupted items show the lines their corruption changed in red (%zu properties read); gold tooltip separator on; %s",
	              g_props.size(), upgrades ? "upgrade note on" : "upgrade note off (an item entry unresolved, cubemain or item tables not read, or no upgrade row)");
	if (upgrades) {
		plog::Info("upgrade note: %zu cubemain upgrade rows, %zu bases", g_upgrade.recipes.size(), g_upgrade.bases.size());
	}
}

void Counters(char* out, size_t size) noexcept {
	std::snprintf(out, size, "corruption: %u property builds, %u of a corrupted item, %u outcome rows matched, %u with stats lowered, %u with red lines, %u red Socketed lines, %u separators, %u upgrade notes",
	              g_calls.load(), g_corrupted.load(), g_rows.load(), g_items.load(), g_marked.load(), g_sockets.load(), g_separated.load(),
	              g_upgrades.load());
}

}  // namespace corruption_marks

namespace {

parts::PartReg g_part(110, "corrupt", corruption_marks::Install);  // the lines a corruption added or changed are red (#2070)
parts::CountersReg g_counters(80, corruption_marks::Counters);

}  // namespace
