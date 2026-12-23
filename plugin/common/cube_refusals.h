// core-events: the cube contents PD2 refuses before it tries any recipe (ProjectDiablo.dll 0x10366050; BRODIABLO/Diablo#1489).
// No engine types, so the host check builds it. PD2 reads each rule over the whole cube: the material and the item it
// spoils only have to be in the cube together. Left out, with reasons in #1489: PD2's limit of two separate stacks, the
// Skeleton Key rule and the quest item list.
#pragma once

#include <cstddef>
#include <cstdint>

namespace pd2::cuberefuse {

// An item code as ItemCode returns it: four characters, space padded, first character in the low byte
constexpr auto Code(const char (&text)[5]) noexcept -> uint32_t {
	uint32_t code = 0;
	for (int i = 3; i >= 0; --i) {
		code = code << 8 | static_cast<uint8_t>(text[i]);
	}
	return code;
}

inline constexpr int32_t QualitySet = 5, QualityUnique = 7;
// itemstatcost rows (PD2's 486, 360, 493 and 500; the event marker sits on layer 1, layer 0 is a player buff)
inline constexpr int32_t StatMirrored = 539, StatCorrupted = 413, StatFortified = 546, StatForceEvent = 553, StatIndestructible = 152;
inline constexpr int32_t ForceEventLayer = 1;
// itemtypes rows; the Amazon bows are bows
inline constexpr int32_t TypeBow = 27, TypeCrossbow = 35, TypeThrowingPotion = 38, TypeCirclet = 76;

// What the rules read of one item in the cube
struct Item {
	uint32_t code = 0;
	int32_t quality = 0;
	bool mirrored = false;
	bool corrupted = false;
	bool fortified = false;
	bool forcedEvent = false;
	bool indestructible = false;
	bool bow = false;  // bow or crossbow
	bool throwingPotion = false;
	bool circlet = false;
};

enum class Refusal : uint8_t {
	None,
	Mirrored,
	PuzzlepieceQuality,
	LarzukThrowingPotion,
	AlreadyFortified,
	AlreadyHasEvent,
	RerollCorrupted,
	CannotBeEthereal,
	ShardCorrupted,
	CircletCraft,
};

// `crafts`: the found row makes a crafted item. PD2's row matcher (0x10364ea0) skips its version 200 rows, which are
// exactly the helm crafts, while a circlet is in the cube; no other crafting row takes one.
constexpr auto Check(const Item* items, size_t count, bool crafts = false) noexcept -> Refusal {
	const auto has = [&](uint32_t code) {
		for (size_t i = 0; i < count; ++i) {
			if (items[i].code == code) {
				return true;
			}
		}
		return false;
	};
	const auto any = [&](auto test) {
		for (size_t i = 0; i < count; ++i) {
			if (test(items[i])) {
				return true;
			}
		}
		return false;
	};
	const bool corrupted = any([](const Item& i) { return i.corrupted; });
	const bool potion = any([](const Item& i) { return i.throwingPotion; });
	if (any([](const Item& i) { return i.mirrored; })) {
		return Refusal::Mirrored;
	}
	if (has(Code("lpp ")) && any([](const Item& i) { return i.quality == QualitySet || i.quality == QualityUnique; })) {
		return Refusal::PuzzlepieceQuality;
	}
	if (potion && (has(Code("lpp ")) || has(Code("lbox")) || has(Code("lmal")))) {
		return Refusal::LarzukThrowingPotion;
	}
	if (has(Code("fort")) && any([](const Item& i) { return i.fortified; })) {
		return Refusal::AlreadyFortified;
	}
	if (has(Code("iwss")) && any([](const Item& i) { return i.forcedEvent; })) {
		return Refusal::AlreadyHasEvent;
	}
	if (has(Code("imrn")) && corrupted) {
		return Refusal::RerollCorrupted;
	}
	if (has(Code("lsvl")) &&
	    any([](const Item& i) { return i.indestructible || i.bow || i.throwingPotion || i.code == Code("7cr "); })) {
		return Refusal::CannotBeEthereal;
	}
	if (corrupted && (has(Code("wss ")) || has(Code("cwss")))) {
		return Refusal::ShardCorrupted;
	}
	if (crafts && any([](const Item& i) { return i.circlet; })) {
		return Refusal::CircletCraft;
	}
	return Refusal::None;
}

}  // namespace pd2::cuberefuse
