// Shadow Inspect (BRODIABLO/Diablo#858, ported as it is from the Suite's reimagined-core-ui, #307): press Inspect (default 9)
// and the Shadow Warrior or Shadow Master nearest the player is read;
// a read-only panel lists the gear it wears, each row in its quality color, with the game's own tooltip for the hovered row.
// A client never receives a Shadow's items (they are not hirelings), so the server unit is read: in process on single
// player and a TCP/IP host, and over a core-ui network channel for a TCP/IP joiner.
#pragma once

#include "shadow_inspect_parts/wire.h"

#include <D2RLPlugin/api.h>
#include <D2RLPlugin/item.h>
#include <D2RLPlugin/network.h>

#include <cstddef>
#include <cstdint>

namespace shadow_inspect {

// The reading's state bits are the preview's, so they pass to it unchanged.
static_assert(WireStateIdentified == D2RL::Items::ItemStateIdentified && WireStateEthereal == D2RL::Items::ItemStateEthereal);
static_assert(MaxStatsPerItem <= D2RL::Items::MaxItemPreviewStats);

// The monsters Inspect accepts (monstats rows). An allow-list, so other equipped pets can be added later.
inline constexpr uint32_t ShadowWarrior = 417, ShadowMaster = 418;
constexpr auto IsShadow(int32_t monsterClass) noexcept -> bool {
	return monsterClass == static_cast<int32_t>(ShadowWarrior) || monsterClass == static_cast<int32_t>(ShadowMaster);
}
static_assert(IsShadow(417) && IsShadow(418) && !IsShadow(416) && !IsShadow(-1));

// The panel lists the occupied slots in SlotOrder (shadow_inspect_parts/wire.h).
constexpr auto SlotName(uint8_t bodyLoc) noexcept -> const char* {
	switch (bodyLoc) {
	case 1: return "Helm";
	case 2: return "Amulet";
	case 3: return "Armor";
	case 4: return "Right hand";
	case 5: return "Left hand";
	case 6: return "Right ring";
	case 7: return "Left ring";
	case 8: return "Belt";
	case 9: return "Boots";
	case 10: return "Gloves";
	}
	return "Slot";
}

// The native quality (1-8) as the preview takes it. The preview does not support Inferior; it shows as Normal.
constexpr auto PreviewQuality(int32_t native) noexcept -> D2RL::Items::Quality {
	return native >= 2 && native <= 8 ? static_cast<D2RL::Items::Quality>(native) : D2RL::Items::Quality::Normal;
}
static_assert(PreviewQuality(1) == D2RL::Items::Quality::Normal && PreviewQuality(7) == D2RL::Items::Quality::Unique);
static_assert(PreviewQuality(0) == D2RL::Items::Quality::Normal && PreviewQuality(9) == D2RL::Items::Quality::Normal);

// Set and unique previews name their SetItems/UniqueItems row; every other quality passes UINT32_MAX.
constexpr auto QualityRecord(D2RL::Items::Quality quality, uint32_t fileIndex) noexcept -> uint32_t {
	return quality == D2RL::Items::Quality::Set || quality == D2RL::Items::Quality::Unique ? fileIndex : UINT32_MAX;
}
static_assert(QualityRecord(D2RL::Items::Quality::Unique, 12) == 12 && QualityRecord(D2RL::Items::Quality::Rare, 12) == UINT32_MAX);

// Inspect opens the Shadow nearest the local player: the game gives no hover for a player's own pets (#307 live
// check, 2026-12-05). The squared distance of a Shadow at (x, y) from the player at (px, py); -1 for any other monster.
constexpr auto ShadowDistance2(int32_t monsterClass, int32_t x, int32_t y, int32_t px, int32_t py) noexcept -> int64_t {
	if (!IsShadow(monsterClass)) {
		return -1;
	}
	const int64_t dx = static_cast<int64_t>(x) - px;
	const int64_t dy = static_cast<int64_t>(y) - py;
	return dx * dx + dy * dy;
}
static_assert(ShadowDistance2(417, 13, 14, 10, 10) == 25 && ShadowDistance2(418, 10, 10, 10, 10) == 0);
static_assert(ShadowDistance2(416, 10, 10, 10, 10) == -1 && ShadowDistance2(-1, 0, 0, 0, 0) == -1);

// --- The reading (shadow_inspect_parts/wire.h), in chunks on the joiner channel ---------------------------------------------------
#pragma pack(push, 1)
struct ChunkHeader {
	uint32_t seq;
	uint16_t offset;
	uint16_t total;
};
#pragma pack(pop)
static_assert(sizeof(ChunkHeader) == 8);

inline constexpr uint32_t ChunkData = D2RL::Network::MaxPayloadSize - sizeof(ChunkHeader);
static_assert(ChunkData > 0 && ChunkData <= UINT16_MAX);

// Network messages on the core-ui channel
inline constexpr uint16_t MessageRequest = 1;  // client -> host: {seq, unitId}
inline constexpr uint16_t MessageChunk = 2;    // host -> client: ChunkHeader + up to ChunkData bytes of the reading
struct Request {
	uint32_t seq;
	uint32_t unitId;
};

// Color code characters D2R puts after "ÿc" in tooltip text; the panel draws a line in the first code it carries.
struct Rgb {
	float r, g, b;
};
constexpr auto CodeColor(char code) noexcept -> Rgb {
	switch (code) {
	case '1': return {1.0f, 0.36f, 0.36f};   // red
	case '2': return {0.0f, 1.0f, 0.0f};     // set green
	case '3': return {0.41f, 0.41f, 1.0f};   // magic blue
	case '4': return {0.78f, 0.7f, 0.47f};   // unique gold
	case '5': return {0.6f, 0.6f, 0.6f};     // gray (ethereal, socketed)
	case '6': return {0.2f, 0.2f, 0.2f};
	case '7': return {0.78f, 0.7f, 0.47f};
	case '8': return {1.0f, 0.65f, 0.0f};    // crafted orange
	case '9': return {1.0f, 1.0f, 0.39f};    // rare yellow
	case ';': return {0.67f, 0.0f, 1.0f};
	case ':': return {0.0f, 0.5f, 0.0f};
	}
	return {1.0f, 1.0f, 1.0f};
}
// The code for a row name in its quality's color
constexpr auto QualityCode(int32_t native) noexcept -> char {
	switch (native) {
	case 4: return '3';
	case 5: return '2';
	case 6: return '9';
	case 7: return '4';
	case 8: return '8';
	}
	return '0';
}

// Starts the Inspect action, the panel and the network channel. Returns the report for the log.
void Install(const D2RL::PluginContext* context, char* report, size_t size) noexcept;

}  // namespace shadow_inspect
