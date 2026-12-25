// Exercise the real invader resolver against separate AI and flag-gated owner records (#3181).
#include "maps/invaders.h"
#include "quantity_drops.h"
#include "host_game.h"
#include "log.h"
#include "sig.h"

#include <D2RLPlugin/units.h>
#include <D2RLPlugin/world.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace {
using d2r::Game;
using d2r::Unit;
using D2RL::Lifecycle::UnitType;

struct Ai {
	uint8_t pad[0x60] {};
	Game* game;
	uint32_t id;
	int32_t type;
};
struct MonsterData {
	uint8_t pad[0x30] {};
	Ai* ai;
};
struct Fake {
	int32_t type;
	uint32_t row = 0;
	uint32_t id;
	uint32_t mode = 0;
	MonsterData* data = nullptr;
	uint8_t pad[0xe8 - 0x18] {};
	int32_t ownerType = -1;
	uint32_t ownerId = UINT32_MAX;
	uint32_t flagsEx = 0;  // probe input only, not a unit offset
	uint8_t tail[d2r::rva::UnitMainFlags - 0xf4] {};
	uint32_t flags = 0;

	Fake(int32_t kind, uint32_t uid) : type(kind), id(uid) {}
	auto unit() noexcept -> Unit* { return reinterpret_cast<Unit*>(this); }
};
static_assert(offsetof(Fake, flags) == d2r::rva::UnitMainFlags &&
              offsetof(Fake, type) == d2r::rva::UnitType && offsetof(Fake, id) == d2r::rva::UnitIdField &&
              offsetof(Fake, data) == d2r::rva::UnitData && offsetof(Fake, ownerType) == d2r::rva::UnitOwnerType &&
              offsetof(Fake, ownerId) == d2r::rva::UnitOwnerId);
Fake host {0, 1}, guest {0, 135}, wolf {1, 2}, bolt {3, 2}, invader {1, 99};
Fake* units[] = {&host, &guest, &wolf, &bolt};
Game* game = reinterpret_cast<Game*>(units);
int failures = 0;

auto Find(Game* current, int32_t type, uint32_t id) noexcept -> Unit* {
	for (auto* u : units) {
		if (current == game && u->type == type && u->id == id) {
			return u->unit();
		}
	}
	return nullptr;
}

// MissileOwner checks flag-ex 0x400 before using the handle. It never reads monster AI.
auto Owner(Game* current, Unit* unit) noexcept -> Unit* {
	const auto* u = reinterpret_cast<Fake*>(unit);
	return (u->flagsEx & 0x400) ? Find(current, u->ownerType, u->ownerId) : nullptr;
}

Unit* statSource = nullptr;
int rolls = 0;

auto Stat(Unit* unit, int32_t stat, int32_t layer) noexcept -> int32_t {
	if (stat != d2r::rva::StatItemQuantity || layer != 0) ++failures;
	statSource = unit;
	return unit == guest.unit() ? 100 : 0;
}

// The SDK services QuantityDrops uses, faked: a handle is the fake unit's address
namespace World = D2RL::World;
namespace Units = D2RL::Units;
World::TreasureRollListenerRegistration listener {};

auto Handle(const void* unit) noexcept -> D2RL::UnitHandle { return reinterpret_cast<uintptr_t>(unit); }

auto __cdecl HandleFromNative(const D2RL::PluginContext*, const D2RL::Native::Unit* unit, D2RL::UnitHandle* handle) noexcept
	-> Units::Result {
	*handle = Handle(unit);
	return Units::Result::Success;
}
auto __cdecl UnitInfo(const D2RL::PluginContext*, D2RL::UnitHandle unit, Units::UnitInfo* info) noexcept -> Units::Result {
	const auto* u = reinterpret_cast<const Fake*>(static_cast<uintptr_t>(unit));
	info->identity.type = static_cast<UnitType>(u->type);
	info->identity.id = u->id;
	return Units::Result::Success;
}
auto __cdecl Listen(const D2RL::PluginContext*, const World::TreasureRollListenerRegistration* r, World::ListenerHandle*) noexcept
	-> World::Result {
	listener = *r;
	return World::Result::Success;
}
auto __cdecl Roll(const D2RL::PluginContext*, const World::TreasureRollRequest* request, uint32_t* count) noexcept -> World::Result {
	if (request->treasureClass != 675 || request->itemLevel != 4 || request->source != Handle(invader.unit()) ||
	    request->player != Handle(guest.unit())) {
		++failures;
	}
	++rolls;
	*count = 1;
	return World::Result::Success;
}

D2RL::UnitService unitService {};
D2RL::WorldService worldService {};

auto __cdecl Query(const D2RL::PluginContext*, D2RL::ServiceId id, uint32_t, const void** service) noexcept -> D2RL::ServiceQueryResult {
	*service = id == D2RL::UnitService::Id    ? static_cast<const void*>(&unitService)
	           : id == D2RL::WorldService::Id ? static_cast<const void*>(&worldService)
	                                          : nullptr;
	return *service != nullptr ? D2RL::ServiceQueryResult::Success : D2RL::ServiceQueryResult::Unavailable;
}
void __cdecl Log(const D2RL::PluginContext*, const char*) noexcept {}

// The roll notice of a drop, as the loader raises it before the death notice
void Notice(World::TreasureSource source, World::TreasureRollAction action) noexcept {
	const World::TreasureRollEvent event {.structSize = World::TreasureRollEventSize, .source = source,
	                                      .unit = Handle(invader.unit()), .treasureClass = 675, .itemLevel = 4};
	World::TreasureRollDecision decision {.structSize = World::TreasureRollDecisionSize, .action = action, .treasureClass = 675};
	(void)listener.callback(nullptr, &event, &decision, listener.userData);
}

void Check(UnitType type, uint32_t id, Fake& expected, const char* name) {
	D2RL::Lifecycle::MonsterDeathEvent event {};
	event.monster.type = UnitType::Monster;
	event.monster.classId = 1200;
	event.monster.id = invader.id;
	event.killer.type = type;
	event.killer.id = id;
	auto* actual = InvaderDropSource(game, invader.unit(), event);
	if (actual != expected.unit()) {
		std::printf("FAIL %s victim %u expected %d/%u got %d/%u\n", name, invader.id, expected.type, expected.id,
		            actual ? d2r::At<int32_t>(actual, d2r::rva::UnitType) : -1,
		            actual ? d2r::At<uint32_t>(actual, d2r::rva::UnitIdField) : UINT32_MAX);
		++failures;
	}
	if (d2r::sig::MissileOwner.state != sigscan::State::Ok) return;
	uint32_t seed[2] {1, 2};
	const DeathContext death {game, invader.unit(), &event, 2, seed};
	for (bool excluded : {false, true}) {
		invader.flags = excluded ? d2r::rva::UnitNoTreasure : 0;
		// Unlike invaders, both extra loot paths skip a kill with no player.
		auto* source = !excluded && expected.type == 0 ? expected.unit() : nullptr;
		statSource = nullptr;
		rolls = 0;
		Notice(World::TreasureSource::Monster, World::TreasureRollAction::Native);
		QuantityDrops(death);
		if (KillerPlayer(death) != source || statSource != source || rolls != (source == guest.unit() ? 1 : 0)) {
			std::printf("FAIL extra loot %s excluded=%d\n", name, excluded);
			++failures;
		}
	}
	invader.flags = 0;
}

// An event's game id finds the game only while that game still holds the id (#3588).
void GameLookup() {
	alignas(8) static uint8_t live[0x10] {};
	const uint16_t held = 7;
	std::memcpy(live + d2r::rva::GameIdField, &held, sizeof(held));
	const auto check = [](const char* label, bool ok) {
		if (ok) return;
		std::printf("FAIL game lookup %s\n", label);
		++failures;
	};
	check("unresolved entries", d2r::HostGameById(7).game == nullptr);
	d2r::sig::GameKey.address = reinterpret_cast<uint64_t>(
		+[](uint16_t id) noexcept -> uint64_t { return id == 7 || id == 8 ? 99 : 0; });
	d2r::sig::GameById.address = reinterpret_cast<uint64_t>(
		+[](uint64_t key) noexcept -> Game* { return key == 99 ? reinterpret_cast<Game*>(live) : nullptr; });
	d2r::sig::GameKey.state = d2r::sig::GameById.state = sigscan::State::Ok;
	const auto found = d2r::HostGameById(7);
	check("live", found.game == reinterpret_cast<Game*>(live) && found.id == 7 && found.key == 99);
	check("empty slot", d2r::HostGameById(9).game == nullptr);
	check("another game's id", d2r::HostGameById(8).game == nullptr);
	check("scan", d2r::FindHostGame().id == 7);
}
}  // namespace

int main() {
	GameLookup();
	d2r::sig::FindUnit.address = reinterpret_cast<uint64_t>(&Find);
	d2r::sig::FindUnit.state = sigscan::State::Ok;
	Check(UnitType::Player, guest.id, guest, "direct without owner service");
	Check(UnitType::Missile, bolt.id, invader, "missing owner service");
	d2r::sig::UnitStat.address = reinterpret_cast<uint64_t>(&Stat);
	d2r::sig::UnitStat.state = sigscan::State::Ok;
	unitService.serviceSize = sizeof(unitService);
	unitService.serviceVersion = D2RL::UnitService::AbiVersion;
	unitService.handleFromNative = HandleFromNative;
	unitService.getUnitInfo = UnitInfo;
	worldService.serviceSize = sizeof(worldService);
	worldService.serviceVersion = D2RL::WorldService::AbiVersion;
	worldService.registerTreasureRollListener = Listen;
	worldService.rollTreasureClass = Roll;
	const D2RL::PluginApi api {.apiSize = D2RL::PluginApiSize, .logInfo = Log, .logWarn = Log, .logError = Log, .queryService = Query};
	const D2RL::PluginContext context {.contextSize = D2RL::PluginContextSize, .api = &api};
	plog::Init(&context, "invader owner check");
	if (!InstallQuantityDrops(&context)) ++failures;
	d2r::sig::MissileOwner.address = reinterpret_cast<uint64_t>(&Owner);
	d2r::sig::MissileOwner.state = sigscan::State::Ok;

	// LAN victims 99 and 103, guest Druid 135. The wolf ID and missing native handle are modeled.
	Ai ai {{}, game, guest.id, 0};
	MonsterData data {{}, &ai};
	wolf.data = &data;
	// #3336: the old native-only lookup lost this kill despite a valid AI owner.
	if (Owner(game, wolf.unit()) != nullptr) ++failures;
	for (uint32_t victim : {99U, 103U}) {
		invader.id = victim;
		Check(UnitType::Monster, wolf.id, guest, "Dire Wolf without native handle");
	}
	bolt.ownerType = 1;
	bolt.ownerId = wolf.id;
	Check(UnitType::Missile, bolt.id, invader, "unflagged missile with stale fields");
	bolt.flagsEx = 0x400;
	Check(UnitType::Missile, bolt.id, guest, "missile to AI-owned wolf");
	wolf.ownerType = 0;
	wolf.ownerId = host.id;
	wolf.flagsEx = 0x400;
	Check(UnitType::Monster, wolf.id, guest, "AI owner precedes generic handle");
	wolf.flagsEx = 0;
	ai.game = reinterpret_cast<Game*>(&host);
	Check(UnitType::Monster, wolf.id, invader, "different game");
	ai.game = game;
	ai.id = 108;
	Check(UnitType::Monster, wolf.id, invader, "departed AI owner");
	ai.id = D2RL::Lifecycle::InvalidUnitId;
	Check(UnitType::Monster, wolf.id, invader, "invalid AI owner");
	ai.type = 3;
	ai.id = bolt.id;
	Check(UnitType::Monster, wolf.id, invader, "unsupported AI owner type");
	ai.type = 1;
	ai.id = wolf.id;
	Check(UnitType::Monster, wolf.id, invader, "AI cycle");
	data.ai = nullptr;
	Check(UnitType::Monster, wolf.id, invader, "no AI and unflagged native handle");
	wolf.data = nullptr;
	wolf.flagsEx = 0x400;
	Check(UnitType::Monster, wolf.id, host, "native-only pet");
	for (auto* player : {&guest, &host}) {
		Check(UnitType::Player, player->id, *player, "direct");
		bolt.ownerType = 0;
		bolt.ownerId = player->id;
		Check(UnitType::Missile, bolt.id, *player, "missile");
	}
	Check(UnitType::Player, 108, invader, "departed player");
	Check(UnitType::Invalid, D2RL::Lifecycle::InvalidUnitId, invader, "debug kill");
	// Only the drop's own roll is rolled again: a quest TC is, a plugin's or a skipped roll is not, and one notice pays once
	D2RL::Lifecycle::MonsterDeathEvent event {};
	event.monster.type = UnitType::Monster;
	event.monster.id = invader.id;
	event.killer.type = UnitType::Player;
	event.killer.id = guest.id;
	uint32_t seed[2] {1, 2};
	const DeathContext death {game, invader.unit(), &event, 2, seed};
	const auto extra = [&](const char* name, int expected) {
		rolls = 0;
		QuantityDrops(death);
		if (rolls != expected) {
			std::printf("FAIL %s: %d extra rolls, expected %d\n", name, rolls, expected);
			++failures;
		}
	};
	Notice(World::TreasureSource::Quest, World::TreasureRollAction::Native);
	extra("quest roll", 1);
	extra("the same notice again", 0);
	Notice(World::TreasureSource::Plugin, World::TreasureRollAction::Native);
	extra("a plugin's roll", 0);
	Notice(World::TreasureSource::Monster, World::TreasureRollAction::Skip);
	extra("a skipped roll", 0);
	return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
