// Host self-check of the PD2R parts registry with parts that have `uses` (#1081): the registration keeps the part, and
// plugin-common's parts::SkipReason (the rule the toolkit tests) installs it when every entry resolved. Also an
// engine-free part and the parts::Counted adapter (#2873). No game.
//   cmake -S plugin -B plugin/build-checks -A x64 && cmake --build plugin/build-checks --config Release --target parts_uses_check
#include "part_registry.h"

#include <cstdio>
#include <cstring>

namespace {

int g_failures = 0;
int g_installs = 0;

void Check(bool ok, const char* what) {
	std::printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
	g_failures += ok ? 0 : 1;
}

void InstallProbe(const D2RL::PluginContext*, char* report, size_t size) noexcept {
	++g_installs;
	std::snprintf(report, size, "on");
}

sigscan::Entry g_resolved {"ProbeResolved", "test", sigscan::Kind::Code, 0, 0, ""};
sigscan::Entry g_missing {"ProbeMissing", "test", sigscan::Kind::Code, 0, 0, ""};
sigscan::Entry* const ResolvedUses[] = {&g_resolved};
sigscan::Entry* const MixedUses[] = {&g_resolved, &g_missing};

auto CountProbe(const D2RL::PluginContext*, char* report, size_t size) noexcept -> int {
	std::snprintf(report, size, "probe rules");
	return 2;
}

parts::PartReg g_probe(900, "usesprobe", InstallProbe, ResolvedUses);
parts::PartReg g_sdkProbe(901, "sdkprobe", false, parts::Counted<CountProbe, 3>);

}  // namespace

int main() {
	size_t count = 0;
	parts::Part* list = parts::Parts(&count);
	Check(count == 2 && std::strcmp(list[0].word, "usesprobe") == 0, "the registration keeps its word");
	Check(count == 2 && list[0].uses.size() == 1 && list[0].uses[0] == &g_resolved, "the registration keeps its uses");
	Check(count == 2 && list[0].engine && std::strcmp(list[1].word, "sdkprobe") == 0 && !list[1].engine,
	      "an engine-free registration keeps engine off");
	if (count == 2) {
		parts::Part& sdk = list[1];
		Check(!parts::SkipReason(sdk, false, "core-ui", sdk.report, sizeof(sdk.report)), "an engine-free part installs on an unknown image");
		sdk.install(nullptr, sdk.report, sizeof(sdk.report));
		Check(std::strcmp(sdk.report, "2/3 installed: probe rules") == 0, "parts::Counted writes installed/total and the rules");
	}

	g_resolved.state = sigscan::State::Ok;
	g_missing.state = sigscan::State::NotFound;

	parts::Part& p = list[0];
	Check(!parts::SkipReason(p, false, "core-events", p.report, sizeof(p.report)), "a part whose entries resolved is not skipped");
	if (!parts::SkipReason(p, false, "core-events", p.report, sizeof(p.report))) {
		p.install(nullptr, p.report, sizeof(p.report));
	}
	Check(g_installs == 1 && std::strcmp(p.report, "on") == 0, "the install runs once for it");

	parts::Part mixed {"usesmiss", true, InstallProbe, nullptr, MixedUses};
	Check(parts::SkipReason(mixed, false, "core-events", mixed.report, sizeof(mixed.report)), "one unresolved entry skips the part");
	Check(std::strstr(mixed.report, "ProbeMissing") != nullptr && std::strncmp(mixed.report, "off:", 4) == 0,
	      "the skip report names the entry");
	Check(g_installs == 1, "a skipped part is not installed");

	std::printf("%d failure(s)\n", g_failures);
	return g_failures == 0 ? 0 : 1;
}
