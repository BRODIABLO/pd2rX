// Ruff Loot Filter's rule files: what loads, what is refused, and that a refused file keeps the last rules.
#include "rule_store.h"
#include "settings.h"
#include "settings_client.h"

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

// A name the Windows code page cannot hold is listed, saved as UTF-8 and found again, whatever the file says.
static void CheckNames(const fs::path& config) {
    struct Case { const wchar_t* file; const char* saved; const char* text; };
    const Case cases[] = {
        {L"\u2605.json", "\xE2\x98\x85.json", R"({"name":"Same","rules":[]})"},
        {L"\u0424\u0438.json", "\xD0\xA4\xD0\xB8.json", R"({"rules":[]})"},
        {L"\u8FC7.json", "\xE8\xBF\x87.json", R"({"name)"},
        {L"caf\u00E9.json", "caf\xC3\xA9.json", R"({"rules":[]})"},
        {L"\xD800.json", "\xEF\xBF\xBD.json", R"({"rules":[]})"},  // not even valid UTF-16
        {L"plain.json", "plain.json", R"({"name":"Same","rules":[]})"},
        {L"my #1 filter.json", "my #1 filter.json", R"({"rules":[]})"},
    };
    fs::create_directories(config / "filter");
    for (const auto& c : cases) std::ofstream(config / "filter" / c.file, std::ios::binary) << c.text;
    Schema::FilterPathInputs in;
    in.pluginConfigPath = config / "loot-filter.toml";
    try {
        const auto found = Schema::DiscoverFilterProfiles(in);
        Check(found.size() == std::size(cases), "every filter name lists: " + std::to_string(found.size()));
        for (const auto& c : cases) {
            const auto path = config / "filter" / c.file;
            const auto option = SettingsHost::OptionOf(found, path);
            const auto saved = SettingsHost::SavedName(found, option);
            Check(option > 0 && saved == c.saved, std::string("saved as UTF-8: ") + c.saved);
            const auto s = ParseTomlConfig("[loot-filter]\nselected_filter = \"" + saved + "\"\n");
            Check(Schema::ResolveConfiguredProfilePath(s.selectedFilter, found) == path, std::string("found again: ") + c.saved);
            Check(Schema::ResolveConfiguredProfilePath("old/place/" + saved, found) == path || c.file[0] == 0xD800,
                  std::string("found by its file name: ") + c.saved);
        }
        Check(Schema::ResolveConfiguredProfilePath("caf\xE9.json", found).empty(), "text that is not UTF-8 finds nothing");
    } catch (const std::exception& e) {
        Check(false, std::string("filter names: ") + e.what());
    }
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

    struct Quoted { const char* value; const char* name; };
    for (const Quoted& c : {
             Quoted{R"("a#b.json" # it's "mine")", "a#b.json"}, Quoted{R"('a#b.json' # note)", "a#b.json"},
             Quoted{R"("\u2605 \U0001F600.json")", "\xE2\x98\x85 \xF0\x9F\x98\x80.json"},
             Quoted{R"("a\"#\"b.json" # note)", "a\"#\"b.json"}, Quoted{R"("filter\\u2605.json")", "filter\\u2605.json"},
             Quoted{R"('\u2605.json')", "\\u2605.json"},  // single quotes: no escapes
             Quoted{R"("filter\mine.json")", "filter\\mine.json"}, Quoted{R"("\uD800\u26.json")", "\\uD800\\u26.json"}}) {
        const auto name = ParseTomlConfig(std::string("[loot-filter] # \"x\"\n# selected_filter = \"no.json\"\nselected_filter = ") +
                                          c.value + "\nlight_beams = false\n");
        Check(name.selectedFilter == c.name && !name.lightBeams, std::string("quoted value ") + c.value + ": " + name.selectedFilter);
    }

    CheckNames(dir / "config");

    std::string listed, skipped;
    for (const wchar_t* name : {L"a.json", L"\u2605.json", L"b.json"}) {
        Schema::ListFile(name, [&](const char* line) { skipped += std::string(line) + "|"; }, [&](const fs::path& file) {
            if (file == L"\u2605.json") throw std::runtime_error("bad file");
            listed += Utf8(file) + "|";
        });
    }
    Check(listed == "a.json|b.json|" && skipped == "Filter file skipped: \xE2\x98\x85.json|", "a bad file is named and the others list");

    std::error_code ec;
    fs::remove_all(dir, ec);
    if (!g_failed) std::printf("loot_rules_check: ok\n");
    return g_failed ? 1 : 0;
}
