// The quantity display, by a native hook (AGENTS.md: SDK first). Why a hook: D2RLoader 1.3.1's WidgetService has no
// getWidgetScreenRect (64 bytes; core-ui logged `widget 1 (size 64, needs 208)`) and its OverlayService draws nothing,
// so the SDK cannot place or draw the number (#359). The D2RLoader dev says the screen-rect call is coming; then this
// file can go back to the SDK version (WidgetService + InventoryService + OverlayService, commit e8da7c5 of PR #402).
// Everything native sits in this file.
//
// The hook replaces D2R's grid item draw (widget, item; 0x2a72d0 on the captured game image, found by
// GridItemDrawPattern in item_quantity.h, BRODIABLO/Diablo#990), which every item widget calls once per item: it does
// what D2R does (picture rect from the grid's vtable, then the picture), then for a stackable item draws its quantity
// stat (70) with D2R's text draw 0x902e20, in the picture rect aligned right and bottom. Drawn inside the grid's own
// draw, so tooltips and the cursor item cover it, as they cover the picture.
//
// PD2 (its D2GL renderer, config 6, which `HOTKEY_ItemQuantity` toggles) draws the quantity of every grid item that has
// one, in white over a 60%-black box, at the bottom left. Here: bottom right (#359 asks for it), in Exocet, white with
// D2R's drop shadow instead of the box (docs/deviations.md). pd2rX (BRODIABLO/Diablo#859): a stack of 1 shows no count.
#include "item_quantity.h"
#include "part_registry.h"
#include "text_font.h"

#include "pd2_engine.h"
#include "log.h"
#include "sig_hook.h"
#include "stash_stack.h"
#include "stash_toml.h"
#include "stock_counts.h"

#include <D2RLPlugin/inventory.h>
#include <D2RLPlugin/item.h>
#include <D2RLPlugin/localization.h>
#include <D2RLPlugin/shared_events.h>
#include <D2RLPlugin/units.h>
#include <D2RLPlugin/widgets.h>

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <atomic>
#include <cstdio>
#include <cstring>

namespace item_quantity {

namespace {

using d2r::Unit;

static_assert(TextRect({100, 200, 98, 196}, 6).width == 92 && TextRect({100, 200, 98, 196}, 6).height == 190);
static_assert(TextRect({100, 200, 98, 196}, 6).x == 100 && TextRect({100, 200, 98, 196}, 6).y == 200);

// The grid item draw's first 15 bytes, which the hook overwrites: test rdx,rdx / jz rel32 / push rsi / push rdi /
// sub rsp,0x68. The hook never calls the original, so the relative jz in them needs no trampoline.
constexpr uint32_t GridItemDrawEntrySize = 15;
// What the draw calls, read from the match (GridCallees: 0x1e6750, 0x1cba904, 0x371850, 0x15bb80 on the captured game
// image): the widget scale (null parent: the base scale float), the item's cells (items record +0x11e/+0x11f), the picture
GridCallees g_callees {};
constexpr uint32_t ItemInfoSlot = 0xc0 / 8;   // grid vtable: (widget, out, item) -> first qword: the item's cell
constexpr uint32_t PlacementSlot = 0xf8 / 8;  // (widget, int32 rect[4] out, height << 32 | width, cell) -> rect
// D2R's text draw (TextBoxWidget::Draw 0x86d410 calls it): (text, int32 rect[4] screen px, D2WinFont*, scale)
constexpr uint64_t DrawText = 0x902e20;
// Numbers only on InventoryGridWidget (inventory, cube, stash pages, trade and vendor grids, HD and legacy layouts):
// the stash's Gems/Materials/Runes tabs (AdvancedStashSlotWidget, vtable 0x1cf4678) draw D2R's own count, and the
// equipment slots, belt and others are not grids.
constexpr uint64_t InventoryGridVtable = 0x1cf3800;
constexpr int32_t StatQuantity = 70;
constexpr uint32_t RecordStackable = 0x142;  // items record: the save writer 0x37d140 writes quantity only when set
constexpr uint32_t RecordCode = 0x80;        // items record: the item code (pd2_engine.h ItemRecord)

using textfont::Font;
constexpr int32_t PointSize = 30;  // HD cell is 98 layout units; the HUD's small text is 22
// Exocet, the font of the rune labels and item tooltips (pd2rX, BRODIABLO/Diablo#859), right, bottom
constexpr Font QuantityFont = textfont::Make(PointSize, 2, 2, textfont::FaceExocet, 0);
static_assert(QuantityFont.v[0] == textfont::FaceExocet && QuantityFont.v[1] == PointSize && QuantityFont.v[0xa] == 2 &&
              QuantityFont.v[0xb] == 2 && QuantityFont.v[0x28] == 0);
// A single item shows no count (pd2rX, BRODIABLO/Diablo#859)
constexpr auto ShowsCount(int32_t quantity) noexcept -> bool {
	return quantity >= 2;
}
static_assert(!ShowsCount(0) && !ShowsCount(1) && ShowsCount(2));

using ScaleFn = float (*)(void* parent) noexcept;
using CellsFn = void (*)(Unit* item, uint8_t* width, uint8_t* height, const char* file, int32_t line) noexcept;
using InfoFn = uint64_t* (*)(void* widget, void* out, Unit* item) noexcept;
using PlaceFn = int32_t* (*)(void* widget, int32_t* rect, uint64_t size, uint64_t cell) noexcept;
using PictureFn = void (*)(Unit* item, uint64_t position, float scale, void* out) noexcept;
using DrawTextFn = void (*)(const char* text, const int32_t* rect, const Font* font, float scale) noexcept;

std::atomic<uint32_t> g_drawn {0}, g_numbers {0}, g_faults {0};
std::atomic<bool> g_on {true};  // off after a fault in the number draw: pictures still draw

template <class T>
auto Slot(void* object, uint32_t slot) noexcept -> T {
	return reinterpret_cast<T>((*reinterpret_cast<void***>(object))[slot]);
}

// The number of a stack (0: none) and its text rect
auto Quantity(Unit* item) noexcept -> int32_t {
	using namespace d2r::rva;
	if (d2r::At<int32_t>(item, UnitType) != 4) {
		return 0;
	}
	const int32_t row = d2r::Engine<int32_t (*)(Unit*, const char*, int32_t) noexcept>(UnitClassOf)(item, __FILE__, __LINE__);
	const uint8_t flag = d2r::Engine<uint8_t (*)(Unit*) noexcept>(UnitDataFlag)(item);
	const auto* record = d2r::Engine<const uint8_t* (*)(uint32_t, int32_t) noexcept>(ItemRecord)(flag, row);
	if (record == nullptr || record[RecordStackable] == 0) {
		return 0;
	}
	// the owner's call on #359: tomes (PD2's only type `book` rows) keep their charges to the tooltip
	const uint32_t code = *reinterpret_cast<const uint32_t*>(record + RecordCode);
	if (code == D2RL::Items::MakeItemCode("tbk") || code == D2RL::Items::MakeItemCode("ibk")) {
		return 0;
	}
	return d2r::Engine<int32_t (*)(Unit*, int32_t, int32_t) noexcept>(UnitStat)(item, StatQuantity, 0);
}

void DrawNumber(Unit* item, const int32_t* picture, uint8_t height, float scale) noexcept {
	__try {
		const int32_t quantity = Quantity(item);
		if (!ShowsCount(quantity)) {
			return;
		}
		char text[12];
		std::snprintf(text, sizeof(text), "%d", quantity);
		const int32_t pad = height != 0 ? picture[3] / height * 6 / 100 : 0;
		const Rect r = TextRect({picture[0], picture[1], picture[2], picture[3]}, pad);
		const int32_t rect[4] = {r.x, r.y, r.width, r.height};
		d2r::Engine<DrawTextFn>(DrawText)(text, rect, &QuantityFont, scale);
		g_numbers.fetch_add(1, std::memory_order_relaxed);
	} __except (EXCEPTION_EXECUTE_HANDLER) {
		g_on = false;
		g_faults.fetch_add(1);
	}
}

// The grid item draw, as D2R does it, then the number
void Draw(void* widget, Unit* item) noexcept {
	if (item == nullptr) {
		return;
	}
	auto* parent = d2r::At<void*>(widget, 0x30);
	float scale = parent != nullptr ? d2r::Engine<ScaleFn>(g_callees.widgetScale)(parent)
	                                : d2r::At<float>(reinterpret_cast<void*>(d2r::imageBase), static_cast<int>(g_callees.baseScale));
	scale *= d2r::At<float>(widget, 0x80);
	uint8_t width = 0, height = 0;
	d2r::Engine<CellsFn>(g_callees.itemCells)(item, &width, &height, __FILE__, __LINE__);
	uint64_t info[4] {};
	const uint64_t cell = *Slot<InfoFn>(widget, ItemInfoSlot)(widget, info, item);
	int32_t picture[4] {};
	Slot<PlaceFn>(widget, PlacementSlot)(widget, picture, static_cast<uint64_t>(height) << 32 | width, cell);
	uint8_t out[8] {};
	d2r::Engine<PictureFn>(g_callees.itemPicture)(item, static_cast<uint64_t>(static_cast<uint32_t>(picture[1])) << 32 | static_cast<uint32_t>(picture[0]), scale, out);
	g_drawn.fetch_add(1, std::memory_order_relaxed);
	if (g_on.load(std::memory_order_relaxed) && d2r::At<uint64_t>(widget, 0) == d2r::imageBase + InventoryGridVtable) {
		DrawNumber(item, picture, height, scale);
	}
}

// The Gems/Materials/Runes tab tooltip (#1827). A tab cell holds one item with a count; its tooltip's Quantity line prints the
// first stack's own quantity of the item's max stack, 20 of 50 on a cell of 32. The SDK's tooltip edit event names the item,
// and the Advanced Stash entry has the cell's count and limit (BRODIABLO/Diablo#1596). D2RLoader 1.4.2 reports a cell's item in
// the belt, not the Advanced Stash, so the cell under the pointer or the pad focus tells it from a carried stack. An item D2R
// does not stack has no such line to edit: its cell's line is added to the whole text (IsUnstackedCell).
const D2RL::InventoryService* g_inventory = nullptr;
const D2RL::ItemService* g_items = nullptr;
const D2RL::UnitService* g_units = nullptr;
const D2RL::WidgetService* g_widgets = nullptr;
const D2RL::LocalizationService* g_strings = nullptr;
std::atomic<uint32_t> g_tabTips {0};

// Whether the tooltip's item is a tab cell's. UI thread.
auto InTabCell(const D2RL::PluginContext* context, const D2RL::Items::ItemInfo& info) noexcept -> bool {
	using D2RL::Items::ItemContainer;
	if (info.container != ItemContainer::AdvancedStash && info.container != ItemContainer::Belt) {
		return false;
	}
	D2RL::Widgets::UiFocus focus {.structSize = D2RL::Widgets::UiFocusSize};
	return g_widgets->getUiFocus(context, &focus) == D2RL::Widgets::Result::Success &&
	       (IsCellOf(focus.hovered.widgetName, info.code) || IsCellOf(focus.focused.widgetName, info.code));
}

// The class's entry on the tab the stash shows, the current season's or the last one's; count 0 when there is none
auto ShownEntry(const D2RL::PluginContext* context, D2RL::UnitHandle player, uint32_t classId) noexcept -> D2RL::Inventory::AdvancedStashEntry {
	namespace inv = D2RL::Inventory;
	inv::AdvancedStashEntry found {.classId = classId};
	g_inventory->forEachAdvancedStashEntry(context, player, [](const D2RL::PluginContext*, const inv::AdvancedStashEntry* entry, void* user) noexcept {
		auto& out = *static_cast<inv::AdvancedStashEntry*>(user);
		if (entry->classId != out.classId || !stock_counts::shown(entry->flags & inv::AdvancedStashPreviousSeason, stock_counts::previousSeason)) {
			return inv::IterationAction::Continue;
		}
		out = *entry;
		return inv::IterationAction::Stop;
	}, &found, nullptr);
	return found;
}

void __cdecl OnTooltip(const D2RL::PluginContext* context, D2RL::SharedEvents::ItemTooltipEditEvent* event, void*) noexcept {
	using D2RL::SharedEvents::ItemTooltipEditPart;
	if (event == nullptr || (event->part != ItemTooltipEditPart::Quantity && event->part != ItemTooltipEditPart::Body)) {
		return;
	}
	const bool body = event->part == ItemTooltipEditPart::Body;
	D2RL::Items::ItemInfo info {.structSize = D2RL::Items::ItemInfoSize};
	D2RL::UnitHandle player = D2RL::InvalidUnitHandle;
	if (g_items->getItemInfo(context, event->item, &info) != D2RL::Items::Result::Success ||
	    (body && !IsUnstackedCell(info.code)) || !InTabCell(context, info) ||
	    g_units->getLocalPlayer(context, &player) != D2RL::Units::Result::Success) {
		return;
	}
	const D2RL::Inventory::AdvancedStashEntry entry = ShownEntry(context, player, info.classId);
	if (entry.count == 0) {
		return;
	}
	char format[128] {};
	if (body && g_strings->getStringByKey(context, "d2r:ItemStats1i", format, sizeof(format), nullptr) != D2RL::Localization::Result::Success) {
		return;
	}
	const std::string_view text {event->text, event->length};
	const uint32_t length = body ? AddCountLine(text, format, entry.count, entry.capacity, event->replacement, event->replacementCapacity)
	                             : CellLine(text, event->value, event->secondValue, entry.count, entry.capacity, event->replacement,
	                                        event->replacementCapacity);
	if (length != 0) {
		event->replacementLength = length;
		g_tabTips.fetch_add(1, std::memory_order_relaxed);
	}
}

}  // namespace

void InstallTabTooltip(const D2RL::PluginContext* context, char* report, size_t size) noexcept {
	namespace shared = D2RL::SharedEvents;
	int32_t limit = -1;
	pd2::stash_toml::Resolve(context->pluginConfigPath, "set_materials_limit", &limit);
	stock_counts::capacity = pd2::stashstack::LimitOf(limit);
	const D2RL::SharedEventService* events = nullptr;
	const shared::ItemTooltipEditListener listener {.structSize = shared::ItemTooltipEditListenerSize,
	                                                .flags = shared::ItemTooltipEditIncludeNamedParts,
	                                                .callback = OnTooltip};
	shared::ListenerHandle handle {};
	const bool ok = context->QueryService(&g_inventory) == D2RL::ServiceQueryResult::Success &&
	                D2RL::HasInventoryServiceField(g_inventory, D2RL::InventoryServiceAdvancedStashFieldEnd) &&
	                context->QueryService(&g_items) == D2RL::ServiceQueryResult::Success &&
	                D2RL::HasItemServiceField(g_items, D2RL::ItemServiceRequiredSize) &&
	                context->QueryService(&g_units) == D2RL::ServiceQueryResult::Success &&
	                D2RL::HasUnitServiceField(g_units, D2RL::UnitServiceGetLocalPlayerFieldEnd) &&
	                context->QueryService(&g_widgets) == D2RL::ServiceQueryResult::Success &&
	                D2RL::HasWidgetServiceField(g_widgets, D2RL::WidgetServiceGetUiFocusFieldEnd) &&
	                context->QueryService(&g_strings) == D2RL::ServiceQueryResult::Success &&
	                D2RL::HasLocalizationServiceField(g_strings, D2RL::LocalizationServiceRequiredSize) &&
	                context->QueryService(&events) == D2RL::ServiceQueryResult::Success &&
	                D2RL::HasSharedEventServiceField(events, D2RL::SharedEventServiceItemTooltipEditFieldEnd) &&
	                events->registerItemTooltipEditListener(context, &listener, &handle) == shared::Result::Success;
	std::snprintf(report, size, ok ? "tab tooltips show the cell count (tooltip listener)" : "FAILED (no tooltip listener, Advanced Stash, focus or text service)");
}

void Install(const D2RL::PluginContext* context, char* report, size_t size) noexcept {
	uint64_t rva = 0;
	const int matches = sigscan::ScanUnique(context->exeBase, GridItemDrawPattern, 0, &rva);
	if (matches != 1) {
		plog::Warn(matches < 0 ? "skipped GridItemDraw: bad pattern" : "skipped GridItemDraw: %d matches", matches);
		std::snprintf(report, size, "FAILED (grid item draw signature: %d matches, needs 1)", matches);
		return;
	}
	plog::Info("found GridItemDraw at 0x%llx", static_cast<unsigned long long>(rva));
	const auto* match = reinterpret_cast<const uint8_t*>(context->exeBase + rva);
	g_callees = CalleesOf(match, rva);
	// The pattern fixes these bytes but the jz's rel32, which the hook drops with the rest of the body
	uint8_t entry[GridItemDrawEntrySize];
	std::memcpy(entry, match, sizeof(entry));
	const bool hook = context->InstallInlineHook(rva, entry, sizeof(entry), Draw);
	std::snprintf(report, size, hook ? "stacks in item grids show their quantity" : "FAILED (grid item draw hook refused)");
}

void Counters(char* out, size_t size) noexcept {
	std::snprintf(out, size, "quantity: %u items drawn, %u numbers, %u faults%s, %u tab tooltips", g_drawn.load(), g_numbers.load(),
	              g_faults.load(), g_on.load() ? "" : " (numbers off)", g_tabTips.load());
}

}  // namespace item_quantity

namespace {

parts::PartReg g_part(40, "quantity", item_quantity::Install);  // PD2's Show Item Quantity on each stack in an open grid (#359); a native hook
parts::PartReg g_tabTipsPart(50, "tabtips", false, item_quantity::InstallTabTooltip);
parts::CountersReg g_counters(20, item_quantity::Counters);

}  // namespace
