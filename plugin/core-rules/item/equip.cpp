// Skill while equipped, phasing and zero-charge skills (docs/research/items/ir7-equipped-items.md, #1992).
// Moved verbatim from item_rules.cpp (#2198).
#include "shared.h"

#include "host_game.h"

#include "phasing.h"

#include <D2RLPlugin/client_commands.h>
#include <D2RLPlugin/combat.h>
#include <D2RLPlugin/item_interactions.h>
#include <D2RLPlugin/lifecycle_events.h>
#include <D2RLPlugin/network.h>
#include <D2RLPlugin/skills.h>
#include <D2RLPlugin/units.h>

#include <utility>

namespace itemrules {

// --- Skill while equipped and phasing (docs/research/items/ir7-equipped-items.md) -------------------------------------
// PD2 copies D2's item aura for item_skillonequip (0x1036f640, 0x10345cc0): the skill runs as an item aura at the
// stat's level. D2R's stat callback has no case for stat 375, so core-rules hands it item_aura's case, and the aura's
// tick reads item_skillonequip where it reads item_aura.
// PD2's 0x1036f640 also puts the skill on the wearer's list, as 1.13c's item_nonclassskill case does: #10708 (no
// owner -1 entry) -> #10008 add, #10302 base level 0, the player's skill packet, #10056; at 0 #10302 removes it. D2R's
// item_nonclassskill case (0x4701e2) is that sequence, so stat 375 goes there too. Blade Shield's srvdo 54 (0x56f610)
// and Thunder Storm's srvdo 29 (0x554e3b) look the skill up on the list (0x33dd40) and do nothing without it (#3069).
constexpr int32_t StatItemAura = 151;
constexpr int32_t StatNonClassSkill = 97;  // item_nonclassskill
constexpr int32_t StatSkillOnEquip = 375;  // item_skillonequip, merged id (PD2 191)
constexpr int32_t SkillPhasing = 674;      // Phasing SelfAura, merged id (PD2 605): Spectral Plate
constexpr int32_t SkillCharge = 107, SkillMonCharge = 486, SkillArmageddonSelfAura = 662;  // merged (PD2 107, 415, 593)
// Path collision bits PD2's phasing (0x10380c50) clears and sets back: 0x1c09 <-> 0xc09 on a player, 0x3c01 <-> 0xc01
// on a monster (a mercenary)
constexpr uint32_t PhasingBitsPlayer = 0x1000, PhasingBitsMonster = 0x3000;
constexpr int32_t UnitPlayer = 0;

std::atomic<uint32_t> g_equipCallbacks {0};
std::atomic<uint32_t> g_equipTicks {0};
std::atomic<uint32_t> g_phasing {0};

// PD2's 0x10380c50: while Phasing SelfAura is equipped or Blaze is active, the unit's path leaves out the unit
// collision bits
// True when the mask changed.
auto SetPhasing(Unit* unit, bool on) noexcept -> bool {
	using namespace d2r::rva;
	uint8_t* path = At<uint8_t*>(unit, UnitPath);
	const int32_t type = At<int32_t>(unit, UnitType);
	if (path == nullptr || (type != UnitPlayer && type != UnitMonster)) {
		return false;
	}
	const uint32_t bits = type == UnitPlayer ? PhasingBitsPlayer : PhasingBitsMonster;
	const uint32_t mask = At<uint32_t>(path, PathCollisionMask);
	const uint32_t want = on ? mask & ~bits : mask | bits;
	if (want == mask) {
		return false;
	}
	d2r::Engine<void (*)(uint8_t*, uint32_t) noexcept>(d2r::sig::PathSetCollisionMask)(path, want);
	++g_phasing;
	return true;
}

// The key carries the game's id, not its pointer: a recount queued as a game ends can run after D2R freed it, and
// FindUnit on the kept pointer read freed memory on the next game's creation (#2257). The id finds the live game.
auto RecountKey(Game* game, Unit* unit) noexcept -> uintptr_t {
	using namespace d2r::rva;
	return static_cast<uintptr_t>(At<uint16_t>(game, GameIdField)) << 48 |
	       static_cast<uintptr_t>(At<uint16_t>(unit, UnitType)) << 32 | At<uint32_t>(unit, UnitIdField);
}

// The live game and unit a RecountKey names, or null (the game or the unit is gone)
auto KeyedUnit(uintptr_t key, Game** gameOut) noexcept -> Unit* {
	using namespace d2r::rva;
	Game* game = d2r::HostGameById(static_cast<uint16_t>(key >> 48)).game;
	if (game == nullptr) {
		return nullptr;  // the game is gone: its units with it
	}
	*gameOut = game;
	return d2r::Engine<Unit* (*)(Game*, int32_t, uint32_t) noexcept>(d2r::sig::FindUnit)(
		game, static_cast<int32_t>(static_cast<uint16_t>(key >> 32)), static_cast<uint32_t>(key));
}

void RecountEthereal(const D2RL::PluginContext*, void* user) noexcept {
	Game* game = nullptr;
	if (Unit* unit = KeyedUnit(reinterpret_cast<uintptr_t>(user), &game); unit != nullptr) {
		RefreshOpBase(unit, StatEquippedEth);
	}
}

// Blaze's phasing (PD2 Season 14) lives in skill/blaze_phasing.cpp; it shares these through phasing.h
auto HasState(Unit* unit, int32_t state) noexcept -> bool {
	return d2r::Engine<int32_t (*)(Unit*, int32_t) noexcept>(d2r::sig::UnitHasState)(unit, state) != 0;
}

// --- Zero-charge skills stay on the skill list (#1992) -------------------------------------------------------------
// 1.13c's item stat handler (D2Game +0xd9470, stat 204 item_charged_skill) removes a charged skill when its charges
// reach 0 or the item is not the unit's (D2Common #10029, last argument 1), else adds it with its charges (last
// argument 0). PD2 NOPs the 0-charge test's jle (+0xd9a41; D2Client's twin at +0x18d51), so 0 charges take the add path
// (through ProjectDiablo.dll 0x1036f940, which only forces that argument to 0): the skill keeps its place and hotkey.
// D2R has the same case 204 in the server's stat callback (93847: 0x46fdd0, `test al,al; jz` at 0x470850) and in the
// client's (0xfd1c0, at 0xfd424), each before the owner check and the add/remove call (0x33a000), but D2RCore
// replaces both entries (`jmp [rip+x]`), so their bodies never run. No SDK service covers the skill list: both callbacks
// are wrapped (WrapStatCallback), and a 0-charge stat 204 of the unit's own item takes the add path with 0 charges
// there, as in PD2. With the add path D2R never flags the skill 0x10,
// so its after-cast removal (0x43b1d8) skips it too. A cast at 0 charges is refused by the charge use (0x4368a0:
// charges < 1 returns 0), as in PD2.
// The server callback's add/remove call (0x4708f8, to 0x33a000): (unit, item id, skill, level, charges, remove)
constexpr const char* ItemSkillCall = "44 89 74 24 28 48 8b cf 44 89 7c 24 20 e8 ?? ?? ?? ?? e9";
constexpr uint32_t ItemSkillCallAt = 13;
// The server callback's 0-charge test and owner check (0x470845): the second call (0x2f8120) is (unit, 0) -> the unit
// whose stats hold this unit's (null once an item is taken off)
constexpr const char* StatOwnerCall =
    "e8 ?? ?? ?? ?? 44 0f b6 f8 84 c0 74 0f 33 d2 48 8b ce e8 ?? ?? ?? ?? 48 3b c7 74";
constexpr uint32_t StatOwnerCallAt = 18;
// Where the client's stat callback (0xfd1c0) is registered (0xfede6): `lea r8,[rip+disp]` hands out its address. Scanned there,
// not at its entry, which D2RLoader and another plugin's hook change.
constexpr const char* ClientStatCallbackRegistration = "45 33 c9 4c 8d 05 ?? ?? ?? ?? 33 d2 48 8b ce e8";
constexpr uint32_t ClientStatCallbackDispAt = 6;  // the lea's disp32; the next instruction starts at +10
using ItemSkillFn = void* (*)(Unit*, uint32_t, int32_t, int32_t, int32_t, int32_t) noexcept;
ItemSkillFn g_itemSkill = nullptr;
Unit* (*g_statOwner)(Unit*, void*) noexcept = nullptr;
uint64_t g_clientStatCallback = 0;  // its RVA, 0 until FindZeroChargeSkills finds all three

// True when it kept the skill: 0 charges on the unit's own item, which D2R would remove
auto KeepZeroChargeSkill(Unit* unit, Unit* item, uint32_t layer) noexcept -> bool {
	using namespace d2r::rva;
	if (g_itemSkill == nullptr || unit == nullptr || item == nullptr ||
	    (StatOf(item, StatChargedSkill, static_cast<int32_t>(layer)) & 0xff) != 0 ||
	    g_statOwner(item, nullptr) != unit) {
		return false;
	}
	const uint32_t dataFlag = d2r::Engine<uint8_t (*)(Unit*) noexcept>(d2r::sig::UnitDataFlag)(unit);
	if (DataTables(dataFlag) == nullptr) {
		return false;
	}
	const int32_t skill = static_cast<int32_t>(layer >> LayerShift(dataFlag));
	const int32_t level = static_cast<int32_t>(layer & LayerMask(dataFlag));
	g_itemSkill(unit, At<uint32_t>(item, UnitIdField), skill, level, 0, 0);
	return true;
}

// D2RCore 1.4.2 plans an SDK pickup (ItemService::pickUpGroundItem) without the stat callback: its own case 204 reads the
// charges (+0x67ee97) and at 0 takes the remove path (+0x67f010 to +0x67f4c4), so the skill leaves the server's list until a
// charge comes back (BRODIABLO/Diablo#1828). D2RCore.dll must not be changed; the finished pickup puts the skills back.
constexpr int32_t WornFirst = 1, WornLast = 10;  // body locations; 11 and 12 hold the swapped weapons
const D2RL::UnitService* g_equipUnits = nullptr;

// The plan's remove path also takes the skill off the server's hand (Attack, row 0, replaces it) while the client still shows
// it selected, so it would not cast once a charge is back. The SDK's selection notice names the skill and its item before the
// change. It is kept here per player and hand, on the host, only from the pickup to the next game update: a hand the game
// emptied at another time, or another plugin emptied, stays as it is (BRODIABLO/Diablo#1942). The memory also ends when the
// player selects a skill, the item is put on or taken off, or the player leaves.
struct HeldSkill {
	uint32_t skill;
	D2RL::UnitHandle item;  // 0: nothing remembered
};
struct HeldSkills {
	D2RL::UnitHandle player;  // 0: a free row
	HeldSkill hands[2];       // by Combat::SkillHand
	bool pickedUp;            // a finished pickup listed a 0-charge skill again
};
HeldSkills g_held[8] {};  // D2R hosts eight players
const D2RL::CombatService* g_equipCombat = nullptr;
const D2RL::SkillService* g_equipSkills = nullptr;

auto HeldBy(D2RL::UnitHandle player) noexcept -> HeldSkills* {
	for (HeldSkills& held : g_held) {
		if (held.player == player) {
			return &held;
		}
	}
	return nullptr;
}

auto EmptyHand(const D2RL::Skills::ActiveSkill& hand) noexcept -> bool {
	return hand.ownerItem == D2RL::InvalidUnitHandle && (hand.skillId == 0 || hand.skillId == D2RL::Skills::NoSkill);
}

void __cdecl SelectAgain(const D2RL::PluginContext* context, void* user) noexcept;

// The player's row until the next game update, where SelectAgain ends it. Null when that update cannot be asked for.
auto HoldUntilUpdate(const D2RL::PluginContext* context, D2RL::UnitHandle player) noexcept -> HeldSkills* {
	if (HeldSkills* held = HeldBy(player); held != nullptr) {
		return held;
	}
	HeldSkills* held = HeldBy(D2RL::InvalidUnitHandle);
	void* user = reinterpret_cast<void*>(static_cast<uintptr_t>(player));
	if (held == nullptr || g_threads == nullptr || g_threads->runOnGameThread(context, SelectAgain, user) != D2RL::Threads::Result::Success) {
		return nullptr;
	}
	held->player = player;
	return held;
}

void __cdecl OnActiveSkill(const D2RL::PluginContext* context, const D2RL::Combat::ActiveSkillEvent* event, void*) noexcept {
	const size_t hand = static_cast<size_t>(event->hand);
	if ((event->flags & D2RL::Combat::SkillEventClient) != 0 || event->unit == D2RL::InvalidUnitHandle || hand > 1) {
		return;
	}
	// The plan's clear has this reason. Any other change is the selection to respect.
	const bool cleared = event->reason == D2RL::Combat::ActiveSkillReason::ItemRemoved && EmptyHand(event->after) &&
	                     event->before.ownerItem != D2RL::InvalidUnitHandle;
	if (HeldSkills* held = cleared ? HoldUntilUpdate(context, event->unit) : HeldBy(event->unit); held != nullptr) {
		held->hands[hand] = cleared ? HeldSkill {event->before.skillId, event->before.ownerItem} : HeldSkill {};
	}
}

// Attack chosen on a hand that already holds it is no change, so no selection notice tells of it: the client's command does. The
// SDK does not describe that command's bytes, so a choice ends the memory of both hands.
void __cdecl OnSelectCommand(const D2RL::PluginContext* context, const D2RL::Network::ClientCommandEvent* event, void*) noexcept {
	D2RL::UnitHandle player = D2RL::InvalidUnitHandle;
	if (!D2RL::Network::HasClientCommandFlag(event->flags, D2RL::Network::ClientCommandFlags::Handled) || g_equipUnits == nullptr ||
	    g_equipUnits->handleFromPlayer(context, event->player, &player) != D2RL::Units::Result::Success ||
	    player == D2RL::InvalidUnitHandle) {
		return;
	}
	if (HeldSkills* held = HeldBy(player); held != nullptr) {
		held->hands[0] = held->hands[1] = {};
	}
}

void __cdecl OnPlayerLeaving(const D2RL::PluginContext*, const D2RL::Lifecycle::HostPlayerEvent* event, void*) noexcept {
	if (HeldSkills* held = event->unit != 0 ? HeldBy(event->unit) : nullptr; held != nullptr) {
		*held = {};
	}
}

// At the next game update: D2RLoader 1.4.2 reports the emptied hand after the pickup. A hand still empty gets its skill back, if the
// player has it from that item. The client is told.
void __cdecl SelectAgain(const D2RL::PluginContext* context, void* user) noexcept {
	const auto player = static_cast<D2RL::UnitHandle>(reinterpret_cast<uintptr_t>(user));
	HeldSkills* row = HeldBy(player);
	if (row == nullptr) {
		return;
	}
	const HeldSkills held = std::exchange(*row, {});
	D2RL::Skills::ActiveSkills active {.structSize = D2RL::Skills::ActiveSkillsSize};
	if (!held.pickedUp || g_equipSkills->getActiveSkills(context, player, &active) != D2RL::Units::Result::Success) {
		return;
	}
	for (size_t hand = 0; hand < 2; ++hand) {
		const HeldSkill& want = held.hands[hand];
		if (want.item == D2RL::InvalidUnitHandle || !EmptyHand(hand == 0 ? active.left : active.right)) {
			continue;
		}
		const auto result = g_equipCombat->setActiveSkill(context, player, static_cast<D2RL::Combat::SkillHand>(hand), want.skill, want.item);
		// NotFound: the item or its skill has gone since the pickup
		if (result != D2RL::Combat::Result::Success && result != D2RL::Combat::Result::NotFound) {
			plog::Error("charges: skill %u not selected again after a pickup (result %u)", want.skill, static_cast<unsigned>(result));
		}
	}
}

void __cdecl KeepAfterPickup(const D2RL::PluginContext*, D2RL::Native::Game*, D2RL::Native::Unit* native, void* data) noexcept {
	bool& kept = *static_cast<bool*>(data);
	Unit* unit = reinterpret_cast<Unit*>(native);
	void* inventory = d2r::Engine<void* (*)(Unit*, const char*, int32_t) noexcept>(d2r::sig::UnitInventory)(unit, __FILE__, __LINE__);
	for (int32_t loc = WornFirst; inventory != nullptr && loc <= WornLast; ++loc) {
		Unit* item = d2r::Engine<Unit* (*)(void*, int32_t) noexcept>(d2r::sig::InventoryBodyItem)(inventory, loc);
		if (item == nullptr) {
			continue;
		}
		using Entry = pd2::mapstack::Entry;  // 16 bytes under D2RCore (map_stack.h)
		Entry entries[64] {};
		const int32_t count = d2r::Engine<int32_t (*)(Unit*, uint32_t, Entry*, int32_t) noexcept>(d2r::sig::UnitStatEntries)(
			item, StatChargedSkill, entries, 64);
		for (int32_t i = 0; i < count && i < 64; ++i) {
			kept |= KeepZeroChargeSkill(unit, item, static_cast<uint32_t>(entries[i].layer));
		}
	}
}

void __cdecl OnItemChange(const D2RL::PluginContext* context, const D2RL::ItemInteractions::ItemChangeEvent* event, void*) noexcept {
	if (event->kind != D2RL::ItemInteractions::ItemChangeKind::PickedUp) {  // put on or taken off: its selection is over
		for (HeldSkills& held : g_held) {
			for (HeldSkill& hand : held.hands) {
				if (hand.item == event->item) {
					hand = {};
				}
			}
		}
		return;
	}
	if (g_itemSkill == nullptr || event->player == D2RL::InvalidUnitHandle) {
		return;
	}
	bool kept = false;
	(void)g_equipUnits->withNativeUnit(context, event->player, KeepAfterPickup, &kept);
	if (kept && g_equipSkills != nullptr && g_equipCombat != nullptr) {
		if (HeldSkills* held = HoldUntilUpdate(context, event->player); held != nullptr) {
			held->pickedUp = true;
		} else {
			plog::Error("charges: no game update after a pickup, a skill it took off a hand stays off");
		}
	}
}

auto ListenForPickups(const D2RL::PluginContext* context) noexcept -> bool {
	namespace II = D2RL::ItemInteractions;
	const D2RL::ItemInteractionService* interactions = nullptr;
	if (context->QueryService(&g_equipUnits) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasUnitServiceField(g_equipUnits, D2RL::UnitServiceWithNativeUnitFieldEnd) ||
	    !D2RL::HasUnitServiceField(g_equipUnits, D2RL::UnitServiceHandleFromPlayerFieldEnd) ||
	    context->QueryService(&interactions) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasItemInteractionServiceField(interactions, D2RL::ItemInteractionServiceItemChangeFieldEnd)) {
		return false;
	}
	const II::ItemChangeListener listener {.structSize = II::ItemChangeListenerSize,
	                                       .callback = OnItemChange,
	                                       .kindMask = 1U << static_cast<uint32_t>(II::ItemChangeKind::PickedUp) |
	                                                   1U << static_cast<uint32_t>(II::ItemChangeKind::Equipped) |
	                                                   1U << static_cast<uint32_t>(II::ItemChangeKind::Unequipped),
	                                       .sideMask = 1U << static_cast<uint32_t>(II::ItemSide::Host)};
	II::ListenerHandle handle = II::InvalidHandle;
	return interactions->registerItemChangeListener(context, &listener, &handle) == II::Result::Success;
}

// All or nothing: without the leave notice a memory could outlive its player, without the select command it could undo a choice
auto ListenForSelections(const D2RL::PluginContext* context) noexcept -> bool {
	namespace LE = D2RL::Lifecycle;
	const D2RL::LifecycleService* lifecycle = nullptr;
	const D2RL::NetworkService* network = nullptr;
	if (context->QueryService(&g_equipCombat) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasCombatServiceField(g_equipCombat, D2RL::CombatServiceSetActiveSkillFieldEnd) ||
	    context->QueryService(&g_equipSkills) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasSkillServiceField(g_equipSkills, D2RL::SkillServiceGetActiveSkillsFieldEnd) ||
	    context->QueryService(&lifecycle) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasLifecycleServiceField(lifecycle, D2RL::LifecycleServiceRegisterHostPlayerListenerFieldEnd) ||
	    context->QueryService(&network) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasNetworkServiceField(network, D2RL::NetworkServiceObserveClientCommandsFieldEnd)) {
		return false;
	}
	const LE::HostPlayerListener leaving {.structSize = LE::HostPlayerListenerSize,
	                                      .events = LE::HostEventBit(LE::HostEventKind::PlayerLeaving),
	                                      .callback = OnPlayerLeaving};
	const D2RL::Combat::ActiveSkillListener selected {.structSize = D2RL::Combat::ActiveSkillListenerSize, .callback = OnActiveSkill};
	const D2RL::Network::ClientCommandObserverRegistration commands {
		.structSize = D2RL::Network::ClientCommandObserverRegistrationSize,
		.opcodes = D2RL::ClientCommands::MakeOpcodeMask(D2RL::ClientCommands::SetSkillOpcode),
		.callback = OnSelectCommand};
	LE::ListenerHandle leavingHandle {};
	D2RL::Network::ClientCommandObserverHandle commandHandle {};
	D2RL::Combat::ListenerHandle selectedHandle {};
	return lifecycle->registerHostPlayerListener(context, &leaving, &leavingHandle) == LE::Result::Success &&
	       network->observeClientCommands(context, &commands, &commandHandle) == D2RL::Network::Result::Success &&
	       g_equipCombat->registerActiveSkillListener(context, &selected, &selectedHandle) == D2RL::Combat::Result::Success;
}

using StatCallbackFn = uint64_t (*)(Game* game, Unit* unit, Unit* item, uint64_t statLayer, int32_t oldValue,
                                    int32_t newValue) noexcept;
using ClientStatCallbackFn = uint64_t (*)(void*, Unit*, Unit*, uint64_t, int32_t, int32_t) noexcept;
// The next layer of each wrapped callback: another plugin's, or D2RLoader's own
StatCallbackFn g_statCallbackNext = nullptr;
ClientStatCallbackFn g_clientStatCallbackNext = nullptr;

auto ClientStatCallback(void* a1, Unit* unit, Unit* item, uint64_t statLayer, int32_t oldValue, int32_t newValue) noexcept
	-> uint64_t {
	if (statLayer >> 32 == StatChargedSkill && KeepZeroChargeSkill(unit, item, static_cast<uint32_t>(statLayer))) {
		return 0;
	}
	return g_clientStatCallbackNext(a1, unit, item, statLayer, oldValue, newValue);
}

// Every unit's stat callback (0x46fdd0, see WrapStatCallback): item_skillonequip goes to D2R's as item_aura, same layer. The
// stat id is r9's high dword, the layer its low one (seen in game: 375/624 arrives as 0x17700000270)
auto EquipStatCallback(Game* game, Unit* unit, Unit* item, uint64_t statLayer, int32_t oldValue, int32_t newValue) noexcept
	-> uint64_t {
	const auto original = g_statCallbackNext;
	const uint64_t stat = statLayer >> 32;
	if (unit != nullptr && stat == StatDurability) {  // fCallback only for the op bases: D2R has no case
		// Counted at the next game update: while the callback runs, an item being taken off still sits in its slot
		if (game == nullptr || g_threads == nullptr || d2r::sig::GameKey.state != sigscan::State::Ok ||
		    d2r::sig::GameById.state != sigscan::State::Ok ||
		    g_threads->runOnGameThread(g_context, RecountEthereal, reinterpret_cast<void*>(RecountKey(game, unit))) !=
		        D2RL::Threads::Result::Success) {
			RefreshOpBase(unit, StatEquippedEth);
		}
		return 0;
	}
	if (unit != nullptr && stat == StatLife) {
		RefreshOpBase(unit, StatMissingHp);
		return 0;
	}
	if (stat == StatChargedSkill && KeepZeroChargeSkill(unit, item, static_cast<uint32_t>(statLayer))) {
		return 0;
	}
	if (stat != static_cast<uint64_t>(StatSkillOnEquip)) {
		const uint64_t result = original(game, unit, item, statLayer, oldValue, newValue);
		if (unit != nullptr && stat == StatMaxLife) {
			RefreshOpBase(unit, StatMissingHp);
		}
		return result;
	}
	const uint32_t layer = static_cast<uint32_t>(statLayer);
	// The skill list first, then the aura, as PD2's order on equip
	original(game, unit, item, (static_cast<uint64_t>(StatNonClassSkill) << 32) | layer, oldValue, newValue);
	const uint64_t result = original(game, unit, item, (static_cast<uint64_t>(StatItemAura) << 32) | layer, oldValue,
	                                 newValue);
	if (unit != nullptr) {
		if (layer == static_cast<uint32_t>(SkillPhasing)) {
			// item_aura's case starts the aura at newValue (0x4705f6); taking the item off leaves Blaze's phasing
			SetPhasing(unit, pd2::phasing::Wanted(HasState(unit, pd2::phasing::StateBlaze), newValue > 0));
		}
		const uint32_t n = ++g_equipCallbacks;
	}
	return result;
}

// Both or neither: one side alone would keep the skill on one list and drop it from the other
auto FindZeroChargeSkills(const D2RL::PluginContext* context) noexcept -> bool {
	uint64_t call = 0;
	uint64_t owner = 0;
	uint64_t registration = 0;
	if (sigscan::ScanUnique(context->exeBase, ItemSkillCall, ItemSkillCallAt, &call) != 1 ||
	    sigscan::ScanUnique(context->exeBase, StatOwnerCall, StatOwnerCallAt, &owner) != 1 ||
	    sigscan::ScanUnique(context->exeBase, ClientStatCallbackRegistration, 0, &registration) != 1) {
		return false;
	}
	const uint64_t client =
		registration + 10 + *reinterpret_cast<const int32_t*>(context->exeBase + registration + ClientStatCallbackDispAt);
	const auto target = [&](uint64_t rva) -> uint64_t {
		const uint64_t site = context->exeBase + rva;
		return *reinterpret_cast<const uint8_t*>(site) == 0xe8 ? site + 5 + *reinterpret_cast<const int32_t*>(site + 1) : 0;
	};
	const uint64_t skillFn = target(call);
	const uint64_t ownerFn = target(owner);
	if (skillFn == 0 || ownerFn == 0) {
		return false;
	}
	g_itemSkill = reinterpret_cast<ItemSkillFn>(skillFn);
	g_statOwner = reinterpret_cast<Unit* (*)(Unit*, void*) noexcept>(ownerFn);
	g_clientStatCallback = client;
	return true;
}

// Runs `wrapper` in place of a stat callback; `next` gets the layer it continues to. The SDK's function wrap, because D2RLoader
// replaced both functions, and because the address a unit's stat list keeps must stay the game's own: D2RCore 1.4.2 (0x67e1d0)
// refuses any other while it plans an automatic pickup, and ItemService::pickUpGroundItem then returned Unavailable for each
// item that needs a new place (BRODIABLO/Diablo#1828). Never hand out another callback at StatCallbackInit (0x2f65d0).
constexpr uint32_t StatCallbackRevision = 1;  // the replacement in D2RLoader 1.4.2 this rule was read against, client and server
template <typename Fn>
auto WrapStatCallback(const D2RL::PluginContext* context, const char* name, uint64_t rva, Fn wrapper, Fn* next) noexcept -> bool {
	namespace mut = D2RL::Mutations;
	const D2RL::MutationService* mutations = nullptr;
	if (context->QueryService(&mutations) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasMutationServiceField(mutations, D2RL::MutationServiceRevertTransactionFieldEnd)) {
		plog::Error("%s: not wrapped (no function wrap service)", name);
		return false;
	}
	const mut::FunctionWrapRequest request {.structSize = mut::FunctionWrapRequestSize,
	                                        .functionRva = rva,
	                                        .expectedRevision = StatCallbackRevision,
	                                        .wrapper = reinterpret_cast<void*>(wrapper)};
	mut::TransactionHandle transaction = 0;
	mut::OperationHandle operation = 0;
	mut::CommitResult commit {.structSize = mut::CommitResultSize};
	mut::Result result = mutations->beginTransaction(context, &transaction);
	if (result == mut::Result::Success) {
		result = mutations->stageFunctionWrap(context, transaction, &request, &operation);
		if (result == mut::Result::Success) {
			result = mutations->commit(context, transaction, &commit);
		}
		if (result != mut::Result::Success) {
			mutations->cancelTransaction(context, transaction);
		}
	}
	if (result != mut::Result::Success) {
		plog::Error("%s: not wrapped (result %u, reason %u)", name, static_cast<unsigned>(result),
		            static_cast<unsigned>(commit.failureReason));
		return false;
	}
	void* layer = nullptr;
	if (mutations->getFunctionWrapNext(context, transaction, operation, &layer) != mut::Result::Success || layer == nullptr) {
		mutations->revertTransaction(context, transaction);
		plog::Error("%s: not wrapped (no next layer)", name);
		return false;
	}
	*next = reinterpret_cast<Fn>(layer);
	return true;
}

ItemAuraTickFn g_itemAuraTickOriginal = nullptr;

// D2R's item aura tick (0x437230) at item_skillonequip's level, as PD2's 0x10345cc0 runs it; item_aura's own ticks
// and an aura whose stat is gone (the event is removed) stay D2R's.
// A hook, not CombatService::startAura (PluginSDK 0.6.0): with Skyfall worn, startAura pulsed Thunder Storm SelfAura but the
// wearer never got the thunderstorm state, which this tick gives (BRODIABLO/Diablo#1594).
auto EquipAuraTick(Game* game, Unit* unit, int32_t key, int32_t skill, int32_t stateKey) noexcept -> void {
	using namespace d2r::rva;
	if (game == nullptr || unit == nullptr || skill < 0 || StatOf(unit, StatItemAura, skill) > 0) {
		g_itemAuraTickOriginal(game, unit, key, skill, stateKey);
		return;
	}
	const int32_t level = StatOf(unit, StatSkillOnEquip, skill);
	const uint32_t dataFlag = d2r::DataFlag(game);
	const uint8_t* record = d2r::api.getSkillRecord(dataFlag, skill);
	const uint8_t* tables = DataTables(dataFlag);
	const int16_t state = record != nullptr ? At<int16_t>(record, SkAuraState) : -1;
	if (level <= 0 || state < 0 || tables == nullptr || static_cast<uint64_t>(state) >= At<uint64_t>(tables, TablesStateCount) ||
	    d2r::Engine<int32_t (*)(Unit*) noexcept>(d2r::sig::UnitDead)(unit) != 0) {
		g_itemAuraTickOriginal(game, unit, key, skill, stateKey);  // finds no item_aura level: removes the event
		if (skill == SkillPhasing) {
			SetPhasing(unit, pd2::phasing::Wanted(HasState(unit, pd2::phasing::StateBlaze), level > 0));
		}
		return;
	}
	const auto stateKeyOf = d2r::Engine<int32_t (*)(Unit*) noexcept>(d2r::sig::UnitStateKey);
	// By signature, never rva::SetUnitStateKey: that is a loader thunk in .maho, whose layout differs per loader build (the fixed
	// 93847 RVA held data on loader 1.4.0 and faulted, #3069); the signature follows D2R's own call to it
	const auto setStateKey = d2r::Engine<void (*)(Unit*, int32_t) noexcept>(d2r::sig::SetUnitStateKey);
	const auto setFlag = d2r::Engine<void (*)(Unit*, uint32_t, int32_t) noexcept>(d2r::sig::SetUnitFlag);
	const int32_t savedKey = stateKeyOf(unit);
	setStateKey(unit, stateKey);
	// PD2's 0x10345cc0 casts nothing while the unit charges, and Armageddon SelfAura only while it stands, walks or
	// runs (modes 1, 2, 3 and town 5, 6)
	const void* currentSkill = d2r::Engine<void* (*)(Unit*) noexcept>(d2r::sig::CurrentSkill)(unit);
	const int32_t current = currentSkill != nullptr ? d2r::Engine<int32_t (*)(const void*, const char*, int32_t) noexcept>(
	                                                d2r::sig::UnitSkillId)(currentSkill, __FILE__, __LINE__)
	                                          : -1;
	const int32_t mode = At<int32_t>(unit, UnitMode);
	const bool moving = mode == 1 || mode == 2 || mode == 3 || mode == 5 || mode == 6;
	const bool cast = current != SkillCharge && current != SkillMonCharge && (skill != SkillArmageddonSelfAura || moving);
	if (cast) {
		setFlag(unit, UnitFlagItemAuraCast, 1);
		d2r::Engine<uint64_t (*)(Game*, Unit*, int32_t, int32_t, int32_t, int32_t, int32_t) noexcept>(
			d2r::sig::SrvSkillDispatch)(game, unit, skill, level, 1, 1, 0);
		setFlag(unit, UnitFlagItemAuraCast, 0);
	}
	const uint32_t flags = At<uint8_t>(record, SkFlags24);
	int32_t next = -1;
	if ((flags & *reinterpret_cast<const uint32_t*>(d2r::sig::SkillTickMaskB.address)) != 0 ||
	    (flags & *reinterpret_cast<const uint32_t*>(d2r::sig::SkillTickMaskA.address)) != 0) {
		const int32_t calc = d2r::api.evalSkillCalc(dataFlag, unit, At<int32_t>(record, SkPerDelayCalc), skill, level);
		const int32_t delay = calc > 5 ? calc : 5;
		const int32_t frame = At<int32_t>(game, GameFrame) - 1 + delay;
		next = frame - frame % delay + 1;
		d2r::Engine<void (*)(Game*, Unit*, int32_t, int32_t) noexcept>(d2r::sig::RemoveUnitEvent)(game, unit, UnitEventItemAura, key);
		d2r::Engine<void (*)(Game*, Unit*, int32_t, int32_t, int32_t, int32_t, int32_t) noexcept>(d2r::sig::AddUnitEvent)(
			game, unit, UnitEventItemAura, next, key, skill, stateKey);
	}
	setStateKey(unit, savedKey);
	if (skill == SkillPhasing) {
		SetPhasing(unit, true);
	}
	const uint32_t n = ++g_equipTicks;
}

}  // namespace itemrules

// Item rules (item/registry.h): the order numbers keep InstallItemRules' earlier call order.
static void InstallItemEquip(const D2RL::PluginContext* context, pd2r::ItemReport& rule) noexcept {
	using namespace d2r::rva;
	const bool zeroFound = FindZeroChargeSkills(context);
	// Both or neither: a callback without the tick would start item_skillonequip's aura and stop it at its first tick.
	// The tick swaps the unit's state key, so it needs the setter (#3069)
	const bool tick = d2r::sig::SetUnitStateKey.state == sigscan::State::Ok && context->InstallInlineHook(d2r::sig::ItemAuraTick.rva, ItemAuraTickEntry, sizeof(ItemAuraTickEntry),
	                                             EquipAuraTick, &g_itemAuraTickOriginal);
	const bool equip = tick && WrapStatCallback<StatCallbackFn>(context, "stat callback", d2r::sig::StatCallback.rva,
	                                                            EquipStatCallback, &g_statCallbackNext);
	rule(equip, "skill on equip and op bases");
	const bool zeroCharges = equip && zeroFound &&
	                         WrapStatCallback<ClientStatCallbackFn>(context, "client stat callback", g_clientStatCallback,
	                                                                ClientStatCallback, &g_clientStatCallbackNext);
	if (!zeroCharges) {
		g_itemSkill = nullptr;  // the server's half stays off without the client's
	}
	plog::Info("charges: keep 0-charge skills %s", zeroCharges ? "on" : "FAILED (signature, or the stat callback wrap)");
	rule(zeroCharges, "zero-charge skills", " FAILED (signature, or the stat callback wrap)");
	rule(zeroCharges && ListenForPickups(context), "zero-charge skills after an SDK pickup", " FAILED (item change listener, or the rule above)");
	rule(zeroCharges && ListenForSelections(context), "zero-charge skills selected after an SDK pickup", " FAILED (skill selection, select command or player listener, or the rule above)");
}
PD2R_ITEM_RULE(InstallItemEquip, 80)

namespace pd2::phasing {
auto SetPhasing(d2r::Unit* unit, bool on) noexcept -> bool { return itemrules::SetPhasing(unit, on); }
auto PhasingFromItem(d2r::Unit* unit) noexcept -> bool {
	return itemrules::StatOf(unit, itemrules::StatSkillOnEquip, itemrules::SkillPhasing) > 0;
}
auto UnitKey(d2r::Game* game, d2r::Unit* unit) noexcept -> uintptr_t { return itemrules::RecountKey(game, unit); }
auto KeyedUnit(uintptr_t key, d2r::Game** game) noexcept -> d2r::Unit* { return itemrules::KeyedUnit(key, game); }
}  // namespace pd2::phasing
