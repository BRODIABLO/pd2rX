// pd2rX (BRODIABLO/Diablo#1997): a missile whose owner left the game starts no sub-missiles.
// D2R's srvhit 4 (0x45ddb0) names the missile's owner as the source of HitSubMissile1-4 without checking that there is one, and
// the create call stops the host's game on it (Missiles.cpp:202 ptCreate->hSource). A guest who leaves with the missile in
// the air is enough.
#include "shared.h"

#include "../sdk_functions/sdk_functions.h"
#include "../skill/registry.h"
#include "sig.h"

namespace {
constexpr int StockSlot = 4;  // Freezing Arrow, Claws of Thunder's bolt, Royal Strike's meteor
constexpr int32_t EndMissile = 1;  // srvhit 4's own answer without a missile row
MissileSrvHitFn g_stock = nullptr;
}  // namespace

auto missiles::HitSubMissiles(Game* game, Unit* missile, Unit* hit) noexcept -> int32_t {
	if (game == nullptr || missile == nullptr ||
	    d2r::Engine<Unit* (*)(Game*, Unit*) noexcept>(d2r::sig::MissileOwner)(game, missile) == nullptr) {
		return EndMissile;
	}
	return d2r::Engine<MissileSrvHitFn>(d2r::sig::SrvHitSubMissiles)(game, missile, hit);
}

auto InstallSubMissileOwner(const D2RL::PluginContext*, char* report, size_t reportSize) noexcept -> bool {
	const bool ok = d2r::sig::MissileOwner.state == sigscan::State::Ok && d2r::sig::SrvHitSubMissiles.state == sigscan::State::Ok &&
	                sdk_functions::Wrap<MissileSrvHitFn>(d2r::sig::MissileSrvHitTable, StockSlot, g_stock, &HitSubMissiles);
	plog::Info("sub-missiles need an owner%s", ok ? "" : " FAILED");
	const size_t used = std::strlen(report);
	if (used < reportSize) {
		std::snprintf(report + used, reportSize - used, "; sub-missiles need an owner%s", ok ? "" : " FAILED");
	}
	return ok;
}

PD2R_RULE(InstallSubMissileOwner, 10190)
