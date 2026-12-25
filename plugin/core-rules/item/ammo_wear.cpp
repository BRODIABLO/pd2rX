// Weapon and armor wear at half D2R's rate and stacks that never run out (IR8 #243, #1489, #1598), on D2RLoader 1.4.2.
//
// D2RCore runs its own copies of D2R's ammo use (0x439130) and durability loss (0x441b10), so the byte patches PD2's one
// byte changes became (docs/research/items/item-durability.md) have nothing left to patch. The SDK's durability loss
// listener runs inside both copies, on the host, after the game's own roll and before the write; an amount of 0 stops the
// write and nothing else (BRODIABLO/Diablo#1406, read in D2RCore's code: 0x22ec30 and the UpdateItemDurability export).
// - Quantity: raised only by the ammo use, for arrows, bolts and thrown weapons. PD2 NOPs its `dec ebp` (1.13c D2Game
//   +0xa16be): always 0 here.
// - Durability of a weapon or armor, the only two types the function takes: raised once the game's chance (4% for a
//   weapon, 10% for armor and for a throwing weapon) said yes. PD2 halves both chances (+0x12f16, +0x12f36), so a second
//   roll on the owner's seed drops one loss in two: 2% and 5%.
// - A throwing stack whose durability runs out: the game would take one off the stack and refill the durability, with no
//   Quantity event. PD2 keeps the stack (+0x13033) and still refills: the loss is stopped and the refill done here. The
//   last item of a stack is used up, as in PD2.
#include "registry.h"

#include "d2r.h"
#include "log.h"
#include "part_registry.h"

#include <D2RLPlugin/inventory.h>
#include <D2RLPlugin/item.h>
#include <D2RLPlugin/item_interactions.h>
#include <D2RLPlugin/units.h>

#include <atomic>
#include <cstdint>
#include <cstdio>

namespace ammowear {

namespace interactions = D2RL::ItemInteractions;
using d2r::Unit;

constexpr uint32_t StatQuantity = 70, StatDurability = 72;
constexpr uint32_t UnitPlayer = 0;

const D2RL::ItemService* g_items = nullptr;
const D2RL::UnitService* g_units = nullptr;
bool g_halve = false;       // wear at half rate: the item and unit services are there
bool g_keepStacks = false;  // throwing stacks: the item read and the refill's calls are there

// The game's calls for the refill, bound at install (the host check binds its own).
struct Native {
	int32_t (*fullStat)(Unit*, uint32_t, uint32_t) noexcept = nullptr;
	void (*setStat)(Unit*, uint32_t, int32_t, uint32_t) noexcept = nullptr;
	void* (*client)(Unit*) noexcept = nullptr;
	void (*sendStat)(void*, Unit*, int32_t, uint32_t, int32_t, uint32_t) noexcept = nullptr;
	auto Ready() const noexcept -> bool {
		return fullStat != nullptr && setStat != nullptr && client != nullptr && sendStat != nullptr;
	}
};
Native g_native;

std::atomic<uint32_t> g_quantityKept {0};
std::atomic<uint32_t> g_weaponLosses {0};
std::atomic<uint32_t> g_weaponStopped {0};
std::atomic<uint32_t> g_stacksRefilled {0};
std::atomic<uint32_t> g_armorLosses {0};
std::atomic<uint32_t> g_armorStopped {0};
std::atomic<uint32_t> g_failedReads {0};

// The full stat 70, as the game reads it: it counts a socketed gem's own quantity too (#1887).
void __cdecl ReadQuantity(const D2RL::PluginContext*, D2RL::Native::Game*, D2RL::Native::Unit* unit, void* out) noexcept {
	*static_cast<int32_t*>(out) = g_native.fullStat(reinterpret_cast<Unit*>(unit), StatQuantity, 0);
}

struct Refill {
	int32_t maximum = 0;
	void* client = nullptr;
};

void __cdecl ReadClient(const D2RL::PluginContext*, D2RL::Native::Game*, D2RL::Native::Unit* unit, void* data) noexcept {
	auto* owner = reinterpret_cast<Unit*>(unit);
	if (d2r::At<uint32_t>(owner, 0) == UnitPlayer) {  // a mercenary has no client
		static_cast<Refill*>(data)->client = g_native.client(owner);
	}
}

void __cdecl WriteDurability(const D2RL::PluginContext*, D2RL::Native::Game*, D2RL::Native::Unit* unit, void* data) noexcept {
	auto* item = reinterpret_cast<Unit*>(unit);
	const Refill& refill = *static_cast<const Refill*>(data);
	g_native.setStat(item, StatDurability, refill.maximum, 0);
	if (refill.client != nullptr) {
		g_native.sendStat(refill.client, item, 1, StatDurability, refill.maximum, 0);
	}
}

// True when the game would take one off a throwing stack: the durability runs out and more than one is left.
auto StackRunsOut(const D2RL::PluginContext* context, const interactions::DurabilityLossEvent& event,
                  D2RL::Items::ItemInfo& info) noexcept -> bool {
	if (event.amount == 0 || event.current > event.amount) {
		return false;
	}
	if (g_items->getItemInfoForUnit(context, event.item, &info) != D2RL::Items::Result::Success) {
		++g_failedReads;
		return false;
	}
	int32_t quantity = 0;
	return (info.traits & D2RL::Items::ItemTraitStackable) != 0 &&
	       g_units->withNativeUnit(context, event.item, ReadQuantity, &quantity) == D2RL::Units::Result::Success &&
	       quantity > 1;
}

// Host, game thread: before each loss.
void __cdecl OnLoss(const D2RL::PluginContext* context, interactions::DurabilityLossEvent* event, void*) noexcept {
	if (event->kind == interactions::DurabilityLossKind::Quantity) {
		event->amount = 0;
		++g_quantityKept;
		return;
	}
	if (event->kind != interactions::DurabilityLossKind::Durability || event->amount == 0) {
		return;
	}
	if (!g_halve) {
		return;
	}
	bool weapon = false;  // for the counters only: both types wear at half rate
	if (g_items->isItemOfType(context, event->item, D2RL::Inventory::MakeItemTypeFourCC("weap"), &weapon) !=
	    D2RL::Items::Result::Success) {
		++g_failedReads;
	}
	++(weapon ? g_weaponLosses : g_armorLosses);
	uint32_t roll = 0;
	if (g_units->rollUnitRandom(context, event->owner, 2, &roll) != D2RL::Units::Result::Success) {
		++g_failedReads;
	} else if (roll == 0) {
		event->amount = 0;
		++(weapon ? g_weaponStopped : g_armorStopped);
		return;
	}
	D2RL::Items::ItemInfo info {.structSize = D2RL::Items::ItemInfoSize};
	if (!g_keepStacks || !StackRunsOut(context, *event, info)) {
		return;
	}
	event->amount = 0;
	Refill refill {.maximum = info.maximumDurability};
	(void)g_units->withNativeUnit(context, event->owner, ReadClient, &refill);
	if (g_units->withNativeUnit(context, event->item, WriteDurability, &refill) == D2RL::Units::Result::Success) {
		++g_stacksRefilled;
	} else {
		++g_failedReads;
	}
}

template <class Service>
auto Query(const D2RL::PluginContext* context, const Service*& service, bool (*has)(const Service*, uint32_t) noexcept,
           uint32_t fieldEnd) noexcept -> bool {
	if (context->QueryService(&service) != D2RL::ServiceQueryResult::Success || !has(service, fieldEnd)) {
		service = nullptr;
	}
	return service != nullptr;
}

auto BindNative() noexcept -> Native {
	using namespace d2r::sig;
	return {.fullStat = d2r::Engine<decltype(Native::fullStat)>(d2r::sig::UnitStat),
	        .setStat = d2r::Engine<decltype(Native::setStat)>(d2r::sig::SetUnitStat),
	        .client = d2r::Engine<decltype(Native::client)>(d2r::sig::PlayerClient),
	        .sendStat = d2r::Engine<decltype(Native::sendStat)>(d2r::sig::SendUnitStat)};
}

// Null when the listener is on, else why not.
auto Listen(const D2RL::PluginContext* context) noexcept -> const char* {
	const D2RL::ItemInteractionService* service = nullptr;
	if (!Query(context, service, D2RL::HasItemInteractionServiceField, D2RL::ItemInteractionServiceDurabilityLossFieldEnd)) {
		return "this loader has no durability loss listener";
	}
	const interactions::DurabilityLossListener listener {.structSize = interactions::DurabilityLossListenerSize,
	                                                     .callback = OnLoss};
	interactions::ListenerHandle handle {};
	return service->registerDurabilityLossListener(context, &listener, &handle) == interactions::Result::Success
	           ? nullptr
	           : "the loader refused the durability loss listener";
}

auto Counters(char* out, size_t size) noexcept -> void {
	std::snprintf(out, size,
	              "ammo wear: ammo and throws kept %u, weapon losses %u (stopped %u), "
	              "armor losses %u (stopped %u), throwing stacks refilled %u, failed reads %u",
	              g_quantityKept.load(), g_weaponLosses.load(), g_weaponStopped.load(), g_armorLosses.load(),
	              g_armorStopped.load(), g_stacksRefilled.load(), g_failedReads.load());
}

auto Install(const D2RL::PluginContext* context, pd2r::ItemReport& rule) noexcept -> void {
	const bool items = Query(context, g_items, D2RL::HasItemServiceField, D2RL::ItemServiceUnitReadsFieldEnd);
	const bool units = Query(context, g_units, D2RL::HasUnitServiceField, D2RL::UnitServiceWithNativeUnitFieldEnd);
	g_native = BindNative();
	g_halve = items && units;
	g_keepStacks = items && units && g_native.Ready();
	const char* off = Listen(context);
	if (off != nullptr) {
		g_halve = g_keepStacks = false;
		plog::Warn("ammo wear: off, %s: arrows, bolts and throwing weapons run out and items wear at D2R's rate", off);
	} else {
		plog::Info("ammo wear: listener on, unlimited ammo on, weapon and armor durability 1/2 %s, throwing quantity %s",
		           g_halve ? "on" : "off (no item or unit service)",
		           g_keepStacks ? "on" : "off (no item or unit service, or a stat call was not found)");
	}
	rule(off == nullptr, "unlimited ammo", " FAILED (no loss listener)");
	rule(g_halve, "weapon and armor durability 1/2", " FAILED (no loss listener or service)");
	rule(g_keepStacks, "throwing quantity", " FAILED (no loss listener, service or stat call)");
}

namespace {
const parts::CountersReg g_counters(21, Counters);
}

}  // namespace ammowear

static void InstallAmmoWear(const D2RL::PluginContext* context, pd2r::ItemReport& rule) noexcept {
	ammowear::Install(context, rule);
}
PD2R_ITEM_RULE(InstallAmmoWear, 10020)
