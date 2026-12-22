// PD2's critical and deadly strike (BRODIABLO/Diablo#1408): one roll, crit first, both caps; the missile roll goes through
// the SDK's function wrap and turns off alone with a reason; the melee block's patch leaves the loader's bytes alone; the
// trace tells a hit doubled once from one doubled twice.
#include "../core-rules/item/strikes.cpp"
#include "../core-rules/item/missile_strikes.cpp"

#include <vector>

// Defined in the item files this check does not build
auto HandStatSum(Unit*, uint32_t) noexcept -> int32_t { return 0; }
auto PatchBytesTogether(const D2RL::PluginContext*, const D2RL::Mutations::BytePatchRequest*, size_t) noexcept -> bool { return false; }

namespace {

namespace mut = D2RL::Mutations;
int g_failures = 0;

void Check(bool ok, const char* what) {
	std::printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
	g_failures += ok ? 0 : 1;
}

struct Draws {
	std::vector<int32_t> values;
	size_t used = 0;
	auto operator()() noexcept -> int32_t { return values[used++]; }
};

auto Pick(int32_t crit, int32_t deadly, int32_t maxDeadly, Draws& draws) -> Strike {
	return PickStrike(crit, deadly, maxDeadly, [&draws] { return draws(); });
}

void Rule() {
	Draws hit {{29}};
	Check(Pick(30, 90, 10, hit).kind == 1 && hit.used == 1, "a critical strike wins and draws no deadly strike roll");
	Draws deadly {{30, 84}};
	Strike s = Pick(30, 90, 10, deadly);
	Check(s.kind == 2 && s.dsChance == 85 && s.dsCap == 85, "after a failed crit, deadly strike is capped at 75 + its maximum");
	Draws miss {{75, 75}};
	s = Pick(100, 100, 0, miss);
	Check(s.kind == 0 && s.critChance == 75 && s.dsChance == 75, "both chances stop at 75");
	Draws none {{}};
	Check(Pick(0, 0, 0, none).kind == 0 && Pick(-5, 0, 20, none).kind == 0 && none.used == 0, "no chance draws no roll");
	Draws only {{0}};
	Check(Pick(0, 1, 0, only).kind == 2 && only.used == 1, "deadly strike alone draws once");
}

mut::FunctionWrapRequest g_request {};
mut::Result g_commit = mut::Result::Success;
int g_cancelled = 0;
D2RL::MutationService g_mutations {};

auto Query(const D2RL::PluginContext*, D2RL::ServiceId, uint32_t, const void** service) noexcept -> D2RL::ServiceQueryResult {
	*service = &g_mutations;
	return D2RL::ServiceQueryResult::Success;
}

void Wrap() {
	g_mutations.serviceSize = D2RL::MutationServiceSize;
	g_mutations.serviceVersion = D2RL::MutationService::AbiVersion;
	g_mutations.beginTransaction = [](const D2RL::PluginContext*, mut::TransactionHandle*) noexcept { return mut::Result::Success; };
	g_mutations.stageFunctionWrap = [](const D2RL::PluginContext*, mut::TransactionHandle, const mut::FunctionWrapRequest* request,
	                                   mut::OperationHandle*) noexcept {
		g_request = *request;
		return mut::Result::Success;
	};
	g_mutations.commit = [](const D2RL::PluginContext*, mut::TransactionHandle, mut::CommitResult* result) noexcept {
		result->failureReason = g_commit == mut::Result::Success ? mut::FailureReason::None : mut::FailureReason::RevisionMismatch;
		return g_commit;
	};
	g_mutations.cancelTransaction = [](const D2RL::PluginContext*, mut::TransactionHandle) noexcept {
		++g_cancelled;
		return mut::Result::Success;
	};
	static const D2RL::PluginApi api {.apiSize = D2RL::PluginApiSize, .queryService = Query};
	static const D2RL::PluginContext context {.contextSize = D2RL::PluginContextSize, .api = &api};
	char why[80] = "";
	Check(WrapMissileRoll(&context, why, sizeof(why)) && why[0] == 0, "the missile roll is wrapped");
	Check(g_request.structSize == mut::FunctionWrapRequestSize && g_request.functionRva == 0x3ba820 && g_request.expectedRevision == 1 &&
	          g_request.wrapper == reinterpret_cast<void*>(&MissileStrike) && g_request.flags == 0 && g_request.priority == 0,
	      "the wrap names the missile roll and the reviewed revision");
	g_commit = mut::Result::Unsupported;
	Check(!WrapMissileRoll(&context, why, sizeof(why)) && std::strstr(why, "FAILED (wrap result") != nullptr &&
	          std::strstr(why, "reason 14") != nullptr && g_cancelled == 1, "another revision is refused, with the reason");
	g_mutations.serviceSize = D2RL::MutationServiceStageRelayFieldEnd;
	Check(!WrapMissileRoll(&context, why, sizeof(why)) && std::strcmp(why, " FAILED (no function wrap service)") == 0,
	      "a loader without the service is named");
	Check(MissileStrike(nullptr, nullptr) == 0, "no unit, no strike");
}

void MeleePatch() {
	uint8_t stub[22], tail[7];
	WeaponCritPatch(stub, tail, 0x1122334455667788, 0x44c320, 0x44c3d9);
	const uint8_t wantStub[22] = {0x48, 0x8b, 0xce, 0x48, 0x8b, 0xd7, 0x45, 0x8b, 0xc6, 0x48, 0xb8,
	                              0x88, 0x77, 0x66, 0x55, 0x44, 0x33, 0x22, 0x11, 0xeb, 0x09, 0x90};
	const uint8_t wantTail[7] = {0xff, 0xd0, 0xe9, 0x94, 0x00, 0x00, 0x00};  // 0x44c345 + 0x94 = 0x44c3d9
	Check(std::memcmp(stub, wantStub, sizeof(stub)) == 0, "the stub loads the arguments and jumps to its tail");
	Check(std::memcmp(tail, wantTail, sizeof(tail)) == 0, "the tail calls PD2's roll and leaves for the block's end");
	Check(sizeof(stub) == sizeof(CritStubStock) && sizeof(stub) <= 0x16 && CritTailAt >= 0x16 + 8,
	      "the 8 bytes the loader patches (0x44c336) are not touched");
}

void Trace() {
	Check(InRange(1000, 1000, 1000, 0, 1) && InRange(2000, 1000, 1000, 0, 2), "a plain hit and a hit doubled once are in range");
	Check(!InRange(4000, 1000, 1000, 0, 2), "a hit doubled twice is out of range");
	Check(!InRange(2000, 1000, 1000, 0, 1) && !InRange(1000, 1000, 1000, 0, 2), "a strike without its double, or the reverse, is out of range");
	Check(InRange(3000, 1000, 2000, 50, 2) && !InRange(2999, 1000, 2000, 50, 2), "the missile's damage percent counts");
}

}  // namespace

int main() {
	Rule();
	Wrap();
	MeleePatch();
	Trace();
	std::printf("%d failure(s)\n", g_failures);
	return g_failures == 0 ? 0 : 1;
}
