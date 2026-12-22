// The inventory gold cap is a flat 5,000,000 at every level, as in PD2 (#2027).
//
// PD2 NOPs D2Common #10049 (1.13c +0x31940, the cap: level (stat 12) x 10000) to `push eax; call 0x102fc790`, which does
// `mov eax, 0x4c4b40; ret 4`. D2R's twin is 0x34b320. D2RLoader 1.4.2 replaced it, so the old byte patch cannot apply:
// a function wrap answers 5,000,000 to every call from D2R.exe (45 sites: pickup, drop, buy and sell, the gold display,
// the mercenary; BRODIABLO/Diablo#1407).
//
// The wrap does not reach D2RLoader's own calls (SDK mutations.h, FunctionWrapRequest). Its stash gold handler (client
// command 0x27) is one: it refuses a withdrawal past the loader's own limit, and a deposit that leaves more than that
// limit SETS THE CARRIED GOLD TO 0. So the same rule wraps command 0x27 and hands such a transfer to the loader's handler
// with amounts its limit accepts, then writes the rest. The handler still does every check (stash in reach, access,
// stash limit, claimed amounts).
//
// Paying an NPC to identify (client command 0x34) is the other: the loader takes the fee off, saves the characters, puts
// the fee back and pays later, and it too SETS CARRIED GOLD ABOVE ITS LIMIT TO 0. The rule holds the gold above that limit
// back while the handler runs. The save in the middle goes to disk, so a hook on the game's save function puts the held
// gold back for the time of that save. All of it goes in, or the cap does not.
#include "common.h"
#include "registry.h"

#include "host_game.h"
#include "log.h"
#include "sig.h"

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <string_view>

namespace goldcap {

constexpr int32_t Cap = 5000000;

enum class Action : uint8_t { Pass, Refuse, Adjust };

// What the loader's handler is given instead of the real transfer: the carried and stash gold it sees, and its amount.
struct Plan {
	Action action = Action::Pass;
	int32_t carried = 0;
	int32_t bank = 0;
	int32_t amount = 0;
	int32_t accepted = 0;  // the carried gold when the handler did the transfer
};

// `limit` is the loader's own carried limit. A transfer it handles correctly by itself passes unchanged.
constexpr auto Withdraw(int32_t carried, int32_t bank, int32_t amount, int32_t limit) noexcept -> Plan {
	if (carried < 0 || amount <= 0 || amount > bank) {
		return {};
	}
	if (int64_t {carried} + amount > Cap) {
		return {Action::Refuse};
	}
	if (limit <= 0 || int64_t {carried} + amount <= limit) {
		return {};
	}
	const int32_t part = std::min(amount, limit);
	return {Action::Adjust, 0, bank - (amount - part), part, part};
}

constexpr auto Deposit(int32_t carried, int32_t bank, int32_t amount, int32_t limit) noexcept -> Plan {
	if (amount <= 0 || amount > carried || carried - amount <= limit) {
		return {};
	}
	return {Action::Adjust, amount, bank, amount, 0};
}

// Command 0x27 stores a withdrawal as amount - 1 and a deposit as its complement (SDK BankGoldCommand).
constexpr auto Encode(int32_t amount, bool deposit) noexcept -> uint32_t {
	const uint32_t value = static_cast<uint32_t>(amount - 1);
	return deposit ? ~value : value;
}
constexpr auto IsDeposit(uint32_t field) noexcept -> bool { return (field >> 31) != 0; }
constexpr auto Amount(uint32_t field) noexcept -> int32_t {
	const uint32_t value = IsDeposit(field) ? ~field : field;
	return value < 0x7fffffffu ? static_cast<int32_t>(value + 1) : 0;
}

}  // namespace goldcap

namespace {

using d2r::At;
using d2r::Game;
using d2r::Unit;
namespace cmd = D2RL::ClientCommands;
namespace mut = D2RL::Mutations;
namespace net = D2RL::Network;

constexpr uint64_t MaxCarriedGold = 0x34b320;  // Game::GetMaxCarriedGold; 1.4.2 leaves no body to find by signature
constexpr uint32_t ReviewedRevision = 1;       // the SDK function list for 1.4.2-beta
constexpr uint32_t StatGold = 14, StatGoldBank = 15;

using MaxCarriedGoldFn = int32_t (*)(Unit*) noexcept;
MaxCarriedGoldFn g_loaderLimit = nullptr;  // null while the wrap is off: the command wrappers then change nothing
std::atomic<bool> g_trace {false};         // `gold-trace on`, a test aid, off at start

// Game 0x406e10 saves every player of the game, then stores the time of the save at +0x5800
constexpr const char* SaveGamePattern = "40 53 48 83 ec 20 33 d2 48 8b d9 e8 ?? ?? ?? ?? e8 ?? ?? ?? ?? 48 89 83 00 58 00 00";
constexpr uint8_t SaveGameEntry[] = {0x40, 0x53, 0x48, 0x83, 0xec, 0x20, 0x33, 0xd2, 0x48, 0x8b, 0xd9};
using SaveGameFn = int64_t (*)(Game*) noexcept;
SaveGameFn g_saveGameOriginal = nullptr;

// Gold taken off a player while the loader's identify handler runs
struct HeldGold {
	Game* game;
	Unit* player;
	int32_t amount;
};
thread_local const HeldGold* t_held = nullptr;

auto FlatCap(Unit*) noexcept -> int32_t {
	return goldcap::Cap;
}

auto Stat(Unit* unit, uint32_t stat) noexcept -> int32_t {
	return d2r::Engine<int32_t (*)(Unit*, uint32_t, uint32_t) noexcept>(d2r::sig::UnitStat)(unit, stat, 0);
}

void SetStat(Unit* unit, uint32_t stat, int32_t value) noexcept {
	d2r::Engine<void (*)(Unit*, uint32_t, int32_t, uint32_t) noexcept>(d2r::sig::SetUnitStat)(unit, stat, value, 0);
}

// The sender's player unit: the client with the command's id, or the only client offline
auto Sender(Game* game, uint32_t clientId) noexcept -> Unit* {
	auto* client = At<uint8_t*>(game, d2r::rva::GameClients);
	const bool only = client != nullptr && At<uint8_t*>(client, d2r::rva::ClientNext) == nullptr;
	for (int n = 0; client != nullptr && n < 64; client = At<uint8_t*>(client, d2r::rva::ClientNext), ++n) {
		if (clientId == net::InvalidClientCommandClientId ? only : At<uint32_t>(client, 0) == clientId) {
			return d2r::Engine<Unit* (*)(void*, int32_t) noexcept>(d2r::sig::ClientUnit)(client, 0);
		}
	}
	return nullptr;
}

auto SaveGame(Game* game) noexcept -> int64_t {
	const HeldGold* held = t_held;
	if (held == nullptr || held->game != game) {
		return g_saveGameOriginal(game);
	}
	const int32_t seen = Stat(held->player, StatGold);
	SetStat(held->player, StatGold, seen + held->amount);
	const int64_t result = g_saveGameOriginal(game);
	if (g_trace.load(std::memory_order_relaxed)) {
		plog::Info("gold-cap: identify saved the character with %d gold", Stat(held->player, StatGold));
	}
	SetStat(held->player, StatGold, seen);
	return result;
}

auto OnIdentify(const D2RL::PluginContext*, const net::ClientCommandRequest* request, void*) noexcept -> net::ClientCommandOutcome {
	Game* game = g_loaderLimit != nullptr ? d2r::FindHostGame().game : nullptr;
	Unit* player = game != nullptr ? Sender(game, request->clientId) : nullptr;
	if (player == nullptr) {
		return net::ClientCommandOutcome::PassThrough;
	}
	const int32_t carried = Stat(player, StatGold), limit = g_loaderLimit(player);
	if (limit <= 0 || carried <= limit) {
		return net::ClientCommandOutcome::PassThrough;
	}
	const HeldGold held {game, player, carried - limit};
	SetStat(player, StatGold, limit);
	t_held = &held;
	const int64_t result = request->callNext(request);
	t_held = nullptr;
	const int32_t after = Stat(player, StatGold) + held.amount;
	SetStat(player, StatGold, after);
	if (g_trace.load(std::memory_order_relaxed)) {
		plog::Info("gold-cap: identify checked, loader limit %d, carried %d -> %d, result %lld", limit, carried, after,
		           static_cast<long long>(result));
	}
	// PassThrough returns the handler's own result. If it never ran, PassThrough would run it now with all the gold.
	return result == net::ClientCommandCallNextError ? net::ClientCommandOutcome::Rejected : net::ClientCommandOutcome::PassThrough;
}

auto OnBankGold(const D2RL::PluginContext*, const net::ClientCommandRequest* request, void*) noexcept -> net::ClientCommandOutcome {
	using goldcap::Action;
	cmd::BankGoldCommand command {};
	if (g_loaderLimit == nullptr || request->bytes == nullptr || request->size != sizeof(command)) {
		return net::ClientCommandOutcome::PassThrough;
	}
	std::memcpy(&command, request->bytes, sizeof(command));
	Game* game = d2r::FindHostGame().game;
	Unit* player = game != nullptr ? Sender(game, request->clientId) : nullptr;
	if (player == nullptr) {
		return net::ClientCommandOutcome::PassThrough;
	}
	// The player's own id names the personal stash, any other id a shared page's unit (type 0 too).
	const bool personal = command.stashId == d2r::Engine<uint32_t (*)(Unit*) noexcept>(d2r::sig::UnitId)(player);
	Unit* stash = personal ? player
	                       : d2r::Engine<Unit* (*)(Game*, int32_t, uint32_t) noexcept>(d2r::sig::FindUnit)(game, 0, command.stashId);
	if (stash == nullptr) {
		return net::ClientCommandOutcome::PassThrough;
	}
	const int32_t carried = Stat(player, StatGold), bank = Stat(stash, StatGoldBank);
	if (command.carriedGold != static_cast<uint32_t>(carried) || command.bankGold != static_cast<uint32_t>(bank)) {
		return net::ClientCommandOutcome::PassThrough;  // the handler refuses stale amounts itself
	}
	const bool deposit = goldcap::IsDeposit(command.amount);
	const int32_t amount = goldcap::Amount(command.amount), limit = g_loaderLimit(player);
	const goldcap::Plan plan = deposit ? goldcap::Deposit(carried, bank, amount, limit) : goldcap::Withdraw(carried, bank, amount, limit);
	if (plan.action == Action::Pass) {
		return net::ClientCommandOutcome::PassThrough;
	}
	const char* kind = deposit ? "deposit" : "withdrawal";
	if (plan.action == Action::Refuse || !net::HasClientCommandRequestField(request, net::ClientCommandRequestCallNextWithFieldEnd)) {
		if (g_trace.load(std::memory_order_relaxed)) {
			plog::Info("gold-cap: stash %s of %d refused, carried %d, cap %d", kind, amount, carried, goldcap::Cap);
		}
		return net::ClientCommandOutcome::Rejected;
	}
	command.carriedGold = static_cast<uint32_t>(plan.carried);
	command.bankGold = static_cast<uint32_t>(plan.bank);
	command.amount = goldcap::Encode(plan.amount, deposit);
	SetStat(player, StatGold, plan.carried);
	if (plan.bank != bank) {
		SetStat(stash, StatGoldBank, plan.bank);
	}
	uint8_t bytes[sizeof(command)];
	std::memcpy(bytes, &command, sizeof(command));
	const int64_t result = request->callNextWith(request, bytes, sizeof(bytes));
	const bool done = result != net::ClientCommandCallNextError && Stat(player, StatGold) == plan.accepted;
	if (!done && plan.bank != bank) {
		SetStat(stash, StatGoldBank, bank);
	}
	const int32_t after = done ? (deposit ? carried - amount : carried + amount) : carried;
	SetStat(player, StatGold, after);
	if (g_trace.load(std::memory_order_relaxed)) {
		plog::Info("gold-cap: stash %s of %d %s, loader limit %d, carried %d -> %d, stash %d -> %d", kind, amount,
		           done ? "done" : "refused by the loader", limit, carried, after, bank, Stat(stash, StatGoldBank));
	}
	return done ? net::ClientCommandOutcome::Done : net::ClientCommandOutcome::Rejected;
}

auto GoldTraceCommand(D2R::Game::Client*, const D2RL::ConsoleCommandContext* command, void*) noexcept -> D2RL::ConsoleCommandResult {
	if (command == nullptr || command->plugin == nullptr) {
		return D2RL::ConsoleCommandResult::Failed;
	}
	const std::string_view args = command->args != nullptr ? command->args : "";
	if (args != "on" && args != "off") {
		command->plugin->WriteConsoleMessage("gold-trace: usage `gold-trace on|off`");
		return D2RL::ConsoleCommandResult::Failed;
	}
	g_trace.store(args == "on", std::memory_order_relaxed);
	command->plugin->WriteConsoleMessage(args == "on" ? "gold-trace: on" : "gold-trace: off");
	return D2RL::ConsoleCommandResult::Handled;
}

// Each returns null on success, else the reason
auto HookSaveGame(const D2RL::PluginContext* context) noexcept -> const char* {
	uint64_t save = 0;
	if (sigscan::ScanUnique(context->exeBase, SaveGamePattern, 0, &save) != 1) {
		return "the game's save function was not found";
	}
	return context->InstallInlineHook(save, SaveGameEntry, sizeof(SaveGameEntry), SaveGame, &g_saveGameOriginal)
	           ? nullptr
	           : "the game's save function not hooked";
}

auto WrapCommands(const D2RL::PluginContext* context) noexcept -> const char* {
	for (const auto* sig : {&d2r::sig::UnitStat, &d2r::sig::SetUnitStat, &d2r::sig::UnitId, &d2r::sig::FindUnit,
	                        &d2r::sig::ClientUnit, &d2r::sig::GameKey, &d2r::sig::GameById}) {
		if (sig->state != sigscan::State::Ok) {
			return "a game function was not found";
		}
	}
	const D2RL::NetworkService* network = nullptr;
	if (context->QueryService(&network) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasNetworkServiceField(network, D2RL::NetworkServiceWrapClientCommandFieldEnd)) {
		return "no client command wrappers";
	}
	const net::ClientCommandWrapperRegistration bank {
		.structSize = net::ClientCommandWrapperRegistrationSize, .opcode = cmd::BankGoldOpcode, .callback = OnBankGold};
	const net::ClientCommandWrapperRegistration identify {
		.structSize = net::ClientCommandWrapperRegistrationSize, .opcode = cmd::IdentifyTransactionOpcode, .callback = OnIdentify};
	net::ClientCommandWrapperHandle handle = net::InvalidClientCommandWrapperHandle;
	if (network->wrapClientCommand(context, &bank, &handle) != net::Result::Success) {
		return "command 0x27 not wrapped";
	}
	return network->wrapClientCommand(context, &identify, &handle) == net::Result::Success ? nullptr : "command 0x34 not wrapped";
}

auto WrapMaxCarriedGold(const D2RL::PluginContext* context) noexcept -> const char* {
	const D2RL::MutationService* mutations = nullptr;
	if (context->QueryService(&mutations) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasMutationServiceField(mutations, D2RL::MutationServiceGetFunctionWrapNextFieldEnd)) {
		return "no function wraps on this loader";
	}
	mut::TransactionHandle transaction = 0;
	if (mutations->beginTransaction(context, &transaction) != mut::Result::Success) {
		return "no transaction";
	}
	const mut::FunctionWrapRequest request {.structSize = mut::FunctionWrapRequestSize, .functionRva = MaxCarriedGold,
	                                        .expectedRevision = ReviewedRevision, .wrapper = reinterpret_cast<void*>(&FlatCap)};
	mut::OperationHandle operation = 0;
	mut::CommitResult result {.structSize = mut::CommitResultSize};
	if (mutations->stageFunctionWrap(context, transaction, &request, &operation) != mut::Result::Success ||
	    mutations->commit(context, transaction, &result) != mut::Result::Success) {
		mutations->cancelTransaction(context, transaction);
		return "GetMaxCarriedGold not wrapped";
	}
	void* next = nullptr;
	if (mutations->getFunctionWrapNext(context, transaction, operation, &next) != mut::Result::Success || next == nullptr) {
		if (D2RL::HasMutationServiceField(mutations, D2RL::MutationServiceRevertTransactionFieldEnd)) {
			mutations->revertTransaction(context, transaction);
		}
		return "the loader's own limit is not readable";
	}
	g_loaderLimit = reinterpret_cast<MaxCarriedGoldFn>(next);
	return nullptr;
}

}  // namespace

auto InstallGoldCap(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> bool {
	const char* why = HookSaveGame(context);
	if (why == nullptr) {
		why = WrapCommands(context);
	}
	if (why == nullptr) {
		why = WrapMaxCarriedGold(context);
	}
	char line[128];
	std::snprintf(line, sizeof(line), "gold-cap: pd2 %d %s%s", goldcap::Cap, why == nullptr ? "on" : "FAILED: ", why == nullptr ? "" : why);
	plog::Info("%s", line);
	const size_t used = std::strlen(report);
	if (used < reportSize) {
		std::snprintf(report + used, reportSize - used, "; %s", line);
	}
	if (!context->RegisterConsoleCommand("gold-trace", GoldTraceCommand,
	                                     "`gold-trace on|off` (dev) logs each stash gold transfer and NPC identify above the loader's carried gold limit.")) {
		plog::Warn("gold-trace: the console command is not registered");
	}
	return why == nullptr;
}

PD2R_RULE(InstallGoldCap, 50)
