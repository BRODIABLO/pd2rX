// Decoy's SQ missile cadence can change mid-burst when it is chilled (#2156).
// PluginSDK has no client missile or HD skill-step notification service. Its
// mutation API wraps Strafe's resolved client slot and leaves missile creation
// to the original callback.
#include "registry.h"

#include <cstdio>
#include <iterator>

namespace {
using d2r::At;
using d2r::Unit;
using ClientSkill = int32_t (*)(Unit*, int32_t, int32_t) noexcept;

constexpr uint32_t MonsterUnit = 1;
constexpr int32_t DecoyClass = 949;
constexpr int32_t DecoyStrafe = 557;
constexpr uint64_t StrafeClientSlot = 20;
constexpr size_t SkillList = 0x100;
constexpr size_t ActiveSkill = 0x18;
constexpr size_t ArrowsRemaining = 0x24;
constexpr size_t SkillStepListeners = 0x288;

sigscan::Entry ClientDoTable {"DecoyClientDoTable", "skills", sigscan::Kind::Rip, 11, 15,
	"48 0f bf 83 4c 01 00 00 4c 8d 0d ?? ?? ?? ?? 4d 8b 0c c1 4d 85 c9 0f 84"};
sigscan::Entry VanillaStrafe {"DecoyVanillaClientStrafe", "skills", sigscan::Kind::Code, 0, 0,
	"48 89 5c 24 20 55 56 57 41 54 41 55 41 56 41 57 48 8d 6c 24 e0 48 81 ec 20 01 00 00 48 8b 05 ?? ?? ?? ?? 48 33 c4 48 89 45 10 41 8b f0"};
// The stock Strafe step-1 call site identifies both functions. Several other
// animation event dispatchers have the same prologue.
constexpr char PresentationCallSite[] =
	"c6 44 24 6c 01 e8 ?? ?? ?? ?? 48 8d 54 24 58 48 8d 88 88 02 00 00 e8 ?? ?? ?? ?? b8 01 00 00 00 eb 02";
sigscan::Entry AnimationDispatcher {"DecoyClientAnimationDispatcher", "skills", sigscan::Kind::Rip, 23, 27, PresentationCallSite};
sigscan::Entry ClientContext {"DecoyAnimationClientContext", "skills", sigscan::Kind::Rip, 6, 10, PresentationCallSite};
ClientSkill original = nullptr;

struct PresentationStep {
	Unit* unit;
	int32_t skill;
	int32_t step;
	int32_t facing;
	uint8_t restart;
};
static_assert(offsetof(PresentationStep, restart) == 20);

auto UsedSkill(Unit* unit) noexcept -> void* {
	auto* list = At<void*>(unit, SkillList);
	return list ? At<void*>(list, ActiveSkill) : nullptr;
}

auto Strafe(Unit* unit, int32_t skill, int32_t level) noexcept -> int32_t {
	if (!unit || skill != DecoyStrafe || At<uint32_t>(unit, 0) != MonsterUnit ||
	    At<int32_t>(unit, d2r::rva::UnitClassId) != DecoyClass) {
		return original(unit, skill, level);
	}
	auto* used = UsedSkill(unit);
	const int32_t remaining = used ? At<int32_t>(used, ArrowsRemaining) : 0;
	const auto result = original(unit, skill, level);
	if ((remaining != 1 && remaining != 2) || UsedSkill(unit) != used ||
	    At<int32_t>(used, ArrowsRemaining) != remaining - 1) {
		return result;
	}
	// Strafe decrements the count after requesting a missile. Its optional
	// retarget sends step 1 inside the callback. Steps 2 and 3 select our
	// release poses after that request, even when the retarget finds no unit.
	auto* client = d2r::Engine<uint8_t* (*)() noexcept>(ClientContext)();
	if (client) {
		const int32_t step = remaining == 2 ? 2 : 3;
		const PresentationStep event{unit, skill, step, -1, 1};
		d2r::Engine<void (*)(void*, const PresentationStep*) noexcept>(AnimationDispatcher)(client + SkillStepListeners, &event);
	}
	return result;
}
}  // namespace

auto InstallDecoyStrafeHD(const D2RL::PluginContext* context, char* report, size_t reportSize) noexcept -> bool {
	if (d2r::imageBase != context->exeBase) {
		return false;
	}
	sigscan::Entry* entries[]{&ClientDoTable, &VanillaStrafe, &AnimationDispatcher, &ClientContext};
	sigscan::Resolve(entries, std::size(entries), context->exeBase, nullptr, 0);
	if (d2r::sig::CltDoTable.state == sigscan::State::Ok) {  // also right on 1.4.2 (sdk_functions.cpp, Diablo#1416)
		ClientDoTable.state = sigscan::State::Ok;
		ClientDoTable.rva = d2r::sig::CltDoTable.rva;
		ClientDoTable.address = d2r::sig::CltDoTable.address;
	}
	for (const auto* entry : entries) {
		if (entry->state != sigscan::State::Ok) {
			std::snprintf(report, reportSize, "unresolved %s", entry->name);
			return false;
		}
	}
	const auto slot = ClientDoTable.rva + StrafeClientSlot * sizeof(uint64_t);
	const auto pointer = At<uint64_t>(reinterpret_cast<const void*>(context->exeBase + slot), 0);
	if (pointer != VanillaStrafe.address) {
		std::snprintf(report, reportSize, "Strafe client slot mismatch");
		return false;
	}
	original = reinterpret_cast<ClientSkill>(pointer);
	return context->PatchWriteU64(slot, &pointer, sizeof(pointer), reinterpret_cast<uint64_t>(&Strafe));
}

PD2R_RULE(InstallDecoyStrafeHD, 510)
