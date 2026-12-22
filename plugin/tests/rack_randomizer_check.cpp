// The rack randomizer's native check and roll (BRODIABLO/Diablo#1410): a moved operand of an audited function is accepted,
// any other changed byte is refused, an unknown image turns the rule off with a reason, and only an offline rack roll gets
// the private seed.
#include "../core-rules/skill/rack_randomizer.cpp"

#include <cstring>
#include <string>
#include <vector>

namespace {

int g_failures = 0;
std::string g_log;

void Check(bool ok, const char* what) {
	std::printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
	g_failures += ok ? 0 : 1;
}

void Log(const D2RL::PluginContext*, const char* line) noexcept {
	g_log += line;
	g_log += '\n';
}

struct Byte {
	uint8_t value;
	bool fixed;
};

auto Bytes(const char* pattern) -> std::vector<Byte> {
	std::vector<Byte> out;
	for (const char* p = pattern; *p != 0; p += p[2] == ' ' ? 3 : 2) {
		out.push_back(p[0] == '?' ? Byte {0, false} : Byte {static_cast<uint8_t>(std::strtoul(std::string(p, 2).c_str(), nullptr, 16)), true});
	}
	return out;
}

auto Accepts(const std::vector<uint8_t>& code, const BodyAudit& audit) -> bool {
	return MatchesBody(reinterpret_cast<uintptr_t>(code.data()), audit);
}

// The candidate filter's signature is its whole body, so it stands in for every audited function.
void AuditedBody() {
	const std::vector<Byte> filter = Bytes(CriteriaPattern);
	Check(filter.size() == CriteriaFilter.size && PatternBytes(CriteriaPattern) == filter.size(), "the filter signature covers the audited size");
	std::vector<uint8_t> code;
	for (const Byte& b : filter) {
		code.push_back(b.value);
	}
	Check(Accepts(code, CriteriaFilter), "the audited filter is accepted");
	bool moved = true;
	bool refused = true;
	for (size_t i = 0; i < code.size(); ++i) {
		code[i] ^= 0x5A;
		(filter[i].fixed ? refused : moved) &= Accepts(code, CriteriaFilter) != filter[i].fixed;
		code[i] ^= 0x5A;
	}
	Check(moved, "a moved call operand is accepted (another loader build)");
	Check(refused, "every other changed byte is refused (another contract)");
	Check(!MatchesBody(0x10, CriteriaFilter), "unreadable code is refused");
	for (const BodyAudit* audit : {&ArmorDrop, &WeaponDrop, &CriteriaFilter, &ArmorSelector, &WeaponSelector, &Rng}) {
		bool inside = audit->size <= MaxBody;
		for (const uint16_t operand : audit->operands) {
			inside = inside && operand + sizeof(int32_t) <= audit->size;
		}
		Check(inside, "an audit's operands lie inside its function");
	}
	Check(PatternBytes(ArmorDropPattern) <= ArmorDrop.size && PatternBytes(WeaponDropPattern) <= WeaponDrop.size,
	      "the thunk call lies inside the audited drop function");
}

int g_transactions = 0;
D2RL::MutationService g_mutations {};

auto QueryMutations(const D2RL::PluginContext*, D2RL::ServiceId, uint32_t, const void** service) noexcept -> D2RL::ServiceQueryResult {
	*service = &g_mutations;
	return D2RL::ServiceQueryResult::Success;
}

// This test's own executable is an image none of the signatures match.
void UnknownImage() {
	g_mutations.serviceSize = D2RL::MutationServiceSize;
	g_mutations.serviceVersion = D2RL::MutationService::AbiVersion;
	g_mutations.beginTransaction = [](const D2RL::PluginContext*, D2RL::Mutations::TransactionHandle*) noexcept {
		++g_transactions;
		return D2RL::Mutations::Result::Success;
	};
	g_mutations.stageBytePatch = [](const D2RL::PluginContext*, D2RL::Mutations::TransactionHandle, const D2RL::Mutations::BytePatchRequest*,
	                                D2RL::Mutations::OperationHandle*) noexcept { return D2RL::Mutations::Result::Success; };
	g_mutations.commit = [](const D2RL::PluginContext*, D2RL::Mutations::TransactionHandle, D2RL::Mutations::CommitResult*) noexcept {
		return D2RL::Mutations::Result::Success;
	};
	g_mutations.cancelTransaction = [](const D2RL::PluginContext*, D2RL::Mutations::TransactionHandle) noexcept {
		return D2RL::Mutations::Result::Success;
	};
	// Static: the logger keeps the context after this returns.
	static const D2RL::PluginApi api {.apiSize = D2RL::PluginApiSize, .logInfo = Log, .logWarn = Log, .logError = Log, .queryService = QueryMutations};
	static const D2RL::PluginContext context {.contextSize = D2RL::PluginContextSize,
	                                   .api = &api,
	                                   .exeBase = reinterpret_cast<uint64_t>(GetModuleHandleW(nullptr))};
	plog::Init(&context, "core-rules");
	char report[256] = "";
	Check(!InstallRackRandomizer(&context, report, sizeof(report)), "an unknown image turns the rule off");
	Check(std::strcmp(report, "rack randomizer FAILED (native mode or RNG contract differs)") == 0, "the report says why");
	Check(g_log.find("rack randomizer: off (native mode or RNG contract differs)") != std::string::npos, "the log says why");
	Check(g_transactions == 0 && g_originalArmor == nullptr && g_originalWeapon == nullptr, "nothing is patched");

	g_log.clear();
	const HMODULE noExports = GetModuleHandleW(nullptr);
	Check(AdmitRack(noExports, g_weapon, 0) == nullptr &&
	          g_log.find("a weapon rack picker SelectWeaponDropRow: D2RCore does not export it") != std::string::npos,
	      "a refused picker is named with its reason");
}

struct Call {
	const void* game;
	Seed* rng;
	Seed seed;
	int level, type, ignoreRarity;
};
Call g_call {};
int g_row = 12;

int __fastcall Stock(const void* game, Seed* rng, int level, int type, int ignoreRarity) {
	g_call = {game, rng, rng != nullptr ? *rng : 0, level, type, ignoreRarity};
	if (rng != nullptr) {
		*rng += 1;  // the stock picker advances the seed it is given
	}
	return g_row;
}

void Rolls() {
	std::array<uint8_t, 0x110> game {};
	game[GameModeOffset] = OfflineGameMode;
	g_exeBase = 0x10000;
	g_weapon.returnRva = 0x234;
	const auto rack = reinterpret_cast<const void*>(g_exeBase + g_weapon.returnRva);
	const auto roll = [&](const void* caller, Seed* room) { return SelectBase(Stock, g_weapon, g_reportedWeapon, caller, game.data(), room, 23, -1, 1); };
	constexpr Seed Room = 0x0000029A12345678;

	Seed room = Room;
	g_log.clear();
	roll(rack, &room);
	roll(rack, &room);
	Check(g_log == "core-rules: rack randomizer: a weapon rack selected a base using a private RNG\n",
	      "with the trace off, only the first pick of a kind logs, without the details");
	g_log.clear();
	SetRackTrace(true);
	Check(roll(rack, &room) == 12, "the stock row is returned");
	Check(g_call.game == game.data() && g_call.level == 23 && g_call.type == -1 && g_call.ignoreRarity == 1,
	      "game, item level, type and rarity flag reach the stock picker unchanged");
	const Seed first = g_call.seed;
	Check(g_call.rng != &room && first != Room && room == Room, "the pick uses a private seed and leaves the room seed alone");
	roll(rack, &room);
	Check(g_call.seed != first, "the next pick uses another seed");
	Check(g_log.find("a weapon rack selected a base using a private RNG (row 12, item level 23, type -1, ignore rarity 1, "
	                 "room seed 0x0000029A12345678)") != std::string::npos, "the trace line names the row, the limits and the room seed");
	Check(std::count(g_log.begin(), g_log.end(), '\n') == 2, "with the trace on, every pick logs one line");

	g_log.clear();
	g_row = -1;
	Check(roll(rack, &room) == -1 && g_log.empty(), "no candidate stays no candidate, with no roll line");
	g_row = 12;
	roll(reinterpret_cast<const void*>(g_exeBase + 0x999), &room);
	Check(g_call.rng == &room && room == Room + 1 && g_log.empty(), "another caller keeps the room seed");
	room = Room;
	game[GameModeOffset] = 1;
	roll(rack, &room);
	Check(g_call.rng == &room && g_log.empty(), "a game that is not offline keeps the room seed");
	game[GameModeOffset] = OfflineGameMode;
	roll(rack, nullptr);
	Check(g_call.rng == nullptr, "no room seed passes through");
	SetRackTrace(false);
	g_log.clear();
	roll(rack, &room);
	Check(g_log.empty(), "the trace turned off stops the lines");
}

}  // namespace

int main() {
	AuditedBody();
	UnknownImage();
	Rolls();
	std::printf("%d failure(s)\n", g_failures);
	return g_failures == 0 ? 0 : 1;
}
