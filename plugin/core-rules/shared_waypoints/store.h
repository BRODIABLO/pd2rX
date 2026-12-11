// The Shared Waypoints ledger file (BRODIABLO/Diablo#853), ported from the Suite's public plugin (waypoint_store.cpp):
// one 56-byte record per save folder, `RuffnecKk.SharedWaypoints.Vanilla39.dat` (8-byte signature, then the six pools),
// read and replaced under an exclusive `.lock` file and swapped in from a `.tmp` file, so a crash never leaves half a
// record. A missing file is an empty ledger; any other read failure, a wrong size or signature, or a bit outside the 39
// slots refuses the transaction and leaves the file as it was.
#pragma once

#include "policy.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <array>
#include <cstring>
#include <filesystem>
#include <optional>
#include <string>
#include <utility>

namespace pd2::waypoints {

inline constexpr const wchar_t* LedgerName = L"RuffnecKk.SharedWaypoints.Vanilla39";
inline constexpr const char* LedgerFile = "RuffnecKk.SharedWaypoints.Vanilla39.dat";
inline constexpr std::array<char, 8> LedgerSignature {'R', 'K', 'S', 'W', 'P', 'V', '0', '1'};
using LedgerRecord = std::array<std::byte, LedgerSignature.size() + sizeof(Ledger::Pools)>;
static_assert(LedgerRecord {}.size() == 56);

namespace store_detail {

class File {
public:
	explicit File(HANDLE handle) noexcept : handle_(handle) {}
	~File() { Close(); }
	File(const File&) = delete;
	File& operator=(const File&) = delete;
	auto Get() const noexcept -> HANDLE { return handle_; }
	explicit operator bool() const noexcept { return handle_ != INVALID_HANDLE_VALUE; }
	void Close() noexcept {
		if (*this) {
			CloseHandle(std::exchange(handle_, INVALID_HANDLE_VALUE));
		}
	}

private:
	HANDLE handle_;
};

inline auto Load(const std::filesystem::path& path) -> std::optional<Ledger> {
	File file(CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT, nullptr));
	if (!file) {
		return GetLastError() == ERROR_FILE_NOT_FOUND ? std::optional<Ledger>(Ledger {}) : std::nullopt;
	}
	LARGE_INTEGER size {};
	LedgerRecord record {};
	DWORD read = 0;
	if (!GetFileSizeEx(file.Get(), &size) || size.QuadPart != static_cast<LONGLONG>(record.size()) ||
	    !ReadFile(file.Get(), record.data(), static_cast<DWORD>(record.size()), &read, nullptr) || read != record.size() ||
	    std::memcmp(record.data(), LedgerSignature.data(), LedgerSignature.size()) != 0) {
		return std::nullopt;
	}
	Ledger::Pools pools {};
	std::memcpy(&pools, record.data() + LedgerSignature.size(), sizeof(pools));
	for (const auto& difficulties : pools) {
		for (const WaypointMask mask : difficulties) {
			if ((mask & ~Slots) != 0) {
				return std::nullopt;
			}
		}
	}
	return Ledger(pools);
}

inline auto Publish(const std::filesystem::path& path, const std::filesystem::path& temporary, const Ledger& ledger) -> bool {
	LedgerRecord record {};
	std::memcpy(record.data(), LedgerSignature.data(), LedgerSignature.size());
	std::memcpy(record.data() + LedgerSignature.size(), &ledger.pools(), sizeof(ledger.pools()));
	File file(CreateFileW(temporary.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OPEN_REPARSE_POINT,
	                      nullptr));
	if (!file) {
		return false;
	}
	DWORD written = 0;
	const bool ok = WriteFile(file.Get(), record.data(), static_cast<DWORD>(record.size()), &written, nullptr) &&
	                written == record.size() && FlushFileBuffers(file.Get());
	file.Close();
	if (ok && MoveFileExW(temporary.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
		return true;
	}
	DeleteFileW(temporary.c_str());
	return false;
}

}  // namespace store_detail

// One transaction on the ledger in `folder`: adds `discoveries` to the pool of (mode, difficulty) and returns the record
// with the pool's `eligible` slots added; *pool gets the pool after the merge. nullopt (nothing written) when the folder
// is empty, the lock is held or the folder does not exist yet, the file is refused, or the new record cannot be written.
inline auto MergeLedger(const std::filesystem::path& folder, CharacterMode mode, Difficulty difficulty, WaypointMask discoveries,
                        WaypointMask eligible, WaypointMask* pool = nullptr) -> std::optional<WaypointMask> {
	if (folder.empty()) {
		return std::nullopt;
	}
	const auto file = [&folder](const wchar_t* extension) { return folder / (std::wstring(LedgerName) + extension); };
	const auto lockPath = file(L".lock");
	store_detail::File lock(CreateFileW(lockPath.c_str(), GENERIC_WRITE, 0, nullptr, OPEN_ALWAYS,
	                                    FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OPEN_REPARSE_POINT, nullptr));
	if (!lock) {
		return std::nullopt;
	}
	const auto storePath = file(L".dat");
	auto ledger = store_detail::Load(storePath);
	if (!ledger) {
		return std::nullopt;
	}
	const auto before = ledger->pools();
	auto result = ledger->Merge(mode, difficulty, discoveries & Slots, eligible & Slots);
	if (!result) {
		return std::nullopt;
	}
	*result |= discoveries;  // bits outside the 39 slots stay the recipient's own
	if (pool != nullptr) {
		*pool = ledger->pools()[static_cast<size_t>(mode)][static_cast<size_t>(difficulty)];
	}
	if (ledger->pools() != before && !store_detail::Publish(storePath, file(L".tmp"), *ledger)) {
		return std::nullopt;
	}
	return result;
}

}  // namespace pd2::waypoints
