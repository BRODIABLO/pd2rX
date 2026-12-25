// aa-settings-host, core-events, core-rules, core-ui: engine addresses from known places instead of a search of the whole image
// (BRODIABLO/Diablo#1548). address_rows.inc (tools/address_rows.py) lists where each signature matches once on one game image and
// D2RCore pair. A place counts only while the whole signature still matches there, and the address is read from the running image
// the way the search reads it. Any difference leaves the entry out, so sigscan::Resolve searches for it as before.
#pragma once

#include "build_guard.h"
#include "sig.h"

#include <D2RLPlugin/core_exports.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <vector>

namespace address_rows {

struct FoundAt {
	const char* name;
	uint32_t match;  // RVA of the signature's first byte
};
#include "address_rows.inc"

inline auto LoadedCoreStamp() noexcept -> uint32_t {
	return build_guard::ImageStamp(reinterpret_cast<uintptr_t>(GetModuleHandleA(D2RL::CoreExports::CoreDllName)));
}

inline auto Read(uint64_t address, void* out, size_t size) noexcept -> bool {
	return ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(address), out, size, nullptr) != 0;
}

inline auto ImageSize(uint64_t exeBase) noexcept -> uint32_t {
	IMAGE_DOS_HEADER dos {};
	IMAGE_NT_HEADERS64 nt {};
	return Read(exeBase, &dos, sizeof(dos)) && Read(exeBase + static_cast<uint64_t>(dos.e_lfanew), &nt, sizeof(nt)) ? nt.OptionalHeader.SizeOfImage : 0;
}

// The address `entry` has when its signature matches at `match`; 0 when it does not, or when the address leaves the image.
inline auto AddressAt(const sigscan::Entry& entry, uint64_t exeBase, uint32_t imageSize, uint32_t match) noexcept -> uint64_t {
	uint8_t bytes[sigscan::MaxPattern], actual[sigscan::MaxPattern];
	bool fixed[sigscan::MaxPattern];
	const int length = sigscan::Parse(entry.pattern, bytes, fixed);
	if (length <= 0 || match >= imageSize || static_cast<uint32_t>(length) > imageSize - match ||
	    (entry.kind != sigscan::Kind::Code && (entry.at < 0 || entry.at + 4 > length)) || !Read(exeBase + match, actual, static_cast<size_t>(length))) {
		return 0;
	}
	for (int i = 0; i < length; ++i) {
		if (fixed[i] && actual[i] != bytes[i]) {
			return 0;
		}
	}
	const auto* image = reinterpret_cast<const uint8_t*>(exeBase);
	const int64_t target = sigscan::Target(entry, image, image + match);
	return target > 0 && target < static_cast<int64_t>(imageSize) ? static_cast<uint64_t>(target) : 0;
}

// The build cache for sigscan::Resolve, made for one Bind. Empty on any other game image or D2RCore.
class Rows {
public:
	Rows(std::span<sigscan::Entry* const> entries, uint64_t exeBase, uint32_t coreStamp, std::span<const FoundAt> found = Found) {
		if (coreStamp != CoreStamp || build_guard::ImageStamp(static_cast<uintptr_t>(exeBase)) != GameStamp) {
			return;
		}
		const uint32_t imageSize = ImageSize(exeBase);
		m_text.reserve(entries.size());  // the rows point into it
		for (sigscan::Entry* entry : entries) {
			for (const FoundAt& f : found) {
				if (std::strcmp(f.name, entry->name) != 0) {
					continue;
				}
				const uint64_t rva = AddressAt(*entry, exeBase, imageSize, f.match);
				uint8_t first = 0;
				if (rva != 0 && Read(exeBase + rva, &first, 1)) {
					// Resolve ignores a row without bytes to compare at the address. The signature is the check, so one byte is enough.
					constexpr char Digits[] = "0123456789abcdef";
					m_text.push_back({Digits[first >> 4], Digits[first & 15], '\0'});
					m_rows.push_back({entry, rva, m_text.back().data()});
				}
				break;
			}
		}
	}
	Rows(const Rows&) = delete;
	auto operator=(const Rows&) -> Rows& = delete;

	auto Cache() const noexcept -> sigscan::Cache { return {GameStamp, m_rows.data(), m_rows.size(), CoreStamp}; }

	// A game variable's first byte changed between the row and Resolve, which does not search such an entry: resolve again without rows.
	auto Stale() const noexcept -> bool {
		for (const sigscan::CacheRow& row : m_rows) {
			if (row.entry->state == sigscan::State::BytesChanged) {
				return true;
			}
		}
		return false;
	}

private:
	std::vector<std::array<char, 3>> m_text;
	std::vector<sigscan::CacheRow> m_rows;
};

}  // namespace address_rows
