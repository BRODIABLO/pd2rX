#include "legacy_point_buttons.h"
#include "part_registry.h"

#include "sig_hook.h"

#include <cstdint>
#include <cstdio>
#include <cstring>

namespace legacy_point_buttons {
namespace {

using Update = void (*)(uint8_t*) noexcept;
using IsHd = bool (*)() noexcept;
using SetVisible = void (*)(uint8_t*, bool) noexcept;

Update g_update = nullptr;
IsHd g_isHd = nullptr;

constexpr size_t Visible = 0x50;
constexpr size_t Disabled = 0x67a;
constexpr size_t ButtonType = 0xb88;
constexpr size_t TypeCount = 0xb94;
constexpr size_t SetVisibleSlot = 0x48 / sizeof(void*);
constexpr uint32_t StatButton = 1;
constexpr uint8_t UpdateEntry[] = {0x40, 0x55, 0x57, 0x48, 0x8b, 0xec, 0x48, 0x83, 0xec, 0x48,
                                   0x48, 0x89, 0x5c, 0x24, 0x70};

void UpdatePointButton(uint8_t* widget) noexcept {
	g_update(widget);
	if (widget[Visible] || !widget[Disabled] || g_isHd()) {
		return;
	}

	uint32_t type, count;
	std::memcpy(&type, widget + ButtonType, sizeof(type));
	std::memcpy(&count, widget + TypeCount, sizeof(count));
	if (count == 1 && type <= StatButton) {
		// Legacy's parent skips invisible children. Keep the disabled socket in its normal update
		// traversal so the native point mask, colors and click handler can respond to the next grant.
		const auto* vtable = *reinterpret_cast<SetVisible* const*>(widget);
		vtable[SetVisibleSlot](widget, true);
	}
}

}  // namespace

void Install(const D2RL::PluginContext* context, char* report, size_t size) noexcept {
	uint64_t hdRva = 0;
	if (sigscan::ScanUnique(context->exeBase, "48 8b 05 ?? ?? ?? ?? 48 85 c0 74 08 0f b6 80 b9 00 00 00 c3",
	                        0, &hdRva) != 1) {
		std::snprintf(report, size, "off: graphics mode query unresolved");
		return;
	}
	g_isHd = reinterpret_cast<IsHd>(context->exeBase + hdRva);
	// The SDK can set widget visibility, but cannot change native update eligibility at this call.
	const bool installed = sigscan::HookBySignature(
	    context, "LevelUpButtonWidget::Update",
	    "40 55 57 48 8b ec 48 83 ec 48 48 89 5c 24 70 48 8b f9 48 89 74 24 40 4c 89 74 24 38",
	    0, UpdateEntry, sizeof(UpdateEntry), UpdatePointButton, &g_update);
	std::snprintf(report, size, "%s", installed ? "on: native Legacy stat and skill updates"
	                                            : "off: point widget update hook unavailable");
}

}  // namespace legacy_point_buttons

namespace {

parts::PartReg g_part(150, "legacy-points", legacy_point_buttons::Install);

}  // namespace
