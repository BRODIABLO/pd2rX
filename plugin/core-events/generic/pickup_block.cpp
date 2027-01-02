// The one wrapper of client command 0x16 behind core-events' pickup rules (pickup_block.h). PluginSDK services only.
#include "pickup_block.h"

#include "beacon.h"  // PickupOpcode and PickupItemId: the command's parse

#include <D2RLPlugin/network.h>
#include <D2RLPlugin/units.h>

#include <iterator>

namespace {

namespace beacon = pd2rx::beacon;
namespace items = D2RL::Items;
namespace net = D2RL::Network;
namespace units = D2RL::Units;

const D2RL::ItemService* g_items = nullptr;
const D2RL::UnitService* g_units = nullptr;
PickupRefusal g_rules[4] {};
size_t g_ruleCount = 0;
bool g_wrapped = false;

auto Refused(const D2RL::PluginContext* context, const net::ClientCommandRequest* request) noexcept -> bool {
	uint32_t itemId = 0;
	D2RL::UnitHandle unit = D2RL::InvalidUnitHandle;
	items::ItemInfo item {.structSize = items::ItemInfoSize};
	if (!beacon::PickupItemId(request->bytes, request->size, &itemId)) {
		return false;
	}
	const auto identity = units::Identity(D2RL::Lifecycle::UnitType::Item, itemId);
	if (g_units->handleFromIdentity(context, &identity, &unit) != units::Result::Success ||
	    g_items->getItemInfoForUnit(context, unit, &item) != items::Result::Success) {
		return false;
	}
	for (size_t i = 0; i < g_ruleCount; ++i) {
		if (g_rules[i](context, request->player, item)) {
			return true;
		}
	}
	return false;
}

auto OnPickup(const D2RL::PluginContext* context, const net::ClientCommandRequest* request, void*) noexcept -> net::ClientCommandOutcome {
	if (request != nullptr && Refused(context, request)) {
		return net::ClientCommandOutcome::Done;
	}
	if (request != nullptr) {
		request->callNext(request);
	}
	return net::ClientCommandOutcome::PassThrough;
}

auto Wrap(const D2RL::PluginContext* context) noexcept -> const char* {
	if (context->QueryService(&g_items) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasItemServiceField(g_items, D2RL::ItemServiceUnitReadsFieldEnd) ||
	    context->QueryService(&g_units) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasUnitServiceField(g_units, D2RL::UnitServiceHandleFromIdentityFieldEnd)) {
		return "no item or unit service";
	}
	const D2RL::NetworkService* network = nullptr;
	if (context->QueryService(&network) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasNetworkServiceField(network, D2RL::NetworkServiceWrapClientCommandFieldEnd)) {
		return "no client command wrappers";
	}
	const net::ClientCommandWrapperRegistration wrap {
		.structSize = net::ClientCommandWrapperRegistrationSize, .opcode = beacon::PickupOpcode, .callback = OnPickup};
	net::ClientCommandWrapperHandle handle = net::InvalidClientCommandWrapperHandle;
	return network->wrapClientCommand(context, &wrap, &handle) == net::Result::Success ? nullptr : "0x16 not wrapped";
}

}  // namespace

auto AddPickupRefusal(const D2RL::PluginContext* context, PickupRefusal rule) noexcept -> const char* {
	if (g_ruleCount == std::size(g_rules)) {
		return "no room for another pickup rule";
	}
	if (!g_wrapped) {
		if (const char* off = Wrap(context)) {
			return off;
		}
		g_wrapped = true;
	}
	g_rules[g_ruleCount++] = rule;
	return nullptr;
}
