// Host check of common/ground_tags/tags.h (BRODIABLO/Diablo#1539): each gold, level and affix level limit on both sides,
// which items a tag can go on, the Grail marker of identified and unidentified items, and the label and tooltip text. The
// Grail part reads the committed tables, so a base the Grail lost or a moved row fails here.
#include "ground_tags/tags.h"
#include "item_notes/tables.h"
#include "maps/catalogue_identity.h"
#include "maps/discovery_history.h"

#include <cstdio>
#include <fstream>
#include <iterator>
#include <set>

using namespace pd2rx::ground_tags;
using notes::Facts;

static int g_fail = 0;
static void check(const std::string& name, bool ok) {
	if (!ok) {
		std::printf("FAIL  %s\n", name.c_str());
		++g_fail;
	}
}

static auto Read(const char* name) -> std::string {
	std::ifstream file(std::string(PD2RX_EXCEL_DIR) + "/" + name, std::ios::binary);
	const std::string text {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
	check(std::string(name) + " is read", !text.empty());
	return text;
}

static void Limit(int difficulty, int fromLevel, int toLevel, int price, Sell below, Sell at) {
	for (const int level : {fromLevel, toLevel}) {
		const std::string where = std::to_string(difficulty) + "/" + std::to_string(level) + "/" + std::to_string(price);
		check("sell limit " + where, SellTag(difficulty, level, price) == at);
		check("one gold below " + where, SellTag(difficulty, level, price - 1) == below);
	}
}

static void SellLimits() {
	Limit(Normal, 1, 4, 1000, Sell::None, Sell::Thousands);
	Limit(Normal, 5, 9, 3000, Sell::None, Sell::Thousands);
	Limit(Normal, 10, 19, 5000, Sell::None, Sell::Thousands);
	Limit(Normal, 20, 29, 10000, Sell::None, Sell::Thousands);
	Limit(Normal, 30, 59, 10000, Sell::None, Sell::Gray);
	Limit(Normal, 30, 59, 20000, Sell::Gray, Sell::Orange);
	Limit(Normal, 60, 99, 20000, Sell::None, Sell::Orange);
	Limit(Nightmare, 1, 59, 10000, Sell::None, Sell::Gray);
	Limit(Nightmare, 1, 59, 20000, Sell::Gray, Sell::Orange);
	Limit(Nightmare, 60, 99, 20000, Sell::None, Sell::Orange);
	Limit(Hell, 1, 99, 25000, Sell::None, Sell::Orange);
	check("no level, no tag", SellTag(Hell, 0, 35000) == Sell::None);
}

static notes::Tables g_tables;

static auto Item(const char* code, int quality) -> Facts {
	Facts f;
	f.code = code;
	f.types = notes::TypesOf(g_tables, code);
	f.quality = quality;
	f.identified = true;
	return f;
}

static void SellItems() {
	for (const char* code : {"rin", "amu", "jew", "cm1", "lsd", "ktr", "plt", "tow", "aqv"}) {
		check(std::string("a magic item can have the tag: ") + code, Sellable(Item(code, notes::Magic)));
		check(std::string("a rare item can have the tag: ") + code, Sellable(Item(code, notes::Rare)));
		for (const int quality : {notes::Set, notes::Unique, notes::Crafted}) {
			check(std::string("other qualities never: ") + code, !Sellable(Item(code, quality)));
		}
	}
	for (const char* code : {"lsd", "sst", "dr1", "ne1"}) {
		check(std::string("a non-magic weapon, pelt or head: ") + code, Sellable(Item(code, notes::Normal)));
	}
	for (const char* code : {"plt", "cap", "tow", "lgl", "lbl", "lbt", "r33", "gzv", "key", "gld", "tbk", "t11", "leg"}) {
		check(std::string("no other non-magic item: ") + code, !Sellable(Item(code, notes::Normal)));
	}
	check("no map", !Sellable(Item("t11", notes::Rare)));
	Facts f = Item("lsd", notes::Magic);
	f.identified = false;
	check("not unidentified", !Sellable(f));
	f = Item("lsd", notes::Magic);
	f.corruption = 1;
	check("not corrupted", !Sellable(f));
	f = Item("lsd", notes::Normal);
	f.runeword = true;
	check("no runeword", !Sellable(f));
}

// Colour codes as {x}, so a label reads in one line
static auto Shown(std::string text) -> std::string {
	for (size_t at = 0; (at = text.find(lines::Lead)) != std::string::npos;) {
		text.replace(at, lines::Lead.size() + 1, std::string("{") + text[at + lines::Lead.size()] + "}");
	}
	return text;
}

static void Labels() {
	const LabelEdit none = Label({}, "Cap", 3);
	check("no tag leaves the label", none.prefix.empty() && none.suffix.empty());
	const LabelEdit thousands = Label({.sell = Sell::Thousands, .price = 1999}, "Cap", 3);
	check("$1k: " + Shown(thousands.prefix), Shown(thousands.prefix) == "{8}${0}1k {3}" && thousands.suffix.empty());
	check("$25k", Shown(SellText(Sell::Thousands, 25000)) == "{8}${0}25k");
	check("gray ($)", Shown(SellText(Sell::Gray, 10000)) == "{5}({5}${5})");
	check("orange ($)", Shown(SellText(Sell::Orange, 20000)) == "{5}({8}${5})");
	const LabelEdit grail = Label({.grail = true}, "Cap", 4);
	check("[GRAIL]: " + Shown(grail.suffix), Shown(grail.suffix) == " {;}[GRAIL]{4}" && grail.prefix.empty());
	for (const uint32_t palette : {0U, 3U, 5U, 9U, 13U, 15U, 18U, 19U, 20U, 25U, 27U}) {
		check("the name keeps its colour after the tag", Label({.sell = Sell::Orange}, "Cap", palette).prefix.ends_with(Coloured(CodeOf(palette), "")));
	}
	const std::string filtered = Coloured('1', "Harpoon\nDread Bolt");
	check("a filter's code carries to the name's line", Label({.sell = Sell::Orange}, filtered, 15).prefix.ends_with(Coloured('1', "")));
	check("and past [GRAIL]", Label({.grail = true}, filtered, 15).suffix.ends_with(Coloured('1', "")));
	check("one line: the tag comes first", WithPrefix("Phase Blade", "$ ") == "$ Phase Blade");
	check("a rare name above its base", WithPrefix("Harpoon\nDread Bolt", "$ ") == "Harpoon\n$ Dread Bolt");
	const LabelEdit both = Label({.sell = Sell::Orange, .grail = true}, "Cap", 18);
	check("tags on both sides keep the name's colour", both.prefix.ends_with(Coloured('B', "")) && both.suffix.ends_with(Coloured('B', "")));
	check("a guest's price is kept apart", PriceKey(1, 7) != PriceKey(2, 7) && PriceKey(1, 7) != PriceKey(1, 8));
}

static void Grail() {
	const std::string uniques = Read("uniqueitems.txt"), sets = Read("setitems.txt");
	const auto counted = [](int category) {
		return [category](int record) {
			const auto* row = catalogue_identity::lookup(category, record);
			return row != nullptr && row->has(catalogue_identity::Counted) ? row->identity : -1;
		};
	};
	const GrailBases bases = ParseGrailBases(uniques, "code", counted(0)), setBases = ParseGrailBases(sets, "item", counted(1));
	const auto one = [](std::initializer_list<int> have) {
		return [found = std::set<int>(have)](int key) { return found.contains(key); };
	};
	const auto all = [](int) { return true; };
	const auto nothing = [](int) { return false; };

	// The records of the marker are the rows the game numbers
	const lines::Table t = lines::ParseTable(uniques);
	int record = 0;
	for (const auto& row : t.rows) {
		const auto name = lines::Table::Cell(row, t.Column("index"));
		if (!name.empty() && name != "Expansion") {
			// "Warlock Class Pack" takes a number but its *ID is empty
			const auto id = lines::Table::Cell(row, t.Column("*ID"));
			check("row number of " + std::string(name), id.empty() || lines::Number(id) == record);
			++record;
		}
	}
	check("rings can be many uniques", bases.keys.at("rin").size() > 5);
	check("set bases are read", setBases.keys.size() > 50);

	const auto& rings = bases.keys.at("rin");
	std::set<int> most(rings.begin(), rings.end() - 1);
	const auto allButOne = [&](int key) { return most.contains(key); };
	check("unidentified: one of several missing", GrailMissing(true, bases, "rin", false, -1, allButOne));
	check("unidentified: all recorded", !GrailMissing(true, bases, "rin", false, -1, all));
	check("unidentified: the record is not looked at", GrailMissing(true, bases, "rin", false, *most.begin(), allButOne));
	check("unidentified: a base with no Grail item", !GrailMissing(true, bases, "r01", false, -1, nothing));
	check("identified: missing", GrailMissing(true, bases, "rin", true, 7, one({8})));
	check("identified: recorded", !GrailMissing(true, bases, "rin", true, 7, one({7})));
	check("identified: not a Grail item", !GrailMissing(true, bases, "rin", true, -1, nothing));
}

// The record as core-events hands it to the marker: loaded with rows, loaded and empty, and a read that failed (#1876).
static void GrailRecord() {
	namespace fs = std::filesystem;
	const std::string uniques = Read("uniqueitems.txt");
	const GrailBases bases = ParseGrailBases(uniques, "code", [](int record) {
		const auto* row = catalogue_identity::lookup(0, record);
		return row != nullptr && row->has(catalogue_identity::Counted) ? row->identity : -1;
	});
	const int ring = bases.keys.at("rin").front();
	const fs::path root = fs::temp_directory_path() / ("pd2rx-ground-tags-check-" + std::to_string(GetCurrentProcessId()));
	fs::remove_all(root);

	grail::HistoryRecord record;
	grail::DiscoverySnapshot seen {};
	const auto marked = [&](bool loaded) {
		return GrailMissing(loaded, bases, "rin", true, ring, [&](int key) { return seen[0].contains(key); });
	};

	check("empty: a character with no marker folder loads", record.load(root / "empty") && record.copyTo(seen));
	check("empty: nothing recorded", seen[0].empty() && seen[1].empty() && seen[2].empty());
	check("empty: a missing item is marked", marked(record.copyTo(seen)));
	check("empty: an unidentified one too", GrailMissing(record.copyTo(seen), bases, "rin", false, -1, [](int) { return false; }));

	check("loaded: the marker is written", grail::writeMarker(root / "one", 0, ring) == grail::WriteResult::Saved);
	check("loaded: the record loads", record.load(root / "one") && record.copyTo(seen));
	check("loaded: the recorded item is not marked", seen[0].contains(ring) && !marked(record.copyTo(seen)));

	// a file where the set folder belongs: the read fails after the unique folder was read
	check("failed: the folder is written", grail::writeMarker(root / "bad", 0, ring) == grail::WriteResult::Saved);
	std::ofstream(root / "bad" / "1") << "x";
	check("failed: the record does not load", !record.load(root / "bad") && !record.loaded);
	seen = {};
	seen[2].insert(3);
	check("failed: the reader's copy is left alone", !record.copyTo(seen) && seen[2].contains(3));
	check("failed: no rows of the record before are kept", record.rows[0].empty());
	check("failed: an identified item is not marked", !marked(record.copyTo(seen)));
	check("failed: nor an unidentified one",
	      !GrailMissing(record.copyTo(seen), bases, "rin", false, -1, [](int) { return false; }));

	check("cleared: not loaded", record.load(root / "one") && (record.clear(), !record.copyTo(seen)));
	fs::remove_all(root);
}

static void Vendor() {
	Facts armour = Item("plt", notes::Magic), shield = Item("tow", notes::Magic), staff = Item("sst", notes::Magic);
	for (const Facts* f : {&armour, &shield}) {
		check("armour: 69,999 at level 80", IsVendorDeal(*f, false, Hell, 80, 69999, 75));
		check("armour: not 70,000", !IsVendorDeal(*f, false, Hell, 80, 70000, 75));
		check("armour: not level 79", !IsVendorDeal(*f, false, Hell, 79, 69999, 75));
		check("armour: not affix level 74", !IsVendorDeal(*f, false, Hell, 80, 69999, 74));
	}
	check("armour that returns damage", !IsVendorDeal(armour, true, Hell, 80, 100, 99));
	constexpr int under[] = {30000, 50000, 100000};
	for (int difficulty = Normal; difficulty <= Hell; ++difficulty) {
		check("staff: under the limit", IsVendorDeal(staff, false, difficulty, 50, under[difficulty] - 1, 50));
		check("staff: not at the limit", !IsVendorDeal(staff, false, difficulty, 50, under[difficulty], 50));
	}
	check("staff: not level 49", !IsVendorDeal(staff, false, Hell, 49, 100, 50));
	check("staff: not affix level 49", !IsVendorDeal(staff, false, Hell, 50, 100, 49));
	check("no price yet", !IsVendorDeal(staff, false, Hell, 50, 0, 50));
	for (const char* code : {"wnd", "scp", "wsp", "ob1", "ne1", "dr1", "ba1", "btl", "9tw", "7tw", "axf", "9xf", "7xf", "clb", "9cl", "spc", "9sp"}) {
		check(std::string("caster deal: ") + code, IsVendorDeal(Item(code, notes::Magic), false, Hell, 60, 5000, 60));
	}
	for (const char* code : {"lsd", "rin", "cap", "ktr", "plt", "7cl"}) {
		check(std::string("no caster deal: ") + code, !IsVendorDeal(Item(code, notes::Magic), false, Hell, 60, 5000, 99));
	}
	check("magic only", !IsVendorDeal(Item("sst", notes::Rare), false, Hell, 60, 5000, 60));
	const std::string body = Coloured('0', "Cost: 5000") + "\n" + Coloured('3', "Jade Short Staff");
	check("the name gets the tag: " + Shown(TagVendorName(body, "Jade Short Staff")),
	      Shown(TagVendorName(body, "Jade Short Staff")) == "{0}Cost: 5000\n{3}{5}({8}${5}) {3}Jade Short Staff");
	check("no name, no change", TagVendorName(body, "Other").empty() && TagVendorName(body, "").empty());
}

// The sell tag in the tooltip of an item the player has: before the whole name line, which keeps its colour
static void OwnedTooltip() {
	const auto tagged = [](const std::string& body, const char* name, Sell sell, int price) {
		return Shown(TagOwnedName(body, name, sell, price));
	};
	const std::string head = Coloured('0', "Defense: 6") + "\n" + Coloured('5', "I * Unraveller Head (68)");
	check("the tag comes before the whole name line: " + tagged(head, "Unraveller Head (68)", Sell::Orange, 25000),
	      tagged(head, "Unraveller Head (68)", Sell::Orange, 25000) == "{0}Defense: 6\n{5}({8}${5}) {0}{5}I * Unraveller Head (68)");
	const std::string rare = Coloured('9', "Bone Shield") + "\nBeast Bite (81)";
	const std::string rareTagged = "{9}Bone Shield\n{5}({5}${5}) {9}Beast Bite (81)";
	check("a rare name above its base, with no code of its own", tagged(rare, "Bone Shield\nBeast Bite (81)", Sell::Gray, 10000) == rareTagged);
	check("a rare name given first", tagged(rare, "Beast Bite (81)\nBone Shield", Sell::Gray, 10000) == rareTagged);
	check("a shop's price line above the name stays as it is: " + tagged(head + "\nSell value: 5000", "Unraveller Head (68)", Sell::Orange, 25000),
	      tagged(head + "\nSell value: 5000", "Unraveller Head (68)", Sell::Orange, 25000) ==
	          "{0}Defense: 6\n{5}({8}${5}) {0}{5}I * Unraveller Head (68)\nSell value: 5000");
	check("a price in thousands", tagged("Cap", "Cap", Sell::Thousands, 1999) == "{8}${0}1k {0}Cap");
	check("no tag, no change", TagOwnedName(head, "Unraveller Head (68)", Sell::None, 0).empty());
	check("no name, no tag", TagOwnedName(head, "", Sell::Orange, 25000).empty() && TagOwnedName(head, "Cap", Sell::Orange, 25000).empty());
}

// The price function reads the quest record only for the quest flags of the vendor's npc.txt row
void Pricing() {
	for (int difficulty = Normal; difficulty <= Hell; ++difficulty) {
		check("a price needs a player and a quest record", CanPrice(true, true, difficulty) && !CanPrice(false, true, difficulty) &&
		                                                       !CanPrice(true, false, difficulty) && !CanPrice(false, false, difficulty));
		check("no price yet, no tag", SellTag(difficulty, 1, NoPrice) == Sell::None && SellTag(difficulty, 99, NoPrice) == Sell::None);
	}
	check("no price outside the three difficulties", !CanPrice(true, true, Normal - 1) && !CanPrice(true, true, Hell + 1));
	const std::string text = Read("npc.txt");
	const lines::Table npc = lines::ParseTable(text);
	const auto number = [&](const auto& row, const char* column) { return lines::Number(lines::Table::Cell(row, npc.Column(column))); };
	int malah = 0;
	for (const auto& row : npc.rows) {
		if (lines::Table::Cell(row, npc.Column("npc")) == "malah") {
			++malah;
			check("her price reads the quest record", number(row, "questflag A") > 0);
			for (const char* group : {"A", "B", "C"}) {
				const bool used = number(row, (std::string("questflag ") + group).c_str()) > 0;
				check("no quest changes what she pays", !used || number(row, (std::string("questbuymult ") + group).c_str()) == 1024);
			}
			check("she pays the most", number(row, "max buy") == 25000 && number(row, "max buy (N)") == 30000 && number(row, "max buy (H)") == 35000);
		}
	}
	check("npc.txt has malah", malah == 1);
}

int main() {
	g_tables = notes::ParseTables(Read("itemtypes.txt"), Read("armor.txt"), Read("weapons.txt"), Read("misc.txt"), Read("charstats.txt"));
	check("the damage return stat", StatId(Read("itemstatcost.txt"), "item_attackertakesdamage") == 78);
	Pricing();
	SellLimits();
	SellItems();
	Labels();
	Grail();
	GrailRecord();
	Vendor();
	OwnedTooltip();
	std::printf(g_fail == 0 ? "ground_tags_check: ok\n" : "ground_tags_check: %d failed\n", g_fail);
	return g_fail == 0 ? 0 : 1;
}
