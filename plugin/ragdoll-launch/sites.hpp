// Ragdoll Launch's native sites in 4Spartah's d2r-ragdoll.dll, found by unique byte pattern in its .text rather than
// fixed RVAs (pd2rX AGENTS.md, "Plugin code"). Pure: the plugin scans the loaded image, ragdoll_launch_check scans the
// 1.1.0 file. Evidence: BRODIABLO/Diablo plugin-dev/ragdoll-launch/notes/native-proof.md.
#pragma once

#include "sig.h"

#include <cstddef>
#include <cstdint>
#include <cstring>

namespace ragdoll_launch {

// A code site: one match of `pattern`, the site at match + `at`. A data site: the rip-relative operand at match + `at`,
// whose instruction ends at match + `next`.
struct SitePattern {
    const char* name;
    const char* pattern;
    int at;
    int next;  // 0 for a code site
};

// The two throws, same arguments (creature body: fresh kill and reused; person body, 18 joints, e.g. zombies):
//   mov rax,rsp; movss [rax+0x20],xmm3; push rbp rbx rsi rdi [r12 r14 r15]; lea rbp,[rax-..]; sub rsp,..; movaps ..
inline constexpr SitePattern CreatureThrow {
    "creature throw", "48 8b c4 f3 0f 11 58 20 55 53 56 57 48 8d 68 ?? 48 81 ec ?? ?? ?? ?? 0f 29 70 ?? 41 8b f8", 0, 0};
inline constexpr SitePattern PersonThrow {
    "person throw",
    "48 8b c4 f3 0f 11 58 20 55 53 56 57 41 54 41 56 41 57 48 8d 68 ?? 48 81 ec ?? ?? ?? ?? 0f 29 70 ?? 41 8b d8", 0, 0};
// In the death handler: `test al,al; jz; mov dl,1; jmp; xor dl,dl` picks the "not thrown" flag, then the site
// `mov [rsp+0x70],dl; movzx ecx,byte [rsp+0x78]; test cl,cl`
inline constexpr SitePattern NotThrownFlag {
    "not-thrown flag", "84 c0 74 ?? b2 01 eb ?? 32 d2 88 54 24 70 0f b6 4c 24 78 84 c9", 10, 0};
// blast(x, y, time, name, reach, strength, direction, char, char): mov r11,rsp; push rbp rbx; lea rbp,[r11-..];
// sub rsp,..; movaps [r11-..],xmm6; movaps [r11-..],xmm7; mov rax,[security cookie]; xor rax,rsp
inline constexpr SitePattern Blast {
    "blast",
    "4c 8b dc 55 53 49 8d ab ?? ?? ?? ?? 48 81 ec ?? ?? ?? ?? 41 0f 29 73 ?? 41 0f 29 7b ?? 48 8b 05 ?? ?? ?? ?? 48 33 c4",
    0, 0};
// D2R Ragdoll's own kill lookup: lea rcx,[lock]; mov rbx,r8; mov rsi,rdx; call [AcquireSRWLockShared]; lea r9,[ring]
inline constexpr const char* KillReader =
    "48 8d 0d ?? ?? ?? ?? 49 8b d8 48 8b f2 ff 15 ?? ?? ?? ?? 4c 8d 0d ?? ?? ?? ?? 48 8d 15";
inline constexpr SitePattern KillRingLock {"kill ring lock", KillReader, 3, 7};
inline constexpr SitePattern KillRing {"kill ring", KillReader, 22, 26};

inline constexpr SitePattern Sites[] = {CreatureThrow, PersonThrow, NotThrownFlag, Blast, KillRingLock, KillRing};
enum SiteId : size_t { CreatureThrowSite, PersonThrowSite, NotThrownSite, BlastSite, KillRingLockSite, KillRingSite, SiteCount };

// The second guard: the bytes each hooked site must hold, which the hook moves to its trampoline or stub (none holds a
// RIP-relative operand). The throws' first 16 bytes; the not-thrown flag's two instructions; the blast's 19-byte
// prologue (mov r11,rsp; push rbp; push rbx; lea rbp,[r11-0x768]; sub rsp,0x858).
inline constexpr size_t ThrowBytesSize = 16;
inline constexpr uint8_t CreatureThrowBytes[ThrowBytesSize] = {0x48, 0x8b, 0xc4, 0xf3, 0x0f, 0x11, 0x58, 0x20,
                                                               0x55, 0x53, 0x56, 0x57, 0x48, 0x8d, 0x68, 0xb1};
inline constexpr uint8_t PersonThrowBytes[ThrowBytesSize] = {0x48, 0x8b, 0xc4, 0xf3, 0x0f, 0x11, 0x58, 0x20,
                                                             0x55, 0x53, 0x56, 0x57, 0x41, 0x54, 0x41, 0x56};
inline constexpr uint8_t NotThrownBytes[] = {0x88, 0x54, 0x24, 0x70, 0x0f, 0xb6, 0x4c, 0x24, 0x78};
inline constexpr uint8_t BlastBytes[] = {0x4c, 0x8b, 0xdc, 0x55, 0x53, 0x49, 0x8d, 0xab, 0x98, 0xf8,
                                         0xff, 0xff, 0x48, 0x81, 0xec, 0x58, 0x08, 0x00, 0x00};

// An image section: its bytes and its RVA
struct Section {
    const uint8_t* data;
    size_t size;
    uint32_t rva;
};

// The .text section of a PE image: `mapped` for a loaded module (VirtualAddress / VirtualSize), else a file buffer of
// `fileSize` bytes (PointerToRawData / SizeOfRawData). {nullptr, 0, 0} when the headers do not hold one.
inline auto TextOf(const uint8_t* image, size_t fileSize, bool mapped) noexcept -> Section {
    auto u16 = [image](size_t at) { uint16_t v; std::memcpy(&v, image + at, sizeof(v)); return v; };
    auto u32 = [image](size_t at) { uint32_t v; std::memcpy(&v, image + at, sizeof(v)); return v; };
    if (image == nullptr || (!mapped && fileSize < 0x40) || u16(0) != 0x5a4d) {
        return {nullptr, 0, 0};
    }
    const uint32_t pe = u32(0x3c);
    if ((!mapped && size_t {pe} + 24 > fileSize) || u32(pe) != 0x4550) {
        return {nullptr, 0, 0};
    }
    const size_t sections = size_t {pe} + 24 + u16(pe + 20);
    for (uint16_t i = 0, count = u16(pe + 6); i < count; ++i) {
        const size_t at = sections + size_t {i} * 40;
        if (!mapped && at + 40 > fileSize) {
            break;
        }
        if (std::memcmp(image + at, ".text\0\0\0", 8) != 0) {
            continue;
        }
        const uint32_t virtualSize = u32(at + 8), rva = u32(at + 12), rawSize = u32(at + 16), raw = u32(at + 20);
        if (mapped) {
            return {image + rva, virtualSize, rva};
        }
        if (size_t {raw} + rawSize > fileSize) {
            break;
        }
        return {image + raw, rawSize < virtualSize ? rawSize : virtualSize, rva};
    }
    return {nullptr, 0, 0};
}

struct Located {
    int matches;   // 0 none, 1 found, 2 several, -1 bad pattern
    uint32_t rva;  // set only when matches == 1
};

// One site in `text`: its pattern must match exactly once
inline auto Locate(const Section& text, const SitePattern& site) noexcept -> Located {
    size_t first = 0;
    const int matches = sigscan::Find(text.data, text.size, site.pattern, &first, 2);
    if (matches != 1) {
        return {matches, 0};
    }
    if (site.next == 0) {
        return {1, static_cast<uint32_t>(text.rva + first + site.at)};
    }
    int32_t disp = 0;
    std::memcpy(&disp, text.data + first + site.at, sizeof(disp));
    return {1, static_cast<uint32_t>(static_cast<int64_t>(text.rva) + static_cast<int64_t>(first) + site.next + disp)};
}

}  // namespace ragdoll_launch
