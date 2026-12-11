#include "legacy_cel_cache.h"
#include "part_registry.h"
#include "level_palette.h"

#include "log.h"
#include "sig.h"
#include "sig_hook.h"

#include <D2RLPlugin/api.h>

#include <atomic>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <mutex>
#include <unordered_map>
#include <utility>

namespace legacy_cel_cache {
namespace {

using Release = void (*)(Pool*, uint16_t) noexcept;
const Pools* g_pools = nullptr;
Release g_release = nullptr;
std::atomic<bool> g_warned {false};

using LoadCell = const std::byte* (*)(const char*) noexcept;
using UploadFrame = uint16_t (*)(Pool*, void*, void*, const std::byte*, const void*, size_t, uint32_t,
                                uint32_t) noexcept;
using ClientTeardown = void* (*)(uint64_t, void*, uint32_t*) noexcept;
using DestroyCell = void (*)(const std::byte*) noexcept;
LoadCell g_loadCell = nullptr;
UploadFrame g_uploadFrame = nullptr;
ClientTeardown g_clientTeardown = nullptr;
DestroyCell g_destroyCell = nullptr;
thread_local const std::byte* g_destroyingCell = nullptr;
thread_local uint32_t g_destroyingFrame = 0;

struct Asset {
	char path[260];
	const std::byte* cell;
	uint32_t frameCount;
	std::array<uint32_t, 16> offsets{};
};

struct FrameTrace {
	std::shared_ptr<const Asset> asset;
	uint32_t index = 0;
	uint32_t beforeUpload = 0;
	uint32_t published = 0;
	uint64_t uploadReset = 0;
	bool uploaded = false;
};

constexpr size_t MaxTrackedFrames = 65536;
constexpr uint32_t MaxFramesPerCell = 4096;
constexpr unsigned MaxTraceReports = 8;
constexpr size_t FrameHandleOffset = 0x18;
constexpr size_t Dc6PoolCount = 4;
std::atomic<bool> g_tracing {false};
std::mutex g_traceMutex;
std::unordered_map<const uint32_t*, FrameTrace> g_frames;
std::unordered_map<const std::byte*, std::shared_ptr<const Asset>> g_cellsWith16Frames;
thread_local std::shared_ptr<const Asset> g_destroyingAsset;
uint64_t g_teardownResets = 0;
unsigned g_traceReports = 0;
bool g_traceSaturated = false;

auto TrackFrame(const uint32_t* field) -> FrameTrace* {
	if (auto it = g_frames.find(field); it != g_frames.end()) {
		return &it->second;
	}
	if (g_frames.size() >= MaxTrackedFrames) {
		g_traceSaturated = true;
		return nullptr;
	}
	return &g_frames.try_emplace(field).first->second;
}

auto ReadWord(const std::byte* bytes) noexcept -> uint32_t {
	uint32_t word;
	std::memcpy(&word, bytes, sizeof word);
	return word;
}

auto OnLoadCell(const char* path) noexcept -> const std::byte* {
	const std::byte* cell = g_loadCell(path);
	if (!g_tracing || cell == nullptr || path == nullptr) {
		return cell;
	}
	// The native loader already traversed this table and cleared these exact fields.
	const uint64_t frameCount = uint64_t{ReadWord(cell + 0x10)} * ReadWord(cell + 0x14);
	if (frameCount == 0 || frameCount > MaxFramesPerCell) {
		return cell;
	}
	try {
		auto asset = std::make_shared<Asset>();
		std::snprintf(asset->path, sizeof asset->path, "%.259s", path);
		asset->cell = cell;
		asset->frameCount = static_cast<uint32_t>(frameCount);
		const std::lock_guard lock(g_traceMutex);
		if (frameCount == asset->offsets.size() && g_cellsWith16Frames.size() < MaxTrackedFrames) {
			std::memcpy(asset->offsets.data(), cell + 0x18, sizeof asset->offsets);
			g_cellsWith16Frames.insert_or_assign(cell, asset);
		}
		for (uint32_t i = 0; i < asset->frameCount; ++i) {
			const uint32_t offset = ReadWord(cell + 0x18 + i * sizeof(uint32_t));
			const auto field = reinterpret_cast<const uint32_t*>(reinterpret_cast<uintptr_t>(cell) + offset +
			                                                     FrameHandleOffset);
			if (auto* record = TrackFrame(field)) {
				*record = FrameTrace{asset, i};
			}
		}
	} catch (...) {
		// Optional diagnostics must leave the native load result intact.
	}
	return cell;
}

auto OnUploadFrame(Pool* pool, void* texture, void* backing, const std::byte* frame, const void* pixels,
                   size_t pixelBytes, uint32_t width, uint32_t height) noexcept -> uint16_t {
	const bool trace = g_tracing && frame != nullptr;
	const uint32_t previous = trace ? ReadWord(frame + FrameHandleOffset) : 0;
	const uint16_t slot = g_uploadFrame(pool, texture, backing, frame, pixels, pixelBytes, width, height);
	if (trace) {
		try {
			const std::lock_guard lock(g_traceMutex);
			const auto field = reinterpret_cast<const uint32_t*>(frame + FrameHandleOffset);
			for (uint32_t index = 0; index < Dc6PoolCount; ++index) {
				if ((*g_pools)[index] == pool && pool != nullptr) {
					if (auto* record = TrackFrame(field)) {
						// The native caller writes this value immediately after allocation returns.
						record->beforeUpload = previous;
						record->published = (static_cast<uint32_t>(static_cast<int16_t>(slot)) << 4) | index;
						record->uploadReset = g_teardownResets;
						record->uploaded = true;
					}
					break;
				}
			}
		} catch (...) {
			// Optional diagnostics must leave the native allocation result intact.
		}
	}
	return slot;
}

auto OnClientTeardown(uint64_t state, void* result, uint32_t* argument) noexcept -> void* {
	void* returned = g_clientTeardown(state, result, argument);
	if (g_tracing) {
		const std::lock_guard lock(g_traceMutex);
		++g_teardownResets;
	}
	return returned;
}

void OnDestroyCell(const std::byte* cell) noexcept {
	if (!g_tracing) {
		g_destroyCell(cell);
		return;
	}
	const auto previousCell = g_destroyingCell;
	const auto previousFrame = g_destroyingFrame;
	auto previousAsset = std::move(g_destroyingAsset);
	{
		const std::lock_guard lock(g_traceMutex);
		if (auto it = g_cellsWith16Frames.find(cell); it != g_cellsWith16Frames.end()) {
			g_destroyingAsset = std::move(it->second);
			g_cellsWith16Frames.erase(it);
		}
	}
	g_destroyingCell = cell;
	g_destroyingFrame = 0;
	g_destroyCell(cell);
	if (g_destroyingAsset) {
		const std::lock_guard lock(g_traceMutex);
		for (uint32_t offset : g_destroyingAsset->offsets) {
			const auto field = reinterpret_cast<const uint32_t*>(reinterpret_cast<uintptr_t>(cell) + offset +
			                                                     FrameHandleOffset);
			if (auto it = g_frames.find(field); it != g_frames.end() && it->second.asset == g_destroyingAsset) {
				g_frames.erase(it);
			}
		}
	}
	g_destroyingCell = previousCell;
	g_destroyingFrame = previousFrame;
	g_destroyingAsset = std::move(previousAsset);
}

void TraceRelease(const uint32_t* field, uint32_t packed, bool invalid) noexcept {
	const uint32_t frameIndex = g_destroyingCell ? g_destroyingFrame++ : 0;
	FrameTrace record;
	uint64_t resetCount;
	bool saturated;
	{
		const std::lock_guard lock(g_traceMutex);
		if (auto it = g_frames.find(field); it != g_frames.end()) {
			record = std::move(it->second);
			g_frames.erase(it);
		}
		if (!invalid || g_traceReports == MaxTraceReports) {
			return;
		}
		++g_traceReports;
		resetCount = g_teardownResets;
		saturated = g_traceSaturated;
	}
	if (record.asset) {
		const auto offset = reinterpret_cast<uintptr_t>(field) - reinterpret_cast<uintptr_t>(record.asset->cell);
		plog::Warn("legacy cel trace: asset=%s cell=%p frame=%u/%u field-offset=0x%zx", record.asset->path,
		           record.asset->cell, record.index + 1, record.asset->frameCount, offset);
	}
	if (g_destroyingCell) {
		const auto offset = reinterpret_cast<uintptr_t>(field) - reinterpret_cast<uintptr_t>(g_destroyingCell);
		plog::Warn("legacy cel trace: destroying cell=%p version=%u flags=0x%x directions=%u frames-per-direction=%u "
		           "release-index=%u field-offset=0x%zx",
		           g_destroyingCell, ReadWord(g_destroyingCell), ReadWord(g_destroyingCell + 4),
		           ReadWord(g_destroyingCell + 0x10), ReadWord(g_destroyingCell + 0x14), frameIndex, offset);
		if (g_destroyingAsset && frameIndex < g_destroyingAsset->offsets.size()) {
			plog::Warn("legacy cel trace: loaded cell asset=%s release-index=%u loaded-field-offset=0x%x",
			           g_destroyingAsset->path, frameIndex, g_destroyingAsset->offsets[frameIndex] +
			           static_cast<uint32_t>(FrameHandleOffset));
		}
	}
	plog::Warn("legacy cel trace: field=%p observed=0x%08x asset-tracked=%u upload-tracked=%u before-upload=0x%08x "
	           "expected-after-upload=0x%08x completed-teardowns-at-upload=%llu completed-teardowns-at-cleanup=%llu "
	           "tracking-cap-reached=%u",
	           field, packed, static_cast<unsigned>(bool(record.asset)), static_cast<unsigned>(record.uploaded),
	           record.beforeUpload, record.published, static_cast<unsigned long long>(record.uploadReset),
	           static_cast<unsigned long long>(resetCount), static_cast<unsigned>(saturated));
}

auto InstallTrace(const D2RL::PluginContext* context) noexcept -> bool {
	// The SDK exposes no DC6 asset, atlas allocation or cache reset events. These detours use
	// register/stack-only entry instructions and preserve each original function via the SDK trampoline.
	constexpr uint8_t LoadEntry[] = {0x48, 0x89, 0x5c, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18,
	                                 0x55, 0x57, 0x41, 0x56};
	constexpr uint8_t UploadEntry[] = {0x48, 0x89, 0x5c, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18,
	                                   0x57, 0x48, 0x83, 0xec, 0x40};
	constexpr uint8_t TeardownEntry[] = {0x48, 0x89, 0x6c, 0x24, 0x18, 0x48, 0x89, 0x74, 0x24, 0x20,
	                                     0x48, 0x89, 0x4c, 0x24, 0x08};
	const bool load = sigscan::HookBySignature(context, "TraceLegacyCellLoad",
	    "48 89 5c 24 10 48 89 74 24 18 55 57 41 56 48 8d ac 24 70 fe ff ff 48 81 ec 90 02 00 00",
	    0, LoadEntry, sizeof LoadEntry, OnLoadCell, &g_loadCell);
	const bool upload = sigscan::HookBySignature(context, "TraceLegacyFrameUpload",
	    "48 89 5c 24 10 48 89 74 24 18 57 48 83 ec 40 8b 84 24 88 00 00 00 49 8b f1 "
	    "4c 8b 4c 24 70 48 8b d9 89 44 24 30 8b 84 24 80 00 00 00 89 44 24 28 48 8b 44 24 78 "
	    "48 89 44 24 20 e8 ?? ?? ?? ?? 83 3b 01 48 8b f8",
	    0, UploadEntry, sizeof UploadEntry, OnUploadFrame, &g_uploadFrame);
	// This client teardown calls the classic renderer pool reset before returning.
	const bool reset = sigscan::HookBySignature(context, "TraceLegacyPoolReset",
	    "48 89 6c 24 18 48 89 74 24 20 48 89 4c 24 08 57 48 83 ec 20 41 8b 00 33 ed 41 89 28 48 8b f2",
	    0, TeardownEntry, sizeof TeardownEntry, OnClientTeardown, &g_clientTeardown);
	// Start after the null check, before the prologue changes RSP. The trampoline need not relocate the branch.
	constexpr uint8_t DestroyEntry[] = {0x56, 0x48, 0x83, 0xec, 0x30, 0x83, 0x39, 0x06,
	                                    0x48, 0x8b, 0xf1, 0x48, 0x89, 0x5c, 0x24, 0x48};
	const bool destroy = sigscan::HookBySignature(context, "TraceLegacyCellDestroy",
	    "48 85 c9 0f 84 ?? ?? ?? ?? 56 48 83 ec 30 83 39 06 48 8b f1 48 89 5c 24 48 "
	    "48 89 6c 24 50 4c 89 74 24 20",
	    9, DestroyEntry, sizeof DestroyEntry, OnDestroyCell, &g_destroyCell);
	g_tracing = load && upload && reset && destroy;
	return g_tracing;
}

constexpr char FrameReleasePattern[] =
    "8b 09 8b c1 c1 e8 04 85 c0 74 16 83 e1 0f 4c 8d 05 ?? ?? ?? ?? "
    "0f b7 d0 49 8b 0c c8 e9 ?? ?? ?? ?? c3";
constexpr uint8_t FrameReleaseEntry[] = {0x8b, 0x09, 0x8b, 0xc1, 0xc1, 0xe8, 0x04, 0x85, 0xc0, 0x74, 0x16, 0x83, 0xe1, 0x0f};

void ReleaseFrame(const uint32_t* handle) noexcept {
	const uint32_t packed = ReadWord(reinterpret_cast<const std::byte*>(handle));
	const auto slot = static_cast<uint16_t>(packed >> 4);
	Pool* pool = packed >> 4 != 0 ? OwnedPool(handle, *g_pools, slot) : nullptr;
	const bool invalid = packed >> 4 != 0 && pool == nullptr;
	if (g_tracing) {
		TraceRelease(handle, packed, invalid);
	}
	if (pool != nullptr) {
		g_release(pool, slot);
	} else if (invalid && !g_warned.exchange(true)) {
		plog::Warn("legacy cel cleanup: skipped an invalid DC6 frame cache handle (0x%x)", packed);
	}
}

}  // namespace

void Install(const D2RL::PluginContext* context, char* report, size_t size) noexcept {
	sigscan::Entry callback {"LegacyCelFrameRelease", "legacy-cel", sigscan::Kind::Code, 0, 0, FrameReleasePattern};
	sigscan::Entry pools {"LegacyCelPools", "legacy-cel", sigscan::Kind::Rip, 17, 21, FrameReleasePattern};
	sigscan::Entry release {"LegacyCelReleaseSlot", "legacy-cel", sigscan::Kind::Rip, 29, 33, FrameReleasePattern};
	release.expectedBytes = "66 85 d2 74 66 57 48 83 ec 30 0f bf c2 48 8b f9 ff c8";
	sigscan::Entry* entries[] = {&callback, &pools, &release};
	sigscan::Resolve(entries, 3, context->exeBase, nullptr, 0);
	if (callback.state != sigscan::State::Ok || pools.state != sigscan::State::Ok || release.state != sigscan::State::Ok) {
		std::snprintf(report, size, "off: Legacy cel release signatures unresolved");
		return;
	}
	g_pools = reinterpret_cast<const Pools*>(pools.address);
	g_release = reinterpret_cast<Release>(release.address);
	// The SDK has no renderer cache service. Replace the DC6 release callback,
	// leaving native eviction and valid slot release in the renderer.
	const bool installed = context->InstallInlineHook(callback.rva, FrameReleaseEntry, sizeof FrameReleaseEntry,
	                                                  ReleaseFrame);
	if (!installed) {
		std::snprintf(report, size, "off: Legacy cel release hook unavailable");
		return;
	}
	char traceOptIn[2];
	size_t traceLength = 0;
	const char* traceStatus = "";
	if (getenv_s(&traceLength, traceOptIn, sizeof traceOptIn, "PD2R_LEGACY_CEL_TRACE") == 0 &&
	    traceLength == sizeof traceOptIn && traceOptIn[0] == '1') {
		traceStatus = InstallTrace(context) ? "; frame tracing on" : "; frame tracing unavailable";
	}
	std::snprintf(report, size, "on: validates Legacy DC6 frame ownership before release%s", traceStatus);
}

}  // namespace legacy_cel_cache

namespace {

// legacy graphics: a level entered without a load screen draws in its own palette (#296). level_palette is plugin-common's
// (toolkit), so its part registers here, beside the other legacy-graphics part. A native hook: it needs the known image.
parts::PartReg g_palettePart(60, "palette", level_palette::Install);
parts::CountersReg g_paletteCounters(30, level_palette::Counters);
parts::PartReg g_part(160, "legacy-cel-cleanup", legacy_cel_cache::Install);

}  // namespace
