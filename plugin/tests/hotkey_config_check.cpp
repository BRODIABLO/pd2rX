// core-ui-hotkeys.toml and what the hotkeys make of it (#3880): the real Install reads a file with rebound actions, reports the
// binds in force, and a stash bind on the left button plays the item's drop sound. No game.
#define _CRT_SECURE_NO_WARNINGS
#include "../core-ui/hotkeys.cpp"
#include "hotkey_fakes.h"

#include <cstdio>
#include <filesystem>
#include <fstream>

auto inventory_lock::IsLocked() noexcept -> bool { return false; }
auto inventory_lock::HoldsHostItem(uint32_t, int32_t) noexcept -> bool { return false; }
auto inventory_lock::GuestMoveAllowed(D2RL::PlayerHandle, uint32_t, int32_t) noexcept -> bool { return true; }

namespace {

using namespace D2RL;
using ItemInteractions::Modifier;
using ItemInteractions::ModifierBit;
constexpr PlayerHandle Player = 21;
constexpr uint32_t ItemId = 77;
constexpr int DropSound = 41;
Items::ItemInfo item {.structSize = Items::ItemInfoSize, .handle = 17, .code = Items::MakeItemCode('c', 'a', 'p', ' '), .runtimeId = ItemId,
                      .container = Items::ItemContainer::Inventory, .quantity = 1};
ItemInteractions::ItemInteractionCallback click = nullptr;
int sound = 0, moves = 0, failures = 0;

void Check(bool ok, const char* name) {
	std::printf("%s  %s\n", ok ? "PASS" : "FAIL", name);
	failures += ok ? 0 : 1;
}

// Install with this config file; the report it leaves
auto Installed(const PluginContext& context, const std::filesystem::path& folder, const char* config) -> std::string {
	std::ofstream(folder / "core-ui-hotkeys.toml", std::ios::binary) << config;
	char report[512] = "";
	hotkeys::Install(&context, report, sizeof report);
	std::printf("      %s\n", report);
	return report;
}

// A left click on the item with these modifiers held: the sound it plays, 0 for none
auto Click(uint32_t mods) -> int {
	const ItemInteractions::ItemInteractionEvent event {.structSize = sizeof event, .player = Player, .item = item.handle,
	    .action = ItemInteractions::Action::Activate, .inputSource = ItemInteractions::InputSource::KeyboardMouse, .modifiers = mods,
	    .container = Items::ItemContainer::Inventory};
	sound = moves = g_identified = 0;
	return click(nullptr, &event, nullptr) == ItemInteractions::Decision::Consume && moves + g_identified == 1 ? sound : -1;
}

}  // namespace

int main() {
	InventoryService inventory {.serviceSize = InventoryServiceSize, .serviceVersion = InventoryService::AbiVersion};
	inventory.getLocalPlayer = [](const PluginContext*, PlayerHandle* out) noexcept { *out = Player; return Inventory::Result::Success; };
	inventory.forEachInventoryItem = [](const PluginContext* ctx, PlayerHandle, const Inventory::ItemFilter*, Inventory::ItemCallback visit, void* user) noexcept {
		visit(ctx, &item, user);
		return Inventory::Result::Success;
	};
	ItemService itemService {.serviceSize = ItemServiceSize, .serviceVersion = ItemService::AbiVersion};
	itemService.getItemInfo = [](const PluginContext*, ItemHandle, Items::ItemInfo* out) noexcept { *out = item; return Items::Result::Success; };
	itemService.executeExistingItemTransaction = [](const PluginContext*, const Items::ExistingItemTransaction*, Items::ExistingItemTransactionResult*) noexcept {
		++moves;
		return Items::Result::Success;
	};
	ThreadService threads {.serviceSize = ThreadServiceSize, .serviceVersion = ThreadService::AbiVersion};
	threads.runOnGameThread = threads.runOnUiThread = [](const PluginContext* ctx, Threads::Callback fn, void* data) noexcept {
		fn(ctx, data);
		return Threads::Result::Success;
	};
	LifecycleService lifecycle {.serviceSize = LifecycleServiceSize, .serviceVersion = LifecycleService::AbiVersion};
	lifecycle.registerGameplayEventListener = [](const PluginContext*, const Lifecycle::GameplayEventListener*, Lifecycle::ListenerHandle*) noexcept {
		return Lifecycle::Result::Success;
	};
	ItemInteractionService interactions {.serviceSize = ItemInteractionServiceSize, .serviceVersion = ItemInteractionService::AbiVersion};
	interactions.registerListener = [](const PluginContext*, const ItemInteractions::ItemInteractionListener* listener, ItemInteractions::ListenerHandle*) noexcept {
		click = listener->callback;
		return ItemInteractions::Result::Success;
	};
	static const void* services[] = {&inventory, &itemService, &threads, &lifecycle, &interactions};
	PluginApi api {.apiSize = PluginApiSize};
	api.queryService = [](const PluginContext*, ServiceId id, uint32_t, const void** out) noexcept {
		constexpr ServiceId ids[] = {InventoryService::Id, ItemService::Id, ThreadService::Id, LifecycleService::Id, ItemInteractionService::Id};
		for (size_t i = 0; i < std::size(ids); ++i) {
			if (ids[i] == id) {
				*out = services[i];
				return ServiceQueryResult::Success;
			}
		}
		return ServiceQueryResult::Unavailable;
	};
	const auto folder = std::filesystem::temp_directory_path() / ("pd2r_hotkey_config_check_" + std::to_string(GetCurrentProcessId()));
	std::filesystem::create_directory(folder);
	const std::wstring config = (folder / "core-ui.toml").wstring();
	const PluginContext context {.contextSize = PluginContextSize, .api = &api, .exeBase = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr)),
	                             .pluginConfigPath = config.c_str()};

	Check(Installed(context, folder, "").find("drop off, stash shift+right, cube ctrl+shift+left, identify ctrl+right ") != std::string::npos,
	      "the report names the default binds");
	const auto file = [&] {
		std::ifstream in(folder / "core-ui-hotkeys.toml", std::ios::binary);
		return std::string(std::istreambuf_iterator<char>(in), {});
	};
	const std::string second = "# pd2rX layout 2\ncube = \"ctrl+shift+right\"\n";
	Check(Installed(context, folder, second.c_str()).find("cube ctrl+shift+left,") != std::string::npos &&
	          file() == "# pd2rX layout 3\ncube = \"ctrl+shift+left\"\n", "a layout 2 file gets the Cube's new click, in the file too");
	std::filesystem::remove(folder / "core-ui-hotkeys.toml");
	char first[512] = "";
	hotkeys::Install(&context, first, sizeof first);
	Check(file() == hotkeys::DefaultFile && hotkeys::identify::Migrate(file()) == file() && std::string(first).find("cube ctrl+shift+left,") != std::string::npos,
	      "a new player's file has the new click and is never moved");
	Check(Installed(context, folder, (second + "identify = \"ctrl+shift+left\"\n").c_str()).find("cube ctrl+shift+right, identify ctrl+shift+left ") != std::string::npos,
	      "identify has the new click: the Cube keeps its old one");
	Check(Installed(context, folder, "identify = \"ctrl+shift+left\"\n").find("cube ctrl+shift+right, identify ctrl+shift+left ") != std::string::npos,
	      "so it does without a Cube line");
	Check(Installed(context, folder, "stash = \"alt+left\"\ncube = \"off\"\n").find("drop off, stash alt+left, cube off, identify ctrl+right ") !=
	          std::string::npos, "the report names the player's binds");
	Installed(context, folder, "identify = 'off'\nstash = 'Alt + Left'  # mine\ncube = 'nonsense'\n");
	using hotkeys::Act;
	Check(!hotkeys::g_binds[static_cast<int>(Act::Identify)].on, "'off' in single quotes turns an action off");
	Check(hotkeys::Match(ModifierBit(Modifier::Alt), false) == static_cast<int>(Act::Stash), "a bind in single quotes is read");
	Check(hotkeys::Match(ModifierBit(Modifier::Control) | ModifierBit(Modifier::Shift), false) == static_cast<int>(Act::Cube),
	      "a bind that is none keeps the default");
	Installed(context, folder, "drop = 'ctrl+right'\n");
	Check(hotkeys::Match(ModifierBit(Modifier::Control), true) == static_cast<int>(Act::Identify), "PD2's old drop bind in single quotes moves to identify");

	Installed(context, folder, "stash = \"alt+left\"\nidentify = \"ctrl+alt+left\"\n");
	d2r::sig::ClientFindUnit.rva = 1;
	d2r::sig::ClientFindUnit.address = reinterpret_cast<uint64_t>(+[](uint32_t id, int32_t) noexcept -> void* { return id == ItemId ? &item : nullptr; });
	d2r::sig::ClientFindUnit.state = sigscan::State::Ok;
	SoundService sounds {};
	sounds.playSound = [](const PluginContext*, const Sounds::SoundRequest* request, Sounds::SoundInstance*) noexcept {
		sound = static_cast<int>(request->soundId);
		return Sounds::Result::Success;
	};
	hotkeys::g_sounds = &sounds;
	hotkeys::g_itemSound = [](void*) noexcept { return DropSound; };
	hotkeys::g_panel = [](int id) noexcept -> uint8_t { return id == hotkeys::PanelStash; };
	Check(Click(ModifierBit(Modifier::Alt)) == DropSound, "a stash move on the left button plays the item's drop sound");
	Check(Click(ModifierBit(Modifier::Control) | ModifierBit(Modifier::Alt)) == hotkeys::SoundIdentify, "identify keeps its own sound");

	std::filesystem::remove_all(folder);
	std::printf(failures == 0 ? "all passed\n" : "%d failed\n", failures);
	return failures == 0 ? 0 : 1;
}
