// Monster auras and Hydras on the mod's own ids (BRODIABLO/Diablo#970): D2R's range scaling still runs for D2R's seven
// auras and for no other, the end overlay stays inside overlay.txt, and each part installs without the others.
#include "../core-rules/skill/monster_aura.cpp"

#include <algorithm>
#include <cstdio>
#include <string>

using pd2r::monster_aura::HydraEndClass;

constexpr int32_t EndOverlay(int32_t classId) { return HydraEndClass(classId) - 173; }  // D2R's own arithmetic
static_assert(EndOverlay(351) == 178 && EndOverlay(352) == 179 && EndOverlay(353) == 180);  // D2R's heads: unchanged
static_assert(EndOverlay(803) == 178 && EndOverlay(804) == 179 && EndOverlay(805) == 180);  // monhydra1 to 3
static_assert(EndOverlay(802) == 178 && EndOverlay(806) == 178 && EndOverlay(-1) == 178);   // never out of range

namespace {

bool g_ok[3] {};  // area, cold, Hydra
uint64_t g_entry[3] {};
int g_failures = 0, g_scaled = 0;

auto StockClass(const Unit*, const char*, int32_t line) noexcept -> int32_t {
	return line;  // the test passes the class as the line
}

void StockRange(void*, const Unit*, const Unit*, int32_t, int32_t, void*) noexcept {
	++g_scaled;
}

void Check(const char* what, bool ok) {
	std::printf("%s: %s\n", ok ? "ok" : "FAIL", what);
	g_failures += ok ? 0 : 1;
}

auto Install(bool area, bool cold, bool hydra, int* installed) -> std::string {
	g_ok[0] = area;
	g_ok[1] = cold;
	g_ok[2] = hydra;
	char report[512] = "start";
	*installed = InstallMonsterAura(nullptr, report, sizeof(report));
	return report;
}

auto Scales(int part, const void* caster, int32_t skill) -> bool {
	g_scaled = 0;
	reinterpret_cast<RangeFn>(g_entry[part])(nullptr, static_cast<const Unit*>(caster), nullptr, skill, 13, nullptr);
	return g_scaled == 1;
}

}  // namespace

auto RedirectCall(const D2RL::PluginContext*, const char* pattern, uint32_t callAt, uint64_t entry,
                  uint64_t* original) noexcept -> bool {
	Check("the redirect aims at a call", std::string(pattern).substr(callAt * 3, 2) == "e8");
	const int part = pattern == AreaRangePattern ? 0 : pattern == ColdRangePattern ? 1 : 2;
	if (!g_ok[part]) {
		return false;
	}
	g_entry[part] = entry;
	*original = part == 2 ? reinterpret_cast<uint64_t>(&StockClass) : reinterpret_cast<uint64_t>(&StockRange);
	return true;
}

int main() {
	int installed = 0;
	std::string report = Install(true, true, true, &installed);
	Check("all parts install", installed == 3 && report.find("FAILED") == std::string::npos);

	const int32_t monster[4] = {1, 347, 34, 1};  // type, class, id, mode
	for (const int part : {0, 1}) {
		for (const int32_t skill : {102, 114, 118, 119, 365, 368, 369}) {
			Check("D2R's aura keeps its range scaling", Scales(part, monster, skill));
		}
		for (const int32_t skill : {543, 544, 545, 570, 600, 601, 603}) {
			Check("the mod's aura skips D2R's range scaling", !Scales(part, monster, skill));
		}
	}
	Check("a call without a caster stays D2R's", Scales(0, nullptr, 543));
	Check("each aura is logged once", std::ranges::count_if(g_seen, [](const auto& seen) { return seen.load() != 0; }) == 7);
	Check("a monhydra3 end reads as hydra3", reinterpret_cast<ClassIdFn>(g_entry[2])(nullptr, "", 805) == 353);

	for (int off = 0; off < 3; ++off) {
		report = Install(off != 0, off != 1, off != 2, &installed);
		const char* names[] = {"lightning auras FAILED", "cold auras FAILED", "overlay FAILED"};
		Check("one part that cannot install leaves the others on", installed == 2 && report.find(names[off]) != std::string::npos);
	}
	return g_failures == 0 ? 0 : 1;
}
