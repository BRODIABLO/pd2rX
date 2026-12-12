// Host check of Shadow Inspect's pure parts (BRODIABLO/Diablo#858): the wire format the joiner channel carries, tooltip color
// escapes and order, the item art choice and the paper doll's layout text. No SDK, no game.
#include "shadow_inspect_parts/doll_layout.h"
#include "shadow_inspect_parts/item_art.h"
#include "shadow_inspect_parts/tooltip_text.h"
#include "shadow_inspect_parts/wire.h"

#include <cstdint>
#include <cstdio>
#include <iterator>
#include <string>
#include <string_view>
#include <vector>

using namespace shadow_inspect;

namespace {

int failures = 0;

void Check(bool ok, const char* what) {
	if (!ok) {
		std::fprintf(stderr, "FAIL: %s\n", what);
		++failures;
	}
}

// A host reading, built the way ReadShadow writes it.
struct Reading {
	std::vector<uint8_t> bytes;

	explicit Reading(uint8_t items, uint8_t version = WireVersion, WireStats stats = {1234, 1500, 812, 75, 40, -20, 95}) {
		const WireHeader header{version, ReadStatus::Ok, items, 0, 418, 24, 77};
		Append(&header, sizeof(header));
		Append(&stats, sizeof(stats));
	}
	void Append(const void* data, size_t size) {
		const auto* p = static_cast<const uint8_t*>(data);
		bytes.insert(bytes.end(), p, p + size);
	}
	void Add(WireItem item, std::vector<WireStat> affix, std::vector<WireStat> base) {
		item.statCount = static_cast<uint8_t>(affix.size());
		item.baseStatCount = static_cast<uint8_t>(base.size());
		Append(&item, sizeof(item));
		Append(affix.data(), affix.size() * sizeof(WireStat));
		Append(base.data(), base.size() * sizeof(WireStat));
	}
};

auto RareGloves(uint8_t itemFlags = 0) -> WireItem {
	WireItem item{};
	item.bodyLoc = 10;
	item.quality = 6;
	item.stateFlags = WireStateEthereal;
	item.code = 0x20676c74;
	item.qualityRecordId = UINT32_MAX;
	item.itemLevel = 40;
	item.sockets = 1;
	item.itemFlags = itemFlags;
	return item;
}

void WireDecode() {
	Reading reading(1);
	reading.Add(RareGloves(), {{31, 0, 20}, {7, 0, 2560}}, {{31, 0, 12}, {73, 0, 18}});
	WireHeader header{};
	Snapshot snapshot;
	Check(DecodeReading(reading.bytes.data(), static_cast<uint32_t>(reading.bytes.size()), header, snapshot),
	      "wire: a well-formed reading decodes");
	Check(header.status == ReadStatus::Ok && header.monsterClass == 418 && header.level == 24 && header.unitId == 77,
	      "wire: the header carries over");
	const UnitStats& stats = snapshot.stats;
	Check(stats.life == 1234 && stats.maxLife == 1500 && stats.defense == 812 && stats.fire == 75 && stats.cold == 40 &&
	          stats.lightning == -20 && stats.poison == 95,
	      "wire: the stat block carries over, field for field");
	if (snapshot.items.size() != 1) {
		Check(false, "wire: one item");
		return;
	}
	const ItemSnapshot& item = snapshot.items[0];
	Check(item.location == BodyLocation::Gloves && item.code == 0x20676c74 && item.quality == 6 && item.itemLevel == 40 &&
	          item.sockets == 1 && item.ethereal && !item.runeword && item.statsComplete,
	      "wire: the item fields carry over");
	Check(item.stats.size() == 4 && !item.stats[0].base && !item.stats[1].base && item.stats[2].base && item.stats[3].base,
	      "wire: affix stats come first, then the base list's, marked as base");

	Reading two(2);
	WireItem helm = RareGloves();
	helm.bodyLoc = 1;
	two.Add(RareGloves(), {{31, 0, 20}}, {});
	two.Add(helm, {}, {{31, 0, 40}});
	Check(DecodeReading(two.bytes.data(), static_cast<uint32_t>(two.bytes.size()), header, snapshot) &&
	          snapshot.items.size() == 2 && snapshot.items[1].location == BodyLocation::Head &&
	          snapshot.items[1].stats.size() == 1 && snapshot.items[1].stats[0].base && snapshot.items[1].stats[0].value == 40,
	      "wire: a second item starts where the first one's stats end");
}

// ReadShadow marks an item whose stat list it cut; the decoder must carry the mark, never hide it.
void WireCutStats() {
	Reading reading(1);
	reading.Add(RareGloves(WireStatsCut), {{31, 0, 20}}, {{31, 0, 12}});
	WireHeader header{};
	Snapshot snapshot;
	Check(DecodeReading(reading.bytes.data(), static_cast<uint32_t>(reading.bytes.size()), header, snapshot) &&
	          snapshot.items.size() == 1,
	      "cut: the reading decodes");
	if (snapshot.items.size() != 1) {
		return;
	}
	Check(!snapshot.items[0].statsComplete, "cut: the item is marked incomplete");
}

void RunewordFlag() {
	Reading reading(1);
	reading.Add(RareGloves(WireRuneword), {{31, 0, 20}}, {});
	WireHeader header{};
	Snapshot snapshot;
	Check(DecodeReading(reading.bytes.data(), static_cast<uint32_t>(reading.bytes.size()), header, snapshot) &&
	          snapshot.items.size() == 1 && snapshot.items[0].runeword && snapshot.items[0].statsComplete,
	      "runeword: the flag carries over");
}

void WireRefusals() {
	Reading reading(1);
	reading.Add(RareGloves(), {{31, 0, 20}}, {{31, 0, 12}});
	WireHeader header{};
	Snapshot snapshot;
	const auto size = static_cast<uint32_t>(reading.bytes.size());
	Check(!DecodeReading(reading.bytes.data(), size - 1, header, snapshot), "refuse: a reading cut short");
	Check(!DecodeReading(reading.bytes.data(), sizeof(WireHeader) - 1, header, snapshot), "refuse: no full header");
	Check(!DecodeReading(reading.bytes.data(), sizeof(WireHeader) + sizeof(WireStats) - 1, header, snapshot) &&
	          snapshot.stats.life == 0 && snapshot.items.empty(),
	      "refuse: a reading cut inside the stat block, with nothing kept");

	Reading other(1, static_cast<uint8_t>(WireVersion - 1));
	other.Add(RareGloves(), {}, {});
	Check(!DecodeReading(other.bytes.data(), static_cast<uint32_t>(other.bytes.size()), header, snapshot),
	      "refuse: another wire version");

	Reading tooMany(1);
	WireItem item = RareGloves();
	item.statCount = MaxStatsPerItem + 1;
	tooMany.Append(&item, sizeof(item));
	tooMany.bytes.resize(tooMany.bytes.size() + (MaxStatsPerItem + 1) * sizeof(WireStat));
	Check(!DecodeReading(tooMany.bytes.data(), static_cast<uint32_t>(tooMany.bytes.size()), header, snapshot),
	      "refuse: more stats than the reader writes");

	Reading tooManyBase(1);
	item = RareGloves();
	item.baseStatCount = MaxBaseStatsPerItem + 1;
	tooManyBase.Append(&item, sizeof(item));
	tooManyBase.bytes.resize(tooManyBase.bytes.size() + (MaxBaseStatsPerItem + 1) * sizeof(WireStat));
	Check(!DecodeReading(tooManyBase.bytes.data(), static_cast<uint32_t>(tooManyBase.bytes.size()), header, snapshot),
	      "refuse: more base stats than the reader writes");

	Reading tooManyItems(MaxSlots + 1);
	for (int i = 0; i < MaxSlots + 1; ++i) {
		tooManyItems.Add(RareGloves(), {}, {});
	}
	Check(!DecodeReading(tooManyItems.bytes.data(), static_cast<uint32_t>(tooManyItems.bytes.size()), header, snapshot),
	      "refuse: more items than body slots");

	Reading empty(0);
	empty.bytes[1] = static_cast<uint8_t>(ReadStatus::NoUnit);
	Check(DecodeReading(empty.bytes.data(), static_cast<uint32_t>(empty.bytes.size()), header, snapshot) &&
	          header.status == ReadStatus::NoUnit && snapshot.items.empty(),
	      "refuse: a failed read decodes to its status and no items");
}

constexpr uint32_t Code(const char (&text)[4]) {
	return static_cast<uint32_t>(static_cast<uint8_t>(text[0])) | (static_cast<uint32_t>(static_cast<uint8_t>(text[1])) << 8) |
	       (static_cast<uint32_t>(static_cast<uint8_t>(text[2])) << 16) | (static_cast<uint32_t>(static_cast<uint8_t>(text[3])) << 24);
}

void Escapes() {
	using tooltip_text::Split;
	// UTF-8 "ÿ" + c + code, the one-byte lead, and a lead with no `c`.
	const auto utf8 = Split("\xc3\xbf" "c3Level 18 Battle Orders\n\xc3\xbf" "c9Rare Cap");
	Check(utf8.size() == 2 && utf8[0].code == '3' && utf8[0].text == "Level 18 Battle Orders" && utf8[1].code == '9' &&
	          utf8[1].text == "Rare Cap",
	      "escape: ÿc3 in UTF-8 gives the code and strips the escape");
	const auto single = Split("\xff" "c4The Gnasher");
	Check(single.size() == 1 && single[0].code == '4' && single[0].text == "The Gnasher", "escape: one-byte lead");
	const auto privateUse = Split("\xee\x81\xbe" "3Level 20 Blessed Hammer (144/255 Charges)");
	Check(privateUse.size() == 1 && privateUse[0].code == '3' && privateUse[0].text == "Level 20 Blessed Hammer (144/255 Charges)",
	      "escape: the private-use lead the live preview writes (EE 81 BE, then the code)");
	const auto bare =Split("\xc3\xbf" "3Level 18");
	Check(bare.size() == 1 && bare[0].code == '3' && bare[0].text == "Level 18", "escape: a lead without the c");
	const auto semicolon = Split("\xc3\xbf" "c;Purple");
	Check(semicolon.size() == 1 && semicolon[0].code == ';' && semicolon[0].text == "Purple", "escape: the ; code");
	const auto plain = Split("Plain\r\n\n  Indented");
	Check(plain.size() == 2 && plain[0].code == 0 && plain[0].text == "Plain" && plain[1].text == "  Indented", "plain lines, CR and empty lines");
	const auto middle = Split("a \xc3\xbf" "c1red\xc3\xbf" "c0 b");
	Check(middle.size() == 1 && middle[0].text == "a red b" && middle[0].code == '1' && middle[0].raw.size() > middle[0].text.size(),
	      "escape: a code inside a line keeps the first and the raw text");
	const auto notEscape = Split("\xc3\xbf" "x");
	Check(notEscape.size() == 1 && notEscape[0].code == 0 && notEscape[0].text.size() == 3, "a lead without a code is text");
}

void Order() {
	using tooltip_text::BottomUp;
	using tooltip_text::Split;
	using tooltip_text::TopDown;
	// The rare preview as the game writes it: the properties first and the name last (#661).
	const auto lines = Split("\xc3\xbf" "c3Level 18 Battle Orders\n\xc3\xbf" "c3+20 Life\n\xc3\xbf" "c9Cap\n\xc3\xbf" "c9Rare Name");
	Check(BottomUp(lines, '9') && !BottomUp(lines, '4'), "order: a later line carries the quality code and the first does not");
	const auto shown = TopDown(lines, '9');
	Check(shown.front().text == "Rare Name" && shown.back().text == "Level 18 Battle Orders" &&
	          lines.front().text == "Level 18 Battle Orders", "order: the display copy is name first, the game's lines stay");
	Check(TopDown(shown, '9').front().text == "Rare Name", "order: already top-down stays");
	const std::string joined = tooltip_text::JoinRaw(lines);
	Check(joined.rfind("\xc3\xbf" "c3Level 18", 0) == 0 && joined.find('\n') != std::string::npos,
	      "join: raw lines keep their escapes and the game's order");
	auto one = Split("\xc3\xbf" "c9Only");
	Check(!BottomUp(one, '9') && tooltip_text::NameIndex(one, '9') == 0, "order: a single line is not reversed");
	// The live 1.4.0 rare preview (#661 run 3 bytes): private-use escapes, properties first, the base in the quality's
	// code, then the name last with no escape and the item level.
	const auto live = Split("\xee\x81\xbe" "3Level 15 Amplify Damage (17/75 Charges)\n\xee\x81\xbe" "3+21 Defense\n\xee\x81\xbe"
	                        "0Claw Class - Very Fast Attack Speed\n\xee\x81\xbe" "9Scissors Suwayyah\nBeast Bite (81)\n \n");
	const std::string name = live[tooltip_text::NameIndex(live, '9')].text;
	Check(BottomUp(live, '9') && name == "Beast Bite (81)", "live: the name is the uncoloured last line, not the base");
	Check(TopDown(live, '9').front().text == "Beast Bite (81)", "live: the display copy starts with the name");
	// The fallback overlay draws TopDown's copy (name first, first property last); the doll's native tooltip takes JoinRaw
	// of the game's lines, still bottom-up (#858 review).
	const auto overlay = TopDown(live, '9');
	Check(overlay.back().text == "Level 15 Amplify Damage (17/75 Charges)" &&
	          tooltip_text::JoinRaw(live).rfind("\xee\x81\xbe" "3Level 15 Amplify", 0) == 0,
	      "overlay: drawn name first; the native tooltip keeps the game's bottom-up order");
	Check(item_art::SnakeName(item_art::WithoutLevel(name)) == "beast_bite", "live: the art key drops the item level");
	// A trailing line in another code does not hide the order.
	const auto tail = Split("\xee\x81\xbe" "3+20 Life\n\xee\x81\xbe" "4The Gnasher\n\xee\x81\xbe" "0(socket hint)");
	Check(BottomUp(tail, '4') && tail[tooltip_text::NameIndex(tail, '4')].text == "The Gnasher", "live: a trailing other line");
	// Top-down text keeps its first line as the name.
	const auto top = Split("\xee\x81\xbe" "4The Gnasher\n\xee\x81\xbe" "3+20 Life");
	Check(!BottomUp(top, '4') && tooltip_text::NameIndex(top, '4') == 0, "order: top-down names its first line");
}

void Art() {
	using item_art::Choose;
	using item_art::Source;
	Check(item_art::SnakeName("Civerb's Ward") == "civerbs_ward", "name: apostrophe dropped");
	Check(item_art::SnakeName("The Gnasher") == "the_gnasher", "name: spaces to underscore");
	Check(item_art::SnakeName("  Ume's  Lament! ") == "umes_lament", "name: runs and edges");
	Check(item_art::SnakeName("Skin of the Flayed One") == "skin_of_the_flayed_one", "name: words");
	Check(item_art::WithoutLevel("The Gnasher (81)") == "The Gnasher" && item_art::WithoutLevel("Rune (x)") == "Rune (x)" &&
	          item_art::WithoutLevel("()") == "()" && item_art::WithoutLevel("A (1) ") == "A",
	      "name: the item-level suffix is dropped, nothing else");
	Check(Choose(Code("hax"), 7, "The Gnasher (81)").source == Source::Unique, "art: a unique with its item level finds its art");

	Check(item_art::PadCode(Code("hax")) == Code("hax") + (0x20U << 24) && item_art::PadCode(0x20786168) == 0x20786168,
	      "code: NUL padding reads as the table's space padding");
	const auto hax = Choose(Code("hax"), 7, "The Gnasher");
	Check(hax.source == Source::Unique && std::string(hax.asset) == "axe/the_gnasher", "art: a unique takes its own art");
	const auto civerb = Choose(Code("lrg"), 5, "Civerb's Ward");
	Check(civerb.source == Source::Set && std::string(civerb.asset) == "shield/stormguild", "art: a set item takes its set art");
	const auto rare = Choose(Code("hax"), 6, "Whatever Name");
	Check(rare.source == Source::Base && std::string(rare.asset) == "axe/hand_axe", "art: a rare takes its base's art");
	const auto unknown = Choose(Code("hax"), 7, "A Name The Lists Do Not Have");
	Check(unknown.source == Source::Base && std::string(unknown.asset) == "axe/hand_axe", "art: an unknown unique falls back to the base");
	const auto nothing = Choose(Code("zzz"), 6, "Rare");
	Check(nothing.source == Source::None && nothing.asset == nullptr, "art: an unknown code has none");
	// The Humongous has one art per tier, chosen by its base's tier: normal on a Giant Axe, uber on the base that upgrades it.
	const auto giant = Choose(Code("gix"), 7, "The Humongous");
	Check(giant.source == Source::Unique && std::string(giant.asset) == "axe/giant_axe", "art: a normal base takes the normal art");
	bool tier1 = false, tier2 = false;
	for (const item_art::CodeArt& base : item_art::BaseArt) {
		if (base.tier == 1 && !tier1) {
			tier1 = true;
		}
		if (base.tier == 2 && !tier2) {
			tier2 = true;
		}
	}
	Check(tier1 && tier2 && item_art::BaseOf(Code("gix"))->tier == 0, "art: the tier columns are in the table");
	// The HD item sprites sit under their base table's folder (data/hd/global/ui/items/weapon/axe/hand_axe.sprite).
	Check(item_art::SpritePath(rare) == "items\\weapon\\axe\\hand_axe", "sprite path: weapon folder, backslashes, no extension");
	Check(item_art::SpritePath(civerb) == "items\\armor\\shield\\stormguild", "sprite path: a set shield sits under armor");
	Check(item_art::SpritePath(Choose(Code("rin"), 6, "Rare")) == "items\\misc\\ring\\ring", "sprite path: a ring sits under misc");
	// The tables are sorted for the binary search.
	bool sorted = true;
	for (size_t i = 1; i < std::size(item_art::BaseArt); ++i) {
		sorted &= item_art::BaseArt[i - 1].code < item_art::BaseArt[i].code;
	}
	for (size_t i = 1; i < std::size(item_art::UniqueArt); ++i) {
		sorted &= std::string_view(item_art::UniqueArt[i - 1].key) < item_art::UniqueArt[i].key;
	}
	for (size_t i = 1; i < std::size(item_art::SetArt); ++i) {
		sorted &= std::string_view(item_art::SetArt[i - 1].key) < item_art::SetArt[i].key;
	}
	Check(sorted, "tables: sorted and without duplicate keys");
}

void Layout() {
	const std::string json = doll::Layout();
	int depth = 0;
	bool balanced = true, inString = false;
	for (size_t i = 0; i < json.size(); ++i) {
		const char c = json[i];
		if (inString) {
			inString = !(c == '"' && json[i - 1] != '\\');
			continue;
		}
		inString = c == '"';
		depth += (c == '{' || c == '[') ? 1 : (c == '}' || c == ']') ? -1 : 0;
		balanced &= depth >= 0;
	}
	Check(balanced && depth == 0 && !inString, "layout: braces and strings balance");
	Check(json.find("\"name\": \"core-ui/ShadowDoll\"") != std::string::npos && json.find("\"type\": \"Panel\"") < 8,
	      "layout: the root is a Panel named <plugin-id>/<localId>");
	Check(json.find("InventoryGridWidget") == std::string::npos && json.find("InventorySlotWidget") == std::string::npos,
	      "layout: no backpack grid and no bound inventory slots");
	for (const uint8_t loc : shadow_inspect::SlotOrder) {
		const doll::Slot* slot = doll::SlotOf(loc);
		Check(slot != nullptr, "layout: every body location has a slot");
		if (slot != nullptr) {
			Check(json.find("\"" + doll::ArtName(*slot) + "\"") != std::string::npos &&
			          json.find("\"" + doll::HitName(*slot) + "\"") != std::string::npos,
			      "layout: each slot has an art widget and a hit widget");
		}
	}
	Check(std::size(doll::Slots) == sizeof(shadow_inspect::SlotOrder), "layout: one slot per body location");
	// The loader refuses a plugin layout text reference without a namespace, the layout parse then fails and the game
	// asserts in WidgetLoader (the #661 first-run hang): every "@" reference names its namespace.
	bool namespaced = true;
	for (size_t at = json.find("\"@"); at != std::string::npos; at = json.find("\"@", at + 2)) {
		const size_t end = json.find('"', at + 1);
		const size_t colon = json.find(':', at + 1);
		namespaced &= colon != std::string::npos && colon < end;
	}
	Check(namespaced, "layout: every text reference has a namespace (@d2r: or @core-ui:)");

	// The stat block: the mercenary panel's rows, names and labels, without the XP bar, name, level, Strength and Dexterity.
	const auto has = [&](const std::string& text) { return json.find(text) != std::string::npos; };
	Check(std::size(doll::StatLines) == 6, "layout: six stat rows (life, defense, four resistances)");
	for (const doll::StatLine& line : doll::StatLines) {
		Check(has(std::string("\"name\": \"") + line.titleName + "\"") && has(std::string("\"name\": \"") + line.valueName + "\"") &&
		          has(std::string("\"text\": \"") + line.label + "\""),
		      "layout: each stat row has its label widget, its label and its value widget");
		Check(std::string_view(line.label).rfind("@d2r:strchr", 0) == 0, "layout: stat labels reuse the game's strchr strings");
	}
	Check(has("\"name\": \"HPStat\", \"fields\": { \"rect\": { \"x\": 328, \"y\": 1081, \"width\": 237, \"height\": 59 }") &&
	          has("\"name\": \"PoisonText\", \"fields\": { \"rect\": { \"x\": 953, \"y\": 1412, \"width\": 115, \"height\": 59 }"),
	      "layout: the rows keep the mercenary panel's positions");
	for (const char* dropped : {"XpProgress", "ExpBarWidget", "CharacterName", "HireTypeText", "StrengthTitle", "StrengthStat",
	                            "DexTitle", "DexStat", "strchrstr", "strchrdex"}) {
		Check(!has(dropped), "layout: no XP bar, name, level, Strength or Dexterity");
	}
}

// The resistances as the native mercenary panel displays them.
void Resists() {
	Check(DisplayedResist(30, 0, 0) == 30, "resist: Normal shows the stat");
	Check(DisplayedResist(30, 0, -100) == -70, "resist: Hell takes the penalty");
	Check(DisplayedResist(250, 0, -100) == 75 && DisplayedResist(250, 5, -100) == 80, "resist: capped at 75 plus max resist");
	Check(DisplayedResist(250, 50, 0) == 95, "resist: never above 95");
	Check(DisplayedResist(-200, 0, -100) == -100, "resist: never below -100");
}


}  // namespace

int main() {
	WireDecode();
	WireCutStats();
	RunewordFlag();
	WireRefusals();
	Escapes();
	Order();
	Art();
	Layout();
	Resists();
	if (failures != 0) {
		std::fprintf(stderr, "%d check(s) failed\n", failures);
		return 1;
	}
	std::puts("shadow inspect: all checks passed");
	return 0;
}
