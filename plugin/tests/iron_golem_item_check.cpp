// Host self-check of core-rules/skill/iron_golem_item.h (BRODIABLO/Diablo#2054): one golem gives one item, once.
//   cmake --build plugin/build --config Release --target iron_golem_item_check
#include "skill/iron_golem_item.h"

#include <cstdio>
#include <map>
#include <set>
#include <string>

using namespace pd2rx::golem;

namespace {

// A small game: items are numbers, a copy of item n is n + 100. Players are units 1 (host) and 2 (guest).
struct World {
	using Unit = int;
	using Item = int;
	using Spot = int;  // the unit it is beside, 0 for none

	std::map<int, int> held;        // golem -> item
	std::map<int, int> pets;        // golem -> owner
	std::map<int, int> room;        // player -> free backpack places
	std::set<int> blocked;          // units with no free spot beside them
	std::map<int, int> backpack;    // item -> player
	std::map<int, int> floor;       // item -> unit it lies beside
	std::set<int> limbo;            // copies that are nowhere yet
	bool copies = true;
	bool pickupWorks = true;

	auto ItemOf(int golem) -> int { return held.contains(golem) ? held[golem] : 0; }
	auto Fits(int owner, int) -> bool { return room[owner] > 0; }
	auto SpotBy(int unit) -> int { return blocked.contains(unit) ? 0 : unit; }
	auto Copy(int item) -> int {
		if (!copies) return 0;
		limbo.insert(item + 100);
		return item + 100;
	}
	void Free(int item) { limbo.erase(item); }
	void Empty(int golem) { held.erase(golem); }
	void Drop(int item, int spot) {
		limbo.erase(item);
		floor[item] = spot;
	}
	auto PickUp(int owner, int item) -> Pickup {
		if (!pickupWorks) return Pickup::Refused;
		if (room[owner] <= 0) return Pickup::NoRoom;
		--room[owner];
		floor.erase(item);
		backpack[item] = owner;
		return Pickup::Taken;
	}
	auto IdOf(int golem) -> uint32_t { return static_cast<uint32_t>(golem); }
	auto IsPet(int owner, uint32_t id) -> bool { return pets.contains(static_cast<int>(id)) && pets[static_cast<int>(id)] == owner; }

	// The game's own steps
	void KillPet(int golem) {  // unsummon, replace, the owner's death, a leave: the item goes first, then the death notice
		held.erase(golem);
		pets.erase(golem);
		GolemDied(golem, 1);
	}
	auto GolemDied(int golem, int owner) -> Where { return GiveBack(*this, golem, owner, MakePlan(*this, golem, owner)); }
	auto OwnerDies(int owner) -> Where {
		Where where = Where::NoItem;
		const auto before = pets;
		for (const auto& [golem, of] : before) {
			if (of == owner) {
				where = GolemDied(golem, owner);
				KillPet(golem);
			}
		}
		return where;
	}
	auto Returned() const -> size_t { return backpack.size() + floor.size(); }
	auto Lost() const -> size_t { return limbo.size(); }
};

constexpr int Host = 1, Guest = 2, Golem = 10, New = 11;

auto Start() -> World {
	World w;
	w.held[Golem] = 7;
	w.pets[Golem] = Host;
	w.room[Host] = w.room[Guest] = 5;
	return w;
}

}  // namespace

int main() {
	int fail = 0;
	const auto check = [&](const char* name, bool ok) { std::printf("%s  %s\n", ok ? "PASS" : "FAIL", name); fail += ok ? 0 : 1; };
	const auto one = [](const World& w) { return w.Returned() == 1 && w.Lost() == 0; };
	const auto summon = [](World& w) {
		return [&w] {
			w.KillPet(Golem);
			w.held[New] = 8;
			w.pets[New] = Host;
		};
	};

	{  // the four moments, with room
		World w = Start();
		const Where went = w.GolemDied(Golem, Host);
		w.KillPet(Golem);
		check("unsummon: one item, in the backpack", went == Where::Backpack && one(w) && w.backpack[107] == Host);
		w = Start();
		const Where replaced = Replace(w, Golem, Host, MakePlan(w, Golem, Host), summon(w));
		check("replace: the old item in the backpack, the new golem keeps its own",
		      replaced == Where::Backpack && one(w) && w.backpack.contains(107) && w.held[New] == 8);
		w = Start();
		check("golem death: in the backpack", w.GolemDied(Golem, Host) == Where::Backpack && one(w));
		w = Start();
		check("owner death: in the backpack", w.OwnerDies(Host) == Where::Backpack && one(w));
	}
	{  // no room
		World w = Start();
		w.room[Host] = 0;
		check("no room: by the golem", w.GolemDied(Golem, Host) == Where::ByGolem && one(w) && w.floor[107] == Golem);
		w = Start();
		w.room[Host] = 0;
		w.blocked.insert(Golem);
		check("no room and no spot by the golem: by the owner", w.OwnerDies(Host) == Where::ByOwner && one(w) && w.floor[107] == Host);
		w = Start();
		w.room[Host] = 0;
		check("no room, replace: by the old golem",
		      Replace(w, Golem, Host, MakePlan(w, Golem, Host), summon(w)) == Where::ByGolem && one(w) && w.floor[107] == Golem);
		w = Start();
		w.blocked = {Golem, Host};
		check("no spot at all: nothing changes", w.GolemDied(Golem, Host) == Where::NoPlace && w.held[Golem] == 7 && w.Returned() == 0 && w.Lost() == 0);
		bool cast = false;
		check("no spot at all, replace: no cast", Replace(w, Golem, Host, MakePlan(w, Golem, Host), [&] { cast = true; }) == Where::NoPlace &&
		                                              !cast && w.Lost() == 0);
	}
	{  // the same golem twice
		World w = Start();
		w.GolemDied(Golem, Host);
		const Where second = w.OwnerDies(Host);
		check("golem then owner in one frame: one item", second == Where::NoItem && one(w));
		w = Start();
		w.OwnerDies(Host);
		check("owner then golem in one frame: one item", w.GolemDied(Golem, Host) == Where::NoItem && one(w));
		w = Start();
		w.GolemDied(Golem, Host);
		check("replace during the golem's death: one item",
		      Replace(w, Golem, Host, MakePlan(w, Golem, Host), summon(w)) == Where::NoItem && one(w) && w.held[New] == 8);
	}
	{  // Save and Exit: the game's own pet removal, no step of ours before it
		World w = Start();
		w.KillPet(Golem);
		check("Save and Exit gives nothing", w.Returned() == 0 && w.Lost() == 0);
	}
	{  // replace without a new golem
		World w = Start();
		check("no new golem: the old one keeps its item, no copy is left",
		      Replace(w, Golem, Host, MakePlan(w, Golem, Host), [] {}) == Where::Kept && w.held[Golem] == 7 && w.Returned() == 0 && w.Lost() == 0);
	}
	{  // a guest's golem
		World w = Start();
		w.pets[Golem] = Guest;
		w.room[Host] = 0;
		check("a guest's item goes to the guest", w.OwnerDies(Guest) == Where::Backpack && one(w) && w.backpack[107] == Guest);
		w = Start();
		w.pets[Golem] = Guest;
		check("the host's death leaves a guest's golem alone", w.OwnerDies(Host) == Where::NoItem && w.held[Golem] == 7 && w.Returned() == 0);
	}
	{  // no copy
		World w = Start();
		w.copies = false;
		check("no copy: the golem keeps its item", w.GolemDied(Golem, Host) == Where::NoCopy && w.held[Golem] == 7 && w.Returned() == 0);
		bool cast = false;
		check("no copy, replace: no cast",
		      Replace(w, Golem, Host, MakePlan(w, Golem, Host), [&] { cast = true; }) == Where::NoCopy && !cast && w.held[Golem] == 7);
	}
	{  // a pickup the game refuses for now
		World w = Start();
		w.pickupWorks = false;
		check("a refused pickup leaves one item at the owner's feet",
		      w.GolemDied(Golem, Host) == Where::Retry && one(w) && w.floor[107] == Host);
	}
	{  // the chat line
		char line[200];
		check("backpack line", ChatLine(Where::Backpack, "Stormshield", line, sizeof(line)) &&
		                           std::string(line) == "Iron Golem: Stormshield is back in your inventory");
		check("ground line", ChatLine(Where::ByGolem, "Long Sword", line, sizeof(line)) &&
		                         std::string(line) == "Iron Golem: Long Sword is on the ground by the golem");
		check("no name", ChatLine(Where::ByOwner, "", line, sizeof(line)) && std::string(line) == "Iron Golem: its item is on the ground by you");
		check("nothing to tell", !ChatLine(Where::NoItem, "x", line, sizeof(line)) && !ChatLine(Where::Kept, "x", line, sizeof(line)) &&
		                             !ChatLine(Where::Retry, "x", line, sizeof(line)));
		check("a long name is cut", ChatLine(Where::Backpack, std::string(500, 'a'), line, sizeof(line)) && std::string(line).size() < 180);
		check("icon glyphs go", PlainName("\xee\xa4\x8e\xee\xa4\x97 Long Sword") == "Long Sword");
		check("color codes and line breaks go", PlainName("\xc3\xbf" "c4Breath of\nthe Dying ") == "Breath of the Dying");
		check("an accent stays", PlainName("\xc3\xa9p\xc3\xa9" "e") == "\xc3\xa9p\xc3\xa9" "e");
		check("a cut code does not overrun", PlainName("a\xc3\xbf" "c") == "a" && PlainName("a\xee") == "a");
	}
	std::printf(fail == 0 ? "iron golem item: all passed\n" : "iron golem item: %d FAILED\n", fail);
	return fail == 0 ? 0 : 1;
}
