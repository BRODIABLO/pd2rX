// Maps (cmap): their final quality, magic maps (BRODIABLO/Diablo#1708) and stacking by stats (#1326).
// Moved verbatim from item_rules.cpp (#2198).
#include "shared.h"


// Maps roll, drop and craft as magic, as in PD2 (BRODIABLO/Diablo#1708): no hook on the magic affix maker, and
// affix_counts.cpp gives a magic map its prefix and suffix. The item maker is hooked only to count each map's final quality.
ItemMakerFn g_itemMakerOriginal = nullptr;
// shortcut: always 0 since maps may be magic; item_rules.cpp still prints it ("magic maps refused").
std::atomic<uint32_t> g_mapMagicRefused {0};
std::atomic<uint32_t> g_mapMade[10];

auto IsMapUnit(Unit* item) noexcept -> bool {
	return item != nullptr &&
	       d2r::Engine<int32_t (*)(Unit*, int32_t) noexcept>(d2r::sig::ItemIsType)(item, d2r::rva::ItemTypeMap) != 0;
}

auto MapItemMaker(void* game, Unit** item, void* request) noexcept -> uint64_t {
	const uint64_t made = g_itemMakerOriginal(game, item, request);
	if (made != 0 && item != nullptr && IsMapUnit(*item)) {
		const int32_t quality = d2r::Engine<int32_t (*)(Unit*) noexcept>(d2r::sig::ItemQuality)(*item);
		const uint32_t n = ++g_mapMade[quality >= 0 && quality < 10 ? quality : 0];
	}
	return made;
}

// Maps (cmap) stack only when both are normal quality and every stat but the quantity matches, layer by layer (#1326).
// Hooks D2Common's stack-equal check (no SDK service covers it): the drop-onto merge, ground pickup, vendor buys and
// the client's cursor guess all call it.
// D2Common Items.cpp #11102: (target, other) -> 1 when two items may stack; found at load by its signature
// (docs/research/maps/map-stacking.md).
StackEqualFn g_stackEqualOriginal = nullptr;
std::atomic<uint32_t> g_mapStackRefused {0};

auto IsMagicMap(Unit* item) noexcept -> bool {
	return item != nullptr &&
	       d2r::Engine<int32_t (*)(Unit*, int32_t) noexcept>(d2r::sig::ItemIsType)(item, ItemTypeAllMaps) != 0 &&
	       d2r::Engine<int32_t (*)(Unit*) noexcept>(d2r::sig::ItemQuality)(item) == ItemQualityMagic;
}

auto MapStackEqual(Unit* a, Unit* b) noexcept -> int32_t {
	using namespace d2r::rva;
	const auto isMap = [](Unit* u) {
		return u != nullptr && d2r::Engine<int32_t (*)(Unit*, int32_t) noexcept>(d2r::sig::ItemIsType)(u, ItemTypeMap) != 0 &&
		       d2r::Engine<int32_t (*)(Unit*) noexcept>(d2r::sig::ItemQuality)(u) == QualityNormal;
	};
	if (isMap(a) && isMap(b)) {
		// Create writes -1 at item data +0x34 (the unique/set row) for a normal item but the save decoder does not, and the native
		// compare reads it: a fresh map would not stack with a loaded one (#1340). Not saved for normal items.
		const auto data = d2r::Engine<uint8_t* (*)(Unit*) noexcept>(d2r::sig::UnitItemData);
		auto* const ra = reinterpret_cast<int32_t*>(data(a) + 0x34);
		auto* const rb = reinterpret_cast<int32_t*>(data(b) + 0x34);
		*ra = -1;
		*rb = -1;
	}
	const int32_t same = g_stackEqualOriginal(a, b);
	// Magic maps never stack. T4 and T5 maps are not under cmap, so this asks for PD2's "map" type (#1708).
	if (same != 0 && (IsMagicMap(a) || IsMagicMap(b))) {
		++g_mapStackRefused;
		return 0;
	}
	if (same == 0 || a == nullptr || b == nullptr ||
	    d2r::Engine<int32_t (*)(Unit*, int32_t) noexcept>(d2r::sig::ItemIsType)(a, ItemTypeMap) == 0) {
		return same;
	}
	const auto quality = d2r::Engine<int32_t (*)(Unit*) noexcept>(d2r::sig::ItemQuality);
	const char* reason = "equal";
	int32_t stat = -1;
	if (quality(a) != QualityNormal || quality(b) != QualityNormal) {
		reason = "quality";
	} else if ((stat = pd2::mapstack::FirstDifference(
	                a, b, ItemStatCostRows, StatQuantity,
	                d2r::Engine<int32_t (*)(Unit*, uint32_t, pd2::mapstack::Entry*, int32_t) noexcept>(d2r::sig::UnitStatEntries))) >= 0) {
		reason = "stat differs";
	}
	const bool merge = reason[0] == 'e';
	if (!merge) {
		++g_mapStackRefused;
	}
	return merge ? 1 : 0;
}

// Item rules (item/registry.h): the order numbers keep InstallItemRules' earlier call order.
static void InstallItemMapStacking(const D2RL::PluginContext* context, pd2r::ItemReport& rule) noexcept {
	const bool mapStack = sigscan::HookBySignature(
	    context, "ItemsCanMerge", "48 89 5C 24 08 48 89 74 24 10 55 57 41 56 48 8B EC 48 83 EC 20", 0,
	    d2r::rva::ItemsCanMergeEntry, sizeof(d2r::rva::ItemsCanMergeEntry), MapStackEqual, &g_stackEqualOriginal);
	rule(mapStack, "map stacking");
}
PD2R_ITEM_RULE(InstallItemMapStacking, 220)

static void InstallItemMagicMaps(const D2RL::PluginContext* context, pd2r::ItemReport& rule) noexcept {
	// 0x442d60 by signature (calls are masked); the entry is whole instructions.
	static constexpr uint8_t ItemMakerEntry[] = {0x40, 0x53, 0x55, 0x41, 0x56, 0x48, 0x83, 0xec, 0x50, 0x4c, 0x8b, 0xf1, 0x49, 0x8b, 0xe8, 0x48, 0x8b, 0x0a};
	const bool mapMakerLog = sigscan::HookBySignature(
	    context, "ItemMaker", "40 53 55 41 56 48 83 EC 50 4C 8B F1 49 8B E8 48 8B 0A 48 8B DA 48 85 C9 74 0A E8 ?? ?? ?? ?? 83 F8 04 74 14", 0,
	    ItemMakerEntry, sizeof(ItemMakerEntry), MapItemMaker, &g_itemMakerOriginal);
	rule(mapMakerLog, "map maker log", " FAILED (signature or bytes differ)");
}
PD2R_ITEM_RULE(InstallItemMagicMaps, 230)
