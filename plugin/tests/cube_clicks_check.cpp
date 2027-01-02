// BRODIABLO/Diablo#2055: the Horadric Cube's mouse shortcuts, through the real click code, the real emptying and the real tooltip
// listener. The inventory is a fake with a limited number of free backpack cells. No game.
#define _CRT_SECURE_NO_WARNINGS
#include "../core-ui/hotkeys.cpp"
#include "hotkey_fakes.h"

#include <cstdio>
#include <filesystem>
#include <vector>

namespace {
using namespace D2RL;
namespace items = D2RL::Items;
using C = items::ItemContainer;
using ItemInteractions::Modifier;
using ItemInteractions::ModifierBit;
constexpr PlayerHandle Player = 21;
constexpr uint32_t CubeId = 1, Shift = ModifierBit(Modifier::Shift), CtrlShift = ModifierBit(Modifier::Control) | Shift;
constexpr uint32_t Healing = items::MakeItemCode("hp5"), Cap = items::MakeItemCode("cap");

std::vector<items::ItemInfo> bag;
int room = 0;            // free backpack cells
uint32_t refused = 0;    // the host refuses this item's move
unsigned generation = 0; // a move makes every older handle stale
int asked = 0, failures = 0;
bool holding = false, locked = false, cubePanel = false, stashPanel = false;
SharedEvents::ItemTooltipCallback tooltip = nullptr;
SharedEvents::ItemTooltipEditCallback editor = nullptr;
// D2R writes its own line to the Cube with a Gems, Materials or Runes tab open, and none with the Cube itself open
bool stackTab = false, drops = true;  // drops: its line to drop the item is there too
const std::string OwnLine = "\xC3\xBF" "c5Ctrl + Shift + Left Click to Move to Cube", Drop = "\xC3\xBF" "c5Ctrl + Right Click to Drop";

void Check(bool ok, const char* name) {
	std::printf("%s  %s\n", ok ? "PASS" : "FAIL", name);
	failures += ok ? 0 : 1;
}

auto Handle(const items::ItemInfo& item) -> ItemHandle { return item.runtimeId + 1000ULL * generation; }

auto Make(uint32_t id, uint32_t code, C where, int32_t x = 0, int32_t y = 0) -> items::ItemInfo {
	return {.structSize = items::ItemInfoSize, .code = code, .runtimeId = id, .container = where, .x = x, .y = y, .quantity = 1};
}

auto Count(C where) -> int {
	int count = 0;
	for (const auto& item : bag) count += item.container == where;
	return count;
}

// A Cube in the backpack or stash with this many caps in it
void Fill(C cube, int inside, int free) {
	bag = {Make(CubeId, hotkeys::binds::Box, cube)};
	for (int i = 0; i < inside; ++i) bag.push_back(Make(10 + i, Cap, C::Cube, i % 4, i / 4));
	room = free;
	refused = 0;
	asked = 0;
}

auto Click(uint32_t id, uint32_t mods, bool right) -> bool {
	for (const auto& item : bag) {
		if (item.runtimeId != id) continue;
		items::ItemInfo info = item;
		info.handle = Handle(item);
		return hotkeys::GridClick(&info, mods, right);
	}
	return false;
}

// The tooltip's own line for this item, without its colour
auto Line(uint32_t id) -> std::string {
	char text[256] = "";
	SharedEvents::ItemTooltipEvent event {.structSize = SharedEvents::ItemTooltipEventSize, .item = 0, .text = text, .capacity = sizeof text};
	for (const auto& item : bag) if (item.runtimeId == id) event.item = Handle(item);
	tooltip(hotkeys::g_context, &event, nullptr);
	return hotkeys::identify::Plain(std::string_view(text, event.length));
}

// The whole footer the player sees: the plugin's line, D2R's own ones, then the edit of the two together
auto Footer(uint32_t id) -> std::string {
	static char buffer[65536];
	SharedEvents::ItemTooltipEvent add {.structSize = SharedEvents::ItemTooltipEventSize, .item = 0, .text = buffer, .capacity = sizeof buffer};
	for (const auto& item : bag) if (item.runtimeId == id) add.item = Handle(item);
	tooltip(hotkeys::g_context, &add, nullptr);
	std::string footer(buffer, add.length);
	for (const auto& own : {stackTab ? OwnLine : std::string(), drops ? Drop : std::string()}) {
		if (!own.empty()) footer += (footer.empty() ? "" : "\n") + own;
	}
	if (editor == nullptr) return footer;
	SharedEvents::ItemTooltipEditEvent edit {.structSize = SharedEvents::ItemTooltipEditEventSize, .part = SharedEvents::ItemTooltipEditPart::ActionFooter, .item = add.item,
	    .text = footer.c_str(), .length = static_cast<uint32_t>(footer.size()), .replacement = buffer, .replacementCapacity = sizeof buffer};
	editor(hotkeys::g_context, &edit, nullptr);
	return edit.remove != 0 ? std::string() : edit.replacementLength != 0 ? std::string(buffer, edit.replacementLength) : footer;
}

auto Times(const std::string& text, std::string_view part) -> int {
	int times = 0;
	for (size_t at = 0; (at = text.find(part, at)) != std::string::npos; at += part.size()) ++times;
	return times;
}

// How many lines to the Cube the player sees; -1 when another line of the footer was lost
auto CubeLines(uint32_t id) -> int {
	const std::string footer = Footer(id);
	return footer.ends_with(Drop) ? Times(footer, "to Move to Cube") : -1;
}

auto Where(uint32_t id) -> C {
	for (const auto& item : bag) if (item.runtimeId == id) return item.container;
	return C::Unknown;
}
}  // namespace

auto inventory_lock::IsLocked() noexcept -> bool { return locked; }
auto inventory_lock::HoldsHostItem(uint32_t, int32_t row) noexcept -> bool { return locked && row >= d2r::CharmFirstRow; }
auto inventory_lock::GuestMoveAllowed(PlayerHandle, uint32_t, int32_t) noexcept -> bool { return true; }

int main() {
	static InventoryService inventory {.serviceSize = InventoryServiceSize, .serviceVersion = InventoryService::AbiVersion};
	inventory.getLocalPlayer = [](const PluginContext*, PlayerHandle* out) noexcept { *out = Player; return Inventory::Result::Success; };
	inventory.getCursorItem = [](const PluginContext*, PlayerHandle, ItemHandle*) noexcept { return holding ? Inventory::Result::Success : Inventory::Result::NotFound; };
	inventory.forEachInventoryItem = [](const PluginContext* context, PlayerHandle, const Inventory::ItemFilter* filter, Inventory::ItemCallback visit, void* user) noexcept {
		const auto now = bag;
		for (auto item : now) {
			item.handle = Handle(item);
			if ((filter->containerMask & items::ContainerBit(item.container)) != 0 && visit(context, &item, user) == Inventory::IterationAction::Stop) break;
		}
		return Inventory::Result::Success;
	};
	static ItemService service {.serviceSize = ItemServiceSize, .serviceVersion = ItemService::AbiVersion};
	service.getItemInfo = [](const PluginContext*, ItemHandle handle, items::ItemInfo* out) noexcept {
		for (const auto& item : bag) {
			if (Handle(item) != handle) continue;
			*out = item;
			out->handle = handle;
			return items::Result::Success;
		}
		return items::Result::StaleHandle;
	};
	service.executeExistingItemTransaction = [](const PluginContext*, const items::ExistingItemTransaction* transaction, items::ExistingItemTransactionResult*) noexcept {
		++asked;
		if (transaction->operationCount != 1 || transaction->player != Player) return items::Result::InvalidArgument;
		for (auto& item : bag) {
			if (Handle(item) != transaction->operations->item) continue;
			const C to = transaction->operations->move.destination.container;
			if (item.runtimeId == refused) return items::Result::Conflict;
			if (to == C::Inventory ? room < 1 : to == C::Cube && Count(C::Cube) >= 16) return items::Result::NoSpace;
			if (to == C::Inventory) --room;
			item.container = to;
			++generation;
			return items::Result::Success;
		}
		return items::Result::StaleHandle;
	};
	static ThreadService threads {.serviceSize = ThreadServiceSize, .serviceVersion = ThreadService::AbiVersion};
	threads.runOnGameThread = threads.runOnUiThread = [](const PluginContext* context, Threads::Callback fn, void* data) noexcept {
		fn(context, data);
		return Threads::Result::Success;
	};
	static LifecycleService lifecycle {.serviceSize = LifecycleServiceSize, .serviceVersion = LifecycleService::AbiVersion};
	lifecycle.registerGameplayEventListener = [](const PluginContext*, const Lifecycle::GameplayEventListener*, Lifecycle::ListenerHandle*) noexcept { return Lifecycle::Result::Success; };
	static ItemInteractionService interactions {.serviceSize = ItemInteractionServiceSize, .serviceVersion = ItemInteractionService::AbiVersion};
	static ItemInteractions::ItemInteractionCallback activate = nullptr;
	interactions.registerListener = [](const PluginContext*, const ItemInteractions::ItemInteractionListener* listener, ItemInteractions::ListenerHandle*) noexcept {
		activate = listener->callback;
		return ItemInteractions::Result::Success;
	};
	static SharedEventService events {.serviceSize = SharedEventServiceSize, .serviceVersion = SharedEventService::AbiVersion};
	events.registerItemTooltipListener = [](const PluginContext*, const SharedEvents::ItemTooltipListener* listener, SharedEvents::ListenerHandle*) noexcept {
		if (listener->region != SharedEvents::ItemTooltipRegion::ActionFooter) return SharedEvents::Result::InvalidArgument;
		tooltip = listener->callback;
		return SharedEvents::Result::Success;
	};
	events.registerItemTooltipEditListener = [](const PluginContext*, const SharedEvents::ItemTooltipEditListener* listener, SharedEvents::ListenerHandle*) noexcept {
		if ((listener->flags & SharedEvents::ItemTooltipEditIncludeNamedParts) == 0) return SharedEvents::Result::InvalidArgument;
		editor = listener->callback;
		return SharedEvents::Result::Success;
	};
	static LocalizationService strings {.serviceSize = sizeof(LocalizationService), .serviceVersion = LocalizationService::AbiVersion};
	strings.getStringByKey = [](const PluginContext*, const char* key, char* out, uint32_t size, uint32_t*) noexcept {
		if (std::string_view(key) != "d2r:InventoryItemTooltipAppenderMoveCube") return Localization::Result::NotFound;
		strcpy_s(out, size, "%s to Move to Cube");  // as the committed ui.json writes it
		return Localization::Result::Success;
	};
	static const std::pair<ServiceId, const void*> services[] = {{LocalizationService::Id, &strings}, {InventoryService::Id, &inventory}, {ItemService::Id, &service}, {ThreadService::Id, &threads},
	    {LifecycleService::Id, &lifecycle}, {ItemInteractionService::Id, &interactions}, {SharedEventService::Id, &events}};
	PluginApi api {.apiSize = PluginApiSize};
	api.queryService = [](const PluginContext*, ServiceId id, uint32_t, const void** out) noexcept {
		for (const auto& [known, pointer] : services) {
			if (known != id) continue;
			*out = pointer;
			return ServiceQueryResult::Success;
		}
		return ServiceQueryResult::Unavailable;
	};
	const PluginContext context {.contextSize = PluginContextSize, .api = &api, .exeBase = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr))};
	char report[512] = "";
	hotkeys::Install(&context, report, sizeof report);
	std::printf("      %s\n", report);
	if (tooltip == nullptr || activate == nullptr) {
		std::printf("FAIL  the listeners are registered\n");
		return 1;
	}
	hotkeys::g_panel = [](int id) noexcept -> uint8_t { return id == hotkeys::PanelStash ? stashPanel : id == hotkeys::PanelCube && cubePanel; };
	g_fits = [](const items::ItemInfo&, C to) { return to == C::Inventory ? room > 0 : Count(C::Cube) < 16; };

	// ---- Shift + right click on the Cube ----
	for (const bool open : {false, true}) {
		stashPanel = open;
		for (const C where : {C::Inventory, C::PersonalStash}) {
			Fill(where, 16, 40);
			Check(Line(CubeId) == "Shift + Right Click to Empty", "a Cube with items shows its line");
			Check(Click(CubeId, Shift, true) && Count(C::Cube) == 0 && Count(C::Inventory) == 16 + (where == C::Inventory), "the whole Cube goes to the backpack");
			Check(Where(CubeId) == where, "the Cube itself stays");
		}
	}
	Fill(C::Inventory, 10, 4);
	Check(Click(CubeId, Shift, true) && Count(C::Cube) == 6 && Count(C::Inventory) == 5 && bag.size() == 11, "little room: four go, six stay, none is lost");
	Fill(C::Inventory, 3, 40);
	refused = 10;
	Check(Click(CubeId, Shift, true) && Where(10) == C::Cube && Where(11) == C::Inventory && Where(12) == C::Inventory, "a refused item stays, the next ones go");
	Fill(C::Inventory, 0, 40);
	Check(Click(CubeId, Shift, true) && asked == 0 && Line(CubeId).empty(), "an empty Cube: no line, and the click does nothing");
	Fill(C::Inventory, 5, 0);
	Check(Click(CubeId, Shift, true) && asked == 0 && Line(CubeId).empty(), "no room at all: no line, and the click does nothing");
	Fill(C::Inventory, 5, 9);
	holding = true;
	Check(!Click(CubeId, Shift, true) && asked == 0, "an item on the cursor: the click is D2R's");
	holding = false;
	Check(!Click(CubeId, ModifierBit(Modifier::Control), false) && asked == 0, "Ctrl + left click on the Cube stays D2R's move");

	// ---- the Cube bind ----
	stashPanel = false;
	const auto with = [](items::ItemInfo item, int inside) {
		Fill(C::Inventory, inside, 40);
		bag.push_back(item);
	};
	for (const C where : {C::Inventory, C::PersonalStash, C::SharedStash}) {
		with(Make(50, Cap, where, 2, 1), 0);
		Check(Line(50) == "Ctrl + Shift + Left Click to Move to Cube", "an item that can go in shows the line");
		Check(Click(50, CtrlShift, false) && Where(50) == C::Cube, "the click sends it into the closed Cube");
		Check(Line(50).empty(), "an item in the Cube has no line to the Cube");
		Check(Click(50, CtrlShift, false) && Where(50) == C::Inventory, "the click takes it back out");
	}
	with(Make(50, Cap, C::Inventory, 2, 1), 0);
	Check(!Click(50, CtrlShift, true) && asked == 0, "the right-click version is gone");
	cubePanel = true;
	Check(CubeLines(50) == 1, "an open Cube, where D2R writes no line: one line");
	Check(Click(50, CtrlShift, false) && Where(50) == C::Cube, "the click works with the Cube open");
	cubePanel = false;
	for (const C where : {C::Inventory, C::PersonalStash, C::SharedStash}) {
		for (const bool tab : {false, true}) {
			stackTab = tab;
			with(Make(50, Cap, where, 2, 1), 0);
			Check(CubeLines(50) == 1 && Footer(50).starts_with("\xEE\x81\xBE" "9Ctrl + Shift + Left Click to Move to Cube\n"), tab ? "D2R writes its own line: one line, and it is ours" : "D2R writes none: one line");
		}
	}
	Check(hotkeys::cube_clicks::OneCubeLine(OwnLine + "\n" + Drop, "%s to Move to Cube", "x", true) == OwnLine + "\n" + Drop, "D2R's line is kept when it is the only one");
	Check(hotkeys::cube_clicks::OneCubeLine(OwnLine, "%s to Move to Cube", "x", false).empty(), "a footer of D2R's line alone can go whole");
	Check(hotkeys::cube_clicks::OneCubeLine("Strg, um im Kubus\nx", "%s, um im Kubus", "", false) == "x" && hotkeys::cube_clicks::OneCubeLine("In den Kubus: Strg\nx", "In den Kubus: %s", "", false) == "x",
	      "another language's line is found by its own text");
	Check(hotkeys::cube_clicks::OneCubeLine("a\nb", "%s", "", false) == "a\nb" && hotkeys::cube_clicks::OneCubeLine("a\nb", "", "", false) == "a\nb", "a string without text of its own matches no line");
	Check(hotkeys::cube_clicks::OneCubeLine("Mit Strg fallen lassen\nx", "In den Kubus: %s", "", false) == "Mit Strg fallen lassen\nx", "a line that starts otherwise is another line");
	Check(hotkeys::cube_clicks::OneCubeLine(OwnLine + "\n" + OwnLine, "%s to Move to Cube", "x", true) == OwnLine, "two lines of D2R's: one stays");
	with(Make(50, Cap, C::Inventory, 2, 1), 16);
	Check(CubeLines(50) == 0, "a full Cube: the click does nothing, so D2R's line goes too");
	drops = false;
	Check(Footer(50).empty(), "and the footer with it when that was its only line");
	drops = true;
	hotkeys::cube_clicks::g_bind.on = false;
	Check(CubeLines(50) == 1, "with the bind switched off that click is D2R's, and its line stays");
	hotkeys::cube_clicks::g_bind.on = true;
	with(Make(50, Cap, C::Equipment), 0);
	Check(CubeLines(50) == 1, "a worn item is not ours: D2R's line stays");
	with(Make(50, items::MakeItemCode("r01"), C::AdvancedStash), 0);
	Check(CubeLines(50) == 1, "nor is a Runes tab's stack, whose click is D2R's");
	stackTab = false;
	with(Make(50, Cap, C::Inventory, 2, 1), 16);
	Check(Line(50).empty() && Click(50, CtrlShift, false) && Where(50) == C::Inventory, "a full Cube: no line, and the item stays");
	with(Make(50, Cap, C::Inventory, 2, 1), 0);
	bag.erase(bag.begin());
	Check(Line(50).empty() && Click(50, CtrlShift, false) && Where(50) == C::Inventory, "no Cube: no line, and the item stays");
	with(Make(50, Cap, C::Inventory, 2, 5), 0);
	locked = true;
	Check(Line(50).empty() && Click(50, CtrlShift, false) && Where(50) == C::Inventory, "a charm behind the padlock: no line, and it stays");
	locked = false;
	with(Make(50, items::MakeItemCode("r01"), C::AdvancedStash), 0);
	Check(Line(50).empty(), "a Runes tab's stack has no line");
	with(Make(50, items::MakeItemCode("r01"), C::SharedStash), 0);
	bag.back().sharedStashPage = UINT32_MAX;
	Check(Line(50).empty(), "nor has one the client reads as a shared stash item of no known page");
	Check(Line(CubeId).empty(), "the Cube has no line to itself");
	with(Make(50, Cap, C::Inventory, 2, 1), 0);
	const ItemInteractions::ItemInteractionEvent event {.structSize = sizeof event, .player = Player, .item = Handle(bag.back()), .action = ItemInteractions::Action::Activate,
	    .inputSource = ItemInteractions::InputSource::KeyboardMouse, .modifiers = CtrlShift, .container = C::Inventory};
	asked = 0;
	Check(activate(nullptr, &event, nullptr) == ItemInteractions::Decision::Continue && asked == 0, "D2R's item event does not run the Cube bind a second time");

	// ---- Merc Belt's potions ----
	with(Make(50, Healing, C::Inventory), 0);
	Check(!Line(50).empty() && Click(50, CtrlShift, false) && Where(50) == C::Cube, "without Merc Belt a potion goes to the Cube");
	const auto folder = std::filesystem::temp_directory_path() / ("pd2r_cube_clicks_check_" + std::to_string(GetCurrentProcessId()));
	std::filesystem::create_directory(folder);
	wchar_t system[MAX_PATH] = L"";
	GetSystemDirectoryW(system, MAX_PATH);
	// any DLL under Merc Belt's file name
	std::filesystem::copy_file(std::filesystem::path(system) / "version.dll", folder / "d2rl-ruffneckk-merc-belt.dll");
	const HMODULE belt = LoadLibraryW((folder / "d2rl-ruffneckk-merc-belt.dll").c_str());
	Check(belt != nullptr, "the stand-in for Merc Belt loads");
	for (const C where : {C::Inventory, C::PersonalStash, C::SharedStash, C::CustomPage}) {
		for (const auto& potion : merc_belt::Potions) {
			with(Make(50, potion.code, where), 0);
			stackTab = true;
			if (CubeLines(50) != 0) Check(false, "D2R's line to the Cube goes from a potion of the belt");
			stackTab = false;
			if (!Line(50).empty() || Click(50, CtrlShift, false) || asked != 0) Check(false, "a potion of the belt is left to Merc Belt, without a line");
		}
	}
	with(Make(50, Healing, C::Cube), 0);
	Check(Click(50, CtrlShift, false) && Where(50) == C::Inventory, "a potion in the Cube comes out");
	with(Make(50, items::MakeItemCode("mp5"), C::Inventory), 0);
	Check(!Line(50).empty() && Click(50, CtrlShift, false) && Where(50) == C::Cube, "a mana potion is no belt potion");
	hotkeys::Parse("alt+left", &hotkeys::g_binds[static_cast<int>(hotkeys::Act::Cube)]);
	const auto& own = hotkeys::g_binds[static_cast<int>(hotkeys::Act::Cube)];
	hotkeys::cube_clicks::Install(&context, &inventory, &service, {own.mods, own.right, own.on, hotkeys::Chord(own)});
	with(Make(50, Healing, C::Inventory), 0);
	Check(Line(50) == "Alt + Left Click to Move to Cube" && Click(50, ModifierBit(Modifier::Alt), false) && Where(50) == C::Cube, "another bind takes the potion, and the line names it");
	stackTab = true;
	with(Make(50, Cap, C::Inventory, 2, 1), 0);
	Check(CubeLines(50) == 1 && Times(Footer(50), "Alt + Left Click") == 1, "another bind and D2R's line: one line, with the player's own bind");
	with(Make(50, Cap, C::Inventory, 2, 1), 16);
	Check(CubeLines(50) == 1, "another bind that does nothing now: D2R's click is its own, and so is its line");
	with(Make(50, Healing, C::Inventory), 16);
	Check(CubeLines(50) == 0, "but the belt takes that click on a potion");
	hotkeys::cube_clicks::g_bind.on = false;
	with(Make(50, Cap, C::Inventory, 2, 1), 0);
	Check(CubeLines(50) == 1 && Times(Footer(50), OwnLine) == 1, "the bind switched off: D2R's line stays");
	stackTab = false;
	hotkeys::Parse("ctrl+shift+left", &hotkeys::g_binds[static_cast<int>(hotkeys::Act::Cube)]);
	hotkeys::cube_clicks::Install(&context, &inventory, &service, {own.mods, own.right, own.on, hotkeys::Chord(own)});
	FreeLibrary(belt);
	std::error_code ignored;
	std::filesystem::remove_all(folder, ignored);

	// ---- a TCP/IP guest ----
	g_guest = true;
	Fill(C::Inventory, 3, 40);
	Check(Click(CubeId, Shift, true) && g_sentEmpty == CubeId && asked == 0, "a guest asks the host to empty the Cube");
	for (const C where : {C::PersonalStash, C::SharedStash}) {
		with(Make(50, Cap, where, 2, 1), 0);
		g_started = 0;
		Check(!Line(50).empty() && Click(50, CtrlShift, false) && g_started == 50 && asked == 0, "a guest's stash item asks for its move to the Cube");
	}
	g_started = 0;
	Fill(C::Inventory, 0, 40);
	Check(Click(CubeId, CtrlShift, false) && g_started == 0, "a guest's Cube never goes into itself");
	g_guest = false;
	// the host's side of that guest's request
	Fill(C::PersonalStash, 3, 2);
	hotkeys::binds::Request request {.session = 1, .serial = 1, .id = CubeId, .code = hotkeys::binds::Box, .from = C::PersonalStash, .quantity = 1};
	hotkeys::binds::ExecuteEmpty(Player, request);
	Check(Count(C::Cube) == 1 && Count(C::Inventory) == 2, "the host empties a guest's Cube as far as it fits");
	room = 9;
	request.id = 50;
	hotkeys::binds::ExecuteEmpty(Player, request);
	request.id = CubeId;
	request.from = C::Inventory;
	hotkeys::binds::ExecuteEmpty(Player, request);
	holding = true;
	request.from = C::PersonalStash;
	hotkeys::binds::ExecuteEmpty(Player, request);
	holding = false;
	Check(Count(C::Cube) == 1, "a Cube that is not there, or an item on the guest's cursor: nothing moves");

	std::printf(failures == 0 ? "all passed\n" : "%d failed\n", failures);
	return failures == 0 ? 0 : 1;
}
