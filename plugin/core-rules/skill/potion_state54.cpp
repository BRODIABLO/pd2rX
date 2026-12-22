// Potions work while the player is uninterruptable (state 54, set by D2Game's 0x48e820 from skill starts such as
// Whirlwind's srvst 38), as in PD2 (#3380).
//
// Use. 1.13c D2Game's client command gate (+0xcc550) refuses commands 0x20 (use item) and 0x26 (use belt item) from a
// player in state 54; PD2 NOPs that jne (+0xcc5ae) and lets its client's belt use through (D2Client +0x29a31 -> 0x102f3e70).
// D2RLoader 1.4.2 asks plugins instead: ItemInteractionService's item use listener runs exactly where state 54 blocks a use,
// on the client before the command is sent (its calls in D2R's use from the backpack, 0x161f7f, and from the belt, 0x229594)
// and on the host (its call in the use-item handler, 0x4f4140). Allow passes only the state check; the death, item and use
// checks still run, and a dead or dying player raises no event. No D2RCore code is matched (BRODIABLO/Diablo#1409).
// PD2's client still refuses a right click in the backpack in state 54 (+0x98cec); pd2rX allows it.
//
// Tint. PD2 also points the state-54 test of two 1.13c draws at 0x102f3ec0 (state 54 counts only with no life): the
// belt's red "blocked" box (+0x28fcf) and the equipped items' background (+0x957ac, the 11 body locations). D2R's belt
// draw (0x226340) and equipment-slot draw (0x2c9940) ask ItemBlocked (0x1c7360) instead; their calls (two and three, the
// second of each the controller highlight) are redirected, so a pending use stays red. No service covers a draw. It is a
// part of its own: when it cannot install, potions still work and the belt keeps D2R's red box.
#include "potion_state54.h"
#include "registry.h"
#include "../item_rules.h"

#include "log.h"
#include "pd2_engine.h"
#include "sig.h"

#include <D2RLPlugin/item.h>
#include <D2RLPlugin/item_interactions.h>

#include <atomic>
#include <cstdio>
#include <cstring>

namespace {

namespace II = D2RL::ItemInteractions;
using d2r::Unit;
using namespace pd2r::potion54;

constexpr auto ItemTypePotion = D2RL::Inventory::MakeItemTypeFourCC("poti");  // itemtypes.txt: healing, mana, rejuvenation, ...
constexpr uint32_t ItemIsOfTypeFieldEnd =
    static_cast<uint32_t>(offsetof(D2RL::ItemService, isItemOfType) + sizeof(D2RL::Items::IsItemOfTypeFn));

const D2RL::ItemService* g_items = nullptr;
std::atomic<uint32_t> g_logged {0};  // one bit per kind of line below: each is logged once a session, never per use
// The host's last allowed potion, until its use takes effect. Host game thread only.
D2RL::UnitHandle g_allowedItem = 0;
II::ItemUseSource g_allowedSource = II::ItemUseSource::Inventory;

auto FirstTime(uint32_t bit) noexcept -> bool {
	return (g_logged.fetch_or(1U << bit, std::memory_order_relaxed) & (1U << bit)) == 0;
}

auto SourceName(II::ItemUseSource source) noexcept -> const char* {
	return source == II::ItemUseSource::Belt ? "belt" : source == II::ItemUseSource::Inventory ? "inventory" : "cursor";
}

// Runs only when state 54 blocks a use, on the client and on the host: both must give the same answer.
void __cdecl OnItemUse(const D2RL::PluginContext* context, II::ItemUseEvent* event, void*) noexcept {
	bool potion = false;
	const auto read = g_items->isItemOfType(context, event->item, ItemTypePotion, &potion);
	const bool pass = read == D2RL::Items::Result::Success && UsePasses(event->source, potion);
	const bool host = event->side == II::ItemSide::Host;
	if (pass) {
		event->decision = II::ItemDecision::Allow;
		if (host) {
			g_allowedItem = event->item;
			g_allowedSource = event->source;
		}
	}
	const uint32_t source = static_cast<uint32_t>(event->source);
	if (source <= 2 && FirstTime(source * 4 + (host ? 2 : 0) + (pass ? 1 : 0))) {
		plog::Info("potion-state54: first %s use %s in state %d (%s): item %.4s, potion %d, read %u, state 54 %u", SourceName(event->source),
		           pass ? "allowed" : "left blocked", StateUninterruptable, host ? "host" : "client", reinterpret_cast<const char*>(&event->code),
		           potion ? 1 : 0, static_cast<uint32_t>(read), event->uninterruptable);
	}
}

// The outcome of an allowed use, once per source.
void __cdecl OnItemUsed(const D2RL::PluginContext*, const II::ItemChangeEvent* event, void*) noexcept {
	if (g_allowedItem == 0 || event->item != g_allowedItem) {
		return;
	}
	g_allowedItem = 0;
	if (FirstTime(12 + static_cast<uint32_t>(g_allowedSource))) {
		plog::Info("potion-state54: first %s potion used in state %d took effect (host): item %.4s", SourceName(g_allowedSource),
		           StateUninterruptable, reinterpret_cast<const char*>(&event->code));
	}
}

// Null when the listener is on, else why not.
auto ListenForUses(const D2RL::PluginContext* context) noexcept -> const char* {
	if (context->QueryService(&g_items) != D2RL::ServiceQueryResult::Success || !D2RL::HasItemServiceField(g_items, ItemIsOfTypeFieldEnd)) {
		return "no item type service";
	}
	const D2RL::ItemInteractionService* interactions = nullptr;
	if (context->QueryService(&interactions) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasItemInteractionServiceField(interactions, D2RL::ItemInteractionServiceItemUseFieldEnd)) {
		return "no item use service";
	}
	const II::ItemUseListener use {.structSize = II::ItemUseListenerSize, .callback = OnItemUse};
	II::ListenerHandle handle = II::InvalidHandle;
	if (interactions->registerItemUseListener(context, &use, &handle) != II::Result::Success) {
		return "item use listener refused";
	}
	const II::ItemChangeListener used {.structSize = II::ItemChangeListenerSize,
	                                   .callback = OnItemUsed,
	                                   .kindMask = 1U << static_cast<uint32_t>(II::ItemChangeKind::Used),
	                                   .sideMask = 1U << static_cast<uint32_t>(II::ItemSide::Host)};
	if (interactions->registerItemChangeListener(context, &used, &handle) != II::Result::Success) {
		plog::Warn("potion-state54: outcome line off, item change listener refused (potions still work)");
	}
	return nullptr;
}

// The client's ItemBlocked 0x1c7360: sub rsp,28h / mov edx,2 / call StateListWithFlags (+9) / test rax,rax / jnz /
// call LocalPlayerSlot / mov ecx,eax / call ClientPlayer / test rax,rax / jz / mov edx,36h
constexpr const char* BlockedPattern =
    "48 83 ec 28 ba 02 00 00 00 e8 ?? ?? ?? ?? 48 85 c0 75 29 e8 ?? ?? ?? ?? 8b c8 e8 ?? ?? ?? ?? 48 85 c0 74 11 ba 36 00 00 00";
constexpr int BlockedPendingCallAt = 9;

struct Site {
	const char* pattern;
	uint32_t callAt;
};
// The ItemBlocked calls of D2R's belt draw (0x22685d red box, 0x226a16 highlight) and equipment-slot draw (0x2c9af7
// background, 0x2c9b3b red box, 0x2c9e02 highlight)
constexpr Site DrawSites[] = {
    {"74 ?? 48 8b ce e8 ?? ?? ?? ?? 85 c0 74 ?? 48 8b ce e8 ?? ?? ?? ?? 85 c0 75 ?? 4d 85 ed 0f 85", 17},
    {"48 83 bf 60 05 00 00 00 48 8b d8 0f 86 ?? ?? ?? ?? 48 85 c0 0f 84 ?? ?? ?? ?? 48 8b c8 e8 ?? ?? ?? ?? 85 c0 0f 85", 29},
    {"48 89 5c 24 20 e8 ?? ?? ?? ?? 85 c0 74 ?? 48 8b ce e8 ?? ?? ?? ?? 85 c0 75 ?? 48 8b ce e8", 17},
    {"48 8b cf e8 ?? ?? ?? ?? 41 8b cf eb ?? 48 8b ce e8 ?? ?? ?? ?? 85 c0 75 ?? 48 8d 54 24 50 48 8b cf", 16},
    {"48 83 bf 60 05 00 00 00 0f 86 ?? ?? ?? ?? 48 8b 5c 24 60 48 85 db 0f 84 ?? ?? ?? ?? 48 8b cb e8 ?? ?? ?? ?? 85 c0 0f 85", 31},
};

using HasStateFn = int32_t (*)(Unit*, int32_t) noexcept;
using PendingFn = void* (*)(Unit*, uint32_t) noexcept;
PendingFn g_pending = nullptr;

auto DrawBlocked(Unit* item) noexcept -> int32_t {
	if (g_pending(item, 2) != nullptr) {
		return 1;
	}
	Unit* player = d2r::Engine<Unit* (*)(uint32_t) noexcept>(d2r::sig::ClientPlayer)(
	    d2r::Engine<uint32_t (*)() noexcept>(d2r::sig::LocalPlayerSlot)());
	if (player == nullptr) {
		return 0;
	}
	const bool uninterruptable = d2r::Engine<HasStateFn>(d2r::sig::UnitHasState)(player, StateUninterruptable) != 0;
	const int32_t life = d2r::Engine<int32_t (*)(Unit*, int32_t, int32_t) noexcept>(d2r::sig::UnitStat)(player, StatHitpoints, 0);
	return TintBlocked(false, uninterruptable, life) ? 1 : 0;
}

// Every draw site must be found and call ItemBlocked before any is redirected, so the tint never changes half way.
// Null when the redirects are on, else why not.
auto RedirectDrawTint(const D2RL::PluginContext* context) noexcept -> const char* {
	for (const auto* sig : {&d2r::sig::ClientPlayer, &d2r::sig::LocalPlayerSlot, &d2r::sig::UnitHasState, &d2r::sig::UnitStat}) {
		if (sig->state != sigscan::State::Ok) {
			return "a player or state function was not found";
		}
	}
	uint64_t blocked = 0;
	if (sigscan::ScanUnique(context->exeBase, BlockedPattern, 0, &blocked) != 1) {
		return "the item-blocked test was not found";
	}
	const uint64_t test = context->exeBase + blocked;
	int32_t rel = 0;
	for (const Site& site : DrawSites) {
		uint64_t at = 0;
		if (sigscan::ScanUnique(context->exeBase, site.pattern, 0, &at) != 1) {
			return "a draw was not found";
		}
		const uint64_t call = context->exeBase + at + site.callAt;
		std::memcpy(&rel, reinterpret_cast<const void*>(call + 1), sizeof(rel));
		if (*reinterpret_cast<const uint8_t*>(call) != 0xe8 || call + 5 + rel != test) {
			return "a draw calls another test";
		}
	}
	std::memcpy(&rel, reinterpret_cast<const void*>(test + BlockedPendingCallAt + 1), sizeof(rel));
	g_pending = reinterpret_cast<PendingFn>(test + BlockedPendingCallAt + 5 + rel);
	bool all = true;
	for (const Site& site : DrawSites) {
		uint64_t original = 0;
		all = RedirectCall(context, site.pattern, site.callAt, reinterpret_cast<uint64_t>(&DrawBlocked), &original) && all;
	}
	return all ? nullptr : "a draw patch was refused";
}

}  // namespace

// Two parts: the use rule, and the tint. The tint shows what the use rule does, so it never installs without it.
auto InstallPotionState54(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> int {
	const char* useOff = ListenForUses(context);
	const char* tintOff = useOff != nullptr ? "potion use is off" : RedirectDrawTint(context);
	char line[256];
	std::snprintf(line, sizeof(line), "potion-state54: belt and inventory potions %s%s%s, belt and equipment tint %s%s%s",
	              useOff == nullptr ? "on" : "FAILED (", useOff == nullptr ? "" : useOff, useOff == nullptr ? "" : ")",
	              tintOff == nullptr ? "on" : "FAILED (", tintOff == nullptr ? "" : tintOff, tintOff == nullptr ? "" : ")");
	plog::Info("%s", line);
	const size_t used = std::strlen(report);
	if (used < reportSize) {
		std::snprintf(report + used, reportSize - used, "; %s", line);
	}
	return (useOff == nullptr ? 1 : 0) + (tintOff == nullptr ? 1 : 0);
}

PD2R_RULE_N(InstallPotionState54, 630, 2)
