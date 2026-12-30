// pd2rX (BRODIABLO/Diablo#1591): one SDK item effect listener for every event function core-rules replaces. The loader
// runs D2R's item and aura event functions from its own table, so a rule here needs no hook, call redirect or table
// write (item_effects.h).
#include "item_effects.h"

#include "log.h"

#include <iterator>

namespace item_effects {
namespace {

namespace combat = D2RL::Combat;

Rule g_rules[combat::LastItemEffectHandler + 1] {};
bool g_ran[combat::LastItemEffectHandler + 1] {};  // one log line per handler; server thread only
Rule g_filter = nullptr;
bool g_registered = false;

void __cdecl OnEffect(const D2RL::PluginContext*, combat::ItemEffectEvent* event, void*) noexcept {
	if (event->handler >= std::size(g_rules)) {
		return;
	}
	const Rule rule = g_rules[event->handler];
	if (rule == nullptr && g_filter == nullptr) {
		return;
	}
	const Call call {.game = reinterpret_cast<d2r::Game*>(event->game),
	                 .unit = reinterpret_cast<d2r::Unit*>(event->ownerUnit),
	                 .target = reinterpret_cast<d2r::Unit*>(event->targetUnit),
	                 .damage = const_cast<D2RL::Native::DamageData*>(event->damage),
	                 .handler = event->handler,
	                 .event = static_cast<int32_t>(event->eventType),
	                 .argument = event->argument,
	                 .arg1 = event->arg1,
	                 .arg2 = event->arg2,
	                 .targetId = event->target};
	if (g_filter != nullptr && g_filter(call)) {
		event->action = combat::ItemEffectAction::Skip;
		return;
	}
	if (rule != nullptr && rule(call)) {
		event->action = combat::ItemEffectAction::Skip;
		if (!g_ran[event->handler]) {
			g_ran[event->handler] = true;
			plog::Info("item effects: event function %u runs PD2's rule", event->handler);
		}
	}
}

auto Register(const D2RL::PluginContext* context) noexcept -> bool {
	if (g_registered) {
		return true;
	}
	const D2RL::CombatService* service = nullptr;
	const combat::ItemEffectListener listener {
		.structSize = combat::ItemEffectListenerSize, .handler = combat::AnyHandler, .callback = OnEffect};
	combat::ListenerHandle handle = combat::InvalidHandle;
	g_registered = context->QueryService(&service) == D2RL::ServiceQueryResult::Success &&
	               D2RL::HasCombatServiceField(service, D2RL::CombatServiceRequiredSize) &&
	               service->registerItemEffectListener(context, &listener, &handle) == combat::Result::Success;
	plog::Info("item effects: listener %s", g_registered ? "on" : "FAILED (combat service)");
	return g_registered;
}

}  // namespace

auto Add(const D2RL::PluginContext* context, uint32_t handler, Rule rule) noexcept -> bool {
	if (handler == 0 || handler >= std::size(g_rules) || g_rules[handler] != nullptr || !Register(context)) {
		return false;
	}
	g_rules[handler] = rule;
	return true;
}

auto SetFilter(const D2RL::PluginContext* context, Rule filter) noexcept -> bool {
	if (g_filter != nullptr || !Register(context)) {
		return false;
	}
	g_filter = filter;
	return true;
}

auto FirstLayer(d2r::Unit* unit, int32_t event, int32_t stat) noexcept -> int32_t {
	int32_t layer = -1;
	d2r::ForEachEventNode(unit, [&](uint8_t* node) noexcept {
		if (d2r::At<uint16_t>(node, d2r::rva::EventNodeEvent) != event ||
		    d2r::At<int32_t>(node, d2r::rva::EventNodeStat) != stat) {
			return true;
		}
		layer = d2r::At<uint16_t>(node, d2r::EventNodeLayer);
		return false;
	});
	return layer;
}

}  // namespace item_effects
