// The Shadow paper doll's panel layout (BRODIABLO/Diablo#858): pd2rX's mercenary inventory panel
// (files/data/global/ui/layouts/hirelinginventorypanelhd.json) without its mercenary widgets, with the same slot
// positions and background. Each slot has its background silhouette, an ImageWidget the item's art is set on, and a
// FocusableWidget over it that carries the item's tooltip. Pure: the layout is built as text, so a check can read it.
#pragma once

#include <cstdint>
#include <cstdio>
#include <string>

namespace doll {

inline constexpr const char* PluginId = "core-ui";
inline constexpr const char* LocalId = "ShadowDoll";
inline constexpr const char* PanelName = "core-ui/ShadowDoll";
inline constexpr const char* ResourcePath = "data/global/ui/layouts/core-ui/ShadowDollhd.json";
// The mercenary panel's size and place (PD2R #1651): the doll opens where the mercenary panel does.
inline constexpr int32_t PanelX = 236, PanelY = -840, PanelWidth = 1162, PanelHeight = 1633;

struct Slot {
	uint8_t bodyLoc;       // the item body location (shadow_wire.h SlotOrder)
	const char* name;      // the mercenary panel's slot location name
	int32_t x, y, w, h;    // the slot's rectangle in the panel, from the mercenary panel
	const char* backdrop;  // the silhouette drawn when the slot is empty
};

inline constexpr Slot Slots[] = {
    {1, "head", 482, 185, 196, 196, "PANEL\\\\Inventory\\\\Inventory_Paperdoll_HeadArmor"},
    {2, "neck", 718, 353, 98, 98, "PANEL\\\\Inventory\\\\Inventory_Paperdoll_Amulet"},
    {3, "torso", 482, 428, 196, 294, "PANEL\\\\Inventory\\\\Inventory_Paperdoll_ChestArmor"},
    {4, "right_arm", 108, 232, 196, 392, "PANEL\\\\Inventory\\\\Inventory_Paperdoll_Weapon"},
    {5, "left_arm", 860, 232, 196, 392, "PANEL\\\\Inventory\\\\Inventory_Paperdoll_Weapon"},
    {6, "right_hand", 344, 770, 98, 98, "PANEL\\\\Inventory\\\\Inventory_Paperdoll_Ring"},
    {7, "left_hand", 718, 770, 98, 98, "PANEL\\\\Inventory\\\\Inventory_Paperdoll_Ring"},
    {8, "belt", 483, 769, 196, 98, "PANEL\\\\Inventory\\\\Inventory_Paperdoll_Belt"},
    {9, "feet", 859, 672, 196, 196, "PANEL\\\\Inventory\\\\Inventory_Paperdoll_Boots"},
    {10, "gloves", 107, 672, 196, 196, "PANEL\\\\Inventory\\\\Inventory_Paperdoll_Glove"},
};

inline auto SlotOf(uint8_t bodyLoc) noexcept -> const Slot* {
	for (const Slot& slot : Slots) {
		if (slot.bodyLoc == bodyLoc) {
			return &slot;
		}
	}
	return nullptr;
}

// Child widget names the plugin looks up after the panel opens.
inline auto ArtName(const Slot& slot) -> std::string {
	return std::string("Art_") + slot.name;
}
inline auto HitName(const Slot& slot) -> std::string {
	return std::string("Hit_") + slot.name;
}

inline auto Layout() -> std::string {
	char text[1024];
	std::snprintf(text, sizeof(text),
	              "{\n"
	              "\t\"type\": \"Panel\", \"name\": \"%s\",\n"
	              "\t\"fields\": { \"rect\": { \"x\": %d, \"y\": %d, \"width\": %d, \"height\": %d }, \"anchor\": \"$LeftPanelAnchor\" },\n"
	              "\t\"children\": [\n"
	              "\t\t{ \"type\": \"ImageWidget\", \"name\": \"Background\", \"fields\": { \"rect\": { \"x\": 0, \"y\": 0 },"
	              " \"filename\": \"PANEL\\\\pd2r\\\\hireling_background\" } },\n"
	              "\t\t{ \"type\": \"ClickCatcherWidget\", \"fields\": { \"rect\": { \"x\": 0, \"y\": 0, \"width\": %d, \"height\": %d } } },\n"
	              "\t\t{ \"type\": \"ImageWidget\", \"name\": \"LeftHinge\", \"fields\": { \"rect\": { \"x\": -236, \"y\": 819 },"
	              " \"filename\": \"$LeftHingeSprite\" } },\n"
	              "\t\t{ \"type\": \"TextBoxWidget\", \"name\": \"Title\", \"fields\": { \"rect\": \"$InGamePanelTitleRect\","
	              " \"style\": \"$StyleTitleBlock\", \"text\": \"\" } }",
	              PanelName, PanelX, PanelY, PanelWidth, PanelHeight, PanelWidth, PanelHeight);
	std::string json = text;
	for (const Slot& slot : Slots) {
		std::snprintf(text, sizeof(text),
		              ",\n\t\t{ \"type\": \"ImageWidget\", \"name\": \"Back_%s\", \"fields\": { \"rect\": { \"x\": %d, \"y\": %d },"
		              " \"filename\": \"%s\" } }",
		              slot.name, slot.x, slot.y, slot.backdrop);
		json += text;
	}
	for (const Slot& slot : Slots) {
		std::snprintf(text, sizeof(text),
		              ",\n\t\t{ \"type\": \"ImageWidget\", \"name\": \"%s\", \"fields\": { \"rect\": { \"x\": %d, \"y\": %d,"
		              " \"width\": %d, \"height\": %d } } }",
		              ArtName(slot).c_str(), slot.x, slot.y, slot.w, slot.h);
		json += text;
	}
	for (const Slot& slot : Slots) {
		std::snprintf(text, sizeof(text),
		              ",\n\t\t{ \"type\": \"FocusableWidget\", \"name\": \"%s\", \"fields\": { \"rect\": { \"x\": %d, \"y\": %d,"
		              " \"width\": %d, \"height\": %d }, \"tooltipString\": \"\" } }",
		              HitName(slot).c_str(), slot.x, slot.y, slot.w, slot.h);
		json += text;
	}
	std::snprintf(text, sizeof(text),
	              ",\n\t\t{ \"type\": \"ButtonWidget\", \"name\": \"CloseButton\", \"fields\": { \"rect\": { \"x\": 1075, \"y\": 9 },"
	              " \"filename\": \"PANEL\\\\closebtn_4x\", \"hoveredFrame\": 3,"
	              " \"onClickMessage\": \"PanelManager:ClosePanel:%s\", \"tooltipString\": \"@d2r:strClose\","
	              " \"sound\": \"cursor_close_window_hd\" } }\n"
	              "\t]\n"
	              "}\n",
	              PanelName);
	json += text;
	return json;
}

}  // namespace doll
