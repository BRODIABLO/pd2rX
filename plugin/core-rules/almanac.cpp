// The Horadric Almanac (IR5, #240), in core-rules since #945. PD2's unlimited Tome of Identify (`rid`) identifies every
// unidentified item in the inventory and in the Cube at once, and leaves the stash, worn and belt items. PD2's skill 513
// handler (ProjectDiablo.dll 0x10383ea0) walks the player's inventory list the same way.
//
// A right click sends client command 0x26 (use an item). The host wraps it through NetworkService, for the local player and
// TCP/IP clients alike, and InventoryService and ItemService find and identify the items (BRODIABLO/Diablo#1575). The
// command of an Almanac stops here: D2R would run its item spell, entry 18 (item/books.cpp), whose use slot 14 belongs to
// the deciphered Scroll of Inifuss and sends the Cairn Stone order to the reader (#1538). A dead or uninterruptable player's
// command goes on to D2R, which refuses it before the spell.
#include "almanac.h"
#include "part_registry.h"

#include "log.h"
#include "pd2_engine.h"

#include <D2RLPlugin/network.h>
#include <D2RLPlugin/stats.h>
#include <D2RLPlugin/units.h>

#include <atomic>
#include <cstdio>
#include <cstring>
#include <vector>
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace {

using d2r::Game;
using d2r::Unit;
namespace items = D2RL::Items;
namespace inv = D2RL::Inventory;
namespace net = D2RL::Network;
namespace units = D2RL::Units;

constexpr uint32_t UninterruptableState = 54;  // states.txt; D2R refuses an item use while it is on
constexpr uint32_t MaxLines = 5;               // log lines per process and kind; the counters go on

const D2RL::InventoryService* g_inventory = nullptr;
const D2RL::ItemService* g_items = nullptr;
const D2RL::UnitService* g_units = nullptr;
const D2RL::StatService* g_stats = nullptr;
std::atomic<uint32_t> g_uses {0}, g_identified {0}, g_failed {0}, g_refused {0};

// The Holy Grail lives in core-events. D2RLoader sends no Identified notice for an item that a plugin edits, so each
// item is reported to it here (BRODIABLO/Diablo#1419). Without core-events nothing is reported.
class GrailReport {
public:
	GrailReport() noexcept {
		if (GetModuleHandleExW(0, L"core-events.dll", &events_) == 0) {
			events_ = nullptr;
			return;
		}
		const auto address = GetProcAddress(events_, "Pd2rXSeason14ItemIdentified");
		static_assert(sizeof notify_ == sizeof address);
		std::memcpy(&notify_, &address, sizeof notify_);
	}
	~GrailReport() {
		if (events_ != nullptr) {
			FreeLibrary(events_);
		}
	}
	GrailReport(const GrailReport&) = delete;
	auto operator=(const GrailReport&) -> GrailReport& = delete;

	void Identified(Game* game, Unit* player, Unit* item) const noexcept {
		if (notify_ != nullptr) {
			notify_(game, player, item);
		}
	}

private:
	HMODULE events_ = nullptr;  // held while the report is in use
	void (*notify_)(Game*, Unit*, Unit*) noexcept = nullptr;
};

struct Target {
	D2RL::ItemHandle item;
	D2RL::UnitHandle unit;
};

auto Collect(const D2RL::PluginContext*, const items::ItemInfo* item, void* user) noexcept -> inv::IterationAction {
	if (almanac::IsTarget(*item)) {
		static_cast<std::vector<Target>*>(user)->push_back({item->handle, item->unit});
	}
	return inv::IterationAction::Continue;
}

struct Report {
	const std::vector<Target>* identified;
	Unit* player;
	GrailReport grail;
};

void ReportItem(const D2RL::PluginContext*, D2RL::Native::Game* nativeGame, D2RL::Native::Unit* unit, void* user) noexcept {
	const auto& [identified, player, grail] = *static_cast<const Report*>(user);
	auto* game = reinterpret_cast<Game*>(nativeGame);
	auto* item = reinterpret_cast<Unit*>(unit);
	grail.Identified(game, player, item);
}

void ReportAll(const D2RL::PluginContext* context, D2RL::Native::Game*, D2RL::Native::Unit* player, void* user) noexcept {
	auto& report = *static_cast<Report*>(user);
	report.player = reinterpret_cast<Unit*>(player);
	for (const Target& target : *report.identified) {
		g_units->withNativeUnit(context, target.unit, ReportItem, &report);
	}
}

void IdentifyAll(const D2RL::PluginContext* context, D2RL::PlayerHandle player) noexcept {
	const uint32_t use = ++g_uses;
	std::vector<Target> targets, identified;
	const inv::ItemFilter filter {.structSize = inv::ItemFilterSize,
	                              .containerMask = items::ContainerBit(items::ItemContainer::Inventory) |
	                                               items::ContainerBit(items::ItemContainer::Cube)};
	const inv::Result listed = g_inventory->forEachInventoryItem(context, player, &filter, Collect, &targets);
	const items::ItemEdit edit {.structSize = items::ItemEditSize,
	                            .fields = items::EditFieldBit(items::EditField::Identified),
	                            .stateFlags = items::ItemStateIdentified};
	items::Result last = items::Result::Success;
	for (const Target& target : targets) {
		const items::Result result = g_items->editItem(context, player, target.item, &edit);
		if (result == items::Result::Success) {
			identified.push_back(target);
		} else {
			last = result;
		}
	}
	const auto failed = static_cast<uint32_t>(targets.size() - identified.size());
	g_identified += static_cast<uint32_t>(identified.size());
	g_failed += failed;
	if (!identified.empty()) {
		Report report {.identified = &identified, .player = nullptr, .grail = {}};
		g_units->withNativePlayer(context, player, ReportAll, &report);
	}
	if (use <= MaxLines) {
		plog::Info("almanac: identified %zu of %zu (list %u, last edit %u)", identified.size(), targets.size(),
		           static_cast<uint32_t>(listed), static_cast<uint32_t>(last));
	}
}

// D2R refuses the use of a dead or uninterruptable player itself.
auto CanUse(const D2RL::PluginContext* context, D2RL::UnitHandle player) noexcept -> bool {
	units::UnitInfo info {.structSize = units::UnitInfoSize};
	bool uninterruptable = true;
	return g_units->getUnitInfo(context, player, &info) == units::Result::Success && (info.flags & units::UnitDeadOrDying) == 0 &&
	       g_stats->hasState(context, player, UninterruptableState, &uninterruptable) == D2RL::Stats::Result::Success && !uninterruptable;
}

auto OnUseItem(const D2RL::PluginContext* context, const net::ClientCommandRequest* request, void*) noexcept -> net::ClientCommandOutcome {
	uint32_t id = 0;
	D2RL::UnitHandle unit = D2RL::InvalidUnitHandle, player = D2RL::InvalidUnitHandle;
	items::ItemInfo item {.structSize = items::ItemInfoSize};
	const bool use = almanac::UsedItemId(request->bytes, request->size, &id);
	const auto identity = units::Identity(D2RL::Lifecycle::UnitType::Item, id);
	// PassThrough without callNext runs D2R's handler
	if (!use ||
	    g_units->handleFromIdentity(context, &identity, &unit) != units::Result::Success ||
	    g_items->getItemInfoForUnit(context, unit, &item) != items::Result::Success || item.code != almanac::Code) {
		return net::ClientCommandOutcome::PassThrough;
	}
	if (request->player == D2RL::InvalidPlayerHandle ||
	    g_units->handleFromPlayer(context, request->player, &player) != units::Result::Success) {
		if (++g_refused <= MaxLines) {
			plog::Warn("almanac: use refused, the player of client %u is unknown", request->clientId);
		}
		return net::ClientCommandOutcome::Done;
	}
	if (!CanUse(context, player)) {
		return net::ClientCommandOutcome::PassThrough;
	}
	if (item.container != items::ItemContainer::Inventory || item.owner != player) {
		if (++g_refused <= MaxLines) {
			plog::Info("almanac: use refused, the Almanac sits in container %u", static_cast<uint32_t>(item.container));
		}
		return net::ClientCommandOutcome::Done;
	}
	IdentifyAll(context, request->player);
	return net::ClientCommandOutcome::Done;
}

// Null when the wrapper is on, else what is missing.
auto WrapUse(const D2RL::PluginContext* context) noexcept -> const char* {
	constexpr auto Ok = D2RL::ServiceQueryResult::Success;
	const D2RL::NetworkService* network = nullptr;
	if (context->QueryService(&g_inventory) != Ok || !D2RL::HasInventoryServiceField(g_inventory, D2RL::InventoryServiceRequiredSize)) {
		return "no inventory service";
	}
	if (context->QueryService(&g_items) != Ok || !D2RL::HasItemServiceField(g_items, D2RL::ItemServiceUnitReadsFieldEnd)) {
		return "no item service";
	}
	if (context->QueryService(&g_units) != Ok || !D2RL::HasUnitServiceField(g_units, D2RL::UnitServiceWithNativeUnitFieldEnd)) {
		return "no unit service";
	}
	if (context->QueryService(&g_stats) != Ok || !D2RL::HasStatServiceField(g_stats, D2RL::StatServiceHasStateFieldEnd)) {
		return "no stat service";
	}
	if (context->QueryService(&network) != Ok || !D2RL::HasNetworkServiceField(network, D2RL::NetworkServiceWrapClientCommandFieldEnd)) {
		return "no client command wrappers";
	}
	const net::ClientCommandWrapperRegistration wrap {
		.structSize = net::ClientCommandWrapperRegistrationSize, .opcode = D2RL::ClientCommands::UseItemOpcode, .callback = OnUseItem};
	net::ClientCommandWrapperHandle handle = net::InvalidClientCommandWrapperHandle;
	return network->wrapClientCommand(context, &wrap, &handle) == net::Result::Success ? nullptr : "0x26 not wrapped";
}

}  // namespace

auto InstallAlmanac(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> int {
	const char* missing = WrapUse(context);
	std::snprintf(report, reportSize, "almanac identify-all, client command 0x26%s%s", missing == nullptr ? "" : " FAILED: ",
	              missing == nullptr ? "" : missing);
	return missing == nullptr ? 1 : 0;
}

auto AlmanacCounters(char* out, size_t size) noexcept -> void {
	std::snprintf(out, size, "almanac uses %u, identified %u, failed %u, refused %u", g_uses.load(), g_identified.load(),
	              g_failed.load(), g_refused.load());
}

namespace {

parts::PartReg g_part(90, "almanac", parts::Counted<InstallAlmanac, 1>);
parts::CountersReg g_counters(90, AlmanacCounters);

}  // namespace
