// pd2rX: rare alternate inventory skins (PD2's Alternative Item Skins). A unique or set item from the table below can
// drop with stat item_shiny_appearance (value = the skin variant); the client then draws the item with its pd2rX_alt_*
// HD sprite instead of its uniques.json/sets.json art, with no inventory colour transform, and its tooltip says so.
//
// - Roll (server): no PluginSDK service reports a fresh drop or adds a saved stat to an existing item (lifecycle's
//   MonsterDeathListener runs after the drop; ItemEdit has no stats; StatService writes the base list, which items do not
//   save). So the one CALL of DropItemAt inside TreasureClassDropCore (1.4.x: 0x4410c7) is redirected: TC drops only
//   (monsters, bosses, chests, quests), never vendors, gambling, the cube or imbue. core-events' DropItemAt entry hook
//   still runs: the original call target is its hooked entry. A hit is `roll % (N * 64) < 100` with the dropping unit's
//   seed (1.5625 / N, N per item below), and the stat goes on the item's saved magic list with D2R's ApplyCubeMod, as
//   core-events' CorruptItem does for corruption on a fresh drop.
// - Sprite (client): the item HD sprite path resolver calls the uniques.json/sets.json name lookup once per draw (1.4.x:
//   CALL at 0xc787f, (asset manager, item) -> name like "helmet/cap_hat", appended to "items" + the category dir). No
//   service draws items, so that one call is redirected, through a stub: an alt-skinned (identified) item gets its alt
//   name, in the same form, and the stub also sets the resolver's "row names an inventory file" flag (r12b), which 17
//   of the table's rows lack and without which the resolver drops the name. Every other item keeps the native name.
// - Colour: dye_tint.cpp's legacy colour hook returns no palette shift for the item AltSkinned() accepts while its HD
//   draw (0xc7020, also dye_tint's) runs, so the draw writes no transform and the alternate shows its own colours. The
//   sprite stays off unless those hooks are in.
// - Tooltip: SharedEventService item tooltip listener + ItemService::getItemDetails, no hook.
// Item rows resolve by name from the mod's uniqueitems.txt / setitems.txt at install (D2R numbers them by row, skipping
// "Expansion"); the ids below are the fallback when a table cannot be read, and pd2rx/tests/test_alt_skins.py checks them.
#include "shared.h"
#include "corruption_lines.h"
#include "mod_resources.h"
#include "property_ids.h"

#include <D2RLPlugin/item.h>
#include <D2RLPlugin/shared_events.h>

#include <array>
#include <vector>

auto AltSkinned(Unit* item) noexcept -> bool;  // below, outside the anonymous namespace (dye_tint.cpp calls it too)
extern bool g_dyeTintPlainOn;                  // dye_tint.cpp

namespace {

enum class Pick : uint8_t {
	Fixed,    // variant 1
	Random,   // one of the sprites, 50/50 for two; the variant is that sprite
	Element,  // variant 1; the sprite follows the Ormus' Robes skill element at draw time (fire, cold, lightning)
};

struct Skin {
	bool set;           // setitems.txt row, else uniqueitems.txt
	const char* row;    // the table's index (name) column
	int32_t id;         // its row number in PD2R's tables, used when a table cannot be read
	int32_t baseN;      // 1 in baseN / 1.5625 drops of this item gets an alternate skin
	Pick pick;
	const char* sprites[3];  // under data/hd/global/ui/items/ (no extension: .sprite and .lowend.sprite both ship)
};

// alt-skins table: one row per item (kind, row name, id, base N, pick, sprite paths)
constexpr Skin Skins[] = {
    {false, "Mang Song's Lesson", 322, 40, Pick::Fixed, {"weapon/staff/pd2rx_alt_mang_songs_lesson"}},
    {false, "Earthshifter", 385, 50, Pick::Fixed, {"weapon/hammer/pd2rx_alt_earth_shifter"}},
    {false, "Herald of Zakarum", 285, 50, Pick::Fixed, {"armor/shield/pd2rx_alt_herald_of_zakarum"}},
    {false, "Shadowdancer", 309, 50, Pick::Fixed, {"armor/boot/pd2rx_alt_shadowdancer"}},
    {false, "Giantskull", 379, 60, Pick::Fixed, {"armor/helmet/pd2rx_alt_giant_skull"}},
    {false, "Ribcracker", 184, 60, Pick::Fixed, {"weapon/staff/pd2rx_alt_ribcracker"}},
    {false, "Headhunter's Glory", 390, 60, Pick::Fixed, {"armor/shield/pd2rx_alt_head_hunters_glory"}},
    {false, "Wartraveler", 240, 60, Pick::Fixed, {"armor/boot/pd2rx_alt_war_traveler"}},
    {false, "Stormspire", 264, 60, Pick::Fixed, {"weapon/polearm/pd2rx_alt_stormspire"}},
    {false, "The Grandfather", 261, 60, Pick::Random,
     {"weapon/sword/pd2rx_alt_the_grandfather", "weapon/sword/pd2rx_alt_the_grandfather_remodded"}},
    {false, "Ormus' Robes", 358, 60, Pick::Element,
     {"armor/armor/pd2rx_alt_ormus_robes_fire", "armor/armor/pd2rx_alt_ormus_robes_cold",
      "armor/armor/pd2rx_alt_ormus_robes_lightning"}},
    {false, "Medusa's Gaze", 349, 80, Pick::Fixed, {"armor/shield/pd2rx_alt_medusas_gaze"}},
    {false, "Guardian Angel", 218, 80, Pick::Fixed, {"armor/armor/pd2rx_alt_guardian_angel"}},
    {false, "Arachnid Mesh", 373, 80, Pick::Fixed, {"armor/belt/pd2rx_alt_arachnid_mesh"}},
    {true, "Natalya's Shadow", 64, 80, Pick::Fixed, {"armor/armor/pd2rx_alt_natalyas_shadow"}},
    {false, "Stormshield", 253, 90, Pick::Fixed, {"armor/shield/pd2rx_alt_stormshield"}},
    {false, "Buriza-Do Kyanon", 198, 100, Pick::Fixed, {"weapon/bow/pd2rx_alt_buriza_do_kyanon"}},
    {false, "Bloodraven's Charge", 332, 100, Pick::Fixed, {"weapon/bow/pd2rx_alt_bloodravens_charge"}},
    {false, "Ravenlore", 350, 100, Pick::Fixed, {"armor/pelt/pd2rx_alt_ravenlore"}},
    {false, "Harlequin Crest", 248, 110, Pick::Fixed, {"armor/helmet/pd2rx_alt_harlequin_crest"}},
    {false, "Fleshripper", 304, 110, Pick::Fixed, {"weapon/knife/pd2rx_alt_fleshripper"}},
    {false, "Shaftstop", 215, 130, Pick::Fixed, {"armor/armor/pd2rx_alt_shaftstop"}},
    {false, "Fenris", 487, 140, Pick::Fixed, {"armor/pelt/pd2rx_alt_fenris"}},
    {false, "String of Ears", 242, 140, Pick::Fixed, {"armor/belt/pd2rx_alt_string_of_ears"}},
    {false, "The Spirit Shroud", 209, 140, Pick::Fixed, {"armor/armor/pd2rx_alt_spirit_shroud"}},
    {false, "Chance Guards", 104, 160, Pick::Fixed, {"armor/glove/pd2rx_alt_chance_guards"}},
    {false, "Venom Grip", 232, 160, Pick::Fixed, {"armor/glove/pd2rx_alt_venom_grip"}},
    {false, "Hellslayer", 254, 160, Pick::Fixed, {"weapon/axe/pd2rx_alt_hellslayer"}},
    {false, "Crainte Vomir", 162, 160, Pick::Fixed, {"weapon/sword/pd2rx_alt_crainte_vomir"}},
    {false, "Hexfire", 156, 160, Pick::Fixed, {"weapon/sword/pd2rx_alt_hexfire"}},
};
constexpr size_t SkinCount = std::size(Skins);

// PD2's odds unit: a hit is roll % (N * RollScale) < RollHits, so 1.5625 / N (1 in 0.64 N).
constexpr uint32_t RollScale = 64, RollHits = 100;

// Ormus' Robes' sorceress skills (item/ormus.cpp SorceressSkills; skills.txt EType) -> sprite 0 fire, 1 cold, 2 lightning.
constexpr int32_t OrmusSkills[][2] = {
    {36, 0}, {47, 0}, {46, 0}, {51, 0}, {56, 0}, {455, 0}, {62, 0}, {448, 0},           // fire
    {39, 1}, {45, 1}, {44, 1}, {55, 1}, {59, 1}, {441, 1}, {64, 1},                     // cold
    {38, 2}, {49, 2}, {48, 2}, {53, 2}, {43, 2},                                        // lightning
};
constexpr uint32_t StatSingleSkill = 107;  // item_singleskill: Ormus' Robes' skill is its layer

constexpr uint32_t UnitTypeItem = 4;
constexpr int UnitTypeAt = 0x0, ItemFileIndexAt = 0x34;  // unit type; the item data's SetItems/UniqueItems row
constexpr int32_t QualitySet = 5, QualityUnique = 7;
constexpr uint32_t ItemIdentified = 0x10;

// "Alternate Skin"; no string id (#839).
// Plain white: this listener's text gets no colour parsing (live check: "ÿc", U+E07E and the one-byte FF lead all
// printed literally), so the line carries no marker.
constexpr char TooltipLine[] = "Alternate Skin";

using DropItemAtFn = Unit* (*)(Game* game, Unit* source, int32_t row, int32_t quality, int32_t index, uint32_t flags) noexcept;
using UniqueNameFn = const char* (*)(void* assets, Unit* item) noexcept;

DropItemAtFn g_dropOriginal = nullptr;
UniqueNameFn g_nameOriginal = nullptr;
std::array<int32_t, SkinCount> g_rows {};  // resolved table row per skin, -1 off
int32_t g_stat = -1;                       // item_shiny_appearance
int32_t g_property = -1;                   // shiny-appearance
const D2RL::ItemService* g_items = nullptr;
bool g_spriteOn = false;  // the sprite redirect is in: only then does the colour transform go

auto UnitStatOf(Unit* unit, uint32_t stat, uint32_t layer) noexcept -> int32_t {
	const auto fn = d2r::Engine<int32_t (*)(Unit*, uint32_t, uint32_t) noexcept>(d2r::sig::UnitStat);
	return fn != nullptr ? fn(unit, stat, layer) : 0;
}

// The table entry of an item unit, or null.
auto SkinOf(Unit* item) noexcept -> const Skin* {
	if (item == nullptr || At<uint32_t>(item, UnitTypeAt) != UnitTypeItem) {
		return nullptr;
	}
	const auto quality = d2r::Engine<int32_t (*)(Unit*) noexcept>(d2r::sig::ItemQuality);
	const auto* data = At<const uint8_t*>(item, d2r::rva::UnitData);
	if (quality == nullptr || data == nullptr) {
		return nullptr;
	}
	const int32_t q = quality(item);
	if (q != QualityUnique && q != QualitySet) {
		return nullptr;
	}
	const auto file = At<int32_t>(data, ItemFileIndexAt);
	for (size_t i = 0; i < SkinCount; ++i) {
		if (g_rows[i] == file && Skins[i].set == (q == QualitySet)) {
			return &Skins[i];
		}
	}
	return nullptr;
}

auto VariantOf(Unit* item) noexcept -> int32_t {
	return g_stat >= 0 ? UnitStatOf(item, static_cast<uint32_t>(g_stat), 0) : 0;
}

auto SpriteCount(const Skin& skin) noexcept -> int32_t {
	int32_t n = 0;
	while (n < 3 && skin.sprites[n] != nullptr) {
		++n;
	}
	return n;
}

// The resolver's form of a sprite path: without the category folder ("armor/" or "weapon/"), which it adds itself.
auto LookupName(const char* path) noexcept -> const char* {
	const char* slash = std::strchr(path, '/');
	return slash != nullptr ? slash + 1 : path;
}

// The sprite of an alt-skinned item, or null.
auto AltSprite(Unit* item) noexcept -> const char* {
	const Skin* skin = SkinOf(item);
	const int32_t variant = skin != nullptr ? VariantOf(item) : 0;
	if (variant <= 0) {
		return nullptr;
	}
	int32_t pick = variant - 1;
	if (skin->pick == Pick::Element) {
		pick = 0;  // fire when no listed skill is on the item
		for (const auto& [skill, element] : OrmusSkills) {
			if (UnitStatOf(item, StatSingleSkill, static_cast<uint32_t>(skill)) != 0) {
				pick = element;
				break;
			}
		}
	}
	return pick < SpriteCount(*skin) ? skin->sprites[pick] : skin->sprites[0];
}

// --- Roll -----------------------------------------------------------------------------------------------------------
auto AltDrop(Game* game, Unit* source, int32_t row, int32_t quality, int32_t index, uint32_t flags) noexcept -> Unit* {
	Unit* const item = g_dropOriginal(game, source, row, quality, index, flags);
	const Skin* skin = source != nullptr && g_property >= 0 ? SkinOf(item) : nullptr;
	const auto seedOf = d2r::Engine<uint32_t* (*)(Unit*) noexcept>(d2r::sig::UnitSeed);
	const auto apply = d2r::Engine<void (*)(Unit*, int32_t*) noexcept>(d2r::sig::ApplyCubeMod);
	if (skin == nullptr || seedOf == nullptr || apply == nullptr || VariantOf(item) > 0) {
		return item;
	}
	uint32_t* const seed = seedOf(source);
	// The roll draws from the dropping unit's seed: later draws of that seed shift by one (two for The Grandfather), with
	// the same distribution.
	if (seed == nullptr || d2r::RandomBelow(seed, static_cast<uint32_t>(skin->baseN) * RollScale) >= RollHits) {
		return item;
	}
	int32_t variant = 1;
	if (skin->pick == Pick::Random) {
		variant += static_cast<int32_t>(d2r::RandomBelow(seed, static_cast<uint32_t>(SpriteCount(*skin))));
	}
	int32_t property[4] = {g_property, 0, variant, variant};
	apply(item, property);
	return item;
}

// --- Sprite ---------------------------------------------------------------------------------------------------------
// The resolver (1.4.x: 0xc7670) uses the looked-up name only when the unique/set row or its base names an inventory file
// (r12b, set from invfile/uniqueinvfile or the set columns); 17 of the table's rows have neither, so their name was
// dropped. AltNameStub sets r12b when *alt comes back true, so the alternate draws for those rows too; a normal copy of
// the same item keeps the native path.
auto AltNameGate(void* assets, Unit* item, bool* alt) noexcept -> const char* {
	const char* const name = g_nameOriginal(assets, item);
	if (!AltSkinned(item)) {
		return name;
	}
	*alt = true;
	return LookupName(AltSprite(item));
}

// sub rsp,38 / mov byte [rsp+30],0 / lea r8,[rsp+30] / call [AltNameGate] / cmp byte [rsp+30],0 / je +3 / mov r12b,1 /
// add rsp,38 / ret / &AltNameGate. r12 is read only at 0xc7910 and reloaded at 0xc795a before the resolver returns.
constexpr uint8_t AltNameStub[] = {0x48, 0x83, 0xec, 0x38, 0xc6, 0x44, 0x24, 0x30, 0x00, 0x4c, 0x8d, 0x44, 0x24, 0x30,
                                   0xff, 0x15, 0x0f, 0x00, 0x00, 0x00, 0x80, 0x7c, 0x24, 0x30, 0x00, 0x74, 0x03, 0x41,
                                   0xb4, 0x01, 0x48, 0x83, 0xc4, 0x38, 0xc3};

// The stub in its own executable page, or 0.
auto BuildNameStub() noexcept -> uint64_t {
	auto* const page = static_cast<uint8_t*>(VirtualAlloc(nullptr, 0x1000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
	if (page == nullptr) {
		return 0;
	}
	const auto gate = reinterpret_cast<uint64_t>(&AltNameGate);
	std::memcpy(page, AltNameStub, sizeof(AltNameStub));
	std::memcpy(page + sizeof(AltNameStub), &gate, sizeof(gate));
	DWORD old = 0;
	if (VirtualProtect(page, 0x1000, PAGE_EXECUTE_READ, &old) == 0) {
		VirtualFree(page, 0, MEM_RELEASE);
		return 0;
	}
	FlushInstructionCache(GetCurrentProcess(), page, sizeof(AltNameStub) + sizeof(gate));
	return reinterpret_cast<uint64_t>(page);
}

constexpr char NameCallPattern[] = "e8 ?? ?? ?? ?? 48 8b d3 48 8b c8 4c 8b f0 e8 ?? ?? ?? ?? 0f 57 c0 4c 8d 0d";
constexpr uint32_t NameCallAt = 14;  // the lookup's `E8 rel32` in that match (1.4.x: 0xc787f)
// The resolver's r12b test (1.4.x: 0xc7903) and its r12 reload (0xc795a), at their distance from the redirected call:
// the stub sets r12b only where both still sit exactly there.
constexpr uint8_t R12Test[] = {0x45, 0x84, 0xff, 0x4c, 0x8b, 0xbc, 0x24, 0x20, 0x01, 0x00, 0x00, 0x75, 0x05,
                               0x45, 0x84, 0xe4, 0x74, 0x0a, 0x48, 0x85, 0xff, 0x74, 0x05, 0x40, 0xb6, 0x01};
constexpr uint8_t R12Reload[] = {0x4c, 0x8b, 0xa4, 0x24, 0x70, 0x01, 0x00, 0x00, 0x0f, 0xb6,
                                 0xf8, 0x84, 0xc0, 0x74, 0x65, 0x40, 0x84, 0xf6, 0x75, 0x60};
constexpr uint64_t R12TestFromCall = 0x84, R12ReloadFromCall = 0xdb;

auto ResolverMatches(const D2RL::PluginContext* context) noexcept -> bool {
	uint64_t match = 0;
	if (sigscan::ScanUnique(context->exeBase, NameCallPattern, 0, &match) != 1) {
		return false;
	}
	const auto* const call = reinterpret_cast<const uint8_t*>(context->exeBase + match + NameCallAt);
	return std::memcmp(call + R12TestFromCall, R12Test, sizeof(R12Test)) == 0 &&
	       std::memcmp(call + R12ReloadFromCall, R12Reload, sizeof(R12Reload)) == 0;
}

// --- Tooltip --------------------------------------------------------------------------------------------------------
void __cdecl AltTooltip(const D2RL::PluginContext* context, D2RL::SharedEvents::ItemTooltipEvent* event, void*) noexcept {
	namespace it = D2RL::Items;
	if (event == nullptr || event->structSize < D2RL::SharedEvents::ItemTooltipEventRequiredSize || event->text == nullptr ||
	    g_items == nullptr || g_stat < 0 || !g_spriteOn) {  // no "Alternate Skin" on an item drawn with its normal art
		return;
	}
	it::ItemInfo info {.structSize = it::ItemInfoSize};
	if (g_items->getItemInfo(context, event->item, &info) != it::Result::Success || (info.stateFlags & it::ItemStateIdentified) == 0) {
		return;  // as the sprite: an unidentified item does not show its skin yet
	}
	it::ItemDetails details {.structSize = it::ItemDetailsSize};
	if (g_items->getItemDetails(context, event->item, &details, nullptr, 0) != it::Result::Success || details.statCount == 0) {
		return;
	}
	std::array<it::ItemStatValue, 64> local {};
	std::vector<it::ItemStatValue> large;
	it::ItemStatValue* stats = local.data();
	if (details.statCount > local.size()) {
		large.resize(details.statCount);
		stats = large.data();
	}
	const uint32_t capacity = details.statCount > local.size() ? details.statCount : static_cast<uint32_t>(local.size());
	if (g_items->getItemDetails(context, event->item, &details, stats, capacity) != it::Result::Success) {
		return;
	}
	const uint32_t count = details.statCount < capacity ? details.statCount : capacity;
	for (uint32_t i = 0; i < count; ++i) {
		if (stats[i].statId == static_cast<uint32_t>(g_stat) && stats[i].value > 0) {
			constexpr uint32_t size = sizeof(TooltipLine) - 1;
			if (size < event->capacity) {
				std::memcpy(event->text, TooltipLine, size + 1);
				event->length = size;
			}
			return;
		}
	}
}

// --- Install --------------------------------------------------------------------------------------------------------
// The row of each name in a mod table's `column`, numbered as D2R does (by row, "Expansion" rows skipped), or empty.
auto RowsByName(const D2RL::PluginContext* context, const char* table, std::string_view column)
    -> std::map<std::string, int32_t, std::less<>> {
	namespace lines = pd2::corruption_lines;
	std::map<std::string, int32_t, std::less<>> rows;
	std::string text;
	if (!propids::ReadExcel(context, table, &text)) {
		return rows;
	}
	const lines::Table parsed = lines::ParseTable(text);
	const int at = parsed.Column(column);
	if (at < 0) {
		return rows;
	}
	int32_t ordinal = 0;
	for (const auto& row : parsed.rows) {
		const std::string_view name = lines::Table::Cell(row, at);
		if (name == "Expansion") {
			continue;
		}
		rows.emplace(std::string(name), ordinal++);  // the first row of a repeated name, as D2R's own lookups
	}
	return rows;
}

auto ResolveRows(const D2RL::PluginContext* context) noexcept -> void {
	const auto uniques = RowsByName(context, "uniqueitems.txt", "index");
	const auto sets = RowsByName(context, "setitems.txt", "index");
	const auto stats = RowsByName(context, "itemstatcost.txt", "Stat");
	for (size_t i = 0; i < SkinCount; ++i) {
		const auto& names = Skins[i].set ? sets : uniques;
		const auto found = names.find(std::string_view(Skins[i].row));
		g_rows[i] = names.empty() ? Skins[i].id : found != names.end() ? found->second : -1;
		if (g_rows[i] != Skins[i].id) {
			plog::Warn("alt skins: %s is row %d, not %d", Skins[i].row, g_rows[i], Skins[i].id);
		}
	}
	const auto stat = stats.find(std::string_view("item_shiny_appearance"));
	g_stat = stat != stats.end() ? stat->second : stats.empty() ? 396 : -1;
	g_property = propids::Resolve("shiny-appearance");
}

void InstallAltSkins(const D2RL::PluginContext* context, pd2r::ItemReport& rule) noexcept {
	ResolveRows(context);
	const bool data = g_stat >= 0 && g_property >= 0;
	// TreasureClassDropCore's one call of DropItemAt (1.4.x: 0x4410c7, `E8 rel32` at +23 of this match)
	const bool roll = data &&
	                  RedirectCall(context, "48 8b 54 24 58 45 8b ce 45 8b c7 90 49 8b cc 89 74 24 28 89 7c 24 20 e8", 23,
	                               reinterpret_cast<uint64_t>(&AltDrop), reinterpret_cast<uint64_t*>(&g_dropOriginal));
	rule(roll, "alt skin roll", data ? " FAILED (signature, bytes or relay)" : " FAILED (no shiny-appearance row)");
	// The HD item sprite path resolver's one call of the uniques/sets name lookup (1.4.x: 0xc787f, at +14 of this match)
	// Off unless dye_tint's hooks are in (item rule 210, installed before this one): an alternate is never drawn tinted.
	const bool resolver = ResolverMatches(context);
	const uint64_t stub = g_stat >= 0 && g_dyeTintPlainOn && resolver ? BuildNameStub() : 0;
	const bool sprite = stub != 0 && RedirectCall(context, NameCallPattern, NameCallAt, stub, reinterpret_cast<uint64_t*>(&g_nameOriginal));
	if (stub != 0 && !sprite) {
		VirtualFree(reinterpret_cast<void*>(stub), 0, MEM_RELEASE);
	}
	rule(sprite, "alt skin sprite",
	     g_stat < 0             ? " FAILED (no item_shiny_appearance row)"
	     : !g_dyeTintPlainOn    ? " FAILED (dye tint hooks are off)"
	     : !resolver            ? " FAILED (resolver signature or bytes differ)"
	     : stub == 0            ? " FAILED (stub page)"
	                            : " FAILED (relay)");
	g_spriteOn = sprite;
	const D2RL::SharedEventService* events = nullptr;
	bool tooltip = context->QueryService(&g_items) == D2RL::ServiceQueryResult::Success &&
	               D2RL::HasItemServiceField(g_items, D2RL::ItemServiceDetailsFieldEnd) && g_items->getItemDetails != nullptr &&
	               context->QueryService(&events) == D2RL::ServiceQueryResult::Success &&
	               D2RL::HasSharedEventServiceField(events, D2RL::SharedEventServiceRequiredSize);
	if (tooltip) {
		const D2RL::SharedEvents::ItemTooltipListener listener {
		    .structSize = D2RL::SharedEvents::ItemTooltipListenerSize,
		    .region = D2RL::SharedEvents::ItemTooltipRegion::Attributes,
		    .position = D2RL::SharedEvents::ItemTooltipPosition::Bottom,
		    .callback = AltTooltip,
		};
		D2RL::SharedEvents::ListenerHandle handle = D2RL::SharedEvents::InvalidHandle;
		tooltip = events->registerItemTooltipListener(context, &listener, &handle) == D2RL::SharedEvents::Result::Success;
	}
	if (!tooltip) {
		g_items = nullptr;
	}
	rule(tooltip, "alt skin tooltip", " FAILED (item or shared event service)");
}

}  // namespace

// For dye_tint.cpp's HD item draw: true for an identified item drawn with its alternate skin (no colour transform).
auto AltSkinned(Unit* item) noexcept -> bool {
	const auto testFlag = d2r::Engine<int32_t (*)(Unit*, uint32_t) noexcept>(d2r::sig::ItemTestFlag);
	return g_spriteOn && AltSprite(item) != nullptr && testFlag != nullptr && testFlag(item, ItemIdentified) != 0;
}

PD2R_ITEM_RULE(InstallAltSkins, 10010)
