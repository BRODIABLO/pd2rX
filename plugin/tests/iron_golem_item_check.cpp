// Host self-check of core-rules/skill/iron_golem_item.h (BRODIABLO/Diablo#2054): one golem gives one item, once.
//   cmake --build plugin/build --config Release --target iron_golem_item_check
#include "skill/iron_golem_item.h"
#include "skill/iron_golem_name.h"

#include <cstdio>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <utility>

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
	bool hostScope = true;          // false: the services read the host player's client copy, as in the owner-death hook

	auto ItemOf(int golem) -> int { return held.contains(golem) ? held[golem] : 0; }
	auto Fits(int owner, int) -> Room {
		if (!hostScope && owner != 1) return Room::Unknown;  // a guest's golem has no item there
		return room[owner] > 0 ? Room::Yes : Room::No;
	}
	auto NameOf(int) -> std::string { return hostScope ? "Stormshield" : ""; }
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
		if (!pickupWorks || !hostScope) return Pickup::Refused;  // the new floor item is not in the client copy yet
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

// The services as D2RLoader 1.4.2 answers them: a finished runeword has its flag, and 0 as its name's string ID
namespace dt = D2RL::DataTables;
namespace it = D2RL::Items;
constexpr D2RL::UnitHandle Handle = 11;
it::ItemInfo g_item {};

auto Keys(dt::TableId table, uint32_t row) -> const char* {
	return table == dt::TableId::Runes && row == 3         ? "Runeword4"
	       : table == dt::TableId::UniqueItems && row == 5 ? "Stormshield"
	       : table == dt::TableId::SetItems && row == 6    ? "Civerb's Ward"
	                                                       : "";
}

auto Name(int32_t runewordRow) -> std::string {
	D2RL::ItemService items {};
	D2RL::DataTableService tables {};
	D2RL::LocalizationService texts {};
	items.getItemInfoForUnit = [](const D2RL::PluginContext*, D2RL::UnitHandle, it::ItemInfo* info) noexcept {
		*info = g_item;
		return it::Result::Success;
	};
	tables.getUnitBank = [](const D2RL::PluginContext*, D2RL::UnitHandle, dt::Bank* bank) noexcept {
		*bank = dt::Bank::Rotw;
		return dt::Result::Success;
	};
	tables.getTable = [](const D2RL::PluginContext*, dt::Bank, dt::TableId table, dt::TableView* view) noexcept {
		view->tableId = table;
		return dt::Result::Success;
	};
	tables.getRow = [](const D2RL::PluginContext*, dt::Bank bank, dt::TableId table, uint32_t row, dt::RowView* view) noexcept {
		view->row = Keys(table, row);
		return bank == dt::Bank::Rotw && *Keys(table, row) != '\0' ? dt::Result::Success : dt::Result::NotFound;
	};
	tables.getColumnInfo = [](const D2RL::PluginContext*, dt::TableId table, const char* column, dt::ColumnInfo*) noexcept {
		return std::string_view(column) == (table == dt::TableId::Runes ? "name" : "index") ? dt::Result::Success : dt::Result::NotFound;
	};
	tables.readColumn = [](const D2RL::PluginContext*, const dt::RowView* row, const dt::ColumnInfo*, dt::ColumnValue* value) noexcept {
		std::snprintf(value->text, value->textSize, "%s", static_cast<const char*>(row->row));
		return dt::Result::Success;
	};
	texts.getStringById = [](const D2RL::PluginContext*, uint32_t, char*, uint32_t, uint32_t*) noexcept {
		return D2RL::Localization::Result::NotFound;
	};
	texts.getStringByKey = [](const D2RL::PluginContext*, const char* key, char* out, uint32_t size, uint32_t*) noexcept {
		const std::string_view k = key;
		std::snprintf(out, size, "%s", k == "d2r:Runeword4" ? "Beast" : k == "d2r:9wa" ? "\xee\xa4\x8e Berserker Axe" : key + 4);
		return D2RL::Localization::Result::Success;
	};
	const NameReader reader {nullptr, &items, &tables, &texts};
	return reader.NameOf(Handle, [=](const dt::TableView& runes) { return runes.tableId == dt::TableId::Runes ? runewordRow : -1; });
}

void SetItem(it::Quality quality, int32_t row, uint32_t stateFlags, uint32_t nativeFlags) {
	g_item = {.structSize = it::ItemInfoSize};
	std::memcpy(&g_item.code, "9wa ", 4);
	g_item.quality = quality;
	g_item.qualityRecordId = row;
	g_item.stateFlags = stateFlags;
	g_item.nativeFlags = nativeFlags;
	g_item.socketedItemCount = 3;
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
	{  // the owner's death is read from the client copy; the next host frame ends it
		struct Waiting {
			int owner;
			int item;
			Where floor;
			std::string name;
		};
		const auto die = [](World& w, int owner) {
			w.pets[Golem] = owner;
			w.hostScope = false;
			const auto plan = MakePlan(w, Golem, owner);
			Where where = w.OwnerDies(owner);
			w.hostScope = true;
			Waiting wait {owner, 107, plan.floor, ""};
			if (where == Where::Retry) where = SecondTry(w, wait);
			return std::pair(where, wait.name);
		};
		World w = Start();
		check("guest death: in the guest's backpack, named",
		      die(w, Guest) == std::pair(Where::Backpack, std::string("Stormshield")) && one(w) && w.backpack[107] == Guest);
		w = Start();
		w.room[Guest] = 0;
		check("guest death, no room: on the ground by the guest, named",
		      die(w, Guest) == std::pair(Where::ByOwner, std::string("Stormshield")) && one(w) && w.floor[107] == Guest);
		w = Start();
		w.room[Guest] = 0;
		w.blocked.insert(Guest);
		check("guest death, no room and no spot by the guest: by the golem",
		      die(w, Guest).first == Where::ByGolem && one(w) && w.floor[107] == Golem);
		w = Start();
		check("one-player owner death: in the backpack", die(w, Host).first == Where::Backpack && one(w) && w.backpack[107] == Host);
		w = Start();
		w.room[Host] = 0;
		check("one-player owner death, no room: by the golem",
		      die(w, Host).first == Where::ByGolem && one(w) && w.floor[107] == Golem);
		w = Start();
		w.GolemDied(Golem, Guest);
		check("the guest's golem, then the guest: one item", die(w, Guest).first == Where::NoItem && one(w));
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
	{  // the item's name
		constexpr auto Known = it::ItemStateIdentified;
		SetItem(it::Quality::Normal, -1, Known, it::ItemFlagRuneword);
		check("a runeword is named by its recipe", Name(3) == "Beast");
		check("a runeword whose recipe is not read is named by its base", Name(-1) == "Berserker Axe");
		SetItem(it::Quality::Normal, -1, Known, 0);
		check("a plain socketed item is named by its base", Name(3) == "Berserker Axe");
		SetItem(it::Quality::Unique, 5, Known, 0);
		check("a unique item is named by its row", Name(-1) == "Stormshield");
		SetItem(it::Quality::Set, 6, Known, 0);
		check("a set item is named by its row", Name(-1) == "Civerb's Ward");
		SetItem(it::Quality::Unique, 5, 0, 0);
		check("an unidentified unique is named by its base", Name(-1) == "Berserker Axe");
	}
	std::printf(fail == 0 ? "iron golem item: all passed\n" : "iron golem item: %d FAILED\n", fail);
	return fail == 0 ? 0 : 1;
}
