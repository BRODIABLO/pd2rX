#include "binds/receipt.h"
#include <cstdio>

using namespace hotkeys::binds;
using pd2::affinity::Code;
using Info = D2RL::Items::ItemInfo;

int main() {
	int failures = 0;
	auto check = [&](bool ok, const char* label) {
		if (!ok) { std::printf("FAIL %s\n", label); ++failures; }
	};
	Info ring {.code = Code("rin"), .runtimeId = 12, .container = C::PersonalStash, .x = 2, .y = 3,
	           .quantity = 1, .generationSeed = 27};
	check(CanStage(ring), "plain item");
	auto changed = ring;
	changed.code = Code("imma");
	check(!CanStage(changed), "reserved");
	changed.code = Code("r01");
	check(!CanStage(changed), "stack base");
	changed = ring;
	for (int quantity : {0, 2, 50, 51, 255}) {
		changed.quantity = quantity;
		check(!CanStage(changed), "ambiguous or oversized");
	}
	ring.container = C::SharedStash;
	ring.sharedStashPage = UINT32_MAX;
	check(!CanStage(ring), "unknown page");
	ring.sharedStashPage = pd2::affinity::MapsPage;
	check(!CanStage(ring), "reserved page");
	ring.sharedStashPage = 2;
	check(CanStage(ring), "ordinary shared");
	for (auto code : {Box, Code("r01"), Code("imma"), Code("zzz")}) {
		changed = ring;
		changed.code = code;
		check(!CanStage(changed), "container, stock-tab stack, reserved or unknown");
	}
	// #2130: a plain stash stack moves whole, up to the 50 a backpack stack holds
	for (auto code : {Code("r01s"), Code("key"), Code("ibk")}) {
		changed = ring;
		changed.code = code;
		for (int quantity : {0, 51, 255}) {
			changed.quantity = quantity;
			check(!CanStage(changed), "empty or oversized stack");
		}
		for (int quantity : {1, 2, 50}) {
			changed.quantity = quantity;
			check(CanStage(changed), "whole stack");
		}
	}
	ring.code = Code("qui");  // quilted armor, 2x3
	ring.x = 8;
	ring.y = 7;
	check(CanStage(ring), "edge footprint");
	changed = ring;
	++changed.x;
	check(!CanStage(changed), "stash overflow");
	Info armor = ring;
	armor.container = C::Inventory;
	armor.y = 2;
	check(BottomRow(armor) == 4, "crosses padlock boundary");
	armor.y = 6;
	check(BottomRow(armor) < 0, "backpack overflow");
	Info cap {.code = Code("cap"), .runtimeId = 14, .container = C::Cube, .x = 3, .y = 2};
	check(BottomRow(cap) < 0, "Cube overflow");
	return failures;
}
