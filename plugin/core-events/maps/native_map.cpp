// Native PD2 maps, B0 (#2359): the signatures the native parts read (native_map.h).
// Hooks nothing: the nativemaps part resolves the entries, proves each matches once, and logs them.
#include "native_map.h"

#include "part_registry.h"

#include <cstdio>
#include <iterator>

namespace {

// The toolkit's entries (d2r::Bind resolved them) and this file's own
sigscan::Entry* const Entries[] = {&d2r::sig::ItemSpellCheck, &d2r::sig::ItemSpellUse, &d2r::sig::OpenRedPortal,
                                   &d2r::sig::GameCounter, &d2r::sig::PlayerTick};

// One entry as "<name> 0x<rva> x<matches>": the cache gives known builds their rva without a scan, so the pattern is
// scanned again here to show it is unique on this image.
auto Describe(const D2RL::PluginContext* context, const sigscan::Entry& e, char* out, size_t size) noexcept -> bool {
	uint64_t rva = 0;
	const int matches = sigscan::ScanUnique(context->exeBase, e.pattern, e.kind == sigscan::Kind::Code ? e.at : 0, &rva);
	const bool ok = e.state == sigscan::State::Ok && matches == 1;
	std::snprintf(out, size, "%s 0x%llx x%d%s", e.name, static_cast<unsigned long long>(e.rva), matches,
	              ok ? "" : e.state == sigscan::State::Ok ? " (not unique)" : " (unresolved)");
	return ok;
}

void InstallNativeMapsPart(const D2RL::PluginContext* context, char* report, size_t size) noexcept {
	int ok = 0;
	size_t used = static_cast<size_t>(std::snprintf(report, size, "native maps: on, signatures"));
	for (const sigscan::Entry* e : Entries) {
		char one[96];
		ok += Describe(context, *e, one, sizeof(one)) ? 1 : 0;
		used += used < size ? static_cast<size_t>(std::snprintf(report + used, size - used, " %s", one)) : 0;
	}
	if (used < size) {
		std::snprintf(report + used, size - used, "; %d/%zu resolve once", ok, std::size(Entries));
	}
}

// Order 5: before every other native part
parts::PartReg r5(5, "nativemaps", InstallNativeMapsPart);

}  // namespace
