// A rejuvenation potion restores at most 2000 life and 2000 mana, as in PD2 (BRODIABLO/Diablo#2185).
//
// PD2 reroutes one call in the item spell of both potions (1.13c D2Game +0xae87c, D2Common #10551, which adds to the stat)
// to ProjectDiablo.dll 0x10384100: min(gain, 0x7d000). D2R's twin is 0x57f790, reached only from the use-item command.
// So the rule wraps client command 0x26 on the host, for local and TCP/IP players alike: it reads life and mana, lets the
// game use the potion, and takes back what a rejuvenation potion gave above the limit. All of it runs inside one command on
// the game thread, so no hit or regeneration falls between the two reads.
//
// The command names its target by unit type and id. The game's handler reads the type first (0x4f4837): 1 is the player's
// mercenary (id compared at 0x4f4da8), and for every other type the sender drinks. The id alone says nothing: a player and
// their mercenary can both be unit 1. The Almanac holds this plugin's one single registration of 0x26, so this rule uses a set.
#include "shared.h"

#include "log.h"
#include "rejuvenation_cap.h"

#include <D2RLPlugin/client_commands.h>
#include <D2RLPlugin/item.h>
#include <D2RLPlugin/network.h>
#include <D2RLPlugin/stats.h>
#include <D2RLPlugin/units.h>

#include <atomic>
#include <cstdio>
#include <cstring>
#include <string_view>

namespace rejuvenation {

// Client command 0x26: the target's id at +2 and its unit type at +6, the used item's id at +0xa.
inline constexpr uint32_t TargetIdAt = 2, TargetTypeAt = 6, ItemIdAt = 0xa, UseItemSize = 0x24;
inline constexpr uint32_t LifeStat = 6, ManaStat = 8;

constexpr auto IsPotion(uint32_t code) noexcept -> bool {
	return code == D2RL::Items::MakeItemCode("rvs") || code == D2RL::Items::MakeItemCode("rvl");
}

}  // namespace rejuvenation

namespace {

namespace net = D2RL::Network;
namespace stats = D2RL::Stats;
namespace units = D2RL::Units;
using D2RL::Lifecycle::UnitType;

const D2RL::ItemService* g_potionItems = nullptr;
const D2RL::UnitService* g_potionUnits = nullptr;
const D2RL::StatService* g_potionStats = nullptr;
std::atomic<bool> g_potionTrace {false};  // `rejuvenation-trace on`, a test aid, off at start

auto FindHandle(const D2RL::PluginContext* context, UnitType type, uint32_t id) noexcept -> D2RL::UnitHandle {
	const auto identity = units::Identity(type, id);
	D2RL::UnitHandle unit = D2RL::InvalidUnitHandle;
	return g_potionUnits->handleFromIdentity(context, &identity, &unit) == units::Result::Success ? unit : D2RL::InvalidUnitHandle;
}

// The mercenary the command names, else the sender. The handler refuses a wrong id, and then nobody gains anything.
auto Drinker(const D2RL::PluginContext* context, D2RL::PlayerHandle sender, UnitType type, uint32_t id) noexcept -> D2RL::UnitHandle {
	if (type == UnitType::Monster) {
		return FindHandle(context, UnitType::Monster, id);
	}
	D2RL::UnitHandle player = D2RL::InvalidUnitHandle;
	return sender != D2RL::InvalidPlayerHandle && g_potionUnits->handleFromPlayer(context, sender, &player) == units::Result::Success
	           ? player
	           : D2RL::InvalidUnitHandle;
}

auto ReadVitals(const D2RL::PluginContext* context, D2RL::UnitHandle unit, stats::StatVitals* vitals) noexcept -> bool {
	*vitals = {.structSize = stats::StatVitalsSize};
	return g_potionStats->readVitals(context, unit, vitals) == stats::Result::Success;
}

void TakeBack(const D2RL::PluginContext* context, D2RL::UnitHandle unit, uint32_t stat, int32_t before, int32_t after) noexcept {
	const int32_t excess = rejuvenation::Excess(before, after);
	if (excess > 0) {
		if (const auto r = g_potionStats->addStat(context, unit, stat, 0, -excess, nullptr); r != stats::Result::Success) {
			plog::Warn("rejuvenation-cap: stat %u keeps %d above the limit (result %u)", stat, excess, static_cast<uint32_t>(r));
		}
	}
}

auto OnUsePotion(const D2RL::PluginContext* context, const net::ClientCommandRequest* request, void*) noexcept -> net::ClientCommandOutcome {
	using namespace rejuvenation;
	constexpr auto Pass = net::ClientCommandOutcome::PassThrough;  // without callNext the game's handler runs unchanged
	if (request->bytes == nullptr || request->size != UseItemSize) {
		return Pass;
	}
	uint32_t targetId = 0, itemId = 0;
	std::memcpy(&targetId, request->bytes + TargetIdAt, sizeof targetId);
	std::memcpy(&itemId, request->bytes + ItemIdAt, sizeof itemId);
	D2RL::Items::ItemInfo item {.structSize = D2RL::Items::ItemInfoSize};
	const D2RL::UnitHandle potion = FindHandle(context, UnitType::Item, itemId);
	if (potion == D2RL::InvalidUnitHandle ||
	    g_potionItems->getItemInfoForUnit(context, potion, &item) != D2RL::Items::Result::Success || !IsPotion(item.code)) {
		return Pass;
	}
	const auto targetType = static_cast<UnitType>(request->bytes[TargetTypeAt]);
	const D2RL::UnitHandle unit = Drinker(context, request->player, targetType, targetId);
	stats::StatVitals before {}, given {}, after {};
	if (unit == D2RL::InvalidUnitHandle || !ReadVitals(context, unit, &before)) {
		return Pass;
	}
	if (request->callNext(request) == net::ClientCommandCallNextError) {
		return net::ClientCommandOutcome::Rejected;  // PassThrough would run the handler now, without the limit
	}
	if (ReadVitals(context, unit, &given)) {
		TakeBack(context, unit, LifeStat, before.life, given.life);
		TakeBack(context, unit, ManaStat, before.mana, given.mana);
		if (g_potionTrace.load(std::memory_order_relaxed) && ReadVitals(context, unit, &after)) {
			plog::Info("rejuvenation-cap: %.3s by %s %u, life %d -> %d -> %d of %d, mana %d -> %d -> %d of %d (1/256 points)",
			           reinterpret_cast<const char*>(&item.code), targetType == UnitType::Monster ? "mercenary" : "player", targetId,
			           before.life, given.life, after.life, after.maxLife, before.mana, given.mana, after.mana, after.maxMana);
		}
	}
	return Pass;  // the handler ran: its own result goes back
}

auto TracePotion(D2R::Game::Client*, const D2RL::ConsoleCommandContext* command, void*) noexcept -> D2RL::ConsoleCommandResult {
	if (command == nullptr || command->plugin == nullptr) {
		return D2RL::ConsoleCommandResult::Failed;
	}
	const std::string_view args = command->args != nullptr ? command->args : "";
	if (args != "on" && args != "off") {
		command->plugin->WriteConsoleMessage("rejuvenation-trace: usage `rejuvenation-trace on|off`");
		return D2RL::ConsoleCommandResult::Failed;
	}
	g_potionTrace.store(args == "on", std::memory_order_relaxed);
	command->plugin->WriteConsoleMessage(args == "on" ? "rejuvenation-trace: on" : "rejuvenation-trace: off");
	return D2RL::ConsoleCommandResult::Handled;
}

// Null when the limit is on, else what is missing.
auto WrapPotionUse(const D2RL::PluginContext* context) noexcept -> const char* {
	constexpr auto Ok = D2RL::ServiceQueryResult::Success;
	const D2RL::NetworkService* network = nullptr;
	if (context->QueryService(&g_potionItems) != Ok || !D2RL::HasItemServiceField(g_potionItems, D2RL::ItemServiceUnitReadsFieldEnd)) {
		return "no item service";
	}
	if (context->QueryService(&g_potionUnits) != Ok || !D2RL::HasUnitServiceField(g_potionUnits, D2RL::UnitServiceWithNativeUnitFieldEnd)) {
		return "no unit service";
	}
	if (context->QueryService(&g_potionStats) != Ok || !D2RL::HasStatServiceField(g_potionStats, D2RL::StatServiceAddStatFieldEnd)) {
		return "no stat service";
	}
	if (context->QueryService(&network) != Ok ||
	    !D2RL::HasNetworkServiceField(network, D2RL::NetworkServiceWrapClientCommandSetFieldEnd)) {
		return "no client command wrapper sets";
	}
	const net::ClientCommandWrapperSetRegistration wrap {
		.structSize = net::ClientCommandWrapperSetRegistrationSize,
		.opcodes = D2RL::ClientCommands::MakeOpcodeMask(D2RL::ClientCommands::UseItemOpcode),
		.callback = OnUsePotion};
	net::ClientCommandWrapperHandle handle = net::InvalidClientCommandWrapperHandle;
	return network->wrapClientCommandSet(context, &wrap, &handle) == net::Result::Success ? nullptr : "0x26 not wrapped";
}

}  // namespace

void InstallRejuvenationCap(const D2RL::PluginContext* context, pd2r::ItemReport& report) noexcept {
	const char* why = WrapPotionUse(context);
	plog::Info("rejuvenation-cap: pd2 2000 life and mana %s%s", why == nullptr ? "on" : "FAILED: ", why == nullptr ? "" : why);
	report(why == nullptr, "rejuvenation potion limit", " FAILED");
	if (!context->RegisterConsoleCommand("rejuvenation-trace", TracePotion,
	                                     "`rejuvenation-trace on|off` (dev) logs life and mana around each rejuvenation potion.")) {
		plog::Warn("rejuvenation-trace: the console command is not registered");
	}
}

PD2R_ITEM_RULE(InstallRejuvenationCap, 10040)
