// Ruff Loot Filter's rule files: what loads, what is refused, and that a refused file keeps the last rules.
#include "rule_store.h"
#include "settings.h"

#include <windows.h>

#include <cstdio>
#include <fstream>

using namespace RuffLootFilter;
namespace fs = std::filesystem;

static int g_failed = 0;
static void Check(bool ok, const std::string& name) {
    if (!ok) {
        std::printf("FAIL %s\n", name.c_str());
        ++g_failed;
    }
}

static const fs::path Root = PD2RX_ROOT;
static fs::path g_file;

static bool Loads(RuleStore& store, const std::string& text, std::string* why = nullptr) {
    std::ofstream(g_file, std::ios::binary | std::ios::trunc) << text;
    std::string error;
    const bool ok = store.Load(g_file, Root / "files", {}, error);
    if (why) *why = error;
    return ok;
}

static std::string Show(const std::string& fields) {
    return R"({"version":3,"name":"t","rules":[{"show":{"conditions":{"code":"r01"})" + fields + "}}]}";
}

int main() {
    const auto dir = fs::temp_directory_path() / ("loot_rules_check_" + std::to_string(GetCurrentProcessId()));
    fs::create_directories(dir);
    g_file = dir / "t.json";

    for (const char* name : {"starter", "regular", "semi-strict", "strict", "very-strict", "ultra-strict", "endgame"}) {
        RuleStore store;
        std::string error;
        const bool ok = store.Load(Root / "companions/config/filter" / (std::string("pd2r-") + name + ".json"), Root / "files", {}, error);
        Check(ok, std::string(name) + " loads: " + error);
        if (ok) Check(store.Current()->lightBeamRules > 0, std::string(name) + " has beams");
    }

    RuleStore store;
    std::string why;
    Check(Loads(store, Show(""), &why), "plain rule loads: " + why);
    struct Case { const char* fields; bool ok; };
    for (const Case& c : {
             Case{R"j("lightBeam":{})j", true},
             Case{R"j("lightBeam":{"color":"rgba(1,2,3,0.5)","width":2,"height":10,"durationMs":0})j", true},
             Case{R"j("lightBeam":{"width":128,"height":2160,"durationMs":60000})j", true},
             Case{R"j("lightBeam":{"width":1.9})j", false}, Case{R"j("lightBeam":{"width":128.1})j", false},
             Case{R"j("lightBeam":{"height":9})j", false}, Case{R"j("lightBeam":{"height":2161})j", false},
             Case{R"j("lightBeam":{"durationMs":-1})j", false}, Case{R"j("lightBeam":{"durationMs":60001})j", false},
             Case{R"j("lightBeam":{"durationMs":1.5})j", false}, Case{R"j("lightBeam":{"color":"nope"})j", false},
             Case{R"j("lightBeam":{"glow":1})j", false}, Case{R"j("lightBeam":true)j", false},
             Case{R"j("lightGlow":{"enabled":false})j", true},
             Case{R"j("lightGlow":{"enabled":true,"color":"rgba(1,2,3,1)","durationMs":500})j", true},
             Case{R"j("lightGlow":{})j", false}, Case{R"j("lightGlow":{"enabled":1})j", false},
             Case{R"j("lightGlow":{"enabled":true,"width":3})j", false}, Case{R"j("other":1)j", false}}) {
        Check(Loads(store, Show(std::string(",") + c.fields)) == c.ok, c.fields);
    }
    Check(!Loads(store, R"({"version":3,"name":"t","rules":[{"hide":{"conditions":{"code":"r01"},"lightBeam":{}}}]})"),
          "a beam on a hide rule is refused");

    Check(Loads(store, Show(R"(,"lightBeam":{"width":20})")), "good file");
    const auto before = store.Current();
    Check(before && before->rules[0].lightBeam.width == 20.0f && before->rules[0].lightBeam.height == 610.0f, "beam defaults");
    Check(!Loads(store, R"({"version":3,"name":"t","rules":[{"show")", &why) && !why.empty(), "a cut-off file is refused");
    Check(store.Current() == before, "the last good rules stay");
    for (const auto& [stat, enhanced] : {std::pair{"enhancedDefense", true}, {"enhancedDamage", true}, {"item_maxdamage_percent", true},
                                         {"allResist", false}, {"maxhp", false}}) {
        const auto text = std::string(R"({"version":3,"name":"t","rules":[{"hide":{"conditions":{"stats":[{"stat":")") + stat +
                          R"(","gte":15}]}}}]})";
        Check(Loads(store, text, &why) && store.Current()->usesEnhancedStats == enhanced, std::string(stat) + " rule: " + why);
    }
    store.Clear();
    Check(!store.Current(), "cleared");

    const auto s = ParseTomlConfig("[other]\nenabled = false\n[loot-filter]\nlight_beams = false # c\ndrop_sounds = false\r\n"
                                   "selected_filter = \"filter/mine.json\"   # note\n");
    Check(s.enabled && !s.lightBeams && s.lightGlows && !s.dropSounds && s.selectedFilter == "filter/mine.json", "settings");
    Check(ParseTomlConfig("").selectedFilter == "filter/pd2r-starter.json", "first profile");

    std::error_code ec;
    fs::remove_all(dir, ec);
    if (!g_failed) std::printf("loot_rules_check: ok\n");
    return g_failed ? 1 : 0;
}
