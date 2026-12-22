// Potions in state 54 (BRODIABLO/Diablo#1409): the item use listener allows a belt or backpack potion on both sides and
// nothing else, a loader without the listener turns the use rule off with a reason, and a tint that cannot install does
// not turn the use rule off.
#include "../core-rules/skill/potion_state54.cpp"

#include <Windows.h>

#include <cstdlib>
#include <string>

using Source = II::ItemUseSource;

static_assert(UsePasses(Source::Belt, true) && UsePasses(Source::Inventory, true));
static_assert(!UsePasses(Source::Belt, false) && !UsePasses(Source::Inventory, false) && !UsePasses(Source::Cursor, true));

static_assert(!TintBlocked(false, true, 1));     // alive and uninterruptable: the potion is usable, no red box
static_assert(!TintBlocked(false, false, 0));
static_assert(TintBlocked(false, true, 0));      // uninterruptable with no life: red, as in PD2
static_assert(TintBlocked(false, true, -256));
static_assert(TintBlocked(true, false, 1 << 8));  // a pending item stays red
static_assert(TintBlocked(true, true, 1 << 8));

// The draw redirects need D2R's code; this executable has none of it, so the tint must stop before it gets here.
int g_redirects = 0;
auto RedirectCall(const D2RL::PluginContext*, const char*, uint32_t, uint64_t, uint64_t*) noexcept -> bool {
	++g_redirects;
	return false;
}

namespace {

constexpr D2RL::UnitHandle Potion = 7, Scroll = 8;

int g_failures = 0;
std::string g_log;
D2RL::ItemService g_itemService {};
D2RL::ItemInteractionService g_interactions {};
II::ItemUseListener g_use {};
II::ItemChangeListener g_used {};
auto g_typeResult = D2RL::Items::Result::Success;

void Check(bool ok, const char* what) {
	std::printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
	g_failures += ok ? 0 : 1;
}

void Log(const D2RL::PluginContext*, const char* line) noexcept {
	g_log += line;
	g_log += '\n';
}

auto Logged(const char* text) -> bool { return g_log.find(text) != std::string::npos; }

auto Query(const D2RL::PluginContext*, D2RL::ServiceId id, uint32_t, const void** service) noexcept -> D2RL::ServiceQueryResult {
	*service = id == D2RL::ServiceId::Item ? static_cast<const void*>(&g_itemService) : &g_interactions;
	return D2RL::ServiceQueryResult::Success;
}

const D2RL::PluginApi Api {.apiSize = D2RL::PluginApiSize, .logInfo = Log, .logWarn = Log, .logError = Log, .queryService = Query};
// The image is this executable: none of the draw signatures are in it.
const D2RL::PluginContext Context {
    .contextSize = D2RL::PluginContextSize, .api = &Api, .exeBase = reinterpret_cast<uint64_t>(GetModuleHandleW(nullptr))};

auto Use(II::ItemSide side, Source source, D2RL::UnitHandle item) -> II::ItemDecision {
	II::ItemUseEvent event {.structSize = II::ItemUseEventSize, .side = side, .source = source, .item = item, .uninterruptable = 1};
	std::memcpy(&event.code, item == Potion ? "hp1 " : "tsc ", 4);
	g_use.callback(&Context, &event, g_use.userData);
	return event.decision;
}

void Used(D2RL::UnitHandle item) {
	II::ItemChangeEvent event {.structSize = II::ItemChangeEventSize, .side = II::ItemSide::Host, .kind = II::ItemChangeKind::Used, .item = item};
	std::memcpy(&event.code, "hp1 ", 4);
	g_used.callback(&Context, &event, g_used.userData);
}

}  // namespace

int main() {
	std::setvbuf(stdout, nullptr, _IONBF, 0);  // a crash keeps the lines before it
	g_itemService.serviceSize = sizeof(g_itemService);
	g_itemService.serviceVersion = D2RL::ItemService::AbiVersion;
	g_interactions.serviceVersion = D2RL::ItemInteractionService::AbiVersion;
	g_itemService.isItemOfType = [](const D2RL::PluginContext*, D2RL::UnitHandle item, D2RL::Inventory::ItemTypeFourCC type, bool* result) noexcept {
		*result = item == Potion && std::memcmp(type.value, "poti", 4) == 0;
		return g_typeResult;
	};
	g_interactions.registerItemUseListener = [](const D2RL::PluginContext*, const II::ItemUseListener* listener, II::ListenerHandle* handle) noexcept {
		g_use = *listener;
		*handle = 1;
		return II::Result::Success;
	};
	g_interactions.registerItemChangeListener = [](const D2RL::PluginContext*, const II::ItemChangeListener* listener, II::ListenerHandle* handle) noexcept {
		g_used = *listener;
		*handle = 2;
		return II::Result::Success;
	};
	plog::Init(&Context, "core-rules");

	char report[512] = "";
	g_interactions.serviceSize = D2RL::ItemInteractionServiceItemUseFieldEnd - 8;  // a loader without the item use listener
	Check(InstallPotionState54(&Context, report, sizeof(report)) == 0 && g_use.callback == nullptr, "without the listener both parts are off");
	Check(std::strstr(report, "potions FAILED (no item use service), belt and equipment tint FAILED (potion use is off)") != nullptr, "the report says why");

	report[0] = '\0';
	g_interactions.serviceSize = D2RL::ItemInteractionServiceSize;
	Check(InstallPotionState54(&Context, report, sizeof(report)) == 1, "the use rule stays on when the tint cannot install");
	Check(std::strstr(report, "potions on, belt and equipment tint FAILED (") != nullptr && g_redirects == 0, "the report names the missing tint, no draw is patched");
	Check(g_use.structSize == II::ItemUseListenerSize && g_use.flags == 0 && g_use.reserved == 0, "the use listener is well formed");
	Check(g_used.kindMask == 1U << 10 && g_used.sideMask == 1, "the outcome listener hears only the host's completed uses");

	g_log.clear();
	for (const auto side : {II::ItemSide::Client, II::ItemSide::Host}) {
		Check(Use(side, Source::Belt, Potion) == II::ItemDecision::Allow, "a belt potion is allowed");
		Check(Use(side, Source::Inventory, Potion) == II::ItemDecision::Allow, "a backpack potion is allowed");
		Check(Use(side, Source::Belt, Scroll) == II::ItemDecision::Native, "a belt scroll keeps the block");
		Check(Use(side, Source::Inventory, Scroll) == II::ItemDecision::Native, "a backpack scroll keeps the block");
		Check(Use(side, Source::Cursor, Potion) == II::ItemDecision::Native, "a potion on the cursor keeps the block");
	}
	g_typeResult = D2RL::Items::Result::NotFound;
	Check(Use(II::ItemSide::Host, Source::Belt, Potion) == II::ItemDecision::Native, "an item whose type cannot be read keeps the block");
	g_typeResult = D2RL::Items::Result::Success;
	Check(Logged("first belt use allowed in state 54 (client): item hp1 , potion 1, read 0, state 54 1"), "the log has the client's answer");
	Check(Logged("first inventory use allowed in state 54 (host)"), "the log has the host's answer");

	Used(Scroll);
	Check(!Logged("took effect"), "another item's use is not the outcome");
	Used(Potion);
	Check(Logged("first inventory potion used in state 54 took effect (host): item hp1"), "the log has the outcome");

	g_log.clear();
	Use(II::ItemSide::Client, Source::Inventory, Potion);
	Use(II::ItemSide::Host, Source::Inventory, Potion);
	Used(Potion);
	Check(g_log.empty(), "a repeated use logs nothing");

	std::printf("%s\n", g_failures == 0 ? "potion_state54_check: ok" : "potion_state54_check: FAILED");
	return g_failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
