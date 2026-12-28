// The stash affinity watch and the stash tabs' open state, with SDK service doubles (#2620): a quick-moved withdrawal
// survives a failed stash read, and a closed stash defers it until the stash shows the tab again.
#include "../core-ui/stash_tabs.cpp"
#include "../core-ui/stash_affinity.cpp"
#include "../core-ui/stash_affinity_parts/stored_maps.cpp"
#include "../core-ui/stash_affinity_parts/watch.cpp"

#include <cstdio>

namespace stack_split {
bool g_claimed = false;  // the split keeps LB from the game (BRODIABLO/Diablo#1598)
auto LbClaimed() noexcept -> bool { return g_claimed; }
}  // namespace stack_split

namespace inventory_lock {
auto GuestMoveAllowed(D2RL::PlayerHandle, uint32_t, int32_t) noexcept -> bool { return false; }
}

namespace {

using D2RL::Inventory::IterationAction;
using InvResult = D2RL::Inventory::Result;
namespace items = D2RL::Items;

constexpr D2RL::PlayerHandle Player = 1;
constexpr uint32_t BigId = 7;
const uint32_t BigCode = pd2::affinity::Code("imma");  // stacks to 255, past WithdrawMax

bool g_hasBig = false;   // the inventory holds the stack of 100
bool g_readFails = false;  // the next stash read fails
uint32_t g_withdrawn = 0;
int g_failures = 0;

void Check(bool ok, const char* what) {
	std::printf("%s  %s\n", ok ? "PASS" : "FAIL", what);
	g_failures += ok ? 0 : 1;
}

InvResult LocalPlayer(const D2RL::PluginContext*, D2RL::PlayerHandle* player) noexcept {
	*player = Player;
	return InvResult::Success;
}

InvResult ForEach(const D2RL::PluginContext* context, D2RL::PlayerHandle, const D2RL::Inventory::ItemFilter* filter,
                  D2RL::Inventory::ItemCallback callback, void* user) noexcept {
	if (filter->containerMask != stash_affinity::detail::InventoryOnly.containerMask) {
		return std::exchange(g_readFails, false) ? InvResult::Unavailable : InvResult::Success;
	}
	if (g_hasBig) {
		const items::ItemInfo item {.structSize = items::ItemInfoSize, .handle = BigId, .code = BigCode, .runtimeId = BigId};
		callback(context, &item, user);
	}
	return InvResult::Success;
}

D2RL::Threads::Result Queue(const D2RL::PluginContext*, D2RL::Threads::Callback, void*) noexcept {
	return D2RL::Threads::Result::Success;  // the next update is run by the test
}

constexpr auto TabLeft = D2RL::Input::ControllerButton::LeftTrigger, TabRight = D2RL::Input::ControllerButton::RightTrigger;
constexpr auto CycleLeft = D2RL::Input::ControllerButton::LeftBumper, CycleRight = D2RL::Input::ControllerButton::RightBumper;
const char* g_focused = "";  // the panel with the focus
int g_native = 0;  // presses the listener left to D2R

uint32_t g_padHeld = 0;  // the pad's buttons as getControllerState gives them

D2RL::Input::Result PadState(const D2RL::PluginContext*, D2RL::Input::ControllerView, D2RL::Input::ControllerState* state) noexcept {
	state->held = g_padHeld;
	return D2RL::Input::Result::Success;
}

// A release the listener never gets: after a press D2R kept, the loader sends no Cancel
void Lose(D2RL::Input::ControllerButton button) { g_padHeld &= ~static_cast<uint32_t>(button); }

// One controller button (its press or its release) as the SDK's input listener gets it
void Pad(bool down, D2RL::Input::ControllerButton button) {
	Lose(button);
	g_padHeld |= down ? static_cast<uint32_t>(button) : 0u;
	D2RL::Input::InputEvent event {};
	event.kind = down ? D2RL::Input::InputEventKind::Down : D2RL::Input::InputEventKind::Up;
	event.device = D2RL::Input::InputDevice::Controller;
	event.code = static_cast<uint32_t>(button);
	const bool native = stash_tabs::OnPadInput(nullptr, &event, nullptr) == D2RL::Input::InputEventResult::Native;
	g_native += down && native ? 1 : 0;
}

void Sent() { stash_tabs::g_head = stash_tabs::g_tail = 0; }

void Shared(uint32_t page) {
	Sent();
	stash_tabs::g_page = page;
	stash_tabs::g_basePress = {};
	g_native = 0;
}

auto Queued(uint32_t count, const char* arrow) -> bool {
	return stash_tabs::g_tail - stash_tabs::g_head == count && std::strcmp(stash_tabs::g_queue[stash_tabs::g_head], arrow) == 0;
}

void Pass() {
	stash_affinity::detail::Update(nullptr, reinterpret_cast<void*>(stash_affinity::detail::g_generation.load()));
}

void Ui(const char* command, const char* text) {
	const D2RL::SharedEvents::UiMessageEvent event {.structSize = sizeof(D2RL::SharedEvents::UiMessageEvent),
	                                                .target = "PanelManager", .command = command, .text = text};
	stash_tabs::OnUiMessage(nullptr, &event, nullptr);
}

// A new stack of 100 lands in the inventory; the passes until it is cut
void NewStack() {
	g_hasBig = false;
	Pass();
	g_hasBig = true;
	g_withdrawn = 0;
}

}  // namespace

// The rest of the affinity, outside this check
namespace stash_affinity::detail {
auto NoteInventory(const D2RL::PluginContext*, const items::ItemInfo* item, void* user) noexcept -> IterationAction {
	auto& list = *static_cast<NotedList*>(user);
	list.item[list.count++] = Noted {item->runtimeId, item->code, item->handle};
	return IterationAction::Continue;
}
auto ReadStash(const D2RL::PluginContext*, const items::ItemInfo*, void*) noexcept -> IterationAction { return IterationAction::Continue; }
auto FindStored(const D2RL::PluginContext*, const items::ItemInfo* item, void* user) noexcept -> IterationAction {
	auto& source = *static_cast<Find*>(user);
	if (source.id == item->runtimeId) source.info = *item;
	return IterationAction::Stop;
}
auto Quantity(D2RL::ItemHandle) noexcept -> int32_t { return 100; }
auto QuickWithdraw(D2RL::PlayerHandle, const items::ItemInfo&, int32_t, uint32_t) noexcept -> bool { return true; }
auto Move(D2RL::PlayerHandle, D2RL::ItemHandle, const items::ItemDestination&) noexcept -> items::Result { return items::Result::Success; }
auto Route(D2RL::PlayerHandle, items::ItemInfo, uint32_t, bool) noexcept -> bool { return false; }
uint32_t refreshed = 0;
void ResendCursor(D2RL::PlayerHandle, uint32_t id) noexcept { refreshed = id; }
void StackNow(const D2RL::PluginContext*, void*) noexcept {}
void ApplyGuestDrop(Peer&, D2RL::PlayerHandle, const HandDrop&) noexcept {}
bool AskSlot(int, uint32_t, bool, bool, uint32_t) noexcept { return false; }
bool AskLocalSlot(int, uint32_t) noexcept { return false; }
void OnGuestSlot(uint16_t, const void*, uint32_t) noexcept {}
void ResetGuestSlots() noexcept {}
void Swap(D2RL::PlayerHandle, uint32_t) noexcept {}
void DepositLocal(const D2RL::PluginContext*, void*) noexcept {}
auto DepositGold() noexcept -> bool { return false; }
void DepositPeer(Peer&, net::PeerHandle, D2RL::PlayerHandle) noexcept {}
void Tidy(D2RL::PlayerHandle, uint32_t, bool) noexcept {}
void Withdraw(D2RL::PlayerHandle, const Noted& noted) noexcept { g_withdrawn += noted.runtimeId == BigId ? 1 : 0; }
auto Listed(const NotedList& list, uint32_t runtimeId) noexcept -> bool {
	for (uint32_t i = 0; i < list.count; ++i) {
		if (list.item[i].runtimeId == runtimeId) {
			return true;
		}
	}
	return false;
}
}  // namespace stash_affinity::detail

void stash_affinity::TickGuestSlot() noexcept {}

int main() {
	static constexpr D2RL::InventoryService Inventory {.serviceSize = D2RL::InventoryServiceSize,
	                                                   .serviceVersion = D2RL::InventoryService::AbiVersion,
	                                                   .getLocalPlayer = LocalPlayer, .forEachInventoryItem = ForEach};
	static constexpr D2RL::ThreadService Threads {.serviceSize = D2RL::ThreadServiceSize,
	                                              .serviceVersion = D2RL::ThreadService::AbiVersion, .runOnGameThread = Queue};
	stash_affinity::detail::g_inventory = &Inventory;
	stash_affinity::detail::g_threads = &Threads;
	stash_affinity::detail::g_generation = 1;
	stash_tabs::g_pages = pd2::affinity::BossingPage + 1;
	stash_tabs::g_legacyLayout = true;  // Exercise the legacy tab commands below.
	static constexpr D2RL::ItemService service {};
	stash_affinity::detail::g_items = &service;
	g_hasBig = true;
	Check(!stash_affinity::RefuseGuestDeposit(Player, BigId, 0, 0), "a matching backpack source passes");
	Check(stash_affinity::RefuseGuestDeposit(Player, BigId, 1, 0), "a stale backpack cell is refused");
	Check(stash_affinity::RefuseGuestDeposit(Player, BigId + 1, 0, 0), "an unknown source is refused");
	for (uint32_t grid : {2u, 3u}) {
		stash_affinity::detail::refreshed = 0;
		Check(stash_affinity::RefuseGuestDeposit(Player, BigId, 0, grid) && stash_affinity::detail::refreshed == BigId,
		      "non-backpack quick input refused and refreshed");
	}
	g_hasBig = false;

	Ui("OpenPanel", stash_tabs::Panel);
	Ui("OpenPanel", "core-ui/StashTabMaps");
	Check(stash_affinity::detail::g_open.load(), "the Maps tab opens the affinity");

	NewStack();
	g_readFails = true;
	Pass();
	Check(g_withdrawn == 0, "a failed stash read withdraws nothing");
	Pass();
	Check(g_withdrawn == 1, "the next good read withdraws the stack once");
	Pass();
	Check(g_withdrawn == 1, "and not again");

	for (const char* open : {"core-ui/StashTabMaps", "core-ui/StashTabBossing", "core-ui/StashPadMaps", "core-ui/StashPadBossing"}) {
		std::printf("%s, then the stash closes (Esc, I, its X, pad B and Start all send ClosePanel)\n", open);
		Ui("OpenPanel", stash_tabs::Panel);
		Ui("OpenPanel", open);
		Ui("ClosePanel", stash_tabs::Panel);
		Check(!stash_affinity::detail::g_open.load() && stash_affinity::ViewPage() == 0, "a closed stash shows no tab");
		NewStack();
		Pass();
		Pass();
		Check(g_withdrawn == 0, "a stack new while the stash is closed waits");
		Ui("OpenPanel", stash_tabs::Panel);
		Check(stash_affinity::detail::g_open.load(), "the stash opens again on its tab");
		Pass();
		Pass();
		Check(g_withdrawn == 1, "the stack is withdrawn once the tab shows");
	}
	// #1659: whole presses through the input listener; what reaches D2R is counted in g_native
	using namespace stash_tabs;
	static D2RL::InputService pads {};
	pads.serviceSize = sizeof(pads);
	pads.serviceVersion = D2RL::InputService::AbiVersion;
	pads.getControllerState = PadState;
	g_input = &pads;
	g_select = true;
	SetOpen(true);
	g_view = View::None;
	g_tab = 1;
	std::printf("LB + LT/RT on Shared, empty cursor\n");
	Shared(1);
	Pad(true, CycleLeft);
	Check(g_tail == 0 && g_native == 0, "the LB press alone turns nothing yet");
	Pad(true, TabRight);
	Check(Queued(1, "SharedStashRight") && g_page == 2 && g_native == 0, "RT turns one page right, D2R gets no tab switch");
	Sent();
	Pad(true, TabRight);
	Check(Queued(1, "SharedStashRight") && g_page == 3, "RT again turns one more");
	Sent();
	Pad(true, TabLeft);
	Check(Queued(1, "SharedStashLeft") && g_page == 2, "LT turns one page left");
	Sent();
	Pad(false, CycleLeft);
	Check(g_tail == 0 && g_page == 2, "the LB release after a chord turns nothing");
	std::printf("LB or RB alone on Shared\n");
	Shared(1);
	Pad(true, CycleLeft), Pad(false, CycleLeft);
	Check(Queued(1, "SharedStashLeft") && g_page == 0, "LB alone turns one page left on its release");
	Sent();
	Pad(true, CycleRight), Pad(false, CycleRight);
	Check(Queued(1, "SharedStashRight") && g_page == 1, "RB alone turns one page right on its release");
	Shared(1);
	Pad(true, CycleLeft), Pad(true, CycleRight), Pad(false, CycleRight), Pad(false, CycleLeft);
	Check(g_tail == 0 && g_page == 1, "LB with RB (the Cube chord) turns nothing");
	std::printf("no late turn\n");
	Shared(1);
	Pad(true, CycleLeft);
	SetOpen(false);
	Pad(false, CycleLeft);
	SetOpen(true);
	Pad(false, CycleLeft);
	Check(g_tail == 0 && g_page == 1, "LB released after the stash closed, or after it opened again");
	Shared(1);
	Pad(true, CycleLeft);
	g_tab = 3;
	Pad(false, CycleLeft);
	g_tab = 1;
	Check(g_tail == 0 && g_page == 1, "LB released on another tab");
	Shared(1);
	g_legacyLayout = false;
	Pad(true, CycleRight), Pad(true, TabRight), Pad(true, TabLeft), Pad(false, CycleRight);
	Check(g_tail == 0 && g_page == 1 && g_native == 2, "RB held through RT and LT, which switch the tab there and back");
	Shared(1);
	Pad(true, CycleLeft);
	CancelBaseStep();  // stack_split.cpp's put-down with the modifier held
	Pad(false, CycleLeft);
	Check(g_tail == 0 && g_page == 1, "LB released after a split");
	std::printf("RB tapped twice while LB is held (BRODIABLO/Diablo#1665)\n");
	Shared(1);
	Pad(true, CycleLeft);
	Pad(true, CycleRight), Pad(false, CycleRight), Pad(true, CycleRight), Pad(false, CycleRight);
	Pad(false, CycleLeft);
	Check(g_tail == 0 && g_page == 1, "neither tap turns a page, nor the LB release");
	Pad(true, CycleRight), Pad(false, CycleRight);
	Check(Queued(1, "SharedStashRight") && g_page == 2, "the next lone RB tap turns one");
	std::printf("a lost LB release (BRODIABLO/Diablo#1665)\n");
	Shared(1);
	g_tab = 3;
	Pad(true, CycleLeft);  // D2R's press: LB on another tab
	Lose(CycleLeft);
	g_tab = 1;
	Pad(true, TabRight);
	Check(g_tail == 0 && g_page == 1 && g_native == 2, "RT alone is D2R's tab switch");
	Pad(true, CycleRight), Pad(false, CycleRight);
	Check(Queued(1, "SharedStashRight") && g_page == 2, "and RB turns a page");
	std::printf("the limits\n");
	Shared(0);
	Pad(true, CycleLeft), Pad(true, TabLeft);
	Check(g_tail == 0 && g_page == 0 && g_native == 0, "LB + LT on the first page stays there");
	Shared(pd2rx_shared::publicPages - 1);  // the test stash ends inside the reserved pages
	Pad(true, TabRight), Pad(false, CycleLeft);
	Check(g_tail == 0 && g_page == pd2rx_shared::publicPages - 1 && g_native == 0, "LB + RT on the last page stays there");
	std::printf("LT/RT alone and the stock tabs\n");
	Shared(1);
	g_legacyLayout = false;
	Pad(true, TabRight);
	Check(g_tail == 0 && g_page == 1 && g_native == 1, "RT alone on Shared is D2R's tab switch");
	g_tab = 3;
	Pad(true, CycleLeft), Pad(false, CycleLeft);
	Check(g_native == 2 && g_tail == 0, "LB on another stock tab stays D2R's");
	g_tab = 1;
	std::printf("LB + LT/RT on Shared while the split keeps LB\n");
	stack_split::g_claimed = true;  // D2R and the stash get no cycleLeft then
	Shared(1);
	Pad(true, TabRight);
	Check(Queued(1, "SharedStashRight") && g_page == 2 && g_native == 0, "RT queues one page right");
	Sent();
	Pad(true, TabLeft);
	Check(Queued(1, "SharedStashLeft") && g_page == 1 && g_native == 0, "LT queues one page left");
	Shared(0);
	Pad(true, TabLeft);
	Check(g_tail == 0 && g_page == 0, "LT on the first page stays there");
	stack_split::g_claimed = false;
	std::printf("a dialog above the stash\n");
	D2RL::WidgetService widgets {};
	widgets.serviceSize = D2RL::WidgetServiceSize;
	widgets.serviceVersion = D2RL::WidgetService::AbiVersion;
	widgets.getUiFocus = [](const D2RL::PluginContext*, D2RL::Widgets::UiFocus* focus) noexcept {
		std::snprintf(focus->focused.panelName, sizeof(focus->focused.panelName), "%s", g_focused);
		return Result::Success;
	};
	const auto* noWidgets = std::exchange(g_widgets, &widgets);
	g_focused = "DropGoldModal";
	Shared(1);
	Pad(true, CycleRight), Pad(false, CycleRight), Pad(true, TabRight);
	Check(g_tail == 0 && g_page == 1 && g_tab == 1 && g_native == 2, "RB and RT stay the dialog's");
	g_focused = "BankExpansionLayout";
	Pad(true, CycleRight), Pad(false, CycleRight);
	Check(Queued(1, "SharedStashRight") && g_page == 2 && g_native == 2, "RB turns the page once it is gone");
	std::printf("the console with the stash closed (BRODIABLO/Diablo#1709)\n");
	static int opened = 0;
	widgets.dispatchUiAction = [](const D2RL::PluginContext*, const D2RL::Widgets::UiAction*) noexcept {
		++opened;
		return Result::Success;
	};
	SetOpen(false);
	char reply[160];
	g_readFails = true;  // the next stash read clears it
	Check(Console("count", reply, sizeof reply) && std::strstr(reply, "opening") == nullptr, "count is taken and does not claim to open a tab");
	RunRequest();
	Check(opened == 0 && !g_stashOpen && g_act == 0 && !g_readFails, "count reads the stash and opens no panel");
	Check(Console("shared", reply, sizeof reply) == false && Console("personal", reply, sizeof reply), "a tab command is still taken");
	RunRequest();
	Check(opened == 1, "and still opens the stash");
	g_act = 0;
	SetOpen(true);
	g_widgets = noWidgets;
	std::printf("the Legacy layout's Maps view\n");
	g_legacyLayout = true;
	Check(!OwnView(), "Shared is not our view");
	g_view = View::Maps;
	Check(OwnView(), "Maps is: the split leaves LB to the stash there");
	Shared(1);
	Pad(true, CycleLeft), Pad(true, TabRight);
	Check(g_view == View::Maps && g_tail == 0 && g_native == 0, "LB + RT keeps the tab");
	Check(g_basePress.pending == 0, "and its LB release steps no base");
	Pad(true, CycleLeft);
	Check(g_basePress.pending == -1, "LB alone steps the base back on its release");
	SetOpen(false);
	Check(!OwnView(), "a closed stash shows no view");
	std::printf(g_failures == 0 ? "all passed\n" : "%d failed\n", g_failures);
	return g_failures == 0 ? 0 : 1;
}
