// Ragdoll Launch: chosen skills throw the bodies they kill upward instead of sideways.
// Layered on 4Spartah's D2R Ragdoll Physics Mod 1.1.0 (d2r-ragdoll.dll), with the author's permission (shipping in pd2rX allowed 2026-12-18).
// Native surfaces: BRODIABLO/Diablo plugin-dev/ragdoll-launch/notes/native-proof.md. Built on PluginSDK ABI 5.
// The SDK hooks only the game image, so the hook on d2r-ragdoll.dll's throw is installed here, on the first
// data-tables-loaded event that finds that DLL.
#include "policy.hpp"
#include "sites.hpp"

#include <D2RLPlugin/api.h>

#include <Windows.h>

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <vector>

namespace {

using namespace ragdoll_launch;

// pd2rX bundles it as zz-d2r-ragdoll.dll so it loads after the plugins that check GetServerUnit's bytes, which it hooks;
// the original name stays accepted for a player's own copy.
constexpr const wchar_t* RagdollModules[] = {L"zz-d2r-ragdoll.dll", L"d2r-ragdoll.dll"};
constexpr DWORD RagdollStamp = 0x6B046441;  // 1.1.0, build 0.2.210

// d2r-ragdoll.dll layout (notes/native-proof.md). Each site is found by its pattern in sites.hpp, then must hold the
// bytes sites.hpp lists there.
// The two throws, same arguments. Creature body (fresh kill and reused); person body, 18 joints, e.g. zombies.
struct ThrowSite {
    SiteId site;
    const uint8_t* bytes;  // ThrowBytesSize
    const char* body;
};
constexpr ThrowSite ThrowSites[] = {
    {CreatureThrowSite, CreatureThrowBytes, "creature"},
    {PersonThrowSite, PersonThrowBytes, "person"},
};
constexpr size_t ThrowSiteCount = sizeof(ThrowSites) / sizeof(ThrowSites[0]);
// The not-thrown flag sits in the death handler (death by burning, poison or bleeding); the unit id is at [rbp-0x7c].
constexpr uint32_t KillRingEntries = 32, KillRingStride = 0x50;
constexpr uint32_t KillUnit = 0x00, KillerType = 0x04, KillerClass = 0x0c, KillTime = 0x10, KillMissile = 0x18;
constexpr uint32_t SeedFactor = 0xF174D0AF;  // inverse of 0x61C8864F: seed = 1 - unitId * 0x61C8864F
// The blast, blast(x, y, time, name, reach, strength, direction, char, char), called by the per-frame skill dispatcher
// with the skill's name, or a null name for a leap landing.

constexpr size_t JumpSize = 14;  // jmp [rip+0]; dq target
constexpr size_t TrampolineSize = 64;

// throw(body, direction, seed, strength, sideways, upward): speeds = strength x the body's own values x the multipliers
using ThrowFn = void (*)(void*, const float*, uint32_t, float, float, float) noexcept;
using BlastFn = void (*)(float, float, uint64_t, const char*, float, float, const float*, char, char) noexcept;

const D2RL::PluginContext* g_context = nullptr;
const D2RL::LifecycleService* g_lifecycle = nullptr;
D2RL::Lifecycle::ListenerHandle g_tablesListener {};
std::atomic<bool> g_active {false};
bool g_installed = false, g_refused = false, g_notLoadedLogged = false;
Table g_table {};
uint8_t* g_ragdoll = nullptr;
Located g_sites[SiteCount] {};  // the scan's result for each site of sites.hpp
bool g_throwInstalled[ThrowSiteCount] {};
ThrowFn g_throwOriginal[ThrowSiteCount] {};

std::atomic<uint32_t> g_deaths {0}, g_noRecord {0}, g_launches[SkillCount] {};
std::atomic<uint32_t> g_notThrown {0}, g_unblocked {0}, g_byBlast {0};
bool g_unblockInstalled = false, g_blastInstalled = false;
BlastFn g_blastOriginal = nullptr;
// The newest blast of a chosen skill: its skill index and GetTickCount64 time (written on the dispatcher's thread,
// read on the physics thread; a torn pair only shifts one kill by one blast)
std::atomic<int> g_blastSkill {-1};
std::atomic<uint64_t> g_blastTick {0};

auto Log(const char* text) noexcept -> void {
    if (g_context != nullptr) {
        g_context->LogInfo(text);
    }
}
auto LogError(const char* text) noexcept -> void {
    if (g_context != nullptr) {
        g_context->LogError(text);
    }
}

template <typename T>
auto At(const uint8_t* p, uint32_t offset) noexcept -> T {
    T value {};
    std::memcpy(&value, p + offset, sizeof(T));
    return value;
}

struct KillRecord {
    bool found;
    int32_t killerType;
    int32_t killerClass;
    int32_t missile;
};

// D2R Ragdoll's own record of this unit's death: the newest ring entry for the unit, read under its lock
auto ReadKill(uint32_t unit) noexcept -> KillRecord {
    KillRecord record {false, -1, -1, -1};
    auto* lock = reinterpret_cast<PSRWLOCK>(g_ragdoll + g_sites[KillRingLockSite].rva);
    const uint8_t* ring = g_ragdoll + g_sites[KillRingSite].rva;
    uint64_t newest = 0;
    AcquireSRWLockShared(lock);
    for (uint32_t i = 0; i < KillRingEntries; ++i) {
        const uint8_t* entry = ring + i * KillRingStride;
        const uint64_t time = At<uint64_t>(entry, KillTime);
        if (At<uint32_t>(entry, KillUnit) == unit && (!record.found || time > newest)) {
            record = {true, At<int32_t>(entry, KillerType), At<int32_t>(entry, KillerClass), At<int32_t>(entry, KillMissile)};
            newest = time;
        }
    }
    ReleaseSRWLockShared(lock);
    return record;
}

struct KillSkill {
    int skill;
    bool byBlast;  // no chosen missile: named by a recent blast or chosen-missile kill
};

// Depth of blasts running on this thread. A throw inside a blast re-throws a body already lying there.
thread_local int t_inBlast = 0;

auto NoteRecent(int skill) noexcept -> void {
    g_blastSkill.store(skill, std::memory_order_relaxed);
    g_blastTick.store(GetTickCount64(), std::memory_order_release);
}

// The skill behind a recorded kill: its missile's, or for a fresh hero kill without one, the skill of the newest blast
// or chosen-missile hero kill (Apocalypse kills a whole pack in one frame, some with no missile within 1.5 m). A fresh
// hero kill by a chosen missile becomes the newest. Bodies re-thrown inside a blast go by their own missile only.
auto SkillOf(const KillRecord& kill, bool fresh) noexcept -> KillSkill {
    if (!kill.found) {
        return {-1, false};
    }
    const int bySelf = SkillOfMissile(kill.missile);
    if (bySelf >= 0) {
        if (fresh && kill.killerType == HeroKiller) {
            NoteRecent(bySelf);
        }
        return {bySelf, false};
    }
    if (!fresh) {
        return {-1, false};
    }
    const uint64_t tick = g_blastTick.load(std::memory_order_acquire);
    const uint64_t now = GetTickCount64();
    const uint64_t age = tick != 0 && now >= tick ? now - tick : BlastWindowMs + 1;
    const int skill = SkillOfKill(kill.missile, kill.killerType, g_blastSkill.load(std::memory_order_acquire), age);
    return {skill, skill >= 0};
}

// --- detours ------------------------------------------------------------------------------------------------------------
// Notes the newest blast of a chosen skill, then runs the blast unchanged
void Blast(float x, float y, uint64_t time, const char* name, float reach, float strength, const float* direction, char a,
           char b) noexcept {
    if (g_active.load(std::memory_order_relaxed)) {
        const int skill = SkillOfBlast(name);
        if (skill >= 0) {
            NoteRecent(skill);
        }
    }
    ++t_inBlast;
    g_blastOriginal(x, y, time, name, reach, strength, direction, a, b);
    --t_inBlast;
}

template <size_t Site>
void Throw(void* body, const float* direction, uint32_t seed, float strength, float sideways, float upward) noexcept {
    if (g_active.load(std::memory_order_acquire)) {
        const uint32_t unit = (1u - seed) * SeedFactor;
        const KillRecord kill = ReadKill(unit);
        g_deaths.fetch_add(1, std::memory_order_relaxed);
        const KillSkill of = SkillOf(kill, t_inBlast == 0);
        const int skill = of.skill;
        const Rule* rule = RuleOf(g_table, skill);
        if (!kill.found) {
            g_noRecord.fetch_add(1, std::memory_order_relaxed);
        }
        if (rule != nullptr && of.byBlast) {
            g_byBlast.fetch_add(1, std::memory_order_relaxed);
        }
        // No per-kill log line (pd2rX AGENTS.md): the ragdolllaunch counters carry the evidence
        if (rule != nullptr) {
            g_launches[skill].fetch_add(1, std::memory_order_relaxed);
            sideways *= rule->side;
            upward *= rule->up;
        }
    }
    g_throwOriginal[Site](body, direction, seed, strength, sideways, upward);
}

constexpr ThrowFn ThrowDetours[ThrowSiteCount] = {&Throw<0>, &Throw<1>};

// Called from the stub when D2R Ragdoll has marked a death "not thrown". True: a chosen skill made the kill, so the
// body is thrown after all (and launched by Throw).
bool KeepThrow(uint32_t unit) noexcept {
    if (!g_active.load(std::memory_order_acquire)) {
        return false;
    }
    const KillRecord kill = ReadKill(unit);
    g_notThrown.fetch_add(1, std::memory_order_relaxed);
    const KillSkill of = SkillOf(kill, true);
    const bool keep = RuleOf(g_table, of.skill) != nullptr;
    if (keep) {
        g_unblocked.fetch_add(1, std::memory_order_relaxed);
    }
    return keep;
}

// --- hooks on d2r-ragdoll.dll ------------------------------------------------------------------------------------------
auto WriteJump(uint8_t* at, const void* target) noexcept -> void {
    at[0] = 0xff;
    at[1] = 0x25;
    std::memset(at + 2, 0, 4);
    const auto address = reinterpret_cast<uint64_t>(target);
    std::memcpy(at + 6, &address, sizeof(address));
}

enum class Outcome { Installed, NotLoaded, Refused };

auto MatchText(int matches) noexcept -> const char* {
    return matches == 0 ? "no match" : matches < 0 ? "a bad pattern" : "several matches";
}

// Why a scanned site is not used, or nullptr when its one match holds the expected bytes
char g_throwOff[ThrowSiteCount][160] {};
auto CheckSite(SiteId id, const uint8_t* bytes, size_t count, char* why, size_t size) noexcept -> bool {
    const Located& at = g_sites[id];
    if (at.matches != 1) {
        std::snprintf(why, size, "the %s pattern found %s", Sites[id].name, MatchText(at.matches));
        return false;
    }
    if (std::memcmp(g_ragdoll + at.rva, bytes, count) != 0) {
        std::snprintf(why, size, "the %s at 0x%x does not hold the expected bytes", Sites[id].name, at.rva);
        return false;
    }
    return true;
}

// Checks the image stamp, finds every site by its pattern (sites.hpp), and checks each throw's entry bytes before the
// first write. A throw whose pattern or bytes fail stays off (g_throwOff); with neither throw, or without the kill ring,
// nothing is written.
auto Install(char* failure, size_t size) noexcept -> Outcome {
    uint8_t* base = nullptr;
    for (const wchar_t* name : RagdollModules) {
        if (base == nullptr) {
            base = reinterpret_cast<uint8_t*>(GetModuleHandleW(name));
        }
    }
    if (base == nullptr) {
        std::snprintf(failure, size, "D2R Ragdoll (d2r-ragdoll.dll) is not loaded");
        return Outcome::NotLoaded;
    }
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE || nt->Signature != IMAGE_NT_SIGNATURE ||
        nt->FileHeader.TimeDateStamp != RagdollStamp) {
        std::snprintf(failure, size, "d2r-ragdoll.dll is not version 1.1.0 build 0.2.210 (stamp 0x%08lX, expected 0x%08lX)",
                      static_cast<unsigned long>(nt->FileHeader.TimeDateStamp), static_cast<unsigned long>(RagdollStamp));
        return Outcome::Refused;
    }
    const Section text = TextOf(base, 0, true);
    if (text.data == nullptr) {
        std::snprintf(failure, size, "d2r-ragdoll.dll has no .text section");
        return Outcome::Refused;
    }
    for (size_t i = 0; i < SiteCount; ++i) {
        g_sites[i] = Locate(text, Sites[i]);
    }
    g_ragdoll = base;
    for (const SiteId id : {KillRingLockSite, KillRingSite}) {
        if (g_sites[id].matches != 1) {
            std::snprintf(failure, size, "the %s pattern found %s", Sites[id].name, MatchText(g_sites[id].matches));
            return Outcome::Refused;
        }
    }
    // Every throw is checked before any is written, so a refusal leaves d2r-ragdoll.dll untouched
    bool any = false;
    for (size_t i = 0; i < ThrowSiteCount; ++i) {
        const ThrowSite& throwSite = ThrowSites[i];
        g_throwInstalled[i] = CheckSite(throwSite.site, throwSite.bytes, ThrowBytesSize, g_throwOff[i],
                                        sizeof(g_throwOff[i]));
        any = any || g_throwInstalled[i];
    }
    if (!any) {
        std::snprintf(failure, size, "%s; %s", g_throwOff[0], g_throwOff[1]);
        return Outcome::Refused;
    }
    // The detours live in this DLL: pin it so an unload never leaves d2r-ragdoll.dll jumping into freed code
    HMODULE self = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
                            reinterpret_cast<LPCWSTR>(ThrowDetours[0]), &self)) {
        std::snprintf(failure, size, "this plugin could not be pinned in memory");
        return Outcome::Refused;
    }
    auto* tramps = static_cast<uint8_t*>(
        VirtualAlloc(nullptr, TrampolineSize * ThrowSiteCount, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    if (tramps == nullptr) {
        std::snprintf(failure, size, "no memory for the trampolines");
        return Outcome::Refused;
    }
    for (size_t i = 0; i < ThrowSiteCount; ++i) {
        if (!g_throwInstalled[i]) {
            continue;  // its trampoline stays zero and is never called
        }
        uint8_t* tramp = tramps + i * TrampolineSize;
        const ThrowSite& throwSite = ThrowSites[i];
        std::memcpy(tramp, throwSite.bytes, ThrowBytesSize);  // no RIP-relative operand
        WriteJump(tramp + ThrowBytesSize, base + g_sites[throwSite.site].rva + ThrowBytesSize);
    }
    DWORD old = 0;
    if (!VirtualProtect(tramps, TrampolineSize * ThrowSiteCount, PAGE_EXECUTE_READ, &old)) {
        VirtualFree(tramps, 0, MEM_RELEASE);
        std::snprintf(failure, size, "the trampolines could not be made executable");
        return Outcome::Refused;
    }
    FlushInstructionCache(GetCurrentProcess(), tramps, TrampolineSize * ThrowSiteCount);
    for (size_t i = 0; i < ThrowSiteCount; ++i) {
        g_throwOriginal[i] = reinterpret_cast<ThrowFn>(tramps + i * TrampolineSize);
    }
    any = false;
    for (size_t i = 0; i < ThrowSiteCount; ++i) {
        if (!g_throwInstalled[i]) {
            continue;
        }
        const ThrowSite& throwSite = ThrowSites[i];
        uint8_t* site = base + g_sites[throwSite.site].rva;
        if (!VirtualProtect(site, ThrowBytesSize, PAGE_EXECUTE_READWRITE, &old)) {
            g_throwInstalled[i] = false;
            std::snprintf(g_throwOff[i], sizeof(g_throwOff[i]), "the %s could not be made writable", Sites[throwSite.site].name);
            continue;
        }
        WriteJump(site, reinterpret_cast<const void*>(ThrowDetours[i]));
        std::memset(site + JumpSize, 0x90, ThrowBytesSize - JumpSize);
        VirtualProtect(site, ThrowBytesSize, old, &old);
        FlushInstructionCache(GetCurrentProcess(), site, ThrowBytesSize);
        any = true;  // a written site stays live
    }
    if (!any) {
        std::snprintf(failure, size, "%s; %s", g_throwOff[0], g_throwOff[1]);
        return Outcome::Refused;
    }
    return Outcome::Installed;
}

// Executable memory within a rel32 jump of `target` (the 9-byte site leaves room only for a 5-byte jump)
auto AllocNear(const uint8_t* target, size_t size) noexcept -> uint8_t* {
    SYSTEM_INFO info {};
    GetSystemInfo(&info);
    const uint64_t granularity = info.dwAllocationGranularity;
    const uint64_t origin = reinterpret_cast<uint64_t>(target) & ~(granularity - 1);
    for (uint64_t step = 1; step < 0x7000; ++step) {  // up to about 1.75 GB away, below then above
        for (const int64_t sign : {-1, 1}) {
            const uint64_t at = origin + sign * static_cast<int64_t>(step * granularity);
            void* p = VirtualAlloc(reinterpret_cast<void*>(at), size, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
            if (p != nullptr) {
                const int64_t distance = static_cast<int64_t>(reinterpret_cast<uint64_t>(p)) - static_cast<int64_t>(origin);
                if (distance > -0x70000000LL && distance < 0x70000000LL) {
                    return static_cast<uint8_t*>(p);
                }
                VirtualFree(p, 0, MEM_RELEASE);
            }
        }
    }
    return nullptr;
}

// The "not thrown" override: the site jumps to a stub that asks KeepThrow when the flag is set, clears it on yes, then
// runs the two moved instructions and jumps back. Its own feature: on any failure only it stays off.
auto InstallUnblock(uint8_t* base, char* failure, size_t size) noexcept -> bool {
    if (!CheckSite(NotThrownSite, NotThrownBytes, sizeof(NotThrownBytes), failure, size)) {
        return false;
    }
    uint8_t* site = base + g_sites[NotThrownSite].rva;
    uint8_t* stub = AllocNear(site, 256);
    if (stub == nullptr) {
        std::snprintf(failure, size, "no memory near d2r-ragdoll.dll for the stub");
        return false;
    }
    std::vector<uint8_t> c;
    auto put = [&c](std::initializer_list<uint8_t> bytes) { c.insert(c.end(), bytes); };
    // test dl, dl; jz done (rel32, patched below: the stub is longer than a short jump reaches)
    put({0x84, 0xd2, 0x0f, 0x84, 0x00, 0x00, 0x00, 0x00});
    const size_t jzDone = c.size() - 4;
    put({0x50, 0x51, 0x52, 0x41, 0x50, 0x41, 0x51, 0x41, 0x52, 0x41, 0x53});  // push rax rcx rdx r8 r9 r10 r11
    put({0x48, 0x81, 0xec, 0x88, 0x00, 0x00, 0x00});                          // sub rsp, 0x88 (16-aligned at the call)
    for (uint8_t i = 0; i < 6; ++i) {
        put({0xf3, 0x0f, 0x7f, static_cast<uint8_t>(0x44 + i * 8), 0x24, static_cast<uint8_t>(0x20 + i * 0x10)});  // movdqu [rsp+..], xmmi
    }
    put({0x8b, 0x4d, 0x84});  // mov ecx, [rbp-0x7c]: the unit id
    put({0x48, 0xb8});        // mov rax, KeepThrow
    const auto keep = reinterpret_cast<uint64_t>(&KeepThrow);
    c.insert(c.end(), reinterpret_cast<const uint8_t*>(&keep), reinterpret_cast<const uint8_t*>(&keep) + 8);
    put({0xff, 0xd0, 0x84, 0xc0});  // call rax; test al, al
    for (uint8_t i = 0; i < 6; ++i) {
        put({0xf3, 0x0f, 0x6f, static_cast<uint8_t>(0x44 + i * 8), 0x24, static_cast<uint8_t>(0x20 + i * 0x10)});  // movdqu xmmi, [rsp+..]
    }
    put({0x48, 0x8d, 0xa4, 0x24, 0x88, 0x00, 0x00, 0x00});                    // lea rsp, [rsp+0x88] (flags kept)
    put({0x41, 0x5b, 0x41, 0x5a, 0x41, 0x59, 0x41, 0x58, 0x5a, 0x59, 0x58});  // pop r11 r10 r9 r8 rdx rcx rax
    put({0x74, 0x02, 0x31, 0xd2});                                            // jz done; xor edx, edx
    const auto toDone = static_cast<int32_t>(c.size() - (jzDone + 4));
    std::memcpy(c.data() + jzDone, &toDone, sizeof(toDone));
    c.insert(c.end(), std::begin(NotThrownBytes), std::end(NotThrownBytes));  // done: the moved instructions
    const size_t back = c.size();
    c.resize(back + JumpSize);
    WriteJump(c.data() + back, site + sizeof(NotThrownBytes));
    if (c.size() > 256) {
        VirtualFree(stub, 0, MEM_RELEASE);
        std::snprintf(failure, size, "the stub (%zu bytes) does not fit its 256", c.size());
        return false;
    }
    std::memcpy(stub, c.data(), c.size());
    DWORD old = 0;
    if (!VirtualProtect(stub, 256, PAGE_EXECUTE_READ, &old)) {
        VirtualFree(stub, 0, MEM_RELEASE);
        std::snprintf(failure, size, "the stub could not be made executable");
        return false;
    }
    FlushInstructionCache(GetCurrentProcess(), stub, 256);
    if (!VirtualProtect(site, sizeof(NotThrownBytes), PAGE_EXECUTE_READWRITE, &old)) {
        std::snprintf(failure, size, "the not-thrown flag site could not be made writable");
        return false;
    }
    const auto rel = static_cast<int32_t>(reinterpret_cast<int64_t>(stub) - reinterpret_cast<int64_t>(site + 5));
    site[0] = 0xe9;
    std::memcpy(site + 1, &rel, sizeof(rel));
    std::memset(site + 5, 0x90, sizeof(NotThrownBytes) - 5);
    VirtualProtect(site, sizeof(NotThrownBytes), old, &old);
    FlushInstructionCache(GetCurrentProcess(), site, sizeof(NotThrownBytes));
    return true;
}

// The blast note: names the skill of hero kills that have no chosen missile (Leap Attack, some Apocalypse kills). Its own
// feature: on any failure only it stays off. Called after Install, which pinned this DLL.
auto InstallBlast(uint8_t* base, char* failure, size_t size) noexcept -> bool {
    if (!CheckSite(BlastSite, BlastBytes, sizeof(BlastBytes), failure, size)) {
        return false;
    }
    uint8_t* site = base + g_sites[BlastSite].rva;
    auto* tramp = static_cast<uint8_t*>(VirtualAlloc(nullptr, TrampolineSize, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    if (tramp == nullptr) {
        std::snprintf(failure, size, "no memory for the blast trampoline");
        return false;
    }
    std::memcpy(tramp, BlastBytes, sizeof(BlastBytes));  // no RIP-relative operand
    WriteJump(tramp + sizeof(BlastBytes), site + sizeof(BlastBytes));
    DWORD old = 0;
    if (!VirtualProtect(tramp, TrampolineSize, PAGE_EXECUTE_READ, &old)) {
        VirtualFree(tramp, 0, MEM_RELEASE);
        std::snprintf(failure, size, "the blast trampoline could not be made executable");
        return false;
    }
    FlushInstructionCache(GetCurrentProcess(), tramp, TrampolineSize);
    g_blastOriginal = reinterpret_cast<BlastFn>(tramp);
    if (!VirtualProtect(site, sizeof(BlastBytes), PAGE_EXECUTE_READWRITE, &old)) {
        std::snprintf(failure, size, "the blast could not be made writable");
        return false;
    }
    WriteJump(site, reinterpret_cast<const void*>(&Blast));
    std::memset(site + JumpSize, 0x90, sizeof(BlastBytes) - JumpSize);
    VirtualProtect(site, sizeof(BlastBytes), old, &old);
    FlushInstructionCache(GetCurrentProcess(), site, sizeof(BlastBytes));
    return true;
}

auto RuleCount() noexcept -> size_t {
    size_t n = 0;
    for (const Rule& rule : g_table.rules) {
        n += rule.set ? 1 : 0;
    }
    return n;
}

// Runs on every table load until the hook is in or refused, so a late d2r-ragdoll.dll is still found
void __cdecl OnTablesLoaded(const D2RL::PluginContext*, const D2RL::Lifecycle::DataTablesLoadedEvent* event, void*) noexcept {
    if (g_installed || g_refused) {
        return;
    }
    char failure[192] = {};
    const Outcome outcome = Install(failure, sizeof(failure));
    char line[256];
    if (outcome != Outcome::Installed) {
        g_refused = outcome == Outcome::Refused;
        if (!g_refused && g_notLoadedLogged) {
            return;  // a missing d2r-ragdoll.dll (bundled, but a player may remove it): say it once
        }
        std::snprintf(line, sizeof(line), "RagdollLaunch off at table load %llu: %s%s.",
                      static_cast<unsigned long long>(event != nullptr ? event->revision : 0), failure,
                      g_refused ? "" : "; tried again at later table loads");
        if (g_refused) {
            LogError(line);
        } else {
            g_notLoadedLogged = true;
            Log(line);
        }
        return;
    }
    g_installed = true;
    // Both names loaded means an old Nexus copy still sits in a plugins folder beside the bundled one: it hooks
    // GetServerUnit a second time (other plugins then refuse to start) and runs without these launch scales.
    if (GetModuleHandleW(RagdollModules[0]) != nullptr && GetModuleHandleW(RagdollModules[1]) != nullptr &&
        g_context != nullptr) {
        g_context->LogWarn("RagdollLaunch: two copies of D2R Ragdoll are loaded. pd2rX bundles it as "
                           "zz-d2r-ragdoll.dll; delete the old d2r-ragdoll.dll from the game's d2rloader\\plugins "
                           "folder.");
    }
    std::snprintf(line, sizeof(line),
                  "RagdollLaunch scan of d2r-ragdoll.dll: creature throw 0x%x, person throw 0x%x, not-thrown flag 0x%x, "
                  "blast 0x%x, kill ring 0x%x, its lock 0x%x (0 = not found).",
                  g_sites[CreatureThrowSite].rva, g_sites[PersonThrowSite].rva, g_sites[NotThrownSite].rva,
                  g_sites[BlastSite].rva, g_sites[KillRingSite].rva, g_sites[KillRingLockSite].rva);
    Log(line);
    for (size_t i = 0; i < ThrowSiteCount; ++i) {
        if (!g_throwInstalled[i]) {
            std::snprintf(line, sizeof(line), "RagdollLaunch %s throw off: %s; those bodies keep the normal throw.",
                          ThrowSites[i].body, g_throwOff[i]);
            LogError(line);
        }
    }
    g_unblockInstalled = InstallUnblock(g_ragdoll, failure, sizeof(failure));
    char blastFailure[192] = {};
    g_blastInstalled = InstallBlast(g_ragdoll, blastFailure, sizeof(blastFailure));
    g_active.store(true, std::memory_order_release);
    std::snprintf(line, sizeof(line), "RagdollLaunch on: %zu skills launch their kills upward (creature throw %s, person throw %s).",
                  RuleCount(), g_throwInstalled[0] ? "on" : "off", g_throwInstalled[1] ? "on" : "off");
    Log(line);
    if (g_unblockInstalled) {
        std::snprintf(line, sizeof(line), "RagdollLaunch fire kills on: their burnt, poisoned or bled bodies are thrown too (0x%x).",
                      g_sites[NotThrownSite].rva);
        Log(line);
    } else {
        std::snprintf(line, sizeof(line), "RagdollLaunch fire kills off: %s; burnt bodies of these skills still fall in place.", failure);
        LogError(line);
    }
    if (g_blastInstalled) {
        std::snprintf(line, sizeof(line),
                      "RagdollLaunch blast note on: fresh hero kills with no chosen missile take the skill of a blast or chosen kill at most %llu ms "
                      "old (0x%x).",
                      static_cast<unsigned long long>(BlastWindowMs), g_sites[BlastSite].rva);
        Log(line);
    } else {
        std::snprintf(line, sizeof(line), "RagdollLaunch blast note off: %s; Leap Attack kills keep the normal throw.",
                      blastFailure);
        LogError(line);
    }
}

// --- configuration ------------------------------------------------------------------------------------------------------
auto LoadTable() noexcept -> bool {
    char error[160] = {};
    if (!g_context->EnsureConfig(DefaultToml)) {
        g_context->LogWarn("RagdollLaunch: no settings file could be created; the built-in skill table is used.");
        return Parse(DefaultToml, g_table, error, sizeof(error));
    }
    std::vector<char> text(64 * 1024);
    uint32_t needed = 0;
    if (!g_context->ReadConfig(text.data(), static_cast<uint32_t>(text.size()), &needed)) {
        char line[160];
        std::snprintf(line, sizeof(line), "RagdollLaunch off: the settings file could not be read%s.",
                      needed > text.size() ? " (larger than 64 KB)" : "");
        LogError(line);
        return false;
    }
    text.back() = '\0';
    if (!Parse(text.data(), g_table, error, sizeof(error))) {
        char line[224];
        std::snprintf(line, sizeof(line), "RagdollLaunch off: the settings file is invalid, %s.", error);
        LogError(line);
        return false;
    }
    return true;
}

// --- console ------------------------------------------------------------------------------------------------------------
auto Command(D2R::Game::Client*, const D2RL::ConsoleCommandContext* command, void*) noexcept -> D2RL::ConsoleCommandResult {
    char text[1024];
    int n = std::snprintf(text, sizeof(text),
                          "Ragdoll Launch %s: %u fresh kills, %u without a kill record; %u not-thrown deaths, %u thrown after all; "
                          "%u launched by a blast's skill.",
                          g_active.load() ? "on" : "off", g_deaths.load(), g_noRecord.load(), g_notThrown.load(),
                          g_unblocked.load(), g_byBlast.load());
    for (size_t i = 0; i < SkillCount && n > 0 && static_cast<size_t>(n) < sizeof(text); ++i) {
        const Rule& r = g_table.rules[i];
        if (r.set) {
            n += std::snprintf(text + n, sizeof(text) - n, " %s (side x%.2f, up x%.2f): %u launched.", Skills[i].name, r.side,
                               r.up, g_launches[i].load());
        }
    }
    if (command != nullptr && command->plugin != nullptr) {
        command->plugin->WriteConsoleMessage(text);
    }
    Log(text);
    return D2RL::ConsoleCommandResult::Handled;
}

constexpr D2RL::PluginInfo Info {
    .infoSize = D2RL::PluginInfoSize,
    .abiVersion = D2RL_PLUGIN_ABI_VERSION,
    .id = "ruffneckk-ragdoll-launch",
    .name = "Ragdoll Launch",
    .version = "0.4.1",
    .author = "RuffnecKk",
    .description = "Apocalypse, Fissure and other chosen skills throw the bodies they kill into the air.",
    .flags = D2RL::PluginFlags::Client | D2RL::PluginFlags::NativeHooks,
};

}  // namespace

D2RL_PLUGIN_EXPORT const D2RL::PluginInfo* D2RLoaderGetPluginInfo() noexcept {
    return &Info;
}

D2RL_PLUGIN_EXPORT bool D2RLoaderLoadPlugin(const D2RL::PluginContext* ctx) noexcept {
    if (!D2RL::HasContext(ctx)) {
        return false;
    }
    g_context = ctx;
    // Every load, a reload included: the command reports "off" when the table or the hook is missing
    (void)ctx->RegisterConsoleCommand("ragdolllaunch", &Command, "Prints how many fresh kills each Ragdoll Launch skill threw.");
    if (!LoadTable()) {
        return true;  // the plugin stays loaded with its one feature off, as logged
    }
    if (g_installed) {  // reloaded: the module is pinned, so the hook from the first load is still in place
        g_active.store(true, std::memory_order_release);
        ctx->LogInfo("RagdollLaunch on again: the hook from the first load is reused.");
        return true;
    }
    if (ctx->QueryService(&g_lifecycle) != D2RL::ServiceQueryResult::Success ||
        !D2RL::HasLifecycleServiceField(g_lifecycle, D2RL::LifecycleServiceRequiredSize) ||
        g_lifecycle->registerDataTablesLoadedListener == nullptr) {
        ctx->LogError("RagdollLaunch off: D2RLoader's lifecycle service is not available.");
        return true;
    }
    const D2RL::Lifecycle::DataTablesLoadedListener listener {
        .structSize = D2RL::Lifecycle::DataTablesLoadedListenerSize,
        .flags = 0,
        .callback = &OnTablesLoaded,
        .userData = nullptr,
    };
    if (g_lifecycle->registerDataTablesLoadedListener(ctx, &listener, &g_tablesListener) != D2RL::Lifecycle::Result::Success) {
        ctx->LogError("RagdollLaunch off: the data-tables-loaded listener was refused.");
        return true;
    }
    return true;
}

D2RL_PLUGIN_EXPORT void D2RLoaderUnloadPlugin() noexcept {
    // The hook stays (d2r-ragdoll.dll may still call it) and passes everything through once inactive
    g_active.store(false, std::memory_order_release);
}
