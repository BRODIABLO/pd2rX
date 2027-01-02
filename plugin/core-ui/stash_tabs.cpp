// Stash tabs (#1553): Maps and Bossing tabs on a row above the stash's own tabs, the Maps tab laid out like Path of
// Exile's map tab and the Bossing tab like the RotW Materials tab, both round the Horadric Cube (common/stash_home.h has
// the page plan; the art is PANEL\pd2r\stash_maps_background and stash_bossing_background, after the RotW tabs').
//
// Each of our tabs is a TabBarWidget of two tabs whose first is hidden (off screen), so a click on it sends its
// tabMessages entry (PanelManager:OpenPanel:core-ui/StashTabMaps, ...), which names it, and a SelectTab the stash
// ignores: the stash takes its tab from its own BankTabs bar. So the frame after, the stock BankTabs is set to Shared
// through D2R's own tab-bar select (found by signature; no SDK service selects a tab, and the SDK's dispatchUiAction
// cannot carry the tab index the stash's SelectTab reads), which sends the stash's SelectTab as a click on Shared does.
// Then the stash's own page arrows (SharedStashLeft to page 1, where it stops, then SharedStashRight) open the tab's
// page. The other widgets are in the HD and Legacy bank layouts; a frame watch shows the ones the state wants,
// because this loader's widget service only shows, hides and enables. Hidden buttons still take clicks on this loader
// (Slot2), so a hidden button is disabled too. Tier and base buttons (PanelManager:OpenPanel:core-ui/Stash..., caught
// and consumed like the padlock's) pick what the Maps tab shows: a base asks stash_affinity to swap its maps onto the
// Maps page. Both tabs show the stock cube (advancedstash_horadriccube, which the stash shows itself on its RotW
// tabs) at its RotW spot, shown and enabled as the stash does there (#1699), and hides the stock page
// arrows while one of our tabs is up, so its page cannot change.
// D2R keeps the tab and page on show across a stash close, so the state stays until a stock tab or a new game.
// The stock Shared tab never pages onto the reserved pages (#1653): no SDK service reads the stash page and this
// loader's widget service has no getText for its label, so the page is counted from the arrows (ours and the player's),
// and a player's Right arrow that would reach a reserved page is consumed; leaving our tab pages the stash back to page 1.
// On the Maps tab the pad's LB/RB step the base and its left stick click the tier (#1669), as the buttons' clicks do.
// The pad (#1661, #1671) does the same, through a First-stage SDK input listener (BRODIABLO/Diablo#1596): its
// page right (LB+RT) is counted and consumed at page 15, and its tab switch past Runes or Personal opens our tabs (the
// controller layout's pd2rPadTabs bar shows them lit; BankTabs stays on Shared, drawn unlit).
#include "stash_tabs.h"
#include "part_registry.h"

#include "log.h"
#include "sig.h"
#include "stash_affinity.h"
#include "stock_counts.h"
#include "stash_home.h"
#include "road_feedback.h"
#include "map_slots.h"
#include "map_tab_view.h"
#include "shared_pages.h"
#include "stack_split.h"
#include "stash_stack.h"
#include "stash_tabs/console_pause.h"
#include "stash_toml.h"
#include "loader_settings.h"
#include "ui_dialog.h"

#include <D2RLPlugin/data_tables.h>
#include <D2RLPlugin/input.h>
#include <D2RLPlugin/inventory.h>
#include <D2RLPlugin/lifecycle.h>
#include <D2RLPlugin/lifecycle_events.h>
#include <D2RLPlugin/localization.h>
#include <D2RLPlugin/overlay.h>
#include <D2RLPlugin/shared_events.h>
#include <D2RLPlugin/units.h>
#include <D2RLPlugin/widgets.h>

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <string>
#include <utility>

namespace stash_tabs {

namespace {

namespace aff = pd2::affinity;
using D2RL::Widgets::WidgetHandle;
using D2RL::Widgets::Result;

enum class View : uint8_t { None, Maps, Bossing };

constexpr char Panel[] = "BankExpansionLayout";
constexpr char Prefix[] = "core-ui/Stash";
constexpr int32_t LeftPresses = 60;  // to page 1 when the shown page cannot be read: covers 55 extra tabs past the counted page
constexpr uint32_t PerFrame = 10;    // queued page arrows sent each frame

const D2RL::PluginContext* g_context = nullptr;
const D2RL::WidgetService* g_widgets = nullptr;
const D2RL::OverlayService* g_overlay = nullptr;
bool g_hasWidgetState = false;  // the loader's widget service has getWidgetState (1.3.1's ends before it)
const D2RL::InputService* g_input = nullptr;

// UI thread only
View g_view = View::None;
aff::BasePress g_basePress;
int32_t g_tier = 0;
int32_t g_base[aff::Tiers] = {};  // the selected base of each tier
bool g_dispatching = false;
uint32_t g_frames = 0, g_opened = 0;  // the frame our tab was clicked or Shared selected for it
constexpr uint32_t OursFrames = 2;      // a SelectTab this soon after is that click's or that select's
const char* g_queue[2 * pd2rx_shared::maxNativePages + LeftPresses];  // arrows from the shown page to any other one
uint32_t g_head = 0, g_tail = 0;
uint32_t g_sendFails = 0;     // consecutive frames the queue's next arrow was not sent
bool g_pending = false;       // our tab is up but its page arrows have not all been sent: the shown page is unknown
bool g_layoutReplay = false;
std::atomic<bool> g_inGame {false};  // a player is in a game: the notice counts down from there, not on the menu
const char* g_notice = nullptr;  // an in-game line about the stash tabs (#1808), set at install
bool g_noticeLogged = false;
float g_noticeLeft = 40.0f;      // seconds it still shows
uint32_t g_pages = UINT32_MAX;  // shared pages the stash has (3 + add_shared_tabs: the fewest any mode has, Classic/LoD; RotW has 5), from d2rloader.toml; unknown: no limit
constexpr uint32_t MaxSendFails = 30;
std::atomic<bool> g_reset {false};
std::atomic<uint32_t> g_clicks {0};

// D2R's tab bar and panel calls (93847 RVAs for reference only); any miss leaves the tabs working from Shared only
// 93847: 0x846170, void* (name): PanelManager::FetchPanel (as altar_panel.cpp)
sigscan::Entry FetchPanel {"PanelFetch", "stash", sigscan::Kind::Code, 0, 0, "48 8b d1 48 8b 0d ?? ?? ?? ?? 48 85 c9 0f 85 ?? ?? ?? ??"};
// 93847: 0x855c90, void* (widget, name): the named child widget, searched down the tree (as altar_panel.cpp)
sigscan::Entry FindChild {"WidgetFind", "stash", sigscan::Kind::Code, 0, 0,
                          "40 53 55 56 57 41 54 48 83 ec 20 4c 89 7c 24 68 48 8b f2 48 8b f9 e8 ?? ?? ?? ?? 44 0f b6 80 18 01 00 00"};
// 93847: 0x878fb0, void (tab bar, index, sound): TabBarWidget's select, which sends its onSwitchTabMessage with the
// index; read from its call in the bar's set-tab-enabled (0x8790d0), as another plugin may detour its entry
sigscan::Entry SelectTab {"TabBarSelect", "stash", sigscan::Kind::Rip, 15, 19,
                          "eb 03 45 8b ca 45 33 c0 41 8b d1 48 8b cb e8 ?? ?? ?? ?? 48 8b 5c 24 40 48 83 c4 20 5f c3"};
sigscan::Entry* const Sigs[] = {&FetchPanel, &FindChild, &SelectTab};
bool g_select = false;
// BankTabs' native selected-index reader (93847/95032). The SDK does not
// expose this index and mouse SelectTab messages do not name the tab.
using ReadTab = uint8_t (*)(void*);
sigscan::Entry BankIndex {"BankIndex", "stash", sigscan::Kind::Rip, 27, 31,
    "48 8b c8 e8 ?? ?? ?? ?? 48 8b 7c 24 30 48 85 c0 74 27 48 85 db 74 22 48 8b cb e8 ?? ?? ?? ?? 0f b6 c8 83 e9 02 74 0a 83 e9 01 74 05 83 f9 01"};
// 3.4.0: 0x23d270, void (): D2R's own forgetting of the stash's last tab and shared pages. The stash notes them as it closes
// (0x23d290) and opens on them again; D2R forgets them on the way from the menu into a game (its "ToGame" message), which
// D2RLoader's Recreate Game skips (#4145). The pattern runs on into the noting function, which starts right behind it.
sigscan::Entry ForgetTab {"BankForgetTab", "stash", sigscan::Kind::Code, 0, 0,
    "c6 05 ?? ?? ?? ?? 00 c6 05 ?? ?? ?? ?? 00 c6 05 ?? ?? ?? ?? 00 c6 05 ?? ?? ?? ?? 00 c3 cc cc cc 40 53 48 83 ec 20 48 8b d9 e8 "
    "?? ?? ?? ?? 80 3d"};
// #2116: our Maps and Bossing tabs glow with their tab bar's own notification icon (notificationIconTemplate), faded as
// the stash fades Gems/Materials/Runes (93847 0x23de70: alpha 0 to 1 and back, tabNotificationFadeOccurrences 3 times
// of 2 x tabNotificationDurationSeconds 0.33), which it does for BankTabs' tabs 2-4 only. No SDK service reaches a tab's icon.
// 93847: 0x879470, void (tab bar, tab, on): shows the tab's icon at alpha 1, or hides it
sigscan::Entry TabNotify {"TabBarNotify", "stash", sigscan::Kind::Code, 0, 0,
                          "40 57 48 83 ec 20 48 63 c2 44 88 84 08 ?? ?? 00 00 48 8b bc c1 ?? ?? 00 00 48 85 ff"};
// 93847: 0x879d20, void (tab bar, tab, alpha): the tab's icon alpha, clamped to 0-1
sigscan::Entry TabNotifyAlpha {"TabBarNotifyAlpha", "stash", sigscan::Kind::Code, 0, 0,
                               "48 63 c2 f3 0f 11 54 24 18 48 8b 94 c1 ?? ?? 00 00 48 85 d2 74 ?? 0f 57 c0 c7 44 24 10 00 00 80 3f"};
sigscan::Entry* const GlowSigs[] = {&TabNotify, &TabNotifyAlpha};
bool g_glowOk = false;
float g_glowLeft[2] = {0.0f, 0.0f};  // UI thread: seconds of the Maps (0) and Bossing (1) glow left
constexpr float GlowStep = 0.33f, GlowTotal = GlowStep * 2 * 3;

// The stash's fade at `left` seconds before its end: 0 to 1 and back, each way GlowStep
auto FadeAlpha(float left) noexcept -> float {
	const float t = std::fmod(GlowTotal - left, 2 * GlowStep) / GlowStep;
	return t < 1.0f ? t : 2.0f - t;
}

// Our tab `i`'s icon: on or off (alpha < 0), else its alpha. The mouse layout's own bar (tab 1), else the pad's BankTabs (tab 5 or 6)

bool RuneNotice() noexcept {
    if(!g_glowOk) return false;
    const auto panel=reinterpret_cast<void* (*)(const char*) noexcept>(FetchPanel.address)(Panel);
    if(!panel) return false;
    const auto find=reinterpret_cast<void* (*)(void*,const char*) noexcept>(FindChild.address);
    const auto bank=static_cast<const unsigned char*>(find(panel,"BankTabs"));
    if(!bank || !find(panel,"RXMapTitle")) return false;
    // The existing resolved TabBarNotify signature stores the per-tab bool
    // at [bar + index + displacement]. Read only the fifth tab's flag.
    uint32_t offset{};
    std::memcpy(&offset,reinterpret_cast<const unsigned char*>(TabNotify.address)+13,sizeof offset);
    return offset && offset<65536 && bank[offset+4]==1;
}
void Glow(int i, bool on, float alpha = -1.0f) noexcept {
	void* panel = g_glowOk ? reinterpret_cast<void* (*)(const char*) noexcept>(FetchPanel.address)(Panel) : nullptr;
	if (panel == nullptr) {
		return;
	}
	const auto find = reinterpret_cast<void* (*)(void*, const char*) noexcept>(FindChild.address);
	int32_t tab = 1;
	void* bar = find(panel, i == 0 ? "pd2rMapsTabs" : "pd2rBossingTabs");
	if (!bar && find(panel,"RXMapTitle")) {
        bar = find(panel,"BankTabs");
        tab = i==0 ? 4 : i==2 ? 2 : 3;
    }
    if (bar == nullptr && find(panel, "pd2rPadTabs") != nullptr) {
		bar = find(panel, "BankTabs");
		tab = 5 + i;
	}
	if (bar == nullptr) {
		return;
	}
	if (alpha < 0.0f) {
		reinterpret_cast<void (*)(void*, int32_t, bool) noexcept>(TabNotify.address)(bar, tab, on);
	} else {
		reinterpret_cast<void (*)(void*, int32_t, float) noexcept>(TabNotifyAlpha.address)(bar, tab, alpha);
	}
}
// UI thread: the shared page on show (0-based), counted from the arrows; a new game starts on page 0.
// A tab's page is published to stash_affinity (ViewPage) only once every arrow was sent (g_pending); until then, and after
// MaxSendFails failed frames, it is unknown (0: no drop filter). Our tab is refused when the stash has too few pages (g_pages).
// shortcut: a page change that sends no arrow (another plugin's jump) is not counted; the counter label corrects it
// (RefreshSharedNavigation). The general pages after the reserved ones (add_shared_tabs above 19) continue the Shared
// tab's paging past the reserved gap (common/shared_pages.h).
uint32_t g_page = 0;
bool g_wantShared = false;  // UI thread: our tab was clicked; the next frame selects the stock Shared tab
// Pad layout (#1661): the stock BankTabs has our Maps and Bossing tabs after its five, but the stash reads its tab from
// that bar's index wherever it refreshes and asserts, then crashes, past its five; so the bar never stays on ours. LT/RT
// onto ours is caught (below) and opens it as a mouse click does, with the bar on Shared, and pd2rPadTabs (our two tabs,
// a bar the stash does not read) is shown over it on our tab.
// UI thread: the stock tab named by the pad bar's SelectTab (0-4; the mouse's bar names none: -1), our pad tab (5 or 6)
int32_t g_tab = 0, g_padTab = 0;
bool g_stashOpen = false;           // UI thread
uint64_t g_viewRevision = 1;
void* g_activeTabBar = nullptr;
bool g_legacyLayout = false;
constexpr const char* TabNames[] = {"Personal", "Shared", "Gems", "Materials", "Maps"};

auto PlayerPage(bool right, const char* how) noexcept -> bool;

// #1808, #2182, BRODIABLO/Diablo#1470: a kept d2rloader.toml lacks settings pd2rX depends on (loader_settings.h); the
// loader reads them at game start, so the player restarts once. Never the game-wide file.
auto RestoreLoaderSettings(const std::wstring& modToml, const std::wstring& gameToml) noexcept -> void {
	const auto result = pd2::loader_settings::Restore(modToml, gameToml);
	if (result.state == pd2::loader_settings::State::Written) {
		g_notice = "pd2rX added missing settings to d2rloader.toml (backup .bak). Restart Diablo II: Resurrected once.";
		plog::Warn("loader settings: wrote %s to the mod's d2rloader.toml (backup .bak); restart D2R once", result.changed.c_str());
	}
	if (!result.byHand.empty()) {
		g_notice = "pd2rX could not add settings to mods/pd2rX/d2rloader/config/d2rloader.toml: see the loader log, then restart.";
		plog::Warn("loader settings: not written to the mod's d2rloader.toml, set by hand and restart D2R: %s", result.byHand.c_str());
	}
}

// The stash's shared pages: 3 + add_shared_tabs (Classic/LoD stock, the fewest of any mode; RotW has 5) of the mod's d2rloader.toml (beside the plugin's own config), else of the game-wide
// <game>/d2rloader/config/d2rloader.toml (the mod's value wins); neither set: the loader default 0; no file readable: no limit
auto ReadPages(const wchar_t* configPath) noexcept -> uint32_t {
	if (configPath == nullptr) {
		plog::Info("stash tabs: no config path: the stash page count is unknown, no tab limit");
		return UINT32_MAX;
	}
	std::wstring dir = configPath;
	const size_t slash = dir.find_last_of(L"\\/");
	dir = slash == std::wstring::npos ? L"" : dir.substr(0, slash + 1);
	std::wstring game = dir;  // <game>/mods/<mod>/d2rloader/config/ up four folders: <game>/
	for (int i = 0; i < 4 && !game.empty(); ++i) {
		game.pop_back();
		const size_t cut = game.find_last_of(L"\\/");
		game = cut == std::wstring::npos ? L"" : game.substr(0, cut + 1);
	}
	const std::wstring modToml = dir + L"d2rloader.toml";
	const std::wstring gameToml = game + L"d2rloader/config/d2rloader.toml";
	const int32_t mod = pd2::stash_toml::ReadKey(modToml, "add_shared_tabs");
	const int32_t all = mod >= 0 ? -1 : pd2::stash_toml::ReadKey(gameToml, "add_shared_tabs");
	if (mod == -2 && all == -2) {
		plog::Info("stash tabs: neither d2rloader.toml could be read: the stash page count is unknown, no tab limit");
		return UINT32_MAX;
	}
	const int32_t extra = mod >= 0 ? mod : all >= 0 ? all : 0;
	RestoreLoaderSettings(modToml, gameToml);
	plog::Info("stash tabs: add_shared_tabs = %d from %s", extra, mod >= 0 ? "the mod's d2rloader.toml" : all >= 0 ? "the game-wide d2rloader.toml" : "the loader default (no live key)");
	return aff::MinStockSharedPages + static_cast<uint32_t>(extra);  // the fewest stock pages (Classic/LoD): below 19 a reserved page could be missing there
}

// The stock BankTabs to `tab`, as a click on it: the stash gets its SelectTab and shows that tab
auto SelectStock(int32_t tab) noexcept -> bool {
	void* panel = reinterpret_cast<void* (*)(const char*) noexcept>(FetchPanel.address)(Panel);
	const auto find = reinterpret_cast<void* (*)(void*, const char*) noexcept>(FindChild.address);
	void* bar = panel != nullptr ? find(panel, "BankTabs") : nullptr;
	if (bar == nullptr) {
		plog::Info("stash tabs: no BankTabs to select tab %d on (panel %p)", tab, panel);
		return false;
	}
	const auto select = reinterpret_cast<void (*)(void*, int32_t, bool) noexcept>(SelectTab.address);
	select(bar, tab, false);
	for (const char* ours : {"pd2rMapsTabs", "pd2rBossingTabs"}) {  // back to the hidden tab: a bar ignores a click on its active tab
		if (void* own = find(panel, ours); own != nullptr) {
			select(own, 0, false);
		}
	}
	if (void* own = g_padTab != 0 ? find(panel, "pd2rPadTabs") : nullptr; own != nullptr) {  // the pad's copy on our tab
		select(own, g_padTab - 5, false);
	}
	return true;
}

auto SelectShared() noexcept -> bool {
	g_opened = g_frames;
	return SelectStock(1);
}

auto ShownSharedPage(uint32_t* page) noexcept -> bool;

// The stash, already on its Shared tab, to shared page `page` (0-based storage index): the arrows from the page the
// counter shows, else page 1 first (LeftPresses past the counted page, as the left arrow stops there), then rights
void OpenPage(uint32_t page) noexcept {
	uint32_t from = 0;
	const bool known = ShownSharedPage(&from);
	const uint32_t lefts = known ? (from > page ? from - page : 0) : g_page + LeftPresses;
	const uint32_t rights = known ? (page > from ? page - from : 0) : page;
	plog::Info("stash tabs: arrows to page %u from %s %u: %u left, %u right", page + 1, known ? "shown page" : "counted page",
	           (known ? from : g_page) + 1, lefts, rights);
	g_page = page;
	g_head = g_tail = 0;
	constexpr uint32_t room = static_cast<uint32_t>(std::size(g_queue));
	for (uint32_t i = 0; i < lefts && g_tail < room; ++i) {
		g_queue[g_tail++] = "SharedStashLeft";
	}
	for (uint32_t i = 0; i < rights && g_tail < room; ++i) {
		g_queue[g_tail++] = "SharedStashRight";
	}
}

// The queued arrows, PerFrame at a time; false: one was not sent and stays queued for the next frame
auto Send() noexcept -> bool {
	for (uint32_t n = 0; n < PerFrame && g_head < g_tail; ++n) {
		const D2RL::Widgets::UiAction action {.structSize = D2RL::Widgets::UiActionSize,
		                                      .target = "BankPanelMessage",
		                                      .command = g_queue[g_head],
		                                      .text = ""};
		g_dispatching = true;
		const Result sent = g_widgets->dispatchUiAction(g_context, &action);
		g_dispatching = false;
		if (sent != Result::Success) {
			plog::Info("stash tabs: BankPanelMessage:%s not sent (%u), try %u", action.command, static_cast<uint32_t>(sent), g_sendFails + 1);
			if (++g_sendFails >= MaxSendFails) {  // give up: the page stays unknown (no drop filter) rather than guessed
				g_head = g_tail = g_sendFails = 0;
				g_pending = g_legacyLayout || g_layoutReplay;
				plog::Warn("stash tabs: page arrows failed %u times, the shown page is unknown", MaxSendFails);
			}
			return false;
		}
		++g_head;
		g_sendFails = 0;
	}
	return true;
}

void ShowTier(int32_t tier) noexcept {
	if (g_tier != tier) map_grid::view.reset();
	g_tier = tier;
	stash_affinity::ShowBase(g_legacyLayout ? aff::BaseCode(tier, g_base[tier]) : 0);
}

auto Open(View view) noexcept -> bool {
	const uint32_t page = view == View::Maps ? aff::MapsPage : aff::BossingPage;
	if (page >= g_pages) {  // the arrows would stop on the last page there is, under our tab
		plog::Warn("stash tabs: %s needs shared page %u but the stash has %u (add_shared_tabs below %u): tab not opened",
		           view == View::Maps ? "Maps" : "Bossing", page + 1, g_pages, aff::RequiredExtraTabs);
		return false;
	}
	g_basePress = {};
	g_view = view;
	++g_viewRevision;
	OpenPage(page);
	if (view == View::Maps) {
		ShowTier(g_tier);
	}
	g_pending = true;  // the page is known once every arrow is sent (OnFrame)
	stash_affinity::SetTabOpen(true, 0);
	return true;
}

// The mode switch can replace the BankTabs widget while keeping the stash open. Select Shared on
// the new layout and replay the same page, with the drop filter suspended until paging completes.
void SyncLayout() noexcept {
	const auto find = reinterpret_cast<void* (*)(void*, const char*) noexcept>(FindChild.address);
	void* panel = reinterpret_cast<void* (*)(const char*) noexcept>(FetchPanel.address)(Panel);
	void* bar = panel != nullptr ? find(panel, "BankTabs") : nullptr;
	if (bar == nullptr) {
		return;
	}
	const bool legacy = find(panel, "pd2rLegacyStash") != nullptr;
	if (bar == g_activeTabBar && legacy == g_legacyLayout) {
		return;
	}
	const bool hadLayout = std::exchange(g_activeTabBar, bar) != nullptr;
	g_legacyLayout = legacy;
    if (hadLayout && !legacy && g_view!=View::None) {
        const int next=g_view==View::Maps ? 4 : 3;
        g_view=View::None;
        g_pending=g_wantShared=g_layoutReplay=false;
        g_head=g_tail=0;
        g_padTab=0;
        stash_affinity::SetTabOpen(false);
        SelectStock(next);
        return;
    }
	if (hadLayout && g_view != View::None && Open(g_view)) {
		g_opened = g_frames;
		g_layoutReplay = true;
		g_wantShared = true;
	}
}

// map_grid_ui.inc: the Maps tab's selection, pages and cells
void SelectMap(int id) noexcept;
void GridPage(int by) noexcept;
bool GridClick(int cell, bool press) noexcept;
void ForgetMapGrid() noexcept;

auto PadInUse() noexcept -> bool;
map_tab_view::PadPress g_padA;  // UI thread: OnPadInput counts the pad's A presses

// True: the take or put a button asks for is the first of this A press, or comes from no pad (#1834)
auto PadMoves() noexcept -> bool { return !PadInUse() || g_padA.take(); }

void Click(const char* what) noexcept {
	++g_clicks;
	int32_t t = 0, i = 0;
	if (const int map = map_tab_view::selectId(what); map != 0) {  // Search or the Compendium names a map
		if (!g_legacyLayout) SelectMap(map);
		return;
	}
	const int active=map_slots::activeTier.load();
    if (g_view != View::Maps && active!=g_tier &&
        !(active==map_slots::materialsView && (!std::strncmp(what,"Take",4) || !std::strncmp(what,"Put",3)))) {
        return;
	}
	const bool put=sscanf_s(what, "Put%d", &i)==1;
    if (sscanf_s(what, "Grid%d", &i) == 1) {
        if(!map_slots::gesture.message(200+i,(GetKeyState(VK_LBUTTON)&0x8000)!=0) && !g_pending && g_stashOpen && PadMoves()) GridClick(i-1,false);
        return;
    }
    if (!std::strcmp(what, "GridPrev") || !std::strcmp(what, "GridNext")) {
        GridPage(what[4]=='N' ? 1 : -1);
        return;
    }
    if (put || sscanf_s(what, "Take%d", &i)==1) {
        if(map_slots::gesture.message(i,(GetKeyState(VK_LBUTTON)&0x8000)!=0)) return;
        if(!put && i<=40 && !stash_affinity::MapCursorSlot()) {  // the map row selects, it never takes a map out
            if(!g_pending && g_stashOpen && map_slots::available(i,map_slots::activeTier.load())) SelectMap(i);
            return;
        }
        if(!g_pending && g_stashOpen && map_slots::available(i,map_slots::activeTier.load())) {
            uint32_t runtime=0;
            const int held=stash_affinity::MapCursorSlot(&runtime);
            const int n=map_slots::total[i].load();
            // The pad has no drop face on a slot: its button's take puts the held item in (#1710)
            if(put ? !map_slots::dropTarget(i,n,held) : !map_slots::selectable(i,n,held) && !map_slots::dropTarget(i,n,held)) return;
            if(!PadMoves()) return;
            const bool quick=!held && (GetKeyState(VK_CONTROL)&0x8000);
            const bool modified=((GetKeyState(VK_SHIFT)|GetKeyState(VK_MENU)|GetKeyState(VK_RBUTTON))&0x8000)!=0;
            stash_affinity::QueueMapClick(held ? i+map_slots::putOffset : quick ? -i : i,runtime,false,modified);
        }
        return;
    }
    if (sscanf_s(what, "Tier%d", &t) == 1 && t >= 1 && t <= aff::Tiers) {
		ShowTier(t - 1);
	} else if (sscanf_s(what, "Base%d_%d", &t, &i) == 2 && t >= 1 && t <= aff::Tiers && aff::BaseCode(t - 1, i) != 0) {
		g_base[t - 1] = i;
		ShowTier(t - 1);
	} else {
		plog::Info("stash tabs: unknown command %s", what);
		return;
	}
}

// The pad's steps on the Maps tab: the same ShowTier the buttons' clicks call
void StepTier() noexcept {
	ShowTier((g_tier + 1) % aff::Tiers);
}

// The pad's LB/RB on the HD Maps tab: the previous or next map of the row (#1710)
void StepMap(int32_t by) noexcept {
	SelectMap(map_tab_view::stepMap(g_tier, map_grid::view.selected[g_tier], by));
}

// Legacy graphics: the previous or next base
void StepBase(int32_t by) noexcept {
	int32_t i = g_base[g_tier];
	do {
		i = (i + by + aff::PageWidth) % aff::PageWidth;
	} while (aff::BaseCode(g_tier, i) == 0);  // the tier has at least the base on show
	g_base[g_tier] = i;
	ShowTier(g_tier);
}

// The layout's widgets by name, found once: handles are paths the loader resolves on each call
struct Named {
	const char* name;
	WidgetHandle handle = D2RL::Widgets::InvalidHandle;
};
WidgetHandle g_panel = D2RL::Widgets::InvalidHandle;

auto Find(Named& w) noexcept -> WidgetHandle {
	if (g_panel != D2RL::Widgets::InvalidHandle && w.handle == D2RL::Widgets::InvalidHandle &&
	    g_widgets->findWidget(g_context, g_panel, w.name, &w.handle) != Result::Success) {
		w.handle = D2RL::Widgets::InvalidHandle;
	}
	return w.handle;
}

void Show(Named& w, bool visible) noexcept {
	if (const WidgetHandle h = Find(w); h != D2RL::Widgets::InvalidHandle) {
		g_widgets->setWidgetVisible(g_context, h, visible);
	}
}

// A button: hidden ones are disabled too, as they still take clicks
void ShowButton(Named& w, bool visible) noexcept {
	if (const WidgetHandle h = Find(w); h != D2RL::Widgets::InvalidHandle) {
		g_widgets->setWidgetVisible(g_context, h, visible);
		g_widgets->setWidgetEnabled(g_context, h, visible);
	}
}

Named g_background {"pd2rMapsBackground"}, g_bossingBackground {"pd2rBossingBackground"}, g_navigation {"StashNavigation"}, g_cube {"advancedstash_horadriccube"},
	g_cubeWithdraw {"withdraw_button"}, g_sharedOff {"pd2rSharedOff"}, g_mapsOn {"pd2rMapsTabsOn"}, g_mapsOnText {"pd2rMapsTabsOnText"},
	g_bossingOn {"pd2rBossingTabsOn"}, g_bossingOnText {"pd2rBossingTabsOnText"}, g_padTabs {"pd2rPadTabs"}, g_mapsBar {"pd2rMapsTabs"}, g_bossingBar {"pd2rBossingTabs"}, g_mapsLegend {"pd2rMapsLegend"}, g_mapsPageLegend {"pd2rMapsPageLegend"};
Named g_grid {"grid"}, g_sharedPageText {"CurrentSharedStashText"};

// One-based native pages (the counter's): the public ones skip the reserved gap, shown by their public ordinal.
static_assert(pd2rx_shared::publicPages == aff::FirstReservedPage && pd2rx_shared::resumePage == aff::LastReservedPage + 1);
constexpr uint32_t SharedLimit(uint32_t total) noexcept {
    return pd2rx_shared::count(total);
}
constexpr bool SharedPublic(uint32_t page,uint32_t total) noexcept {
    return page && pd2rx_shared::accepts(page-1,total);
}
// The arrow may leave native `page`: a public page with a public page on that side
constexpr bool SharedAllowed(uint32_t page,uint32_t total,bool right) noexcept {
    if(!SharedPublic(page,total)) return false;
    const auto ordinal=pd2rx_shared::ordinalOf(page-1);
    return right ? ordinal+1<SharedLimit(total) : ordinal>0;
}
// The native page one arrow lands on, before the skip over the gap
constexpr uint32_t SharedStep(uint32_t page,bool right) noexcept {
    return static_cast<uint32_t>(pd2rx_shared::storageOf(pd2rx_shared::ordinalOf(page-1)+(right ? 1 : -1)))+1;
}
constexpr bool CheckSharedArrows() noexcept {
    for(uint32_t total=1;total<=60;++total) {
        const auto last=pd2rx_shared::count(total);
        for(uint32_t p=1;p<=total;++p) {
            const bool pub=p<=15 || p>22;
            const auto ord=p<=15 ? p : p-7;
            if(SharedAllowed(p,total,true)!=(pub && ord<last)) return false;
            if(SharedAllowed(p,total,false)!=(pub && ord>1)) return false;
        }
    }
    return SharedStep(15,true)==23 && SharedStep(23,false)==15 && SharedStep(1,true)==2 && SharedStep(30,false)==29 &&
           SharedAllowed(998,998,false) && !SharedAllowed(998,998,true) && !SharedAllowed(16,998,true);
}
static_assert(CheckSharedArrows());

// The native counter text we last replaced with public numbers, and the native page and total it stood for: reading
// our own text back must give the native values, not the public ones.
char g_counterShown[176]{};
uint32_t g_counterPage = 0, g_counterTotal = 0;

struct SharedCounter {
    uint32_t page{},total{};
    char text[160]{};
    char* first{};
    char* end{};
    char* second{};
    char* suffix{};
    bool read() noexcept {
        if(!D2RL::HasWidgetServiceField(g_widgets,D2RL::WidgetServiceGetTextFieldEnd) || !g_widgets->getText) return false;
        const auto label=Find(g_sharedPageText);
        uint32_t needed{};
        if(label==D2RL::Widgets::InvalidHandle ||
           g_widgets->getText(g_context,label,text,sizeof text,&needed)!=Result::Success) return false;
        first=std::strpbrk(text,"0123456789");
        if(!first) return false;
        page=std::strtoul(first,&end,10);
        second=std::strpbrk(end,"0123456789");
        if(!second) return false;
        total=std::strtoul(second,&suffix,10);
        if(g_counterShown[0] && std::strcmp(text,g_counterShown)==0) {
            page=g_counterPage;
            total=g_counterTotal;
        }
        return page && page<=total && total<=pd2rx_shared::maxNativePages;
    }
};

auto ShownSharedPage(uint32_t* page) noexcept -> bool {
    SharedCounter counter;
    if(!counter.read()) return false;
    *page=counter.page-1;
    return true;
}

void RefreshSharedNavigation() noexcept {
    // An external page jump can bypass PlayerPage. Only the visible stock Shared
    // view may unwind it. Never send a pending reset into a later Maps selection.
    static uint64_t recoveryRevision{};
    SharedCounter counter;
    if(g_head!=g_tail || g_pending || g_dispatching || g_wantShared || g_layoutReplay || !counter.read()) return;
    if(!SharedPublic(counter.page,counter.total)) {
        if(recoveryRevision==g_viewRevision) return;
        plog::Info("stash tabs: returning Shared from reserved page %u to page 1",counter.page);
        // The counter validates the bound. Use the existing native arrow path,
        // then wait for a fresh counter before changing the label or enabling input.
        OpenPage(0);
        while(g_head<g_tail && Send()) {}
        // Synchronous BankPanelMessage callbacks can advance the revision even
        // under g_dispatching. Latch after the last attempt, including failures,
        // so a stale label cannot restart the reset on the next refresh.
        recoveryRevision=g_viewRevision;
        if(g_head!=g_tail) {
            g_head=g_tail=g_sendFails=0;
            plog::Warn("stash tabs: Shared reset interrupted, reopen the stash to retry");
        }
        return;
    }
    recoveryRevision=0;
    g_page=counter.page-1;
    static Named display{"RXSharedPage"};
    const auto output=Find(display);
    const auto shown=static_cast<uint32_t>(pd2rx_shared::ordinalOf(counter.page-1))+1;
    if(output!=D2RL::Widgets::InvalidHandle) {
        char formatted[32]{};
        std::snprintf(formatted,sizeof formatted,"%u/%u",shown,SharedLimit(counter.total));
        g_widgets->setText(g_context,output,formatted);
    } else if(counter.total>SharedLimit(counter.total)) {
        // Replace both numbers with the public ones, keeping the game's language and spacing.
        const char lead=*counter.first;
        *counter.first=0;
        char head[160]{};
        std::snprintf(head,sizeof head,"%s",counter.text);
        *counter.first=lead;
        const char totalLead=*counter.second;
        *counter.second=0;
        char formatted[176]{};
        std::snprintf(formatted,sizeof formatted,"%s%u%s%u%s",head,shown,counter.end,SharedLimit(counter.total),counter.suffix);
        *counter.second=totalLead;
        // Compare with the widget, not the cache: a new game or layout recreates it with the native numbers.
        if(std::strcmp(formatted,counter.text)!=0) {
            std::memcpy(g_counterShown,formatted,sizeof g_counterShown);
            g_counterPage=counter.page;
            g_counterTotal=counter.total;
            g_widgets->setText(g_context,Find(g_sharedPageText),formatted);
        }
    }
    static Named arrows[]={{"StashLeftArrow"},{"StashRightArrow"}};
    for(int i=0;i<2;++i) {
        const auto h=Find(arrows[i]);
        if(h!=D2RL::Widgets::InvalidHandle)
            g_widgets->setWidgetEnabled(g_context,h,SharedAllowed(counter.page,counter.total,i==1));
    }
}

auto PlayerPage(bool right,const char* how) noexcept -> bool {
    if(g_head!=g_tail || g_dispatching) return false;
    SharedCounter counter;
    const bool live=counter.read();
    const auto page=live ? counter.page : g_page+1;
    const auto total=live ? counter.total : g_pages;
    if(!SharedAllowed(page,total,right)) {
        plog::Info("stash tabs: Shared boundary %s %s at %u of %u",how,right ? "right" : "left",
                   static_cast<uint32_t>(pd2rx_shared::ordinalOf(page-1))+1,SharedLimit(total));  // both public
        return false;
    }
    // The native arrow moves one page; over the reserved gap, queue the rest in the same direction (OnFrame sends them)
    const auto target=SharedStep(page,right);
    const auto extra=right ? target-page-1 : page-target-1;
    g_head=g_tail=0;
    for(uint32_t i=0;i<extra;++i) g_queue[g_tail++]=right ? "SharedStashRight" : "SharedStashLeft";
    g_page=target-1;
    return true;
}

auto SharedPageConfirmed() noexcept -> bool {
	if (!(g_legacyLayout || g_layoutReplay) ||
	    !D2RL::HasWidgetServiceField(g_widgets, D2RL::WidgetServiceGetTextFieldEnd)) {
		return true;
	}
	// SharedStashPage starts with localized text. Every translation formats the current page first.
	uint32_t page = 0;
	return ShownSharedPage(&page) && page == g_page;
}
struct TierWidgets {
	char names[3][24];
	Named button, on;
};
TierWidgets g_tiers[aff::Tiers];
// #2116: in the Maps tab, a map gone home to another tier fades that tier's button, one to another base of the shown tier
// that base's button: pd2rTierGlow<t> and pd2rBaseGlow<t>_<i> (PANEL\pd2r\stash_glow, the tab icon's fill), faded as the tabs
struct Fade {
	Named glow;
	float left = 0.0f;  // UI thread: seconds of the fade left
};
Fade g_tierFade[aff::Tiers];

// One frame of a button's fade: `start` restarts it, `stop` ends it. The alpha is the ImageWidget's +0x94, the field
// TabBarNotifyAlpha writes on the tab icon (an ImageWidget): the SDK's widget service sets no alpha (1.3.1)
void Tick(Fade& f, bool start, bool stop, float dt) noexcept {
	if (start) {
		f.left = GlowTotal;
	}
	f.left = stop || f.left <= 0.0f ? 0.0f : f.left - dt;  // hidden every frame it is not fading: the stash shows it again on a tab change
	void* panel = g_glowOk && f.left > 0.0f ? reinterpret_cast<void* (*)(const char*) noexcept>(FetchPanel.address)(Panel) : nullptr;
	void* image = panel != nullptr ? reinterpret_cast<void* (*)(void*, const char*) noexcept>(FindChild.address)(panel, f.glow.name) : nullptr;
	if (image != nullptr) {
		*reinterpret_cast<float*>(static_cast<char*>(image) + 0x94) = FadeAlpha(f.left);
	}
	Show(f.glow, image != nullptr);
	f.left = f.left > 0.0f ? f.left : 0.0f;
}
struct BaseWidgets {
	char names[4][24];
	Named button, frame, box;
	Fade fade;
};
BaseWidgets g_bases[aff::Tiers][aff::PageWidth];

void InitNames() noexcept {
	for (int t = 0; t < aff::Tiers; ++t) {
		TierWidgets& w = g_tiers[t];
		std::snprintf(w.names[0], sizeof w.names[0], "pd2rTier%d", t + 1);
		std::snprintf(w.names[1], sizeof w.names[1], "pd2rTier%dOn", t + 1);
		std::snprintf(w.names[2], sizeof w.names[2], "pd2rTierGlow%d", t + 1);
		w.button.name = w.names[0];
		w.on.name = w.names[1];
		g_tierFade[t].glow.name = w.names[2];
		for (int i = 0; i < aff::PageWidth; ++i) {
			BaseWidgets& b = g_bases[t][i];
			std::snprintf(b.names[0], sizeof b.names[0], "pd2rBase%d_%d", t + 1, i);
			std::snprintf(b.names[1], sizeof b.names[1], "pd2rBaseSel%d_%d", t + 1, i);
			std::snprintf(b.names[2], sizeof b.names[2], "pd2rBaseBox%d_%d", t + 1, i);
			b.button.name = b.names[0];
			b.frame.name = b.names[1];
			b.box.name = b.names[2];
			std::snprintf(b.names[3], sizeof b.names[3], "pd2rBaseGlow%d_%d", t + 1, i);
			b.fade.glow.name = b.names[3];
		}
	}
}

// Back to a stock tab, before the stash handles its SelectTab: the stock widgets ours hid are shown, and the stash's own
// handling of the message then hides the ones its tab does not use
void Leave() noexcept {
	g_basePress = {};
	g_view = View::None;
	g_padTab = 0;
	g_wantShared = false;
	OpenPage(0);  // the stash is still on Shared under ours: page 1 now, so a stock Shared tab never opens on a reserved page
	g_pending = false;
	if (g_legacyLayout || g_layoutReplay || map_slots::activeTier.load()>=0) {
		ShowButton(g_grid, true);
	}
	g_layoutReplay = false;
	while (g_head < g_tail && Send()) {
	}
	stash_affinity::SetTabOpen(false);
	Show(g_navigation, true);
	ShowButton(g_cube, false);
}

// The pad on our tab (5 Maps, 6 Bossing) as a mouse click on it opens it, the stock bar going to Shared next frame
void OpenPad(View view) noexcept {
	g_padTab = view == View::Maps ? 5 : 6;
	if (view != g_view && !Open(view)) {
		g_padTab = 0;
		return;
	}
	g_opened = g_frames;
	g_wantShared = g_select;
}

// The pad's LT/RT along Personal..Runes, Maps, Bossing (round from either end); true: done here, the press is consumed
auto PadTab(bool right) noexcept -> bool {
    if (!g_legacyLayout) return false;
	if (!g_select) {
		return false;  // no Shared select: our tabs are the mouse's only
	}
	if (g_view == View::None) {
		if (g_tab != (right ? (g_legacyLayout ? 1 : 4) : 0)) {
			return false;  // the stock bar's own step
		}
		OpenPad(right ? View::Maps : View::Bossing);
	} else if (g_view == View::Maps && !right) {
		Leave();
		SelectStock(g_legacyLayout ? 1 : 4);
	} else if (g_view == View::Bossing && right) {
		Leave();
		SelectStock(0);
	} else {
		OpenPad(right ? View::Bossing : View::Maps);
	}
	return true;
}

using D2RL::Input::ControllerButton;

// LB and RB as the pad has them now: a release can go unseen (alt-tab or an unplugged pad after a press D2R kept), so
// no press is remembered from its events
auto Held(ControllerButton button) noexcept -> bool {
	D2RL::Input::ControllerState pad {.structSize = D2RL::Input::ControllerStateSize};
	return g_input != nullptr && D2RL::HasInputServiceField(g_input, D2RL::InputServiceGetControllerStateFieldEnd) &&
	       g_input->getControllerState(g_context, D2RL::Input::ControllerView::Device, &pad) == D2RL::Input::Result::Success &&
	       (pad.held & static_cast<uint32_t>(button)) != 0;
}

// One Shared page from the pad: the page arrow, sent by OnFrame. D2R does not page on the LB + LT/RT chord itself, it
// switches the tab (BRODIABLO/Diablo#1659).
void PadPage(bool right) noexcept {
	if (PlayerPage(right, "pad page")) {
		g_queue[g_tail++] = right ? "SharedStashRight" : "SharedStashLeft";
	}
}

// The HD Maps tab with its grid is on show: it is one of the stock bar's tabs, so g_view stays None there
auto OnMapGrid() noexcept -> bool {
	return !g_legacyLayout && g_view == View::None && map_slots::activeTier.load() == g_tier;
}

// One switch on the pressed button; true: done here, the press is consumed. A new pad button of the stash is a new case.
auto OnPadPress(ControllerButton button) noexcept -> bool {
	switch (button) {
	case ControllerButton::LeftTrigger:
	case ControllerButton::RightTrigger:
		g_basePress = {};  // a chord or a tab switch used the held LB or RB: its release steps nothing
		if (Held(ControllerButton::LeftBumper) || stack_split::LbClaimed()) {  // LB + LT/RT, also while the split keeps LB: a Shared or grid page step
			if (OnMapGrid()) {
				GridPage(button == ControllerButton::RightTrigger ? 1 : -1);
				return true;  // at the first and last page too: the stash tab never changes on Maps
			}
			if (g_view == View::None && g_tab == 1) {
				PadPage(button == ControllerButton::RightTrigger);
				return true;
			}
			return g_view != View::None;
		}
		return PadTab(button == ControllerButton::RightTrigger);
	case ControllerButton::LeftBumper:
	case ControllerButton::RightBumper:
		// A map or base step on Maps, a page on Shared: on the release, so a chord with LB or RB steps nothing by itself
		if (g_view == View::Maps || OnMapGrid() || (g_view == View::None && g_tab == 1)) {
			g_basePress.Begin(button == ControllerButton::RightBumper ? 1 : -1,
			                  Held(button == ControllerButton::RightBumper ? ControllerButton::LeftBumper : ControllerButton::RightBumper));
			return true;
		}
		return g_view != View::None;  // our tab's page stays ours (the mouse's arrows are hidden there)
	case ControllerButton::LeftStick:  // its click: nothing in the stash uses it (the right stick's is Hold to Sort)
		if (g_view != View::Maps && map_slots::activeTier.load()!=g_tier) {
        return false;
		}
		StepTier();  // the next tier, as a click on its button
		return true;
	default:
		return false;
	}
}

bool g_shownSeen = false;   // UI thread: getWidgetState read the stash visible since its last OpenPanel
bool g_hiddenDone = false;  // UI thread: the hidden stash's widgets were set since it hid
bool g_syncClosed = false;  // UI thread: SyncStashOpen closed it, not a ClosePanel: a show without OpenPanel reopens it

// UI thread: the stash shows or hides; our state follows it
void SetOpen(bool open) noexcept {
	if (open != g_stashOpen) ++g_viewRevision;
	g_stashOpen = open;
	if (!open) g_basePress = {};
	g_shownSeen = false;
	g_syncClosed = false;
	stash_affinity::SetStashOpen(open);  // a closed stash defers our tab's work until it shows again (#2620)
}

// UI thread: a death or close-all may hide the stash with no ClosePanel (#1676). With getWidgetState (not in loader
// 1.3.1) a stash seen visible since its OpenPanel and now hidden is closed. A hidden read never closes one not yet seen
// (it may show a frame after OpenPanel), and a show reopens only a stash this closed (a panel briefly over it). No field
// or a failed read: the Open/ClosePanel messages' flag stands.
void SyncStashOpen() noexcept {
	D2RL::Widgets::State state {};
	if (!(g_stashOpen || g_syncClosed) || !g_hasWidgetState || g_panel == D2RL::Widgets::InvalidHandle ||
	    g_widgets->getWidgetState(g_context, g_panel, &state) != Result::Success) {
		return;
	}
	if (!g_stashOpen) {
		if (state.visible) {
			SetOpen(true);
			g_shownSeen = true;
		}
		return;
	}
	if (state.visible || !g_shownSeen) {
		g_shownSeen = g_shownSeen || state.visible;
		return;
	}
	plog::Info("stash tabs: the stash hid without ClosePanel: its pad input is released");
	SetOpen(false);
	g_syncClosed = true;
}

// UI thread: no stash on screen. Without getWidgetState (loader 1.3.1) a shown stash cannot be ruled out
auto StashHidden() noexcept -> bool {
	D2RL::Widgets::State state {};
	return !g_stashOpen && g_hasWidgetState &&
	       (g_widgets->getWidgetState(g_context, g_panel, &state) != Result::Success || !state.visible);
}

// UI thread, before D2R: the presses our tabs own are consumed, so neither the stash nor its tab bar sees them. While a
// dialog is above the stash every press stays D2R's.
auto __cdecl OnPadInput(const D2RL::PluginContext* context, D2RL::Input::InputEvent* event, void*) noexcept -> D2RL::Input::InputEventResult {
	using D2RL::Input::InputEventKind;
	using D2RL::Input::InputEventResult;
	const auto button = static_cast<ControllerButton>(event->code);
	const bool bumper = button == ControllerButton::LeftBumper || button == ControllerButton::RightBumper;
	if (event->kind == InputEventKind::Down) {
		if (button == ControllerButton::A) g_padA.down();  // D2R still gets it
		SyncStashOpen();
		return g_select && g_stashOpen && !ui_dialog::Above(context, g_widgets) && OnPadPress(button) ? InputEventResult::Consume
		                                                                                             : InputEventResult::Native;
	}
	if ((event->kind == InputEventKind::Up || event->kind == InputEventKind::Cancel) && bumper) {
		if (event->kind == InputEventKind::Cancel) {
			g_basePress = {};  // the press ended without a release: no step
			return InputEventResult::Native;
		}
		const int step = g_basePress.End(button == ControllerButton::RightBumper ? 1 : -1);
		if (step && g_stashOpen && g_view == View::Maps) StepBase(step);
		if (step && g_stashOpen && OnMapGrid()) {
			StepMap(step);
		} else if (step && g_stashOpen && g_view == View::None && g_tab == 1) {
			PadPage(step > 0);
		}
	}
	return InputEventResult::Native;
}

std::atomic<int32_t> g_request {0};
std::atomic<bool> g_pauseUp {false};  // read each frame on the UI thread, for the console's reply (#1733)
constexpr int32_t CombinedGemsRequest = stash_console::CombinedGems, CountRequest = stash_console::Count;
auto OnUiMessage(const D2RL::PluginContext*, const D2RL::SharedEvents::UiMessageEvent* event, void*) noexcept
	-> D2RL::SharedEvents::UiMessageAction {
	using Action = D2RL::SharedEvents::UiMessageAction;
	if (event == nullptr || event->target == nullptr || event->command == nullptr) {
		return Action::Continue;
	}
	const char* text = event->text != nullptr ? event->text : "";
	if (std::strcmp(event->target, "PanelManager") == 0 &&
        std::strcmp(event->command, "OpenPanel") == 0 && std::strcmp(text, "compendium/Stock4") == 0) {
        if (g_select) g_request = CombinedGemsRequest;
        return Action::Consume;
    }
    if (std::strcmp(event->target, "BankPanelMessage") == 0) {
		if (std::strcmp(event->command, "SelectTab") == 0 || std::strcmp(event->command, "SharedStashLeft") == 0 ||
		    std::strcmp(event->command, "SharedStashRight") == 0 || std::strcmp(event->command, "TogglePreviousSeasonTabs") == 0)
			++g_viewRevision;
		const bool right = std::strcmp(event->command, "SharedStashRight") == 0;
		if (!g_dispatching && (right || std::strcmp(event->command, "SharedStashLeft") == 0)) {
			if (g_view != View::None) {
				return Action::Consume;  // Legacy can still send an arrow through a hidden parent.
			}
			g_tab = 1;  // the arrows are the Shared tab's
			return PlayerPage(right, "arrow") ? Action::Continue : Action::Consume;
		}
		if (g_legacyLayout && g_view != View::None && std::strcmp(event->command, "TogglePreviousSeasonTabs") == 0) {
			return Action::Consume;
		}
		if (g_dispatching || std::strcmp(event->command, "SelectTab") != 0) {
			return Action::Continue;
		}
		if (g_select && g_view != View::None) {
			SyncLayout();
		}
		g_tab = -1;  // the pad's bar names the tab; the mouse's names none
		g_basePress = {};  // another tab: an LB or RB held since the last one turns nothing on its release
		for (int32_t i = 0; i < 5; ++i) {
			g_tab = std::strcmp(text, TabNames[i]) == 0 ? i : g_tab;
		}
		if (g_view != View::None && g_frames - g_opened > OursFrames) {  // not our tab's own SelectTab, nor our select's
			Leave();
		}
		return Action::Continue;  // the stash selects the tab (ours: Shared)
	}
	if (std::strcmp(event->target, "PanelManager") != 0) {
		return Action::Continue;
	}
	// Esc, its X, I, pad B and pad Start send ClosePanel:BankExpansionLayout; SyncStashOpen catches a close that sends none.
	if (std::strcmp(text, Panel) == 0) {
		SetOpen(std::strcmp(event->command, "OpenPanel") == 0 || (g_stashOpen && std::strcmp(event->command, "ClosePanel") != 0));
		return Action::Continue;
	}
	if (std::strcmp(event->command, "OpenPanel") != 0 || std::strncmp(text, Prefix, sizeof Prefix - 1) != 0) {
		return Action::Continue;
	}
	const char* what = text + sizeof Prefix - 1;
    if (!g_legacyLayout) {
        const bool boss = !std::strcmp(what,"TabBossing") || !std::strcmp(what,"PadBossing");
        if (boss || !std::strcmp(what,"TabMaps") || !std::strcmp(what,"PadMaps")) {
            if (g_select) g_request = boss ? 2 : 3;
            return Action::Consume;
        }
    }
	if (std::strcmp(what, "TabMaps") == 0 || std::strcmp(what, "TabBossing") == 0) {
		if (Open(what[3] == 'M' ? View::Maps : View::Bossing)) {
			g_opened = g_frames;
			g_wantShared = g_select;
		}
	} else if (std::strcmp(what, "PadMaps") == 0 || std::strcmp(what, "PadBossing") == 0) {
		// the pad's bar on our tab, a press PadTab did not catch: the next frame puts it back on Shared
		OpenPad(what[3] == 'M' ? View::Maps : View::Bossing);
	} else if (std::strcmp(what, "Shared") == 0) {  // the stock Shared tab, already selected under ours: its first page
		Leave();
		g_tab = 1;
	} else if (std::strcmp(what, "Hidden") != 0) {  // Hidden: our bars' off-screen tab 0 (an empty message asserts, #1649)
		Click(what);
	}
	return Action::Consume;
}

// Console `core-ui stash <tab>` (#1740): the request is read on the UI thread, as the console may not run there.
// g_request: 0 none, 1-4 Personal/Materials/Maps/Bossing, 6 count, 100 + n shared page n (1-based)

int32_t g_act = 0, g_actFrame = 0;  // UI thread: the request waiting for the opened stash, and the frame to act on

auto DispatchPanel(const char* command, const char* text) noexcept -> Result {
	const D2RL::Widgets::UiAction action {.structSize = D2RL::Widgets::UiActionSize, .target = "PanelManager", .command = command, .text = text};
	return g_widgets->dispatchUiAction(g_context, &action);
}

// Reads the stash and nothing else: a stash the console opens is not open to the game, which then asserts at Save and Exit
void CountStored() noexcept {
	static stash_affinity::StoredTally tally;
	if (!stash_affinity::TallyStored(tally)) {
		plog::Warn("stash count: the shared stash could not be read");
		return;
	}
	int32_t items = 0, units = 0;
	for (int id = 1; id <= map_slots::last; ++id) {
		if (tally.items[id] == 0) continue;
		const uint32_t code = map_slots::code(id);
		plog::Info("stash count: %.4s %d items, %d units", reinterpret_cast<const char*>(&code), tally.items[id], tally.units[id]);
		items += tally.items[id];
		units += tally.units[id];
	}
	plog::Info("stash count: total %d items, %d units", items, units);
}

// UI thread. The pause menu is up (PauseLayoutGarden is RotW's). No getWidgetState: unknown, read as down.
auto PauseUp() noexcept -> bool {
	for (const char* layout : {"PauseLayout", "PauseLayoutGarden"}) {
		WidgetHandle pause {};
		D2RL::Widgets::State state {};
		if (g_hasWidgetState && g_widgets->findPanel(g_context, layout, &pause) == Result::Success && pause != D2RL::Widgets::InvalidHandle &&
		    g_widgets->getWidgetState(g_context, pause, &state) == Result::Success && state.visible) {
			return true;
		}
	}
	return false;
}

void RunRequest() noexcept {
	if (g_act == 0) {
		g_act = g_request.exchange(0);
		if (g_act == 0) {
			return;
		}
		if (g_act == CountRequest) {
			g_act = 0;
			CountStored();
			return;
		}
		if (stash_console::PauseRefuses(g_act, g_pauseUp)) {  // typed before the menu came up
			plog::Info("stash tabs: console open refused: the pause menu is up");
			g_act = 0;
			return;
		}
		if (!g_stashOpen) {
			if (const Result r = DispatchPanel("OpenPanel", Panel); r != Result::Success) {
				plog::Warn("stash tabs: console open failed (%u)", static_cast<uint32_t>(r));
				g_act = 0;
				return;
			}
		}
		g_actFrame = static_cast<int32_t>(g_frames) + 5;  // the panel needs a few frames to show
		return;
	}
	if (static_cast<int32_t>(g_frames) < g_actFrame) {
		return;
	}
	const int32_t what = std::exchange(g_act, 0);
	if (!g_legacyLayout && (what==3 || what==4 || what==CombinedGemsRequest)) {
        if (!g_select || !g_stashOpen) return;
        g_tab = what==3 ? 4 : what==4 ? 3 : 2;
        SelectStock(g_tab);
        g_opened=g_frames;
        return;
    }
    if (what == CombinedGemsRequest) return;
    if (what == 3 || what == 4) {
		if (const Result r = DispatchPanel("OpenPanel", what == 3 ? "core-ui/StashTabMaps" : "core-ui/StashTabBossing"); r != Result::Success) {
			plog::Warn("stash tabs: console open failed (%u)", static_cast<uint32_t>(r));
			return;
		}
	} else if (what == 1 || what == 2) {
		if (what == 2 && g_legacyLayout) {
			plog::Info("stash tabs: the native Legacy layout has no Materials tab");
			return;
		}
		Leave();
		g_tab = what == 1 ? 0 : 3;
		SelectStock(g_tab);
		g_opened = g_frames;
	} else {
		Leave();
		g_tab = 1;
		SelectShared();
		OpenPage(static_cast<uint32_t>(what - 101));
	}
	plog::Info("stash tabs: console opened %s (page %u)", what == 1 ? "Personal" : what == 2 ? "Materials" : what == 3 ? "Maps" : what == 4 ? "Bossing" : "Shared", g_page + 1);
}

template <class Service>
auto Query(const Service*& service, bool (*has)(const Service*, uint32_t), uint32_t required) noexcept -> bool;

// UI thread. The game is in controller mode (#1710); no service or no field: the mouse's behaviour.
auto PadInUse() noexcept -> bool {
	D2RL::Input::InputModeInfo info {};
	info.structSize = D2RL::Input::InputModeInfoSize;
	return g_input != nullptr && D2RL::HasInputServiceField(g_input, D2RL::InputServiceGetInputModeFieldEnd) &&
	       g_input->getInputMode(g_context, &info) == D2RL::Input::Result::Success && info.mode == D2RL::Input::InputMode::Controller;
}

// The last name of the widget the pad's (or keyboard's) focus is on; empty: none, or no focus read
auto FocusedName() noexcept -> const char* {
	static D2RL::Widgets::UiFocus focus;
	focus = {};
	focus.structSize = D2RL::Widgets::UiFocusSize;
	return D2RL::HasWidgetServiceField(g_widgets, D2RL::WidgetServiceGetUiFocusFieldEnd) &&
	               g_widgets->getUiFocus(g_context, &focus) == Result::Success
	           ? map_tab_view::leaf(focus.focused.widgetName)
	           : "";
}

// #1710: a tier, map or page change can hide the widget the pad is on; its replacement takes the focus
void KeepPadFocus() noexcept {
	char name[24] {};
	if (!D2RL::HasWidgetServiceField(g_widgets, D2RL::WidgetServiceFocusWidgetFieldEnd) ||
	    !map_tab_view::refocus(FocusedName(), g_tier, map_grid::view.selected[g_tier], map_grid::view.list.pages(), name)) {
		return;
	}
	Named target {name};
	if (const WidgetHandle h = Find(target); h != D2RL::Widgets::InvalidHandle) {
		g_widgets->focusWidget(g_context, h);  // a refusal is tried again next frame
	}
}

#include "cursor_sample.inc"
#include "stock_ui.inc"
#include "map_ui.inc"
void OnFrame(const D2RL::PluginContext*, const D2RL::Overlay::Frame* frame, void*) noexcept {
	++g_frames;
	if (g_notice != nullptr && g_inGame.load() && g_noticeLeft > 0.0f) {
		g_noticeLeft -= frame->deltaTimeSeconds;
		const D2RL::Overlay::TextRequest text {.structSize = D2RL::Overlay::TextRequestSize,
		                                       .canvas = frame->canvas,
		                                       .position = {frame->screenWidth * 0.02f, frame->screenHeight * 0.05f},
		                                       .color = {1.0f, 0.35f, 0.3f, 1.0f},
		                                       .text = g_notice,
		                                       .textLength = static_cast<uint32_t>(std::strlen(g_notice))};
		const D2RL::Overlay::Result drawn = g_overlay->drawText(g_context, &text);
		if (!std::exchange(g_noticeLogged, true)) {
			plog::Info("stash tabs: the on-screen notice is up (draw result %u)", static_cast<uint32_t>(drawn));
		}
	}
	if (g_reset.exchange(false)) {
		g_basePress = {};
		g_view = View::None;
		g_head = g_tail = g_page = g_sendFails = 0;
		g_pending = false;
		g_layoutReplay = false;
		g_wantShared = false;
		g_activeTabBar = nullptr;
		g_legacyLayout = false;
		if (ForgetTab.state == sigscan::State::Ok) {
			reinterpret_cast<void (*)() noexcept>(ForgetTab.address)();
		}
		g_tab = g_padTab = 0;  // a new game opens the stash on Personal
		g_counterShown[0] = 0;  // its counter starts with the native numbers
		for (int i = 0; i < 2; ++i) {
			if (std::exchange(g_glowLeft[i], 0.0f) > 0.0f) {
				Glow(i, false);
			}
		}
		stash_affinity::TakeGlow();  // drops a glow routed as the last game ended
		ForgetMapGrid();
		for (int t = 0; t < aff::Tiers; ++t) {  // nor a tier's or base's fade
			stash_affinity::TakeMapGlow(t);
			g_tierFade[t].left = 0.0f;
			for (auto& base : g_bases[t]) base.fade.left = 0.0f;
		}
		g_stashOpen = false;
		g_syncClosed = false;
		g_hiddenDone = false;
		stash_affinity::SetStashOpen(false);
		stash_affinity::ShowBase(0);
		stash_affinity::SetTabOpen(false);
		g_request = 0;  // a command typed before the game ended must not fire in the next one
		g_act = 0;
	}
	if (g_panel == D2RL::Widgets::InvalidHandle && g_widgets->findPanel(g_context, Panel, &g_panel) != Result::Success) {
		g_panel = D2RL::Widgets::InvalidHandle;
		return;
	}
	SyncStashOpen();
	if (g_select && g_stashOpen) {
		SyncLayout();
	}
	g_pauseUp = PauseUp();
	RunRequest();
	if (g_wantShared && g_stashOpen) {
		g_wantShared = !SelectShared();
	}
	if (!g_wantShared && g_frames - g_opened > OursFrames) {
		Send();  // the page arrows, once the stash is on its Shared tab (it reads them there only)
		if (g_pending && g_view != View::None && g_head == g_tail && SharedPageConfirmed()) {
			g_pending = false;
			if (g_layoutReplay) {
				ShowButton(g_grid, true);
			}
			g_layoutReplay = false;
			stash_affinity::SetTabOpen(true, g_page);
		}
	}
	if (g_pages <= aff::BossingPage) {  // no such page: its tab is gone, not a button onto another page
		ShowButton(g_bossingBar, false);
		if (g_pages <= aff::MapsPage) {
			ShowButton(g_mapsBar, false);
		}
	}
	static Named materialLayer{"advancedstash_materialsCells"};
    const auto visible=[](Named& widget) noexcept {
        D2RL::Widgets::State state{};
        return g_stashOpen && g_hasWidgetState && Find(widget) &&
            g_widgets->getWidgetState(g_context,Find(widget),&state)==Result::Success && state.visible;
    };
    static Named sharedContainer{"SharedStashTabContainer"};
    const bool materials=!g_legacyLayout && visible(materialLayer);
    static Named gemLayer{"advancedstash_gemsCells"};
    cursorCell=nullptr;
    StockColors(!g_legacyLayout && visible(gemLayer),materials);
    const bool maps=g_legacyLayout ? g_view==View::Maps : visible(g_background);
    if(g_view==View::None && !maps && !materials && visible(sharedContainer) && visible(g_navigation))
        RefreshSharedNavigation();
    static float runeLeft{};
    if(!g_stashOpen || g_legacyLayout) runeLeft=0;
    else if(g_glowLeft[0]<=0 && RuneNotice()) {
        Glow(0,false);
        if(!visible(gemLayer)) {
            runeLeft=GlowTotal;
            Glow(2,true);
        }
    }
    if(runeLeft>0) {
        runeLeft=visible(gemLayer)?0:runeLeft-frame->deltaTimeSeconds;
        if(runeLeft<=0) Glow(2,false);
        else Glow(2,true,FadeAlpha(runeLeft));
    }
    const uint32_t glow = stash_affinity::TakeGlow();
	for (int i = 0; i < 2; ++i) {
		const bool open = i==0 ? maps : (materials || g_view==View::Bossing);  // an item onto the open tab is seen there
		if (!open && (glow & (i == 0 ? stash_affinity::GlowMaps : stash_affinity::GlowBossing)) != 0) {
			g_glowLeft[i] = GlowTotal;
			Glow(i, true);
		}
		if (g_glowLeft[i] <= 0.0f) {
			continue;
		}
		g_glowLeft[i] = open ? 0.0f : g_glowLeft[i] - frame->deltaTimeSeconds;
		if (g_glowLeft[i] <= 0.0f) {
			g_glowLeft[i] = 0.0f;
			Glow(i, false);
			continue;
		}
		Glow(i, true, FadeAlpha(g_glowLeft[i]));
	}
	// The calls below, some 240 a frame, are for a stash on screen: a hidden one gets them once, and its map fades end
	if (!StashHidden()) {
		g_hiddenDone = false;
	} else {
		for (int t = 0; t < aff::Tiers; ++t) {
			stash_affinity::TakeMapGlow(t);
			g_tierFade[t].left = 0.0f;
			for (BaseWidgets& b : g_bases[t]) {
				b.fade.left = 0.0f;
			}
		}
		if (std::exchange(g_hiddenDone, true)) {
			return;
		}
	}
	const bool ours = g_view != View::None;
	for (int t = 0; t < aff::Tiers; ++t) {
		const uint32_t homed = stash_affinity::TakeMapGlow(t);
		Tick(g_tierFade[t], maps && t != g_tier && homed != 0, !maps || t == g_tier, frame->deltaTimeSeconds);
		for (int i = 0; i < aff::PageWidth && aff::BaseCode(t, i) != 0; ++i) {
			const bool shown = g_legacyLayout ? g_base[t] == i : aff::BaseCode(t, i) == map_slots::code(map_grid::view.selected[t]);
			const bool other = maps && t == g_tier && !shown;
			Tick(g_bases[t][i].fade, other && (homed >> i & 1) != 0, !other, frame->deltaTimeSeconds);
		}
	}
	Show(g_mapsOn, maps);
	Show(g_mapsOnText, maps);
	Show(g_bossingOn, g_view == View::Bossing);
	Show(g_bossingOnText, g_view == View::Bossing);
	if(g_legacyLayout) Show(g_background, maps);
    DrawMapSlots(maps,materials);
    SampleStashCursor(maps,materials,visible(gemLayer),visible(sharedContainer));
	Show(g_mapsLegend, maps);
	Show(g_mapsPageLegend, maps);
	Show(g_bossingBackground, g_view == View::Bossing);
	ShowButton(g_sharedOff, ours);  // the stock Shared tab, lit under ours, drawn unlit: one tab looks selected
	ShowButton(g_padTabs, ours);   // the pad layout's Maps and Bossing tabs, ours lit
	if ((g_legacyLayout || g_layoutReplay) && ours) {
		ShowButton(g_grid, !g_pending);
	}
	if (ours) {
		Show(g_navigation, false);  // the page stays ours
		ShowButton(g_cube, true);  // enabled too: off a RotW tab the stash disables it, and its grid and Transmute with it
		Show(g_cubeWithdraw, false);  // the RotW tabs' Withdraw, not ours
	} else if (g_legacyLayout) {
		ShowButton(g_cube, false);
	}
	for (int t = 0; t < aff::Tiers; ++t) {
		ShowButton(g_tiers[t].button, maps && g_tier != t);
		ShowButton(g_tiers[t].on, maps && g_tier == t);
		if (!g_legacyLayout) continue;
		for (int i = 0; i < aff::PageWidth; ++i) {
			if (aff::BaseCode(t, i) == 0) {
				continue;
			}
			BaseWidgets& b = g_bases[t][i];
			const bool shown = g_legacyLayout && maps && g_tier == t;
			Show(b.box, shown);
			ShowButton(b.button, shown);
			Show(b.frame, shown && g_base[t] == i);
		}
	}
	if (maps && map_grid::view.open && PadInUse()) {
		KeepPadFocus();  // after every button of this frame is shown or hidden
	}
}

void OnGameLeft(const D2RL::PluginContext*, const D2RL::Lifecycle::GameplayEvent*, void*) noexcept {
	g_inGame.store(false);  // the notice is not drawn on the menu
}

void OnPlayerReady(const D2RL::PluginContext*, const D2RL::Lifecycle::GameplayEvent*, void*) noexcept {
	g_inGame.store(true);
	g_reset.store(true);  // the UI thread starts the new game on the stock tabs
}

template <class Service>
auto Query(const Service*& service, bool (*has)(const Service*, uint32_t), uint32_t required) noexcept -> bool {
	if (g_context->QueryService(&service) != D2RL::ServiceQueryResult::Success || !has(service, required)) {
		service = nullptr;
	}
	return service != nullptr;
}

}  // namespace

void CancelBaseStep() noexcept { g_basePress = {}; }

auto OwnView() noexcept -> bool { return g_stashOpen && g_view != View::None; }

uint64_t StockView() noexcept {
	return g_stashOpen && g_view == View::None && !g_pending && !g_wantShared && !g_act && !g_request ? g_viewRevision : 0;
}

uint64_t OrdinaryView(bool shared, uint32_t page) noexcept {
	if (!g_select || BankIndex.state != sigscan::State::Ok || !g_stashOpen || g_view != View::None || g_pending || g_wantShared ||
	    g_act || g_request || (shared && (page != g_page || !pd2rx_shared::accepts(page, pd2rx_shared::maxNativePages)))) return 0;
	void* panel = reinterpret_cast<void* (*)(const char*) noexcept>(FetchPanel.address)(Panel);
	const auto find = reinterpret_cast<void* (*)(void*, const char*) noexcept>(FindChild.address);
	if (!panel || !find(panel, "BankTabs") || reinterpret_cast<ReadTab>(BankIndex.address)(panel) != (shared ? 1 : 0)) return 0;
	return g_viewRevision;
}

// The queued sound callback runs during root widget update, before AfterGameUi.
void PresentMapMove() noexcept {
    const int tier=map_slots::activeTier.load();
    if(tier<0 || !map_slots::completedAt.load() || !g_stashOpen || g_pending || !g_hasWidgetState) return;
    static Named material{"advancedstash_materialsCells"};
    D2RL::Widgets::State state{};
    const bool materials=tier==map_slots::materialsView;
    auto& layer=materials?material:g_background;
    if(Find(layer) && g_widgets->getWidgetState(g_context,Find(layer),&state)==Result::Success &&
       state.visible && (materials || tier==g_tier)) DrawMapSlots(!materials,materials,true);
}

void Install(const D2RL::PluginContext* context, char* report, size_t size) noexcept {
	g_context = context;
	sigscan::Entry* bank[] = {&BankIndex, &ForgetTab};
	sigscan::Resolve(bank, std::size(bank), context->exeBase, nullptr, 0);
	if (ForgetTab.state != sigscan::State::Ok) {
		plog::Info("stash tabs: signature %s %s: after Recreate Game the stash opens on the last game's tab", ForgetTab.name,
		           sigscan::StateText(ForgetTab.state));
	}
	sigscan::Resolve(Sigs, std::size(Sigs), context->exeBase, nullptr, 0);
	g_select = true;
	for (const sigscan::Entry* e : Sigs) {
		if (e->state != sigscan::State::Ok) {
			g_select = false;
			plog::Info("stash tabs: signature %s %s", e->name, sigscan::StateText(e->state));
		}
	}
	sigscan::Resolve(GlowSigs, std::size(GlowSigs), context->exeBase, nullptr, 0);
	g_glowOk = FetchPanel.state == sigscan::State::Ok && FindChild.state == sigscan::State::Ok;
	for (const sigscan::Entry* e : GlowSigs) {
		if (e->state != sigscan::State::Ok) {
			g_glowOk = false;
			plog::Info("stash tabs: signature %s %s: the Maps and Bossing tabs do not glow", e->name, sigscan::StateText(e->state));
		}
	}
	InitNames();
	g_pages = ReadPages(context->pluginConfigPath);
	if (g_pages <= aff::BossingPage) {
		plog::Warn("stash tabs: the stash has %u shared pages (add_shared_tabs below %u): the %s hidden", g_pages, aff::RequiredExtraTabs,
		           g_pages <= aff::MapsPage ? "Maps and Bossing tabs are" : "Bossing tab is");
	}
	const D2RL::LifecycleService* lifecycle = nullptr;
	const D2RL::SharedEventService* events = nullptr;
	if (!(Query(g_widgets, D2RL::HasWidgetServiceField, D2RL::WidgetServiceRequiredSize) &
	      Query(lifecycle, D2RL::HasLifecycleServiceField, D2RL::LifecycleServiceRequiredSize) &
	      Query(events, D2RL::HasSharedEventServiceField, D2RL::SharedEventServiceRequiredSize) &
	      Query(g_overlay, D2RL::HasOverlayServiceField, D2RL::OverlayServiceRequiredSize))) {
		std::snprintf(report, size, "FAILED (a widget, lifecycle, event or overlay service is missing)");
		return;
	}
	g_hasWidgetState = D2RL::HasWidgetServiceField(g_widgets, D2RL::WidgetServiceGetWidgetStateFieldEnd);
	const D2RL::Lifecycle::GameplayEventListener ready {.structSize = D2RL::Lifecycle::GameplayEventListenerSize,
	                                                    .kind = D2RL::Lifecycle::GameplayEventKind::LocalPlayerReady,
	                                                    .callback = OnPlayerReady};
	const D2RL::Lifecycle::GameplayEventListener left {.structSize = D2RL::Lifecycle::GameplayEventListenerSize,
	                                                  .kind = D2RL::Lifecycle::GameplayEventKind::GameLeft,
	                                                  .callback = OnGameLeft};
	D2RL::Lifecycle::ListenerHandle leftHandle = D2RL::Lifecycle::InvalidHandle;
	const D2RL::SharedEvents::UiMessageListener listener {.structSize = D2RL::SharedEvents::UiMessageListenerSize,
	                                                      .callback = OnUiMessage};
	const D2RL::Overlay::CallbackRegistration frame {.structSize = D2RL::Overlay::CallbackRegistrationSize,
	                                                 .phase = D2RL::Overlay::Phase::AfterGameUi,
	                                                 .callback = OnFrame};
	D2RL::Lifecycle::ListenerHandle readyHandle = D2RL::Lifecycle::InvalidHandle;
	D2RL::SharedEvents::ListenerHandle listenerHandle = D2RL::SharedEvents::InvalidHandle;
	D2RL::Overlay::CallbackHandle frameHandle = D2RL::Overlay::InvalidCallbackHandle;
	if (lifecycle->registerGameplayEventListener(context, &ready, &readyHandle) != D2RL::Lifecycle::Result::Success ||
	    lifecycle->registerGameplayEventListener(context, &left, &leftHandle) != D2RL::Lifecycle::Result::Success ||
	    events->registerUiMessageListener(context, &listener, &listenerHandle) != D2RL::SharedEvents::Result::Success ||
	    g_overlay->registerFrameCallback(context, &frame, &frameHandle) != D2RL::Overlay::Result::Success) {
		std::snprintf(report, size, "FAILED (a listener was refused)");
		return;
	}
	namespace in = D2RL::Input;
	const D2RL::InputService*& input = g_input;
	const in::InputListenerRegistration pad {.structSize = in::InputListenerRegistrationSize, .stage = in::InputStage::First,
	                                         .devices = static_cast<uint32_t>(in::InputDeviceMask::Controller),
	                                         .events = static_cast<uint32_t>(in::InputEventMask::ControllerButton), .callback = OnPadInput};
	in::ListenerHandle padHandle {};
	const bool padded = Query(input, D2RL::HasInputServiceField, D2RL::InputServiceRegisterInputListenerFieldEnd) &&
	                    input->registerInputListener(context, &pad, &padHandle) == in::Result::Success;
	std::snprintf(report, size, "Maps and Bossing stash tabs in HD and Legacy; Shared tab select %s; stash shown by %s; pad buttons %s",
	              g_select ? "by signature" : "off (signature not found: the tabs work from the Shared tab only)",
	              g_hasWidgetState ? "getWidgetState" : "panel messages", padded ? "by input listener" : "off (no input listener)");
}

auto Console(const char* args, char* reply, size_t size) noexcept -> bool {
	int32_t what = 0;
	const char* const words[] = {"personal", "materials", "maps", "bossing"};
	for (int32_t i = 0; i < 4; ++i) {
		what = std::strcmp(args, words[i]) == 0 ? i + 1 : what;
	}
	if (std::strcmp(args, "count") == 0) what = CountRequest;
	char* end = nullptr;
	const long page = what == 0 ? std::strtol(args, &end, 10) : 0;
	if (what == 0 && page >= 1 && page <= static_cast<long>(pd2rx_shared::maxNativePages) && end != args && *end == '\0') {
		what = 100 + static_cast<int32_t>(page);
	}
	if (what == 0 || g_widgets == nullptr || !g_select) {
		std::snprintf(reply, size, "usage: core-ui stash personal|materials|maps|bossing|count|<native shared page 1-%u>%s", pd2rx_shared::maxNativePages,
		              g_select ? "" : " (off: stash tab signatures not found)");
		return false;
	}
	if (stash_console::PauseRefuses(what, g_pauseUp)) {
		plog::Info("stash tabs: console %s refused: the pause menu is up", args);
		std::snprintf(reply, size, "%s", stash_console::PauseReply);
		return false;
	}
	g_request = what;
	if (what == CountRequest) {
		std::snprintf(reply, size, "core-ui stash: counting, see the log lines 'stash count'");
		return true;
	}
	std::snprintf(reply, size, "core-ui stash: opening %s, see the log line 'stash tabs: console opened'", args);
	return true;
}

// The Compendium DLL's hover contract (common/map_tab_view.h). UI thread.
bool MapHover(RXMapHover* out) noexcept {
	return map_tab_view::hover(map_grid::view, g_stashOpen ? g_tier : -1, out);
}

auto HasPage(uint32_t page) noexcept -> bool {
	return page < g_pages;
}

void Counters(char* out, size_t size) noexcept {
	std::snprintf(out, size, "stash tabs: view %u, tier %d, %u clicks", static_cast<uint32_t>(g_view), g_tier + 1,
	              g_clicks.load());
}

}  // namespace stash_tabs

namespace {

parts::PartReg g_tabsPart(90, "tabs", false, stash_tabs::Install);  // a second tab row with the Maps tab (tiers, bases, the cube) and the Bossing tab (#1553)
parts::CountersReg g_tabsCounters(60, stash_tabs::Counters);

}  // namespace

extern "C" __declspec(dllexport) bool __cdecl RXCoreMapHover(RXMapHover* out) noexcept { return stash_tabs::MapHover(out); }
