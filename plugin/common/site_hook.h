// core-rules: site hooks through the SDK's MutationService (stageSiteHook): a callback at one instruction inside a D2R function, for
// code whose neighbourhood D2RLoader rewrote. Sites are found by signature, and one call's sites go in together or not at
// all (BRODIABLO/Diablo#1435).
#pragma once

#include "sig.h"

#include <D2RLPlugin/api.h>
#include <D2RLPlugin/mutations.h>

#include <cstddef>
#include <cstdint>
#include <cstdio>

namespace sitehook {

struct Site {
	const char* name;
	const char* pattern;
	int offset;     // from the match to the site
	uint32_t size;  // whole instructions, 5 to 32 bytes; no code may jump past the first one
	D2RL::Mutations::SiteHookCallback callback;
};

// False with the reason in `why` when a site is not found or D2RLoader refuses one; nothing is hooked then.
inline auto Install(const D2RL::PluginContext* context, const Site* sites, size_t count, char* why, size_t whySize) noexcept -> bool {
	namespace mut = D2RL::Mutations;
	const D2RL::MutationService* mutations = nullptr;
	if (context->QueryService(&mutations) != D2RL::ServiceQueryResult::Success ||
	    !D2RL::HasMutationServiceField(mutations, D2RL::MutationServiceStageSiteHookFieldEnd)) {
		std::snprintf(why, whySize, "no site hook service");
		return false;
	}
	mut::TransactionHandle transaction = 0;
	mut::Result result = mutations->beginTransaction(context, &transaction);
	if (result != mut::Result::Success) {
		std::snprintf(why, whySize, "transaction result %u", static_cast<unsigned>(result));
		return false;
	}
	for (size_t i = 0; i < count; ++i) {
		const Site& site = sites[i];
		uint64_t rva = 0;
		const int matches = sigscan::ScanUnique(context->exeBase, site.pattern, site.offset, &rva);
		if (matches != 1) {
			std::snprintf(why, whySize, "%s has %d matches", site.name, matches);
			mutations->cancelTransaction(context, transaction);
			return false;
		}
		// The pattern checked the instructions; a call's distance in them is this image's own
		const mut::SiteHookRequest request {.structSize = mut::SiteHookRequestSize,
		                                    .rva = rva,
		                                    .expectedBytes = reinterpret_cast<const void*>(context->exeBase + rva),
		                                    .expectedSize = site.size,
		                                    .callback = site.callback};
		mut::OperationHandle operation = 0;
		result = mutations->stageSiteHook(context, transaction, &request, &operation);
		if (result != mut::Result::Success) {
			std::snprintf(why, whySize, "%s refused, result %u", site.name, static_cast<unsigned>(result));
			mutations->cancelTransaction(context, transaction);
			return false;
		}
	}
	mut::CommitResult commit {.structSize = mut::CommitResultSize};
	result = mutations->commit(context, transaction, &commit);
	if (result != mut::Result::Success) {
		std::snprintf(why, whySize, "commit result %u, reason %u", static_cast<unsigned>(result),
		              static_cast<unsigned>(commit.failureReason));
		mutations->cancelTransaction(context, transaction);
		return false;
	}
	return true;
}

}  // namespace sitehook
