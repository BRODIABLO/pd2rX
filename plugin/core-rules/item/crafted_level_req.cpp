// Crafted level requirement (#1866, BRODIABLO/Diablo#1426). PD2 NOPs 1.13c D2Common's `add ebp,esi` (+0x26473): a crafted
// item (quality 8) needs only the highest requirement of its base and affixes, not that plus 10 + 3 per affix. An item
// holding a crafted one in a socket takes the filler's requirement without the bonus too.
//
// D2R's requirement is read only in PluginSDK 0.6.0, so nothing is changed in the game: the item requirement listener
// allows a check that fails on the level alone when the user meets PD2's level (the inventory tint follows), and the
// tooltip edit listener writes that level on the Required Level line, white instead of red when the player meets it, or
// removes the line below level 2 as D2R does. PD2's level is common/crafted_level_read.h's.
#include "shared.h"

#include "crafted_level_read.h"

#include <D2RLPlugin/item_interactions.h>
#include <D2RLPlugin/shared_events.h>

namespace {

namespace interactions = D2RL::ItemInteractions;
namespace shared = D2RL::SharedEvents;
namespace items = D2RL::Items;
using namespace pd2::craftedlevel::read;

std::atomic<bool> g_allowLogged {false}, g_shownLogged {false};

void __cdecl OnRequirement(const D2RL::PluginContext* context, interactions::ItemRequirementEvent* event, void*) noexcept {
	if (event == nullptr || event->failedMask != items::RequirementLevel || event->decision == interactions::ItemDecision::Deny) {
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
	if (*pd2 <= 1 && event->structSize >= offsetof(shared::ItemTooltipEditEvent, remove) + sizeof(uint32_t)) {
		event->remove = 1;  // D2R shows no line below level 2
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
	if (!Bind(context)) {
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
