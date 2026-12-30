// The client half of D2R's Chronicle rewards in the Cosmetics tab (chronicle.h). No hook: it calls the four D2R
// functions D2RCore 1.4.0's own reward restore calls (ReceiveChronicleUpdateWithRewardRestore, D2RCore.dll 0x9ffd60),
// found by signature. The server's 0x65 handler (D2RCore 0x43de60) checks Chronicle completion again, so a client
// request can never grant a reward.
#include "chronicle.h"

#include "../character_time.h"
#include "../chat_commands.h"
#include "../sdk_functions/sdk_functions.h"
#include "../skill/registry.h"
#include "account_appearance.h"
#include "blade_glow.h"
#include "portal_state.h"
#include "presentation_glue.h"
#include "log.h"
#include "cosmetic_aura.h"
#include "pd2_engine.h"

#include <D2RLPlugin/data_tables.h>
#include <D2RLPlugin/stats.h>
#include <D2RLPlugin/units.h>

#include <windows.h>

#include <atomic>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <string_view>
#include <utility>

namespace pd2::chronicle {

namespace {

using d2r::Unit;
using persistence::AuraChoice;
using persistence::FootstepsChoice;
using persistence::PortalChoice;
namespace dt = D2RL::DataTables;
namespace units = D2RL::Units;

// 1.4.0 (image 0x69a774a9) RVAs in comments. (name, int* out) -> found; (name, value) -> stored.
sigscan::Entry SettingGet {"ChronicleSettingGet", "chronicle", sigscan::Kind::Code, 0, 0,
                           "48 89 5c 24 20 56 48 83 ec 60 48 8b 05 ?? ?? ?? ?? 48 33 c4 48 89 44 24 50 48 8b f2 48 8b d9 48 85 c9 74 ?? 48 85 d2 74 ?? 80 3d ?? ?? ?? ?? 00"};  // 0xa07480
sigscan::Entry SettingSet {"ChronicleSettingSet", "chronicle", sigscan::Kind::Code, 0, 0,
                           "40 55 41 56 48 8b ec 48 83 ec 78 48 8b 05 ?? ?? ?? ?? 48 33 c4 48 89 45 e0 44 8b f2 48 85 c9 74 ?? 80 3d ?? ?? ?? ?? 00"};  // 0xa07d10
// (packet, size): a client command to the server
sigscan::Entry SendToServer {"ClientSendToServer", "chronicle", sigscan::Kind::Code, 0, 0,
                             "48 89 5c 24 18 55 56 57 48 81 ec 30 02 00 00 48 8b 05 ?? ?? ?? ?? 48 33 c4 48 89 84 24 20 02 00 00 48 63 ea 48 8b d9 e8"};  // 0xee2a0
// (player data + 0x220, category) -> the completed fraction of that Chronicle category
sigscan::Entry Completion {"ChronicleCompletion", "chronicle", sigscan::Kind::Code, 0, 0,
                           "48 89 5c 24 08 55 56 57 48 83 ec 20 44 0f b6 c2 48 8b f9 84 d2 0f 84 ?? ?? ?? ?? 41 83 e8 01 0f 84"};  // 0x3d8870
sigscan::Entry* const Own[] = {&SettingGet, &SettingSet, &SendToServer, &Completion};
// The client's own overlay calls, as its state-on (0x21a880 -> 0x21b640) and state-off (0x21ac50 -> 0x21b400) handlers
// use them for a states.txt overlay1. No SDK service puts an overlay on a unit.
// (unit, overlay row, 3 = as a plain state's, 0, 0, 0, 0)
sigscan::Entry AddOverlay {"ClientAddOverlay", "chronicle", sigscan::Kind::Code, 0, 0,
                           "40 55 56 57 41 54 41 57 48 81 ec 30 01 00 00 45 8b e1 45 8b f8 8b fa 48 8b f1"};  // 0x150280
// (unit, unused, overlay row): off the unit when it is on
sigscan::Entry RemoveOverlay {"ClientRemoveOverlay", "chronicle", sigscan::Kind::Code, 0, 0,
                              "48 85 c9 0f 84 ?? ?? ?? ?? 48 89 5c 24 10 57 48 83 ec 20 41 8b d8 48 89 74 24 30 48 8b f9"};  // 0x152090
// (unit, overlay row) -> 1 while the unit has it; reads the unit's graphics block without a null test
sigscan::Entry HasOverlay {"ClientHasOverlay", "chronicle", sigscan::Kind::Code, 0, 0,
                           "40 53 48 83 ec 20 8b da e8 ?? ?? ?? ?? 48 8b 80 40 04 00 00 48 85 c0 74"};  // 0x152650
sigscan::Entry* const Overlays[] = {&AddOverlay, &RemoveOverlay, &HasOverlay};
// What a hand holds, for DrawBladeGlow alone. Its own entries, not d2r::sig's: entry_uses.inc turns the whole Cosmetics tab off
// for a missing d2r::sig entry, and without these only the glow's weapon check is off.
// (unit, file, line) -> the unit's inventory, or null
sigscan::Entry HeldInventory {"UnitInventory", "chronicle", sigscan::Kind::Code, 0, 0, "48 89 5c 24 18 56 48 83 ec 20 48 8b f1 48 85 c9"};  // 0x34a360
// (unit, inventory, int* class, -1, 1)
sigscan::Entry HeldClass {"CompositClass", "chronicle", sigscan::Kind::Code, -15, 0, "48 8b ea 48 8b f9 48 85 c9 75 20"};  // 0x3b6e00
sigscan::Entry* const Held[] = {&HeldInventory, &HeldClass};
constexpr int UnitGraphics = 0x78;  // what 0x9a600 returns for HasOverlay
constexpr int ChronicleData = 0x220;  // in the player's unit data, as D2RCore's restore reads it

std::atomic<bool> g_ready {false};
std::atomic<bool> g_wings {false};  // the three overlay calls resolved; without them no client draws Wings
std::atomic<bool> g_glow {false};   // what DrawBladeGlow needs; without it the glow stays in an empty hand
Mirror g_backlight, g_portal, g_footsteps;
persistence::HomeIdentity g_bound {};
Prints g_prints;
const D2RL::PluginContext* g_context = nullptr;
const D2RL::DataTableService* g_tables = nullptr;
const D2RL::StatService* g_stats = nullptr;
const D2RL::UnitService* g_units = nullptr;
std::atomic<bool> g_looks {false};  // the three services are there; without them no client draws a look

auto LocalPlayer() noexcept -> Unit* {
	using namespace d2r::rva;
	auto* unit = d2r::Engine<Unit* (*)(uint32_t) noexcept>(d2r::sig::ClientPlayer)(d2r::Engine<uint32_t (*)() noexcept>(d2r::sig::LocalPlayerSlot)());
	return unit && d2r::At<uint32_t>(unit, UnitType) == 0 && d2r::At<uint8_t*>(unit, UnitData) ? unit : nullptr;
}

// What this client calls that player.
auto NameOf(Unit* player) noexcept -> std::string_view {
	const auto* name = d2r::At<const char*>(player, d2r::rva::UnitData);
	return name ? std::string_view(name + portal::PlayerName, strnlen(name + portal::PlayerName, portal::NameSize)) : std::string_view();
}

// The host's marker says which look a player wears. Whether this client draws it is its own check (#3603): its own
// account for its own player, a record it verified for anyone else.
auto MayDraw(const units::PlayerInfo& player, std::string_view look, int64_t now) noexcept -> bool {
	return (player.flags & units::PlayerLocal) != 0
	           ? appearance::Owns(look, now)
	           : presentation::link::PeerAllows(player.unitId, std::string_view(player.name, strnlen(player.name, sizeof(player.name))), look, now);
}

// cdo 81: a print moves on as cdo 1 while it is one DrawLooks made. The host can send these rows as its own missiles, and
// D2R steps every client missile through its row's function whoever made it, so any other one ends here (#3603).
void CltDoPrint(Unit* missile, float partFrame) noexcept {
	if (!missile) return;
	if (g_prints.Has(missile, d2r::At<uint32_t>(missile, d2r::rva::UnitIdField), GetTickCount64()))
		sdk_functions::ClientMissileStep(missile, partFrame);
	else
		d2r::Engine<void (*)(Unit*) noexcept>(d2r::sig::ClientRemoveMissile)(missile);
}

PD2R_SLOT(70, MissileCltDo, PrintDo, static_cast<MissileCltDoFn>(CltDoPrint), "account print")

// Adds or removes the overlay so it matches: late proof, expiry, withdrawal, a rebuilt unit, and an overlay the host
// put on by itself all settle within one sample. Never on a dying or dead player: the host marks the choice again after
// death takes the state away.
void DrawWings(Unit* player, bool on, bool dead) noexcept {
	if (!d2r::At<void*>(player, UnitGraphics)) return;
	on = on && !dead;
	if ((d2r::Engine<int (*)(Unit*, int) noexcept>(HasOverlay)(player, aura::WingsOverlay) != 0) == on) return;
	if (on) d2r::Engine<void (*)(Unit*, int, int, int, int, int, int) noexcept>(AddOverlay)(player, aura::WingsOverlay, 3, 0, 0, 0, 0);
	else d2r::Engine<void (*)(Unit*, int, int) noexcept>(RemoveOverlay)(player, 0, aura::WingsOverlay);
}

auto Complete(Unit* player, const Reward& reward) noexcept -> bool {
	auto* data = d2r::At<uint8_t*>(player, d2r::rva::UnitData) + ChronicleData;
	return d2r::Engine<float (*)(void*, uint8_t) noexcept>(Completion)(data, reward.category) >= 1.0f;
}

// A profile that never ticked the reward has no such setting: off, as D2RCore's restore reads it.
auto ReadSetting(const Reward& reward) noexcept -> int {
	int value = 0;
	return d2r::Engine<bool (*)(const char*, int*) noexcept>(SettingGet)(reward.setting, &value) && value != 0;
}

void Send(const Reward& reward, bool on) noexcept {
#pragma pack(push, 1)
	struct {
		uint8_t command = 0x65;
		uint32_t state, on, variant;
	} packet {0x65, static_cast<uint32_t>(reward.state), on, on && reward.category == Portal.category};
#pragma pack(pop)
	static_assert(sizeof(packet) == 13);
	d2r::Engine<void (*)(void*, int) noexcept>(SendToServer)(&packet, sizeof(packet));
}

void Run(Mirror& m, const Reward& reward, Unit* player, Input in, Cosmetic category) noexcept {
	in.unlocked = Complete(player, reward);
	in.setting = ReadSetting(reward);
	in.stateOn = d2r::Engine<int (*)(Unit*, int) noexcept>(d2r::sig::UnitHasState)(player, reward.state) != 0;
	const auto step = Decide(m, in, GetTickCount64());
	if (step.adopt >= 0 && !EquipCosmetic(category, step.adopt)) m.adoptUntil = 0;  // retried on the next tick
	if (step.setting >= 0) d2r::Engine<bool (*)(const char*, int) noexcept>(SettingSet)(reward.setting, step.setting);
	if (step.send >= 0) Send(reward, step.send != 0);
}

}  // namespace

auto Resolve(const D2RL::PluginContext* context, char* report, size_t size) noexcept -> bool {
	constexpr auto Ok = D2RL::ServiceQueryResult::Success;
	const uintptr_t exeBase = context->exeBase;
	g_context = context;
	sigscan::Resolve(Overlays, std::size(Overlays), exeBase, nullptr, 0);
	g_wings = true;
	for (const auto* e : Overlays) {
		if (e->state == sigscan::State::Ok) continue;
		g_wings = false;
		plog::Warn("Wings off: signature %s %s", e->name, sigscan::StateText(e->state));
	}
	g_looks = context->QueryService(&g_tables) == Ok && D2RL::HasDataTableServiceField(g_tables, D2RL::DataTableServiceGetUnitBankFieldEnd) &&
	          context->QueryService(&g_stats) == Ok && D2RL::HasStatServiceField(g_stats, D2RL::StatServiceHasStateFieldEnd) &&
	          context->QueryService(&g_units) == Ok && D2RL::HasUnitServiceField(g_units, D2RL::UnitServiceWithNativeUnitFieldEnd);
	if (!g_looks) plog::Warn("account looks off: no unit, state or table service");
	sigscan::Resolve(Held, std::size(Held), exeBase, nullptr, 0);
	g_glow = g_looks && g_wings && D2RL::HasDataTableServiceField(g_tables, D2RL::DataTableServiceReadColumnFieldEnd) &&
	         HeldInventory.state == sigscan::State::Ok && HeldClass.state == sigscan::State::Ok;
	if (!g_glow) plog::Warn("Holy Sword's glow also shows without a two-handed sword: a service or signature is missing");
	sigscan::Resolve(Own, std::size(Own), exeBase, nullptr, 0);
	for (const auto* e : Own) {
		if (e->state != sigscan::State::Ok) {
			std::snprintf(report, size, "Chronicle rewards off: signature %s %s", e->name, sigscan::StateText(e->state));
			return false;
		}
	}
	g_ready = d2r::sig::UnitHasState.state == sigscan::State::Ok;
	return g_ready;
}

namespace {

// One visible player's looks, drawn inside withNativeUnit: the client missile and overlay calls take the native unit.
struct Look {
	int32_t missile;  // the print to leave now, or 0
	int32_t x, y;
	bool wings, wingsOn, dead;
	uint64_t now;
};
void DrawLook(const D2RL::PluginContext*, D2RL::Native::Game*, D2RL::Native::Unit* native, void* user) noexcept {
	auto* unit = reinterpret_cast<Unit*>(native);
	const auto& look = *static_cast<const Look*>(user);
	if (look.wings) DrawWings(unit, look.wingsOn, look.dead);
	if (look.missile == 0) return;
	d2r::MissileParams print {};
	print.x = look.x;
	print.y = look.y;
	print.flags = d2r::rva::MissileAtXY;
	print.owner = unit;
	print.missile = look.missile;
	if (const auto* made = d2r::api.clientCreateMissile(&print, 0))
		g_prints.Add(made, d2r::At<uint32_t>(made, d2r::rva::UnitIdField), look.now);
}

struct Players {
	units::PlayerInfo list[16];
	unsigned count;
};
auto __cdecl AddPlayer(const D2RL::PluginContext*, const units::PlayerInfo* player, void* user) noexcept -> units::Visit {
	auto& players = *static_cast<Players*>(user);
	if ((player->flags & units::PlayerHasUnit) != 0 && players.count < std::size(players.list)) players.list[players.count++] = *player;
	return units::Visit::Continue;
}

auto Rows(dt::Bank bank, dt::TableId table) noexcept -> int64_t {
	dt::TableView view {.structSize = dt::TableViewSize};
	return g_tables->getTable(g_context, bank, table, &view) == dt::Result::Success ? view.rowCount : 0;
}

auto HasState(D2RL::UnitHandle unit, int state) noexcept -> bool {
	bool on = false;
	return g_stats->hasState(g_context, unit, static_cast<uint32_t>(state), &on) == D2RL::Stats::Result::Success && on;
}

// Once each: that the frame callback may read units, or why not (the SDK documents the callback for the render thread and the
// unit reads for the UI thread). No game yet is neither.
void NoteLocalPlayer(units::Result result) noexcept {
	static bool read = false, refused = false;
	if (result == units::Result::Success) {
		if (!std::exchange(read, true)) plog::Info("account looks: the frame callback reads the players");
	} else if (result != units::Result::Unavailable && result != units::Result::NotFound && !std::exchange(refused, true)) {
		plog::Warn("account looks: the local player was refused (result %u), so no look is drawn", static_cast<unsigned>(result));
	}
}

}  // namespace

// The host replicates only the markers. Read them on each visible player, including a player already wearing one when we
// join: PluginSDK 0.6.0 lists the players with their units, states and places. SDK 0x65 cannot express another reward, and no
// service makes a missile on the client alone, so D2R's client missile factory draws the stationary visual, with no server
// missile, damage or traffic per step.
void DrawLooks() noexcept {
	static Trails trails;
	static uint64_t after = 0;
	const auto now = GetTickCount64();
	if (!g_ready || !g_looks || now < after) return;
	after = now + 60;
	D2RL::UnitHandle local {};
	dt::Bank bank {};
	const auto found = g_units->getLocalPlayer(g_context, &local);
	NoteLocalPlayer(found);
	if (!d2r::api.clientCreateMissile || found != units::Result::Success ||
	    g_tables->getUnitBank(g_context, local, &bank) != dt::Result::Success) {
		trails = {};
		return;
	}
	// Each look needs its own state and missile row, so older tables keep whichever look they carry.
	const auto states = Rows(bank, dt::TableId::States), missiles = Rows(bank, dt::TableId::Missiles);
	// else no slot to step one
	const bool prints = sdk_functions::SlotFunction(d2r::sig::MissileCltDoTable, PrintDo) == reinterpret_cast<uint64_t>(&CltDoPrint);
	const bool genesis = prints && states > aura::GenesisState && missiles > GenesisPrint;
	const bool angelic = prints && states > aura::AngelicState && missiles > AngelicPrint;
	const bool wings = g_wings && states > aura::WingsState && Rows(bank, dt::TableId::Overlay) > aura::WingsOverlay;
	if (!genesis && !angelic && !wings) return;
	const int64_t time = std::time(nullptr);
	static Players players;  // the UI thread alone draws
	players.count = 0;
	if (g_units->forEachPlayer(g_context, AddPlayer, &players, nullptr) != units::Result::Success) return;
	Trails current;
	for (unsigned i = 0; i < players.count; ++i) {
		const auto& player = players.list[i];
		units::UnitInfo info {.structSize = units::UnitInfoSize};
		if (g_units->getUnitInfo(g_context, player.unit, &info) != units::Result::Success) continue;
		Look look {.x = static_cast<int32_t>(info.x), .y = static_cast<int32_t>(info.y), .wings = wings,
		           .dead = (info.flags & units::UnitDeadOrDying) != 0, .now = now};
		look.wingsOn = wings && HasState(player.unit, aura::WingsState) && MayDraw(player, appearance::AngelicWings, time);
		if (!HasState(player.unit, Footsteps.state)) {
			const int missile = genesis && HasState(player.unit, aura::GenesisState) ? GenesisPrint
			                  : angelic && HasState(player.unit, aura::AngelicState) ? AngelicPrint : 0;
			if (missile && MayDraw(player, missile == GenesisPrint ? appearance::GenesisFootsteps : appearance::AngelicFootprints, time) &&
			    current.Sample(trails, player.unitId, static_cast<int>(info.mode), look.x, look.y, now))
				look.missile = missile;
		}
		if (look.wings || look.missile) g_units->withNativeUnit(g_context, player.unit, DrawLook, &look);
	}
	trails = current;
}

namespace {

// Holy Sword's state and the overlay its own states.txt row names, so neither row number is fixed here
struct BladeGlow {
	uint32_t state;
	int overlay;
};
auto ReadBladeGlow(dt::Bank bank, BladeGlow& glow) noexcept -> bool {
	dt::RowView row {.structSize = dt::RowViewSize};
	dt::ColumnInfo column {.structSize = dt::ColumnInfoSize};
	dt::ColumnValue value {.structSize = dt::ColumnValueSize};
	auto result = g_tables->findRowByName(g_context, bank, dt::TableId::States, "holysword", &row);
	if (result == dt::Result::Success) result = g_tables->getColumnInfo(g_context, dt::TableId::States, "overlay1", &column);
	value.type = column.type;  // a name link: the service refuses a plain integer type for it
	if (result == dt::Result::Success) result = g_tables->readColumn(g_context, &row, &column, &value);
	if (result != dt::Result::Success) {
		static bool told = false;
		if (!told && result != dt::Result::Busy && result != dt::Result::Unavailable) {
			told = true;
			plog::Warn("Holy Sword's glow also shows without a two-handed sword: states.txt overlay1 not read (%d)", static_cast<int>(result));
		}
		return false;
	}
	glow = {row.rowIndex, static_cast<int16_t>(value.integer)};
	return glow.overlay > 0;
}

struct GlowCall {
	int overlay;
	bool dead;
};
// PluginSDK's getWeaponState has no active weapon set of another player on this client, so D2R's own composit class says
// what is held, as Holy Sword's parry asks (holy_sword_parry.cpp). No service puts an overlay on a unit.
void DrawGlow(const D2RL::PluginContext*, D2RL::Native::Game*, D2RL::Native::Unit* native, void* user) noexcept {
	auto* unit = reinterpret_cast<Unit*>(native);
	const auto& call = *static_cast<const GlowCall*>(user);
	if (!d2r::At<void*>(unit, UnitGraphics)) return;
	auto* inventory = d2r::Engine<void* (*)(Unit*, const char*, int32_t) noexcept>(HeldInventory)(unit, __FILE__, __LINE__);
	if (!inventory) return;
	int32_t weaponClass = -1;
	d2r::Engine<int64_t (*)(Unit*, void*, int32_t*, int32_t, int32_t) noexcept>(HeldClass)(unit, inventory, &weaponClass, -1, 1);
	const bool drawn = d2r::Engine<int (*)(Unit*, int) noexcept>(HasOverlay)(unit, call.overlay) != 0;
	switch (glow::Next(glow::Wanted(true, call.dead, weaponClass), drawn)) {
	case glow::Step::Add:
		d2r::Engine<void (*)(Unit*, int, int, int, int, int, int) noexcept>(AddOverlay)(unit, call.overlay, 3, 0, 0, 0, 0);
		break;
	case glow::Step::Remove:
		d2r::Engine<void (*)(Unit*, int, int) noexcept>(RemoveOverlay)(unit, 0, call.overlay);
		break;
	case glow::Step::None: break;
	}
}

}  // namespace

// The state's end stays D2R's: it takes the overlay off with the state, so only players with the state are looked at.
void DrawBladeGlow() noexcept {
	static uint64_t after = 0;
	const auto now = GetTickCount64();
	if (!g_glow || now < after) return;
	after = now + 60;
	D2RL::UnitHandle local {};
	dt::Bank bank {};
	BladeGlow glow {};
	if (g_units->getLocalPlayer(g_context, &local) != units::Result::Success ||
	    g_tables->getUnitBank(g_context, local, &bank) != dt::Result::Success || !ReadBladeGlow(bank, glow)) {
		return;
	}
	static Players players;  // the UI thread alone draws
	players.count = 0;
	if (g_units->forEachPlayer(g_context, AddPlayer, &players, nullptr) != units::Result::Success) return;
	for (unsigned i = 0; i < players.count; ++i) {
		const auto unit = players.list[i].unit;
		units::UnitInfo info {.structSize = units::UnitInfoSize};
		if (!HasState(unit, static_cast<int>(glow.state)) || g_units->getUnitInfo(g_context, unit, &info) != units::Result::Success) continue;
		GlowCall call {.overlay = glow.overlay, .dead = (info.flags & units::UnitDeadOrDying) != 0};
		g_units->withNativeUnit(g_context, unit, DrawGlow, &call);
	}
}

auto WakeShown(const char* opener) noexcept -> bool {
	const std::string_view name(opener, strnlen(opener, portal::NameSize));
	auto* local = g_ready ? LocalPlayer() : nullptr;
	if (name.empty() || !local) return false;
	const int64_t now = std::time(nullptr);
	return presentation::SameName(name, NameOf(local)) ? appearance::Owns(appearance::ArchangelsWake, now)
	                                                   : presentation::link::PeerAllows(name, appearance::ArchangelsWake, now);
}

void Tick() noexcept {
	if (!g_ready) return;
	auto* player = LocalPlayer();
	const auto choices = playtime::LoadedCosmetics();
	if (!player || !choices) return;
	const auto& [identity, c] = *choices;
	if (std::strcmp(identity.account, g_bound.account) != 0 || std::strcmp(identity.key, g_bound.key) != 0) {  // another character: its choice drives the profile
		g_bound = identity;
		g_backlight = g_portal = g_footsteps = {};
	}
	Run(g_backlight, Backlight, player,
	    {.choice = c.aura, .stored = c.auraStored, .native = AuraChoice::Chronicle, .off = AuraChoice::None}, Cosmetic::Aura);
	Run(g_portal, Portal, player,
	    {.choice = c.portal, .stored = c.portalStored, .native = PortalChoice::Chronicle,
	     .off = PortalChoice::Blue, .hostOwned = c.portal == PortalChoice::Invader || c.portal == PortalChoice::Wake}, Cosmetic::Portal);
	Run(g_footsteps, Footsteps, player,
	    {.choice = c.footsteps, .stored = c.footstepsStored, .native = FootstepsChoice::Chronicle,
	     .off = FootstepsChoice::None}, Cosmetic::Footsteps);
}

auto ClassLetter() noexcept -> char {
	auto* player = g_ready ? LocalPlayer() : nullptr;
	const int cls = player ? d2r::At<int>(player, d2r::rva::UnitClassId) : -1;
	constexpr char Letters[] = "asnpbdiw";  // Amazon, Sorceress, Necromancer, Paladin, Barbarian, Druid, Assassin, Warlock
	return cls >= 0 && cls < 8 ? Letters[cls] : 0;
}

auto ReadProgress() noexcept -> Progress {
	auto* player = g_ready ? LocalPlayer() : nullptr;
	if (!player) return {};
	return {true, d2r::Engine<int (*)(Unit*, int, int) noexcept>(d2r::sig::UnitStat)(player, 12, 0),
	        Complete(player, Backlight), Complete(player, Portal), Complete(player, Footsteps)};
}

}  // namespace pd2::chronicle
