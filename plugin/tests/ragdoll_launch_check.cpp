// Host check of Ragdoll Launch (plugin/ragdoll-launch/): the policy (skill table, TOML parser, kill-to-skill rules), ported
// from BRODIABLO/Diablo plugin-dev/ragdoll-launch/tests/policy_tests.cpp, and the site scan (sites.hpp) against
// d2r-ragdoll.dll 1.1.0's bytes. That DLL ships only from Nexus, so the scan runs on its bytes laid out at their 1.1.0
// RVAs; with RAGDOLL_LAUNCH_DLL naming the real DLL it also scans the whole .text, where each pattern must match once.
#include "policy.hpp"
#include "sites.hpp"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <vector>

using namespace ragdoll_launch;

namespace {

int g_failures = 0;

// Unlike assert, also checks in the Release build CTest runs
#define CHECK(expr)                                                     \
    do {                                                                \
        if (!(expr)) {                                                  \
            std::printf("FAIL line %d: %s\n", __LINE__, #expr);         \
            ++g_failures;                                               \
        }                                                               \
    } while (0)
auto Near(float a, float b) -> bool {
    return std::fabs(a - b) < 1e-5f;
}

auto ParseOk(const char* text, Table& table) -> bool {
    char error[160] = {};
    const bool ok = Parse(text, table, error, sizeof(error));
    if (!ok) {
        std::printf("unexpected parse failure: %s\n", error);
    }
    return ok;
}

auto ParseFails(const char* text, const char* expectedLine) -> bool {
    Table table {};
    char error[160] = {};
    const bool ok = Parse(text, table, error, sizeof(error));
    bool empty = true;
    for (const Rule& rule : table.rules) {
        empty = empty && !rule.set;
    }
    return !ok && empty && std::strncmp(error, expectedLine, std::strlen(expectedLine)) == 0;
}

// d2r-ragdoll.dll 1.1.0 (SHA-256 9a1a7f08...59f2bb3769be3c7, PE stamp 0x6B046441): each site's RVA,
// and the bytes its pattern matches there
constexpr uint32_t TextRva = 0x1000;
struct Known {
    SiteId site;
    uint32_t rva;    // where the plugin hooks or reads
    uint32_t match;  // where the pattern starts
    std::vector<uint8_t> bytes;
};
const Known Known110[] = {
    {CreatureThrowSite, 0x53220, 0x53220,
     {0x48, 0x8b, 0xc4, 0xf3, 0x0f, 0x11, 0x58, 0x20, 0x55, 0x53, 0x56, 0x57, 0x48, 0x8d, 0x68, 0xb1,
      0x48, 0x81, 0xec, 0xe8, 0x00, 0x00, 0x00, 0x0f, 0x29, 0x70, 0xc8, 0x41, 0x8b, 0xf8}},
    {PersonThrowSite, 0x52420, 0x52420,
     {0x48, 0x8b, 0xc4, 0xf3, 0x0f, 0x11, 0x58, 0x20, 0x55, 0x53, 0x56, 0x57, 0x41, 0x54, 0x41, 0x56, 0x41, 0x57,
      0x48, 0x8d, 0x68, 0xa8, 0x48, 0x81, 0xec, 0x20, 0x01, 0x00, 0x00, 0x0f, 0x29, 0x70, 0xb8, 0x41, 0x8b, 0xd8}},
    {NotThrownSite, 0x8cb46, 0x8cb3c,
     {0x84, 0xc0, 0x74, 0x04, 0xb2, 0x01, 0xeb, 0x02, 0x32, 0xd2, 0x88, 0x54, 0x24, 0x70, 0x0f, 0xb6, 0x4c, 0x24, 0x78,
      0x84, 0xc9}},
    {BlastSite, 0xa7250, 0xa7250,
     {0x4c, 0x8b, 0xdc, 0x55, 0x53, 0x49, 0x8d, 0xab, 0x98, 0xf8, 0xff, 0xff, 0x48, 0x81, 0xec, 0x58, 0x08, 0x00, 0x00,
      0x41, 0x0f, 0x29, 0x73, 0xa8, 0x41, 0x0f, 0x29, 0x7b, 0x98, 0x48, 0x8b, 0x05, 0x44, 0xe6, 0x0f, 0x00, 0x48, 0x33,
      0xc4}},
    {KillRingLockSite, 0x1a9728, 0x51289,
     {0x48, 0x8d, 0x0d, 0x98, 0x84, 0x15, 0x00, 0x49, 0x8b, 0xd8, 0x48, 0x8b, 0xf2, 0xff, 0x15, 0xe4, 0x7d, 0x0b, 0x00,
      0x4c, 0x8d, 0x0d, 0x1d, 0xf6, 0x14, 0x00, 0x48, 0x8d, 0x15}},
    {KillRingSite, 0x1a08c0, 0x51289, {}},  // the same reader as its lock
};

auto RvaOf(SiteId site) -> uint32_t {
    for (const Known& known : Known110) {
        if (known.site == site) {
            return known.rva;
        }
    }
    return 0;
}

// The expected bytes the plugin checks at a site before hooking it (sites.hpp); none for the kill ring
auto Expected(SiteId site, size_t* size) -> const uint8_t* {
    switch (site) {
    case CreatureThrowSite: *size = ThrowBytesSize; return CreatureThrowBytes;
    case PersonThrowSite: *size = ThrowBytesSize; return PersonThrowBytes;
    case NotThrownSite: *size = sizeof(NotThrownBytes); return NotThrownBytes;
    case BlastSite: *size = sizeof(BlastBytes); return BlastBytes;
    default: *size = 0; return nullptr;
    }
}

// Every site resolves to its 1.1.0 RVA in `text`, and each hooked site holds the bytes the plugin expects
auto CheckSites(const Section& text, const char* what) -> void {
    for (size_t i = 0; i < SiteCount; ++i) {
        const SiteId site = static_cast<SiteId>(i);
        const Located at = Locate(text, Sites[i]);
        if (at.matches != 1 || at.rva != RvaOf(site)) {
            std::printf("FAIL %s: %s found %d matches, rva 0x%x, expected one at 0x%x\n", what, Sites[i].name, at.matches,
                        at.rva, RvaOf(site));
            ++g_failures;
            continue;
        }
        size_t size = 0;
        const uint8_t* bytes = Expected(site, &size);
        const size_t offset = at.rva - text.rva;
        if (bytes != nullptr && (offset + size > text.size || std::memcmp(text.data + offset, bytes, size) != 0)) {
            std::printf("FAIL %s: %s at 0x%x does not hold the expected bytes\n", what, Sites[i].name, at.rva);
            ++g_failures;
        }
    }
}

auto Launches(const Table& table, int32_t missile, float side, float up) -> bool {
    const Rule* rule = Find(table, missile);
    return rule != nullptr && Near(rule->side, side) && Near(rule->up, up);
}

}  // namespace

int main() {
    // Every default skill, by each of its missiles
    Table table {};
    CHECK(ParseOk(DefaultToml, table));
    CHECK(Launches(table, 722, 0.1f, 3.0f));  // apocalypse
    for (int32_t m : {457, 458, 461, 462, 463}) {
        CHECK(Launches(table, m, 0.1f, 3.0f));  // fissure
    }
    for (int32_t m : {758, 685}) {
        CHECK(Launches(table, m, 0.1f, 3.0f));  // leap attack
    }
    for (int32_t m : {100, 101, 102, 103, 240, 790}) {
        CHECK(Launches(table, m, 0.5f, 2.0f));  // meteor, 790 its burning ground
    }
    for (int32_t m : {479, 480, 481, 482, 483, 619}) {
        CHECK(Launches(table, m, 0.5f, 2.0f));  // volcano
    }
    CHECK(Launches(table, 115, 0.5f, 2.0f));  // corpse explosion

    // Shock Wave and other kills keep the normal throw; -1 is "no missile near"
    CHECK(Find(table, 511) == nullptr);  // shockwave
    CHECK(Find(table, 876) == nullptr);  // shockwave boss
    CHECK(Find(table, -1) == nullptr);
    CHECK(Find(table, 0) == nullptr);

    // A skill left out of the file keeps the normal throw
    CHECK(ParseOk("[launch]\n\"meteor\" = { side = 1, up = 1.5 }\n", table));
    CHECK(Launches(table, 100, 1.0f, 1.5f) && Find(table, 722) == nullptr);

    // Fields in either order, bare keys, CRLF, tabs, a byte order mark, comments
    CHECK(ParseOk("\xEF\xBB\xBF[launch]\r\nfissure\t= { up = 4, side = 0 } # straight up\r\n", table));
    CHECK(Launches(table, 462, 0.0f, 4.0f));
    CHECK(ParseOk("[launch]\n\"volcano\" = { side = .5, up = 1. }\n", table) && Launches(table, 479, 0.5f, 1.0f));

    // An empty table turns every launch off without an error
    CHECK(ParseOk("# nothing\n[launch]\n", table) && Find(table, 722) == nullptr);

    // A present but invalid file is refused, naming the line
    CHECK(ParseFails("\"meteor\" = { side = 1, up = 1 }\n", "line 1"));
    CHECK(ParseFails("[launch]\n\"meteor\" = { side = 1 }\n", "line 2"));
    CHECK(ParseFails("[launch]\n\"meteor\" = { side = 11, up = 1 }\n", "line 2"));
    CHECK(ParseFails("[launch]\n\"meteor\" = { side = -1, up = 1 }\n", "line 2"));
    CHECK(ParseFails("[launch]\n\"meteor\" = { side = 1, up = 1 }\n\"meteor\" = { side = 1, up = 2 }\n", "line 3"));
    CHECK(ParseFails("[launch]\n\"shock wave\" = { side = 1, up = 1 }\n", "line 2"));
    CHECK(ParseFails("[launch]\n\"Meteor\" = { side = 1, up = 1 }\n", "line 2"));
    CHECK(ParseFails("[launch]\n[launch]\n", "line 2"));
    CHECK(ParseFails("[other]\n", "line 1"));
    CHECK(ParseFails("[launch]\n\"meteor\" = { side = 1, up = 1 } extra\n", "line 2"));
    CHECK(ParseFails("[launch]\n\"meteor\" = { side = 1, side = 1 }\n", "line 2"));
    CHECK(ParseFails("[launch]\n\"meteor\" = { side = 1, up = 1, spin = 2 }\n", "line 2"));
    CHECK(ParseFails("[launch]\n\"a name that is far too long for any skill\" = { side = 1, up = 1 }\n", "line 2"));

    // Meteor's burning ground (790) counts as Meteor
    CHECK(SkillOfMissile(790) == SkillIndex("meteor"));

    // Blast names: the dispatcher's labels, and a null name for a leap landing
    CHECK(SkillOfBlast("apocalypse burning") == SkillIndex("apocalypse"));
    CHECK(SkillOfBlast("apocalypse") == SkillIndex("apocalypse"));
    CHECK(SkillOfBlast("meteor") == SkillIndex("meteor"));
    CHECK(SkillOfBlast("corpse explosion") == SkillIndex("corpse explosion"));
    CHECK(SkillOfBlast(nullptr) == SkillIndex("leap attack"));
    CHECK(SkillOfBlast("shock wave") == -1);
    CHECK(SkillOfBlast("") == -1);

    // A kill's own missile wins over any blast
    const int apoc = SkillIndex("apocalypse"), leap = SkillIndex("leap attack");
    CHECK(SkillOfKill(479, HeroKiller, apoc, 0) == SkillIndex("volcano"));
    // A hero kill with no chosen missile takes a recent blast's skill
    CHECK(SkillOfKill(-1, HeroKiller, apoc, 0) == apoc);
    CHECK(SkillOfKill(-1, HeroKiller, leap, BlastWindowMs) == leap);
    CHECK(SkillOfKill(36, HeroKiller, leap, 100) == leap);  // fire bolt is not a chosen missile
    // Too old, no blast, or not the hero's kill: no skill
    CHECK(SkillOfKill(-1, HeroKiller, apoc, BlastWindowMs + 1) == -1);
    CHECK(SkillOfKill(-1, HeroKiller, -1, 0) == -1);
    CHECK(SkillOfKill(-1, 1, apoc, 0) == -1);
    CHECK(SkillOfKill(-1, 3, apoc, 0) == -1);
    CHECK(SkillOfKill(-1, HeroKiller, static_cast<int>(SkillCount), 0) == -1);
    // The rule lookup by skill follows the table
    CHECK(ParseOk("[launch]\n\"leap attack\" = { side = 0.1, up = 3 }\n", table));
    CHECK(RuleOf(table, leap) != nullptr && RuleOf(table, apoc) == nullptr && RuleOf(table, -1) == nullptr);

    // The scan on 1.1.0's bytes, laid out at their RVAs in a .text of int3 filler
    std::vector<uint8_t> laid(0xb0000, 0xcc);
    for (const Known& known : Known110) {
        std::copy(known.bytes.begin(), known.bytes.end(), laid.begin() + (known.match - TextRva));
    }
    CheckSites({laid.data(), laid.size(), TextRva}, "laid-out 1.1.0 bytes");
    // A second copy of a pattern, or none, finds no site
    std::vector<uint8_t> twice = laid;
    const Known& blast = Known110[3];
    std::copy(blast.bytes.begin(), blast.bytes.end(), twice.begin() + 0x10);
    CHECK(Locate({twice.data(), twice.size(), TextRva}, Sites[BlastSite]).matches == 2);
    std::vector<uint8_t> none(0x1000, 0xcc);
    for (const SitePattern& site : Sites) {
        CHECK(Locate({none.data(), none.size(), TextRva}, site).matches == 0);
    }
    // TextOf reads a file's .text by its raw offset
    CHECK(TextOf(none.data(), none.size(), false).data == nullptr);

    // The real DLL, when given: one match per pattern in its whole .text
#pragma warning(suppress : 4996)  // getenv: read once, not kept
    if (const char* path = std::getenv("RAGDOLL_LAUNCH_DLL"); path != nullptr && *path != '\0') {
        std::ifstream file(path, std::ios::binary);
        const std::vector<uint8_t> image((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
        const Section text = TextOf(image.data(), image.size(), false);
        CHECK(text.data != nullptr && text.rva == TextRva);
        if (text.data != nullptr) {
            CheckSites(text, path);
        }
        std::printf("ragdoll-launch sites: scanned %s (%zu bytes of .text)\n", path, text.size);
    } else {
        std::printf("ragdoll-launch sites: RAGDOLL_LAUNCH_DLL not set, the whole-DLL scan is skipped\n");
    }

    if (g_failures != 0) {
        std::printf("ragdoll-launch: %d checks failed\n", g_failures);
        return 1;
    }
    std::printf("ragdoll-launch policy: all checks passed\n");
    return 0;
}
