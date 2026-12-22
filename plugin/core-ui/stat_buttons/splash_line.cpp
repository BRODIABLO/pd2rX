// The splash tier line of the Advanced Stats panel (BRODIABLO/Diablo#1361) and of the mercenary panel (#1362): a text
// widget of its own (the layouts' SplashTier: between the title and the stat list, and under the resistances), filled through the SDK's WidgetService after the game UI each frame
// while the panel shows. The widget is read back first, so it is written only when the line changes or the panel was
// built again. No native hook: a row of the scrolling list would need one in the panel's row builder.
#include "splash_line.h"
#include "splash_line_text.h"

#include "log.h"
#include "part_registry.h"
#include "pd2_engine.h"

#include <D2RLPlugin/overlay.h>

#include <cstdint>
#include <cstdio>
#include <cstring>

namespace splash_line {
namespace {

using Result = D2RL::Widgets::Result;
using WidgetHandle = D2RL::Widgets::WidgetHandle;

constexpr int32_t IncSplashRadius = 531;  // itemstatcost inc_splash_radius
constexpr const char* Panel = "AdvancedStatsPanel";  // the HD and controller layouts share the name
constexpr const char* MercPanel = "HirelingInventoryPanel";  // the HD and controller layouts share the name
constexpr const char* Widget = "SplashTier";
constexpr int32_t PetHireable = 7;  // pettype.txt row
constexpr uint32_t NoUnit = UINT32_MAX;
constexpr int32_t UnitMonster = 1;

// (unit, pettype row, 0) -> the id of the unit's first client pet of that type, or -1: how D2R's mercenary panel finds
// the hireling it shows.
// Resolved in Install, not listed in Uses: without it only the mercenary's line stays off.
sigscan::Entry ClientPetUnitId {"ClientPetUnitId", "splashline", sigscan::Kind::Code, 0, 0,
                                "48 89 5c 24 08 48 89 74 24 10 57 48 83 ec 20 41 8b f8 8b f2 48 85 c9 74 ?? 48 8b 1d"};

// The local player's mercenary as the client holds it, or null. No SDK service names a player's hireling.
auto Mercenary(void* player) noexcept -> void* {
	if (player == nullptr || ClientPetUnitId.state != sigscan::State::Ok) {
		return nullptr;
	}
	const uint32_t id = d2r::Engine<uint32_t (*)(void*, int32_t, int32_t) noexcept>(ClientPetUnitId)(player, PetHireable, 0);
	return id != NoUnit ? d2r::Engine<void* (*)(uint32_t, int32_t) noexcept>(d2r::sig::ClientFindUnit)(id, UnitMonster)
	                    : nullptr;
}

const D2RL::PluginContext* g_context = nullptr;
const D2RL::WidgetService* g_widgets = nullptr;

auto Stat(void* unit, int32_t stat, int32_t layer) noexcept -> int32_t {
	return d2r::Engine<int32_t (*)(void*, int32_t, int32_t) noexcept>(d2r::sig::UnitStat)(unit, stat, layer);
}

// inc_splash_radius on the layers of the weapon's item types, as melee splash sums it (the masteries' passive stats).
auto WeaponTypeSplash(void* unit) noexcept -> int32_t {
	void* weapon = d2r::Engine<void* (*)(void*) noexcept>(d2r::sig::ClientUnitWeapon)(unit);
	const uint32_t flag = d2r::Engine<uint8_t (*)(void*) noexcept>(d2r::sig::UnitDataFlag)(unit);
	const auto* tables = d2r::Engine<const uint8_t* (*)(uint32_t) noexcept>(d2r::sig::DataTables)(flag);
	if (weapon == nullptr || tables == nullptr) {
		return 0;
	}
	const auto isType = d2r::Engine<int32_t (*)(void*, int32_t) noexcept>(d2r::sig::ItemIsType);
	int64_t types = 0;
	std::memcpy(&types, tables + d2r::rva::TablesItemTypesCount, sizeof(types));
	int32_t sum = 0;
	for (int32_t type = 1; type < types; ++type) {  // layer 0 is the stat's own
		if (isType(weapon, type) != 0) {
			sum += Stat(unit, IncSplashRadius, type);
		}
	}
	return sum;
}

void OnFrame(const D2RL::PluginContext*, const D2RL::Overlay::Frame*, void*) noexcept {
	void* player = d2r::Engine<void* (*)(uint32_t) noexcept>(d2r::sig::ClientPlayer)(
		d2r::Engine<uint32_t (*)() noexcept>(d2r::sig::LocalPlayerSlot)());
	Write(g_context, g_widgets, Panel, Widget, player, player);
	// The mercenary splashes with its owner's tier and its own radius bonuses (melee_splash.cpp's TierOwner).
	Write(g_context, g_widgets, MercPanel, Widget, player, Mercenary(player));
}

}  // namespace

void Write(const D2RL::PluginContext* context, const D2RL::WidgetService* widgets, const char* panel,
           const char* widget, void* tierOwner, void* splasher) noexcept {
	WidgetHandle root {}, label {};
	D2RL::Widgets::State state {};
	if (tierOwner == nullptr || splasher == nullptr || widgets->findPanel(context, panel, &root) != Result::Success ||
	    widgets->getWidgetState(context, root, &state) != Result::Success || !state.visible ||
	    widgets->findWidget(context, root, widget, &label) != Result::Success) {
		return;
	}
	const int32_t tier = Stat(tierOwner, pd2rx::splash::TierStat, 0);
	const int32_t own = Stat(splasher, IncSplashRadius, 0);
	const int32_t types = WeaponTypeSplash(splasher);
	char text[64] {}, shown[64] {};
	uint32_t required = 0;
	Text(tier, own, types, text, sizeof(text));
	if (widgets->getText(context, label, shown, sizeof(shown), &required) == Result::Success &&
	    std::strcmp(shown, text) == 0) {
		return;
	}
	const Result result = widgets->setText(context, label, text);
	// One line per write: the line changed, or the panel was opened again.
	plog::Info("splash line: %s setText \"%s\" (tier %d, own %d, weapon types %d, result %u)", panel, text, tier, own,
	           types, static_cast<uint32_t>(result));
}

sigscan::Entry* const Uses[8] = {&d2r::sig::ClientPlayer,   &d2r::sig::LocalPlayerSlot,  &d2r::sig::UnitStat,
                                 &d2r::sig::UnitDataFlag,   &d2r::sig::DataTables,       &d2r::sig::ClientUnitWeapon,
                                 &d2r::sig::ItemIsType,     &d2r::sig::ClientFindUnit};

void Install(const D2RL::PluginContext* context, char* report, size_t size) noexcept {
	g_context = context;
	const D2RL::OverlayService* overlay = nullptr;
	if (context->QueryService(&g_widgets) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasWidgetServiceField(g_widgets, D2RL::WidgetServiceGetTextFieldEnd) ||
	    context->QueryService(&overlay) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasOverlayServiceField(overlay, D2RL::OverlayServiceRequiredSize)) {
		std::snprintf(report, size, "off: widget or overlay service missing");
		return;
	}
	const D2RL::Overlay::CallbackRegistration frame {.structSize = D2RL::Overlay::CallbackRegistrationSize,
	                                                 .phase = D2RL::Overlay::Phase::AfterGameUi,
	                                                 .callback = OnFrame};
	D2RL::Overlay::CallbackHandle handle = D2RL::Overlay::InvalidCallbackHandle;
	if (overlay->registerFrameCallback(context, &frame, &handle) != D2RL::Overlay::Result::Success) {
		std::snprintf(report, size, "off: frame callback refused");
		return;
	}
	sigscan::Entry* const own[] = {&ClientPetUnitId};
	sigscan::Resolve(own, 1, context->exeBase, nullptr, 0);
	std::snprintf(report, size, "on: Advanced Stats %sshows the splash tier",
	              ClientPetUnitId.state == sigscan::State::Ok ? "and the mercenary panel " : "");
}

}  // namespace splash_line

namespace {

parts::PartReg g_part(157, "splashline", splash_line::Install, splash_line::Uses);

}  // namespace
