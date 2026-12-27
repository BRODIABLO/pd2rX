// pd2rX: while a right-click material is armed (shard_corrupt.h), its own inventory icon stands beside the mouse cursor
// (BRODIABLO/Diablo#1899, docs/features/right-click-corruption.md). SDK only: OverlayService draws the item's HD sprite after
// the game UI, InputService gives the pointer. Its own part: without a service the icon is missing and the clicks still work.
// The SDK does not tell where the game draws a tooltip. Its final text and the grid's place give the span the icon stays out of.
#include "shard_corrupt.h"

#include "armed_icon.h"
#include "log.h"
#include "part_registry.h"
#include "../shadow_inspect_parts/item_art.h"

#include <D2RLPlugin/input.h>
#include <D2RLPlugin/item.h>
#include <D2RLPlugin/overlay.h>
#include <D2RLPlugin/shared_events.h>
#include <D2RLPlugin/widgets.h>

#include <windows.h>

#include <algorithm>
#include <cstdio>
#include <map>
#include <string>

namespace hotkeys::shard {
namespace {

namespace icon = pd2rx::armed_icon;
namespace overlay = D2RL::Overlay;
namespace items = D2RL::Items;
namespace shared = D2RL::SharedEvents;
namespace widgets = D2RL::Widgets;

const D2RL::OverlayService* g_overlay = nullptr;
const D2RL::InputService* g_input = nullptr;
const D2RL::ItemService* g_items = nullptr;      // null with g_widgets: tooltips are not watched
const D2RL::WidgetService* g_widgets = nullptr;

// The last inventory item tooltip the game drew. UI thread.
struct Drawn {
	uint32_t item = 0;
	int body = 0, footer = 0;  // lines
	int32_t y = 0, rows = 0;   // the item's cells
	ULONGLONG at = 0;
};
Drawn g_tip {};
constexpr ULONGLONG TipMs = 100;     // the game draws it each frame
constexpr int32_t GridRows = 8;      // the inventory's
constexpr const char* Panels[] = {"PlayerInventoryExpansionLayout", "PlayerInventoryOriginalLayout"};

void __cdecl OnTooltip(const D2RL::PluginContext* context, shared::ItemTooltipEditEvent* event, void*) noexcept {
	const bool body = event != nullptr && event->part == shared::ItemTooltipEditPart::Body;
	if (ArmedCode() == 0 || event == nullptr || event->text == nullptr || (!body && event->part != shared::ItemTooltipEditPart::ActionFooter)) {
		return;
	}
	items::ItemInfo info {.structSize = items::ItemInfoSize};
	if (g_items->getItemInfo(context, event->item, &info) != items::Result::Success || info.container != items::ItemContainer::Inventory) {
		return;
	}
	if (g_tip.item != info.runtimeId || GetTickCount64() - g_tip.at > TipMs) {
		g_tip = {.item = info.runtimeId};
	}
	(body ? g_tip.body : g_tip.footer) = icon::Lines({event->text, event->length});
	g_tip.y = info.y;
	g_tip.rows = static_cast<int32_t>(info.height);
	g_tip.at = GetTickCount64();
}

auto TipNow(const D2RL::PluginContext* context) noexcept -> icon::Tip {
	if (g_widgets == nullptr || g_tip.at == 0 || GetTickCount64() - g_tip.at > TipMs) {
		return {};
	}
	for (const char* name : Panels) {
		widgets::WidgetHandle panel = widgets::InvalidHandle, grid = widgets::InvalidHandle;
		widgets::ScreenRect rect {};
		widgets::Point top {}, bottom {};
		if (g_widgets->findPanel(context, name, &panel) != widgets::Result::Success ||
		    g_widgets->findWidget(context, panel, "grid", &grid) != widgets::Result::Success ||
		    g_widgets->getWidgetScreenRect(context, grid, &rect) != widgets::Result::Success) {
			continue;
		}
		const widgets::Point first {rect.x, rect.y}, last {rect.x, rect.y + rect.height};
		if (g_widgets->uiToOverlayPoint(context, &first, &top) != widgets::Result::Success ||
		    g_widgets->uiToOverlayPoint(context, &last, &bottom) != widgets::Result::Success) {
			continue;
		}
		const float cell = (bottom.y - top.y) / static_cast<float>(GridRows);
		return {g_tip.body + g_tip.footer, top.y + cell * static_cast<float>(g_tip.y), top.y + cell * static_cast<float>(g_tip.y + g_tip.rows)};
	}
	return {};
}

struct Image {
	overlay::ImageHandle handle = overlay::InvalidImageHandle;  // invalid: it did not load, and is not tried again
	float width = 0, height = 0;
};
std::map<uint32_t, Image> g_images;  // item code -> its art, loaded when first armed. UI thread.
bool g_drawFailed = false;           // logged once
uint32_t g_traced = 0, g_tracedTip = 0;  // the code on screen, 0 for none, and the tooltip's item, as `shard-trace on` last logged them

void Trace(const icon::Facts& f, uint32_t drawn, const icon::Box& box, const icon::Tip& tip = {}) {
	const uint32_t under = tip.lines > 0 ? g_tip.item : 0;
	if ((drawn == g_traced && (drawn == 0 || under == g_tracedTip)) || !Tracing()) {
		return;
	}
	g_traced = drawn;
	g_tracedTip = under;
	const icon::Box span = under != 0 ? icon::TipSpan(tip, f.height) : icon::Box {};
	const auto at = [](float v) { return static_cast<int>(v); };
	plog::Info("armed icon: %.4s (armed %.4s, pointer %d,%d read %d, pad %d, window %dx%d, plate %d,%d to %d,%d, tooltip lines %d, rows %d to %d)",
	           drawn != 0 ? reinterpret_cast<const char*>(&drawn) : "gone", f.code != 0 ? reinterpret_cast<const char*>(&f.code) : "none", at(f.x), at(f.y),
	           f.pointer ? 1 : 0, f.controller ? 1 : 0, at(f.width), at(f.height), at(box.left), at(box.top), at(box.right), at(box.bottom),
	           tip.lines, at(span.top), at(span.bottom));
}

auto ImageOf(const D2RL::PluginContext* context, uint32_t code) -> const Image& {
	const auto [at, added] = g_images.try_emplace(code);
	if (!added) {
		return at->second;
	}
	const item_art::Choice art = item_art::Choose(code, 0, {});
	overlay::ImageInfo info {.structSize = overlay::ImageInfoSize};
	const std::string path = art.asset != nullptr ? "data/hd/global/ui/items/" + std::string(art.folder) + "/" + art.asset + ".sprite" : "";
	Image& image = at->second;
	const auto status = path.empty() ? overlay::Result::NotFound : g_overlay->loadImage(context, path.c_str(), 0, &image.handle, &info);
	if (status == overlay::Result::Success) {
		image.width = static_cast<float>(info.width);
		image.height = static_cast<float>(info.height);
	} else {
		image.handle = overlay::InvalidImageHandle;
		plog::Warn("armed icon: no icon for item code %08x, art %s (%u)", code, path.empty() ? "unknown" : path.c_str(), static_cast<uint32_t>(status));
	}
	return image;
}

// UI thread, each frame
auto __cdecl OnFrame(const D2RL::PluginContext* context, const overlay::Frame* frame, void*) noexcept -> overlay::FrameResult {
	icon::Facts facts {.code = ArmedCode()};
	CursorFrame(facts.code != 0);
	if (facts.code == 0) {
		Trace(facts, 0, {});
		return overlay::FrameResult::Nothing;
	}
	D2RL::Input::InputState state {.structSize = D2RL::Input::InputStateSize};
	D2RL::Input::InputModeInfo mode {.structSize = D2RL::Input::InputModeInfoSize};
	facts.pointer = g_input->getInputState(context, &state) == D2RL::Input::Result::Success;
	facts.controller = g_input->getInputMode(context, &mode) == D2RL::Input::Result::Success && mode.mode == D2RL::Input::InputMode::Controller;
	facts.x = static_cast<float>(state.pointerX);
	facts.y = static_cast<float>(state.pointerY);
	facts.width = frame->screenWidth;
	facts.height = frame->screenHeight;
	if (!icon::Shown(facts)) {
		Trace(facts, 0, {});
		return overlay::FrameResult::Nothing;
	}
	const Image& image = ImageOf(context, facts.code);
	if (image.handle == overlay::InvalidImageHandle) {
		return overlay::FrameResult::Nothing;
	}
	const icon::Tip tip = TipNow(context);
	icon::Box box;
	if (!icon::Place(facts, tip, &box)) {
		Trace(facts, 0, {}, tip);
		return overlay::FrameResult::Nothing;
	}
	const icon::Box art = icon::Art(box, image.width, image.height);
	const overlay::Rect plate {box.left, box.top, box.right, box.bottom}, where {art.left, art.top, art.right, art.bottom};
	const float line = (std::max)(1.0f, facts.height / 1080);
	const overlay::FilledRectangleRequest back {.structSize = overlay::FilledRectangleRequestSize, .canvas = frame->canvas, .rect = plate,
	                                            .color = {0.02f, 0.02f, 0.02f, 0.85f}};
	const overlay::RectangleRequest border {.structSize = overlay::RectangleRequestSize, .canvas = frame->canvas, .rect = plate,
	                                        .color = {0.78f, 0.70f, 0.47f, 0.9f}, .thickness = line};  // the game's gold text
	g_overlay->drawFilledRectangle(context, &back);
	g_overlay->drawRectangle(context, &border);
	if (const auto status = g_overlay->drawImage(context, frame->canvas, image.handle, &where, nullptr, nullptr); status != overlay::Result::Success) {
		if (!g_drawFailed) {
			g_drawFailed = true;
			plog::Warn("armed icon: not drawn (%u)", static_cast<uint32_t>(status));
		}
		return overlay::FrameResult::Nothing;
	}
	Trace(facts, facts.code, box, tip);
	return overlay::FrameResult::Drawn;
}

void Install(const D2RL::PluginContext* context, char* report, size_t size) noexcept {
	if (context->QueryService(&g_overlay) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasOverlayServiceField(g_overlay, D2RL::OverlayServiceDrawImageFieldEnd) ||
	    context->QueryService(&g_input) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasInputServiceField(g_input, D2RL::InputServiceGetInputModeFieldEnd)) {
		std::snprintf(report, size, "FAILED (no overlay images or no input state; right-click materials work without the icon)");
		return;
	}
	const overlay::FrameListenerRegistration listener {.structSize = overlay::FrameListenerRegistrationSize,
	                                                   .phase = overlay::Phase::AfterGameUi,
	                                                   .callback = OnFrame};
	overlay::ListenerHandle handle = overlay::InvalidListenerHandle;
	if (const auto status = g_overlay->registerFrameListener(context, &listener, &handle); status != overlay::Result::Success) {
		std::snprintf(report, size, "FAILED (frame listener refused, %u; right-click materials work without the icon)", static_cast<uint32_t>(status));
		return;
	}
	const D2RL::SharedEventService* events = nullptr;
	const shared::ItemTooltipEditListener tooltips {.structSize = shared::ItemTooltipEditListenerSize,
	                                                .flags = shared::ItemTooltipEditIncludeNamedParts,
	                                                .priority = -1000,  // last: the text the game draws
	                                                .callback = OnTooltip};
	shared::ListenerHandle tooltip = shared::InvalidHandle;
	const bool watched = context->QueryService(&g_items) == D2RL::ServiceQueryResult::Success &&
	                     D2RL::HasItemServiceField(g_items, D2RL::ItemServiceRequiredSize) &&
	                     context->QueryService(&g_widgets) == D2RL::ServiceQueryResult::Success &&
	                     D2RL::HasWidgetServiceField(g_widgets, D2RL::WidgetServiceUiToOverlayPointFieldEnd) &&
	                     context->QueryService(&events) == D2RL::ServiceQueryResult::Success &&
	                     D2RL::HasSharedEventServiceField(events, D2RL::SharedEventServiceItemTooltipEditFieldEnd) &&
	                     events->registerItemTooltipEditListener(context, &tooltips, &tooltip) == shared::Result::Success;
	if (!watched) {
		g_widgets = nullptr;
	}
	std::snprintf(report, size, watched ? "the armed material's icon stands beside the cursor, clear of the tooltip"
	                                    : "the armed material's icon stands beside the cursor; tooltips are not watched, it can cover one");
}

parts::PartReg g_part(33, "armedicon", false, Install);  // after shardcorrupt (32), whose state it shows

}  // namespace
}  // namespace hotkeys::shard
