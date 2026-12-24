// Crafted level requirement (#1866, BRODIABLO/Diablo#1426). PD2 NOPs 1.13c D2Common's `add ebp,esi` (+0x26473): a crafted
// item (quality 8) needs only the highest requirement of its base and affixes, not that plus 10 + 3 per affix. An item
// holding a crafted one in a socket takes the filler's requirement without the bonus too.
//
// D2R's requirement is read only in PluginSDK 0.6.0, so nothing is changed in the game: the item requirement listener
// allows a check that fails on the level alone when the user meets PD2's level (the inventory tint follows), and the
// tooltip edit listener writes that level on the Required Level line, white instead of red when the player meets it. PD2's level is recomputed from the loaded tables, once with the bonus and once without
// (common/crafted_level.h): the first must equal D2R's level, or D2R's answer stands (logged once). Host and client compute
// it from the same tables, so they agree.
#include "shared.h"

#include "crafted_level.h"

#include <D2RLPlugin/item_interactions.h>
#include <D2RLPlugin/shared_events.h>
#include <D2RLPlugin/stats.h>
#include <D2RLPlugin/units.h>

#include <optional>

namespace {

namespace interactions = D2RL::ItemInteractions;
namespace shared = D2RL::SharedEvents;
namespace tables = D2RL::DataTables;
namespace items = D2RL::Items;
namespace craft = pd2::craftedlevel;

const D2RL::ItemService* g_items = nullptr;
const D2RL::UnitService* g_units = nullptr;
const D2RL::StatService* g_stats = nullptr;
const D2RL::DataTableService* g_data = nullptr;
std::atomic<bool> g_allowLogged {false}, g_shownLogged {false}, g_mismatchLogged {false}, g_unreadLogged {false};
thread_local const char* g_unread = "";  // what did not answer, for the one warning
thread_local bool g_busy = false;  // a filler's requirement read raises the requirement listener again

constexpr int32_t StatSingleSkill = 107, StatNonClassSkill = 97, StatItemLevelReq = 92;
constexpr int MaxDepth = 2;  // an item and its fillers
constexpr uint32_t MaxFillers = 6;

struct Column {
	tables::TableId table;
	const char* name;
};
// The service reads rows of the affix and item tables but describes none of their columns (Unsupported), so these are
// offsets in the game's compiled rows (the layout D2R's own requirement reads, affix record 0x8c, item record 0x1c0)
constexpr uint32_t AffixLevelAt = 0x65, AffixClassAt = 0x67, AffixClassLevelAt = 0x68, BaseLevelAt = 0x14f;
constexpr Column UniqueLevel {tables::TableId::UniqueItems, "lvl req"};
constexpr Column SetLevel {tables::TableId::SetItems, "lvl req"};
constexpr Column SkillLevel {tables::TableId::Skills, "reqlevel"};
constexpr Column SkillClass {tables::TableId::Skills, "charclass"};
constexpr Column MaxLevelRow {tables::TableId::Experience, "Amazon"};  // row 0 is MaxLvl

// One row's cells; `ok` turns false on a row or column the service does not give
struct Row {
	const D2RL::PluginContext* context;
	tables::RowView view {.structSize = tables::RowViewSize};
	bool* ok;

	Row(const D2RL::PluginContext* c, tables::Bank bank, tables::TableId table, uint32_t index, bool* good) noexcept
		: context(c), ok(good) {
		if (g_data->getRow(c, bank, table, index, &view) != tables::Result::Success) {
			g_unread = "table row";
			*ok = false;
		}
	}
	auto Byte(uint32_t at) const noexcept -> int32_t {
		if (!*ok || view.row == nullptr) {
			*ok = false;
			return 0;
		}
		return static_cast<const uint8_t*>(view.row)[at];
	}
	auto operator()(const Column& column) const noexcept -> int32_t {
		tables::ColumnInfo info {.structSize = tables::ColumnInfoSize};
		if (!*ok || g_data->getColumnInfo(context, column.table, column.name, &info) != tables::Result::Success) {
			if (*ok) {
				g_unread = column.name;
			}
			*ok = false;
			return 0;
		}
		tables::ColumnValue value {.structSize = tables::ColumnValueSize, .type = info.type};
		if (g_data->readColumn(context, &view, &info, &value) != tables::Result::Success) {
			g_unread = column.name;
			*ok = false;
			return 0;
		}
		return static_cast<int32_t>(value.integer);
	}
};

// The requirement of one item: D2R's (with the bonus) and PD2's (without)
struct Levels {
	int32_t d2r = 0;
	int32_t pd2 = 0;
	bool crafted = false;  // the item or a filler is crafted
};

struct Fillers {
	items::ItemInfo info[MaxFillers] {};
	uint32_t count = 0;
};

auto CollectFiller(const D2RL::PluginContext*, const items::ItemInfo* item, uint32_t, void* data) noexcept -> D2RL::Units::Visit {
	auto& fillers = *static_cast<Fillers*>(data);
	if (fillers.count < MaxFillers) {
		fillers.info[fillers.count++] = *item;
	}
	return D2RL::Units::Visit::Continue;
}

struct SkillStats {
	uint32_t skill[16] {};
	bool nonClass[16] {};
	uint32_t count = 0;
};

auto CollectSkill(const D2RL::PluginContext*, const D2RL::Stats::StatEntry* entry, void* data) noexcept -> D2RL::Units::Visit {
	auto& found = *static_cast<SkillStats*>(data);
	const bool nonClass = entry->statId == StatNonClassSkill;
	if ((nonClass || entry->statId == StatSingleSkill) && entry->layer < 0x8000 && found.count < std::size(found.skill)) {
		found.nonClass[found.count] = nonClass;
		found.skill[found.count++] = entry->layer;
	}
	return D2RL::Units::Visit::Continue;
}

// The level a unit's class gives a class-bound requirement: -1 for no player
auto ClassOf(const D2RL::PluginContext* context, D2RL::UnitHandle user) noexcept -> int32_t {
	D2RL::Units::UnitInfo info {.structSize = D2RL::Units::UnitInfoSize};
	return user != D2RL::InvalidUnitHandle && g_units->getUnitInfo(context, user, &info) == D2RL::Units::Result::Success &&
	               info.identity.type == D2RL::Lifecycle::UnitType::Player
	           ? static_cast<int32_t>(info.identity.classId)
	           : -1;
}

// The item service names no automagic affix, so it is read from the item's data (the pointer at unit +0x10): the
// combined affix IDs sit before it, automagic at -0x1c, three prefixes from -0x18 and three suffixes from -0xc. The six
// must be the ones the service reports, else the layout is not this one and nothing is returned. A read, no patch.
struct NativeAffixes {
	uint32_t six[6] {};
	uint32_t automagic = 0;
	bool     read = false;
};

void __cdecl ReadAffixes(const D2RL::PluginContext*, D2RL::Native::Game*, D2RL::Native::Unit* unit, void* out) noexcept {
	const uint8_t* data = *reinterpret_cast<const uint8_t* const*>(reinterpret_cast<const uint8_t*>(unit) + 0x10);
	if (data == nullptr) {
		return;
	}
	auto& affixes = *static_cast<NativeAffixes*>(out);
	std::memcpy(&affixes.automagic, data - 0x1c, sizeof(uint32_t));
	std::memcpy(affixes.six, data - 0x18, sizeof(affixes.six));
	affixes.read = true;
}

auto AutomagicOf(const D2RL::PluginContext* context, const items::ItemInfo& info) noexcept -> std::optional<uint32_t> {
	NativeAffixes native;
	if (g_units->withNativeUnit(context, info.unit, ReadAffixes, &native) != D2RL::Units::Result::Success || !native.read) {
		return std::nullopt;
	}
	for (int i = 0; i < 3; ++i) {
		if (native.six[i] != info.prefixIds[i] || native.six[3 + i] != info.suffixIds[i]) {
			return std::nullopt;
		}
	}
	return native.automagic;
}

// The requirement of `info` for `user`. `shown` is D2R's own when the caller knows it, else it is asked (never for an
// item that is or holds a crafted one). Empty when a service does not answer.
auto Requirement(const D2RL::PluginContext* context, const items::ItemInfo& info, D2RL::UnitHandle user,
                 std::optional<int32_t> shown, int depth) noexcept -> std::optional<Levels> {
	Fillers fillers;
	if (depth < MaxDepth && info.socketedItemCount != 0) {
		uint32_t total = 0;
		if (g_items->forEachSocketedItem(context, info.unit, CollectFiller, &fillers, &total) != items::Result::Success) {
			g_unread = "socket fillers";
			return std::nullopt;
		}
	}
	int32_t d2rFillers = 0, pd2Fillers = 0;
	bool craftedFiller = false;
	for (uint32_t i = 0; i < fillers.count; ++i) {
		const auto filler = Requirement(context, fillers.info[i], user, std::nullopt, depth + 1);
		if (!filler) {
			return std::nullopt;
		}
		d2rFillers = std::max(d2rFillers, filler->d2r);
		pd2Fillers = std::max(pd2Fillers, filler->pd2);
		craftedFiller = craftedFiller || filler->crafted;
	}
	const bool crafted = info.quality == items::Quality::Crafted;
	if (!crafted && !shown) {
		items::ItemRequirements required {.structSize = items::ItemRequirementsSize};
		if (g_items->getItemRequirements(context, info.unit, user, &required) != items::Result::Success) {
			g_unread = "filler requirement";
			return std::nullopt;
		}
		shown = static_cast<int32_t>(required.level);
	}
	if (!crafted && !craftedFiller) {
		return Levels {.d2r = *shown, .pd2 = *shown};
	}

	tables::Bank bank {};
	int32_t stat = 0;
	if (g_data->getUnitBank(context, info.unit, &bank) != tables::Result::Success ||
	    g_stats->readStat(context, info.unit, StatItemLevelReq, 0, D2RL::Stats::ValueKind::Effective, &stat) !=
	        D2RL::Stats::Result::Success) {
		g_unread = "bank or stat 92";
		return std::nullopt;
	}
	bool ok = true;
	craft::Terms terms {.stat = stat};
	const int32_t userClass = ClassOf(context, user);
	const auto required = [&](uint32_t id) -> int32_t {
		const Row row(context, bank, tables::TableId::MagicAffixes, id - 1, &ok);
		const bool own = userClass >= 0 && row.Byte(AffixClassAt) == userClass;
		return row.Byte(own ? AffixClassLevelAt : AffixLevelAt);
	};
	const auto affix = [&](uint32_t id) {
		if (id != 0) {
			terms.affix = std::max(terms.affix, required(id));
			++terms.affixes;
		}
	};
	if (crafted || info.quality == items::Quality::Magic || info.quality == items::Quality::Rare) {
		for (int i = 0; i < 3; ++i) {
			affix(info.prefixIds[i]);
			affix(info.suffixIds[i]);
		}
	}
	if (info.quality == items::Quality::Magic || info.quality == items::Quality::Rare) {
		const auto automagic = AutomagicOf(context, info);
		if (!automagic) {
			g_unread = "automagic affix";
			return std::nullopt;
		}
		if (*automagic != 0) {
			terms.automagic = required(*automagic);
		}
	}
	terms.base = Row(context, bank, tables::TableId::Items, info.classId, &ok).Byte(BaseLevelAt);
	int32_t record = 0;
	if (info.quality == items::Quality::Unique || info.quality == items::Quality::Set) {
		const bool unique = info.quality == items::Quality::Unique;
		if (info.qualityRecordId >= 0) {
			record = Row(context, bank, unique ? tables::TableId::UniqueItems : tables::TableId::SetItems,
			             static_cast<uint32_t>(info.qualityRecordId), &ok)(unique ? UniqueLevel : SetLevel);
		}
	}
	SkillStats skills;
	uint32_t total = 0;
	if (g_stats->forEachStat(context, info.unit, D2RL::Stats::ValueKind::Effective, CollectSkill, &skills, &total) !=
	    D2RL::Stats::Result::Success) {
		g_unread = "stat list";
		return std::nullopt;
	}
	for (uint32_t i = 0; i < skills.count; ++i) {
		const Row row(context, bank, tables::TableId::Skills, skills.skill[i], &ok);
		int32_t level = row(SkillLevel);
		if (skills.nonClass[i] && (userClass < 0 || row(SkillClass) != userClass)) {
			level += 6;  // another class's skill needs 6 more levels
		}
		terms.skills = std::max(terms.skills, level);
	}
	Levels out {.crafted = true};
	if (crafted) {
		const int32_t maxLevel = Row(context, bank, tables::TableId::Experience, 0, &ok)(MaxLevelRow);
		craft::Terms d2r = terms;
		d2r.fillers = d2rFillers;
		terms.fillers = pd2Fillers;
		out.d2r = craft::Crafted(d2r, maxLevel, true);
		out.pd2 = craft::Crafted(terms, maxLevel, false);
	} else {
		out.d2r = *shown;
		out.pd2 = craft::Host(*shown, d2rFillers, pd2Fillers,
		                      craft::Own(terms, record), stat);
	}
	return ok ? std::optional<Levels> {out} : std::nullopt;
}

// PD2's level for an item D2R says needs `shown`: nothing for an item without a crafted unit, or one that cannot be read
auto Pd2Level(const D2RL::PluginContext* context, D2RL::UnitHandle item, D2RL::UnitHandle user, int32_t shown) noexcept
    -> std::optional<int32_t> {
	items::ItemInfo info {.structSize = items::ItemInfoSize};
	if (g_busy || g_items->getItemInfoForUnit(context, item, &info) != items::Result::Success ||
	    (info.quality != items::Quality::Crafted && info.socketedItemCount == 0)) {
		return std::nullopt;
	}
	g_busy = true;
	const auto levels = Requirement(context, info, user, shown, 0);
	g_busy = false;
	if (!levels) {
		if (!g_unreadLogged.exchange(true, std::memory_order_relaxed)) {
			plog::Warn("crafted level requirement: an item was not read (%s), D2R's value kept; logged once", g_unread);
		}
		return std::nullopt;
	}
	if (!levels->crafted) {
		return std::nullopt;
	}
	if (levels->d2r != shown) {  // our model of D2R's requirement is off for this item: keep its answer
		if (!g_mismatchLogged.exchange(true, std::memory_order_relaxed)) {
			plog::Warn("crafted level requirement: recompute %d differs from D2R's %d, its value kept; logged once", levels->d2r,
			           shown);
		}
		return std::nullopt;
	}
	return levels->pd2;
}

void __cdecl OnRequirement(const D2RL::PluginContext* context, interactions::ItemRequirementEvent* event, void*) noexcept {
	if (event == nullptr || event->failedMask != items::RequirementLevel) {
		return;
	}
	const auto pd2 = Pd2Level(context, event->item, event->user, static_cast<int32_t>(event->level));
	int32_t level = 0;
	if (!pd2 || g_stats->readStat(context, event->user, 12, 0, D2RL::Stats::ValueKind::Effective, &level) !=
	                D2RL::Stats::Result::Success || level < *pd2) {
		return;
	}
	event->decision = interactions::ItemDecision::Allow;
	if (!g_allowLogged.exchange(true, std::memory_order_relaxed)) {
		plog::Info("crafted level requirement: level %d allowed for %d where D2R asks %u; logged once", level, *pd2,
		           event->level);
	}
}

void __cdecl OnTooltip(const D2RL::PluginContext* context, shared::ItemTooltipEditEvent* event, void*) noexcept {
	if (event == nullptr || event->part != shared::ItemTooltipEditPart::RequiredLevel) {
		return;
	}
	D2RL::UnitHandle item = D2RL::InvalidUnitHandle, user = D2RL::InvalidUnitHandle;
	if (g_units->handleFromItem(context, event->item, &item) != D2RL::Units::Result::Success ||
	    g_units->getLocalPlayer(context, &user) != D2RL::Units::Result::Success) {
		return;
	}
	const auto pd2 = Pd2Level(context, item, user, event->value);
	if (!pd2 || *pd2 == event->value) {
		return;
	}
	const std::string_view text(event->text, event->length);
	char was[12], now[12];
	std::snprintf(was, sizeof(was), "%d", event->value);
	std::snprintf(now, sizeof(now), "%d", *pd2);
	const size_t at = text.rfind(was);
	if (at == std::string_view::npos) {
		return;
	}
	std::string line(text);
	line.replace(at, std::strlen(was), now);
	int32_t level = 0;
	// D2R coloured the line red for its own level: white when the player meets PD2's
	const size_t red = line.find("\xEE\x81\xBE" "1");
	if (red != std::string::npos && g_stats->readStat(context, user, 12, 0, D2RL::Stats::ValueKind::Effective, &level) ==
	                                    D2RL::Stats::Result::Success && level >= *pd2) {
		line[red + 3] = '0';
	}
	if (line.size() + 1 > event->replacementCapacity) {
		return;
	}
	std::memcpy(event->replacement, line.c_str(), line.size() + 1);
	event->replacementLength = static_cast<uint32_t>(line.size());
	if (!g_shownLogged.exchange(true, std::memory_order_relaxed)) {
		plog::Info("crafted level requirement: tooltip shows %d for D2R's %d; logged once", *pd2, event->value);
	}
}

// Null when both listeners are in, else why not
auto Listen(const D2RL::PluginContext* context) noexcept -> const char* {
	const D2RL::ItemInteractionService* interaction = nullptr;
	const D2RL::SharedEventService* events = nullptr;
	if (context->QueryService(&interaction) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasItemInteractionServiceField(interaction, D2RL::ItemInteractionServiceItemRequirementFieldEnd) ||
	    context->QueryService(&events) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasSharedEventServiceField(events, D2RL::SharedEventServiceItemTooltipEditFieldEnd)) {
		return "no requirement or tooltip service";
	}
	if (context->QueryService(&g_items) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasItemServiceField(g_items, D2RL::ItemServiceRequirementsFieldEnd) ||
	    context->QueryService(&g_units) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasUnitServiceField(g_units, D2RL::UnitServiceWithNativeUnitFieldEnd) ||
	    context->QueryService(&g_stats) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasStatServiceField(g_stats, D2RL::StatServiceReadStatFieldEnd) ||
	    context->QueryService(&g_data) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasDataTableServiceField(g_data, D2RL::DataTableServiceReadColumnFieldEnd)) {
		return "no item, unit, stat or data table service";
	}
	const shared::ItemTooltipEditListener tooltip {.structSize = shared::ItemTooltipEditListenerSize,
	                                               .flags = shared::ItemTooltipEditIncludeNamedParts,
	                                               .callback = OnTooltip};
	const interactions::ItemRequirementListener requirement {.structSize = interactions::ItemRequirementListenerSize,
	                                                         .callback = OnRequirement};
	shared::ListenerHandle tooltipHandle {};
	interactions::ListenerHandle handle {};
	// The tooltip first: an item allowed without its line saying so would mislead less than the other way round
	if (events->registerItemTooltipEditListener(context, &tooltip, &tooltipHandle) != shared::Result::Success ||
	    interaction->registerItemRequirementListener(context, &requirement, &handle) != interactions::Result::Success) {
		return "listener refused";
	}
	return nullptr;
}

void InstallItemCraftedLevelReq(const D2RL::PluginContext* context, pd2r::ItemReport& rule) noexcept {
	const char* why = Listen(context);
	if (why == nullptr) {
		plog::Info("crafted level requirement: no +10 +3 per affix bonus on (requirement and tooltip listeners)");
	} else {
		plog::Error("crafted level requirement: FAILED (%s), D2R's +10 +3 per affix stays", why);
	}
	rule(why == nullptr, "crafted level requirement", " FAILED: D2R's +10 +3 per affix stays (no listener)");
}
PD2R_ITEM_RULE(InstallItemCraftedLevelReq, 140)

}  // namespace
