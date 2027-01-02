// The Iron Golem's item always comes back to its owner (BRODIABLO/Diablo#2054): on unsummon, on a new Iron Golem, when the
// golem dies and when its owner dies. The steps are here, over `Ops`, so a host check runs them without the game; the
// game's own calls are in unsummon.cpp.
//
// One golem gives one item: the golem is emptied before its copy is handed out, so a second event (the owner dies in the
// golem's last frame, the pet's removal after its death) finds no item. Save and Exit empties the golem itself and no
// event here runs before that, so it gives nothing.
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string>
#include <string_view>

namespace pd2rx::golem {

enum class Moment : uint8_t { Unsummon, Replace, GolemDeath, OwnerDeath };

enum class Where : uint8_t {
	NoItem,    // the golem holds none (or gave it already)
	NoCopy,    // the game made no copy: nothing changed
	NoPlace,   // no free floor spot by the golem or its owner: nothing changed
	Kept,      // no new golem was made, the old one keeps its item
	Retry,     // on the floor; the pickup was refused for now
	Backpack,
	ByGolem,
	ByOwner,
};

enum class Pickup : uint8_t { Taken, NoRoom, Refused };

// Unknown: the backpack cannot be read at this moment, so the pickup of the next host frame finds out
enum class Room : uint8_t { No, Yes, Unknown };

template <typename Ops>
struct Plan {
	typename Ops::Item item {};
	typename Ops::Spot spot {};
	Room room = Room::No;
	Where floor = Where::NoPlace;  // what `spot` is beside
};

// Reads only. An item that fits, or may fit, goes down at its owner's feet, from where it is picked up; one that does not, by
// the golem.
template <typename Ops>
auto MakePlan(Ops& ops, typename Ops::Unit golem, typename Ops::Unit owner) -> Plan<Ops> {
	Plan<Ops> plan;
	plan.item = ops.ItemOf(golem);
	if (!plan.item) {
		return plan;
	}
	plan.room = ops.Fits(owner, plan.item);
	const auto by = [&](typename Ops::Unit unit, Where floor) {
		if (!plan.spot && (plan.spot = ops.SpotBy(unit))) {
			plan.floor = floor;
		}
	};
	if (plan.room != Room::No) {
		by(owner, Where::ByOwner);
		by(golem, Where::ByGolem);
	} else {
		by(golem, Where::ByGolem);
		by(owner, Where::ByOwner);
	}
	return plan;
}

template <typename Ops>
auto Deliver(Ops& ops, typename Ops::Unit owner, typename Ops::Item copy, const Plan<Ops>& plan) -> Where {
	ops.Drop(copy, plan.spot);
	if (plan.room == Room::No) {
		return plan.floor;
	}
	switch (ops.PickUp(owner, copy)) {
	case Pickup::Taken: return Where::Backpack;
	case Pickup::NoRoom: return plan.floor;
	case Pickup::Refused: break;
	}
	return Where::Retry;
}

// The one more try after Where::Retry, on the next host frame, where the game's units can be read. `wait` has the owner, the
// item on the floor, its `floor` and its `name`, empty when it could not be read before.
template <typename Ops, typename Waiting>
auto SecondTry(Ops& ops, Waiting& wait) -> Where {
	if (wait.name.empty()) {
		wait.name = ops.NameOf(wait.item);  // before the pickup: an item can lose its handle there
	}
	return ops.PickUp(wait.owner, wait.item) == Pickup::Taken ? Where::Backpack : wait.floor;
}

// Unsummon and both deaths. `plan` comes from MakePlan in the same call.
template <typename Ops>
auto GiveBack(Ops& ops, typename Ops::Unit golem, typename Ops::Unit owner, const Plan<Ops>& plan) -> Where {
	if (!plan.item) {
		return Where::NoItem;
	}
	if (!plan.spot) {
		return Where::NoPlace;
	}
	const auto copy = ops.Copy(plan.item);
	if (!copy) {
		return Where::NoCopy;
	}
	ops.Empty(golem);
	return Deliver(ops, owner, copy, plan);
}

// A new Iron Golem over the old one. `summon` kills the old golem with its item, so the copy comes first and is handed out
// only when the old golem is gone. NoPlace and NoCopy: no cast, both items stay.
template <typename Ops, typename Summon>
auto Replace(Ops& ops, typename Ops::Unit golem, typename Ops::Unit owner, const Plan<Ops>& plan, Summon summon) -> Where {
	if (!plan.item) {
		summon();
		return Where::NoItem;
	}
	if (!plan.spot) {
		return Where::NoPlace;
	}
	const auto copy = ops.Copy(plan.item);
	if (!copy) {
		return Where::NoCopy;
	}
	const uint32_t old = ops.IdOf(golem);
	summon();
	if (ops.IsPet(owner, old)) {
		ops.Free(copy);
		return Where::Kept;
	}
	return Deliver(ops, owner, copy, plan);
}

// The name as a chat line shows it: no icon glyphs (the private-use characters pd2rX puts before base names), no color
// codes (U+00FF, 'c', one character), one line.
inline auto PlainName(std::string_view text) -> std::string {
	std::string out;
	for (size_t i = 0; i < text.size();) {
		const auto byte = [&](size_t at) { return at < text.size() ? static_cast<uint8_t>(text[at]) : uint8_t {0}; };
		if (byte(i) == 0xc3 && byte(i + 1) == 0xbf && byte(i + 2) == 'c') {
			i += 4;
		} else if (byte(i) == 0xee || (byte(i) == 0xef && byte(i + 1) >= 0x80 && byte(i + 1) <= 0xa3)) {
			i += 3;
		} else {
			const char c = text[i++];
			const bool space = c == ' ' || c == '\n' || c == '\r' || c == '\t';
			if (!space) {
				out += c;
			} else if (!out.empty() && out.back() != ' ') {
				out += ' ';
			}
		}
	}
	while (!out.empty() && out.back() == ' ') {
		out.pop_back();
	}
	return out;
}

// False when there is nothing to tell
inline auto ChatLine(Where where, std::string_view item, char* out, size_t size) noexcept -> bool {
	const char* place = where == Where::Backpack  ? "is back in your inventory"
	                    : where == Where::ByGolem ? "is on the ground by the golem"
	                    : where == Where::ByOwner ? "is on the ground by you"
	                                              : nullptr;
	if (place == nullptr) {
		return false;
	}
	if (item.empty()) {
		item = "its item";
	}
	std::snprintf(out, size, "Iron Golem: %.*s %s", static_cast<int>(item.size() > 120 ? 120 : item.size()), item.data(), place);
	return true;
}

}  // namespace pd2rx::golem
