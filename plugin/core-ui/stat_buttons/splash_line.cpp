// The splash tier line of the Advanced Stats panel (BRODIABLO/Diablo#1361) and of the mercenary panel (#1362): a text
// widget of its own (the layouts' SplashTier: between the title and the stat list, and under the resistances), filled
// through the SDK's WidgetService in each client update while the panel shows. The widget is read back first, so it is
// written only when the line changes or the panel was built again. The player, both units' stats and the item types are
// SDK reads (#1577). The game calls left: ClientUnitWeapon and the reads beside it in PickWeapon, as the SDK lists the weapons
// in both hands but not which one the unit's current skill uses, and ClientPetUnitId, as it does not tell a mercenary from
// another pet.
#include "splash_line.h"
#include "splash_line_text.h"

#include "hand_layers.h"
#include "log.h"
#include "part_registry.h"
#include "pd2_engine.h"

#include <D2RLPlugin/data_tables.h>
#include <D2RLPlugin/item.h>
#include <D2RLPlugin/stats.h>
#include <D2RLPlugin/threads.h>
#include <D2RLPlugin/units.h>

#include <cstdint>
#include <cstdio>
#include <cstring>

namespace splash_line {
namespace {

namespace un = D2RL::Units;
namespace dt = D2RL::DataTables;
using Result = D2RL::Widgets::Result;
using WidgetHandle = D2RL::Widgets::WidgetHandle;

constexpr uint32_t IncSplashRadius = 531;  // itemstatcost inc_splash_radius
constexpr const char* Panel = "AdvancedStatsPanel";  // the HD and controller layouts share the name
constexpr const char* MercPanel = "HirelingInventoryPanel";  // the HD and controller layouts share the name
constexpr const char* Widget = "SplashTier";

const D2RL::PluginContext* g_context = nullptr;
const D2RL::WidgetService* g_widgets = nullptr;
const D2RL::UnitService* g_units = nullptr;
const D2RL::StatService* g_stats = nullptr;
const D2RL::ItemService* g_items = nullptr;
const D2RL::DataTableService* g_tables = nullptr;

template <class Service>
auto Query(const D2RL::PluginContext* context, const Service*& service, bool (*has)(const Service*, uint32_t) noexcept,
           uint32_t fieldEnd) noexcept -> bool {
	if (context->QueryService(&service) != D2RL::ServiceQueryResult::Success || !has(service, fieldEnd)) {
		service = nullptr;
	}
	return service != nullptr;
}

constexpr int32_t PetHireable = 7;  // pettype.txt row

// (unit, pettype row, 0) -> the id of the unit's first client pet of that type, or -1: how D2R's mercenary panel finds
// the hireling it shows.
// Resolved in Install, not listed in Uses: without it only the mercenary's line stays off.
sigscan::Entry ClientPetUnitId {"ClientPetUnitId", "splashline", sigscan::Kind::Code, 0, 0,
                                "48 89 5c 24 08 48 89 74 24 10 57 48 83 ec 20 41 8b f8 8b f2 48 85 c9 74 ?? 48 8b 1d"};

// The local player's mercenary as the client holds it, or InvalidUnitHandle. The SDK names no pet's type, and its
// hirelingAct is 0 for the Holy Freeze hirelings, whose Hireling.txt Act is 0.
auto Mercenary(D2RL::UnitHandle player) noexcept -> D2RL::UnitHandle {
	D2RL::UnitHandle found = D2RL::InvalidUnitHandle;
	if (ClientPetUnitId.state != sigscan::State::Ok) {
		return found;
	}
	uint32_t id = un::InvalidUnitId;
	const auto pick = [](const D2RL::PluginContext*, D2RL::Native::Game*, D2RL::Native::Unit* unit, void* user) noexcept {
		*static_cast<uint32_t*>(user) =
		    d2r::Engine<uint32_t (*)(D2RL::Native::Unit*, int32_t, int32_t) noexcept>(ClientPetUnitId)(unit, PetHireable, 0);
	};
	if (g_units->withNativeUnit(g_context, player, pick, &id) != un::Result::Success || id == un::InvalidUnitId) {
		return found;
	}
	const D2RL::Lifecycle::UnitIdentity identity = un::Identity(D2RL::Lifecycle::UnitType::Monster, id);
	return g_units->handleFromIdentity(g_context, &identity, &found) == un::Result::Success ? found : D2RL::InvalidUnitHandle;
}

auto Stat(D2RL::UnitHandle unit, uint32_t stat, int32_t* value) noexcept -> bool {
	return g_stats->readStat(g_context, unit, stat, 0, D2RL::Stats::ValueKind::Effective, value) ==
	       D2RL::Stats::Result::Success;
}

constexpr int32_t ItemType2han = 120, ItemType1han = 122;  // itemtypes.txt rows, as core-rules' item/shared.h

// The weapon in use and what is in the other hand, as core-rules' HandStatSum reads them for the splash itself
struct Wield {
	D2RL::UnitHandle weapon = D2RL::InvalidUnitHandle;
	pd2::hand_layers::Hands hands;
};

// The weapon the unit's current skill uses, as D2R picks it (weapsel, then the hand of the last attack).
void PickWeapon(const D2RL::PluginContext* context, D2RL::Native::Game*, D2RL::Native::Unit* unit, void* user) noexcept {
	using NativeUnit = D2RL::Native::Unit;
	namespace hl = pd2::hand_layers;
	auto& out = *static_cast<Wield*>(user);
	const auto* weapon = d2r::Engine<NativeUnit* (*)(NativeUnit*) noexcept>(d2r::sig::ClientUnitWeapon)(unit);
	if (weapon == nullptr || g_units->handleFromNative(context, weapon, &out.weapon) != un::Result::Success) {
		return;
	}
	void* inventory = d2r::Engine<void* (*)(NativeUnit*, const char*, int32_t) noexcept>(d2r::sig::UnitInventory)(unit, __FILE__, __LINE__);
	const auto bodyItem = d2r::Engine<NativeUnit* (*)(void*, int32_t) noexcept>(d2r::sig::InventoryBodyItem);
	const NativeUnit* right = inventory != nullptr ? bodyItem(inventory, 4) : nullptr;  // bodylocs 4 and 5 are the hands
	const NativeUnit* other = right == weapon ? bodyItem(inventory, 5) : right;
	out.hands = {.other = other == nullptr ? hl::Other::Empty : other == weapon ? hl::Other::Same : hl::Other::Another,
	             .twoHanded = d2r::Engine<int32_t (*)(const NativeUnit*, int32_t) noexcept>(d2r::sig::ItemIsType)(weapon, ItemType2han) != 0,
	             .dualWields = d2r::Engine<uint8_t (*)(NativeUnit*) noexcept>(d2r::sig::DualWieldClass)(unit) != 0};
}

auto Shown(const D2RL::PluginContext* context, const D2RL::WidgetService* widgets, const char* panel, WidgetHandle* root) noexcept
    -> bool {
	D2RL::Widgets::State state {};
	return widgets->findPanel(context, panel, root) == Result::Success &&
	       widgets->getWidgetState(context, *root, &state) == Result::Success && state.visible;
}

struct TypeSum {
	Wield wield;
	dt::Bank bank;
	int32_t sum;
};

// The code of an ItemTypes row: the row starts with it, and the lookup by that code must give the same row back.
auto TypeCode(dt::Bank bank, uint32_t type, uint32_t* code) noexcept -> bool {
	dt::RowView row {.structSize = dt::RowViewSize}, same {.structSize = dt::RowViewSize};
	if (g_tables->getRow(g_context, bank, dt::TableId::ItemTypes, type, &row) != dt::Result::Success ||
	    row.row == nullptr || row.rowSize < sizeof(*code)) {
		return false;
	}
	std::memcpy(code, row.row, sizeof(*code));
	return g_tables->findRowByCode(g_context, bank, dt::TableId::ItemTypes, *code, &same) == dt::Result::Success &&
	       same.rowIndex == type;
}

// The table pads a short code with spaces, isItemOfType with zero bytes.
auto TypeFourCC(uint32_t code) noexcept -> D2RL::Inventory::ItemTypeFourCC {
	D2RL::Inventory::ItemTypeFourCC type {};
	std::memcpy(type.value, &code, sizeof(type.value));
	for (int i = 3; i > 0 && type.value[i] == ' '; --i) {
		type.value[i] = 0;
	}
	return type;
}

// inc_splash_radius on the layers of the weapon's item types, as melee splash sums it (the masteries' passive stats): the
// 1han and 2han layers also look at the other hand (hand_layers.h).
auto WeaponTypeSplash(D2RL::UnitHandle unit) noexcept -> int32_t {
	TypeSum types {};
	un::UnitInfo info {.structSize = un::UnitInfoSize};
	if (g_units->withNativeUnit(g_context, unit, PickWeapon, &types.wield) != un::Result::Success ||
	    types.wield.weapon == D2RL::InvalidUnitHandle || g_units->getUnitInfo(g_context, unit, &info) != un::Result::Success) {
		return 0;
	}
	types.bank = info.bank;
	const auto visit = [](const D2RL::PluginContext* context, const D2RL::Stats::StatEntry* entry, void* user) noexcept {
		auto& out = *static_cast<TypeSum*>(user);
		uint32_t code = 0;
		bool matches = false;
		// layer 0 is the stat's own
		if (entry->statId == IncSplashRadius && entry->layer != 0 && TypeCode(out.bank, entry->layer, &code) &&
		    g_items->isItemOfType(context, out.wield.weapon, TypeFourCC(code), &matches) == D2RL::Items::Result::Success) {
			using pd2::hand_layers::Layer;
			const auto layer = entry->layer == ItemType2han   ? Layer::TwoHand
			                   : entry->layer == ItemType1han ? Layer::OneHand
			                                                  : Layer::Other;
			out.sum += pd2::hand_layers::Counts(layer, matches, out.wield.hands) ? entry->value : 0;
		}
		return un::Visit::Continue;
	};
	g_stats->forEachStat(g_context, unit, D2RL::Stats::ValueKind::Effective, visit, &types, nullptr);
	return types.sum;
}

void __cdecl OnUpdate(const D2RL::PluginContext*, const D2RL::Threads::ClientUpdateEvent* event, void*) noexcept {
	D2RL::UnitHandle player = D2RL::InvalidUnitHandle;
	if ((event->flags & D2RL::Threads::ClientUpdateLocalPlayerReady) == 0 ||
	    g_units->getLocalPlayer(g_context, &player) != un::Result::Success) {
		return;
	}
	WidgetHandle root {};
	Write(g_context, g_widgets, Panel, Widget, player, player);
	// The mercenary splashes with its owner's tier and its own radius bonuses (melee_splash.cpp's RuleOf).
	if (Shown(g_context, g_widgets, MercPanel, &root)) {  // looked up only while the panel is open
		Write(g_context, g_widgets, MercPanel, Widget, player, Mercenary(player));
	}
}

}  // namespace

void Write(const D2RL::PluginContext* context, const D2RL::WidgetService* widgets, const char* panel,
           const char* widget, D2RL::UnitHandle tierOwner, D2RL::UnitHandle splasher) noexcept {
	WidgetHandle root {}, label {};
	int32_t tier = 0, own = 0;
	if (tierOwner == D2RL::InvalidUnitHandle || splasher == D2RL::InvalidUnitHandle ||
	    !Shown(context, widgets, panel, &root) ||
	    widgets->findWidget(context, root, widget, &label) != Result::Success ||
	    !Stat(tierOwner, pd2rx::splash::TierStat, &tier) || !Stat(splasher, IncSplashRadius, &own)) {
		return;
	}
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

sigscan::Entry* const Uses[5] = {&d2r::sig::ClientUnitWeapon, &d2r::sig::UnitInventory, &d2r::sig::InventoryBodyItem, &d2r::sig::ItemIsType,
                                 &d2r::sig::DualWieldClass};

void Install(const D2RL::PluginContext* context, char* report, size_t size) noexcept {
	g_context = context;
	const D2RL::ThreadService* threads = nullptr;
	// `&`, not `&&`: every service is queried
	if (!(Query(context, g_widgets, D2RL::HasWidgetServiceField, D2RL::WidgetServiceGetTextFieldEnd) &
	      Query(context, g_units, D2RL::HasUnitServiceField, D2RL::UnitServiceWithNativeUnitFieldEnd) &
	      Query(context, g_stats, D2RL::HasStatServiceField, D2RL::StatServiceForEachStatFieldEnd) &
	      Query(context, g_items, D2RL::HasItemServiceField, D2RL::ItemServiceUnitReadsFieldEnd) &
	      Query(context, g_tables, D2RL::HasDataTableServiceField, D2RL::DataTableServiceRequiredSize) &
	      Query(context, threads, D2RL::HasThreadServiceField, D2RL::ThreadServiceRegisterClientUpdateCallbackFieldEnd))) {
		std::snprintf(report, size, "off: a widget, unit, stat, item, table or thread service is missing");
		return;
	}
	const D2RL::Threads::ClientUpdateCallbackRegistration update {
	    .structSize = D2RL::Threads::ClientUpdateCallbackRegistrationSize, .callback = OnUpdate};
	D2RL::Threads::CallbackHandle handle = D2RL::Threads::InvalidCallbackHandle;
	if (threads->registerClientUpdateCallback(context, &update, &handle) != D2RL::Threads::Result::Success) {
		std::snprintf(report, size, "off: client update callback refused");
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
