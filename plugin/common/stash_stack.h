// The RotW stash tabs (Gems, Materials, Runes) with PD2's stacks (#1537), with no engine types so
// tests/stash_stack_check.cpp builds it on the host. A tab slot keeps a count byte (at most 255) that D2R raises by one per
// item put in; a PD2 stack is `quantity` items (stat 70; a single may have none), so it raises the count by that many.
#pragma once

#include <cstddef>
#include <cstdint>

namespace pd2::stashstack {

// 255 is the ceiling of the saved 8-bit count. The limit in force is D2RCore's `set_materials_limit` (default 99): past it D2RCore's
// own add stops and loses the rest, so the plugin must refuse there (#1767). stash_stacks.cpp asks D2RCore for it (ProbeLimit);
// LimitOf is core-ui's reading of the toml for the tooltip and the settings repair.
inline constexpr int32_t TabMax = 255;
inline constexpr int32_t DefaultLimit = 99;

// The limit in force for a `set_materials_limit` read from the toml (-1: no key)
constexpr auto LimitOf(int32_t raw) noexcept -> int32_t {
	return raw < 1 ? DefaultLimit : raw > TabMax ? TabMax : raw;
}

// How many items a stack of `quantity` is
constexpr auto Units(int32_t quantity) noexcept -> int32_t {
	return quantity < 1 ? 1 : quantity;
}

// How many of a stack of `quantity` a slot holding `count` takes under `limit` (the toml's set_materials_limit), and what is left (#1816)
struct TopUp {
	int32_t added;
	int32_t left;
};
constexpr auto TopUpOf(uint8_t count, int32_t quantity, int32_t limit) noexcept -> TopUp {
	const int32_t cap = limit > TabMax ? TabMax : limit;
	const int32_t room = cap > count ? cap - count : 0;
	const int32_t units = Units(quantity);
	const int32_t added = units < room ? units : room;
	return {added, units - added};
}

// Whether a deposit is taken: only a stack that fits whole. D2R detaches the source before its add, and a short add cannot
// put it back (game check, #2616), so a stack that does not fit is refused before the source moves and split to what fits
// (socket_stack.h SplitOff) for the next click.
constexpr auto Takes(uint8_t count, int32_t quantity, int32_t limit) noexcept -> bool {
	const TopUp t = TopUpOf(count, quantity, limit);
	return t.added > 0 && t.left == 0;
}

// The byte the count relay gives D2R's fixed `cmp al,0x63; jb accept`: 0 takes the deposit, 255 refuses it
constexpr auto CountAnswer(uint8_t count, int32_t quantity, int32_t limit) noexcept -> uint8_t {
	return Takes(count, quantity, limit) ? 0 : 255;
}

// The bytes that send `size` stock bytes at `site` (ending in or holding a `0f 8x rel32` at `jccAt`) through a relay:
// `call relay` (E8), the same jcc to the same target, then NOPs. False when either rel32 does not reach, the jcc is not a
// `0f 8x`, or the patch does not fit. The relay redoes the stock instructions the call replaced (#2694).
constexpr auto RelayPatch(uint64_t site, uint64_t relay, const uint8_t* stock, size_t jccAt, size_t size, uint8_t* out) noexcept -> bool {
	if (size < 11 || jccAt + 6 > size || stock[jccAt] != 0x0f || (stock[jccAt + 1] & 0xf0) != 0x80) {
		return false;
	}
	const int32_t old = static_cast<int32_t>(stock[jccAt + 2] | stock[jccAt + 3] << 8 | stock[jccAt + 4] << 16 |
	                                         static_cast<uint32_t>(stock[jccAt + 5]) << 24);
	const int64_t target = static_cast<int64_t>(site + jccAt + 6) + old;
	const int64_t toRelay = static_cast<int64_t>(relay) - static_cast<int64_t>(site + 5);
	const int64_t toTarget = target - static_cast<int64_t>(site + 11);
	if (toRelay != static_cast<int32_t>(toRelay) || toTarget != static_cast<int32_t>(toTarget)) {
		return false;
	}
	const auto put = [out](size_t at, int64_t v) {
		for (size_t i = 0; i < 4; ++i) {
			out[at + i] = static_cast<uint8_t>(static_cast<uint64_t>(v) >> (8 * i));
		}
	};
	out[0] = 0xe8;
	put(1, toRelay);
	out[5] = 0x0f;
	out[6] = stock[jccAt + 1];
	put(7, toTarget);
	for (size_t i = 11; i < size; ++i) {
		out[i] = 0x90;
	}
	return true;
}

// The relay stubs the patched sites call (#2694); `target` is the C++ relay. The patched site's [rsp+0x68] is the stub's
// [rsp+0xb8] after the pushed return address and `sub rsp,0x48`. Each stub is at most StubSize bytes.
// Count: (rax, rdi, rbx, rbp, r15) -> relay; then `mov rcx,[caller rsp+0x68]; cmp al,0x63`, the instructions it replaced.
inline constexpr uint8_t CountStubHead[] = {0x48, 0x83, 0xec, 0x48, 0x4c, 0x89, 0x7c, 0x24, 0x20, 0x48, 0x89, 0xc1,
                                            0x48, 0x89, 0xfa, 0x49, 0x89, 0xd8, 0x49, 0x89, 0xe9, 0x48, 0xb8};
inline constexpr uint8_t CountStubTail[] = {0xff, 0xd0, 0x48, 0x8b, 0x8c, 0x24, 0xb8, 0x00, 0x00, 0x00, 0x48, 0x83, 0xc4, 0x48, 0x3c, 0x63, 0xc3};
// Add: (rax, rdi, r15, rbx, rbp) -> relay; then `mov r15,rax; test rax,rax`.
inline constexpr uint8_t AddStubHead[] = {0x48, 0x83, 0xec, 0x48, 0x48, 0x89, 0x6c, 0x24, 0x20, 0x48, 0x89, 0xc1,
                                          0x48, 0x89, 0xfa, 0x4d, 0x89, 0xf8, 0x49, 0x89, 0xd9, 0x48, 0xb8};
inline constexpr uint8_t AddStubTail[] = {0xff, 0xd0, 0x48, 0x83, 0xc4, 0x48, 0x49, 0x89, 0xc7, 0x48, 0x85, 0xc0, 0xc3};
inline constexpr size_t StubSize = 0x40;

// Writes head, the 8-byte `mov rax,imm64` operand `target`, then tail; returns the bytes written
template <size_t H, size_t T>
constexpr auto WriteStub(uint8_t* out, const uint8_t (&head)[H], uint64_t target, const uint8_t (&tail)[T]) noexcept -> size_t {
	static_assert(H + 8 + T <= StubSize);
	for (size_t i = 0; i < H; ++i) {
		out[i] = head[i];
	}
	for (size_t i = 0; i < 8; ++i) {
		out[H + i] = static_cast<uint8_t>(target >> (8 * i));
	}
	for (size_t i = 0; i < T; ++i) {
		out[H + 8 + i] = tail[i];
	}
	return H + 8 + T;
}

// D2RCore's own limit (#2656), asked for instead of read out of its code (BRODIABLO/Diablo#1405: loader 1.4.2 compiled the add
// differently, and a byte pattern on it found nothing). `accepts(count)` is D2RCore's count check, the function D2R itself
// calls before a deposit, on a slot holding `count`: true while one more item fits. The first count it refuses is the
// limit, at most the saved byte's 255. 0 when the answers name no limit (an empty slot refused, or a count past a refused
// one accepted): the caller then takes no stack.
template <typename Accepts>
constexpr auto ProbeLimit(Accepts accepts) -> int32_t {  // not noexcept: the caller's __except must see a fault in `accepts`
	int32_t limit = 0;
	while (limit < TabMax && accepts(limit)) {
		++limit;
	}
	for (int32_t count = limit + 1; count <= TabMax; ++count) {
		if (accepts(count)) {
			return 0;
		}
	}
	return limit;
}

// Whether D2RCore's add takes the last of `units` onto a slot at `count`, tried on the slot and undone. Asked before the
// source moves, so the count check's limit and the add's are the same for this deposit, whatever the loader: a lower limit
// in the add would lose the rest (#2616). The caller has checked Takes, so `count` + `units` is at most TabMax.
template <typename AddOne>
constexpr auto AddTakes(uint32_t& count, int32_t units, AddOne addOne) noexcept -> bool {
	const uint32_t before = count;
	const uint32_t whole = before + static_cast<uint32_t>(units);
	count = whole - 1;
	const bool taken = addOne() && count == whole;
	count = before;
	return taken;
}

// The first native add has already succeeded. The caller publishes the last increment when we return success.
template <typename AddOne, typename Publish, typename KeepSource>
auto FinishTopUp(int32_t wanted, int32_t planned, AddOne addOne, Publish publish, KeepSource keepSource) noexcept -> bool {
	int32_t added = 1;
	for (; added < planned; ++added) {
		publish();
		if (!addOne()) {
			keepSource(wanted - added);
			return false;
		}
	}
	if (added == wanted) {
		return true;
	}
	publish();
	keepSource(wanted - added);
	return false;
}

}  // namespace pd2::stashstack
