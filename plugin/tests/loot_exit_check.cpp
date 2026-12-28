// Ruff Loot Filter at game exit: D2RLoader ends the process without calling D2RLoaderUnloadPlugin, so the DLL must also
// leave cleanly while its worker thread runs (BRODIABLO/Diablo#1932). Loads the built DLL over a stand-in game image, in
// a child process per case. loot_exit_check [dll] checks another build.
#include "labels.h"

#include <D2RLPlugin/api.h>
#include <D2RLPlugin/chat_commands.h>

#include <cstdio>
#include <string>
#include <vector>

namespace {
using namespace D2RL;
namespace L = RuffLootFilter::Labels;

constexpr DWORD NotReady = 100;
constexpr DWORD CommandFailed = 101;
bool g_ready = false;
bool g_hasChat = false;
int g_noCommand = 0;               // log lines about a missing /filter
ChatCommands::Callback g_command = nullptr;
std::string g_said, g_posted, g_saved;
std::vector<std::uint8_t> g_image(0x8000);

// The bytes of a pattern at `at`; a Rip entry's field then points at `target`.
void Put(const sigscan::Entry& e, std::uint32_t at, std::uint32_t target) {
    std::uint8_t bytes[sigscan::MaxPattern];
    bool fixed[sigscan::MaxPattern];
    const int length = sigscan::Parse(e.pattern, bytes, fixed);
    std::memcpy(g_image.data() + at, bytes, static_cast<std::size_t>(length));
    const auto field = static_cast<std::int32_t>(target) - static_cast<std::int32_t>(at) - e.next;
    std::memcpy(g_image.data() + at + e.at, &field, sizeof(field));
}

template <std::size_t N>
void PutBytes(std::uint32_t at, const std::array<std::uint8_t, N>& bytes) {
    std::memcpy(g_image.data() + at, bytes.data(), N);
}

void BuildImage() {
    auto* dos = reinterpret_cast<IMAGE_DOS_HEADER*>(g_image.data());
    dos->e_magic = IMAGE_DOS_SIGNATURE;
    dos->e_lfanew = 0x80;
    auto* nt = reinterpret_cast<IMAGE_NT_HEADERS64*>(g_image.data() + 0x80);
    nt->Signature = IMAGE_NT_SIGNATURE;
    nt->FileHeader.NumberOfSections = 1;
    nt->FileHeader.SizeOfOptionalHeader = sizeof(IMAGE_OPTIONAL_HEADER64);
    nt->OptionalHeader.SizeOfImage = static_cast<DWORD>(g_image.size());
    auto* text = IMAGE_FIRST_SECTION(nt);
    text->VirtualAddress = 0x1000;
    text->Misc.VirtualSize = 0x6000;
    text->Characteristics = IMAGE_SCN_MEM_EXECUTE;
    Put(L::LabelPaint, 0x1000, 0x3000);
    Put(L::PadLabelPaint, 0x1100, 0x3000);
    Put(L::GlyphDraw, 0x1200, 0x3100);
    Put(L::HdMode, 0x1300, 0x3200);
    Put(L::LegacyPosition, 0x1400, 0x3300);
    Put(L::FilledRect, 0x1500, 0x3400);
    PutBytes(0x3000, L::LabelPaintBytes);
    PutBytes(0x3100, L::GlyphDrawBytes);
    PutBytes(0x3400, L::FilledRectBytes);
}

void __cdecl Log(const PluginContext*, const char* message) noexcept {
    std::printf("  %s\n", message);
    if (std::strstr(message, "Ready")) g_ready = true;
    if (std::strstr(message, "No /filter chat command")) ++g_noCommand;
}

bool __cdecl SameBytes(const PluginContext*, uint64_t rva, const void* expected, uint32_t size) noexcept {
    return rva + size <= g_image.size() && std::memcmp(g_image.data() + rva, expected, size) == 0;
}

bool __cdecl Hook(const PluginContext*, const InlineHookRegistration*) noexcept { return true; }

SharedEvents::Result __cdecl AddLabel(const PluginContext*, const SharedEvents::GroundItemLabelListener* listener,
                                      SharedEvents::ListenerHandle* handle) noexcept {
    // core-ui's ground tags listen at 0 and add to the label: after them our own name would erase the sell tag.
    if (listener->priority <= 0) return SharedEvents::Result::InvalidArgument;
    *handle = SharedEvents::ListenerHandle{1};
    return SharedEvents::Result::Success;
}

SharedEvents::Result __cdecl RemoveLabel(const PluginContext*, SharedEvents::ListenerHandle) noexcept {
    return SharedEvents::Result::Success;
}

Input::Result __cdecl AddClick(const PluginContext*, const Input::WorldActionListenerRegistration*,
                              Input::ListenerHandle* handle) noexcept {
    *handle = 1;
    return Input::Result::Success;
}

Input::Result __cdecl RemoveClick(const PluginContext*, Input::ListenerHandle) noexcept { return Input::Result::Success; }

ChatCommands::Result __cdecl AddCommand(const PluginContext*, const char* name, ChatCommands::Callback callback, void*) noexcept {
    if (std::strcmp(name, "filter") == 0) g_command = callback;
    return ChatCommands::Result::Success;
}

ChatCommands::Result __cdecl RemoveCommand(const PluginContext*, const char*) noexcept {
    g_command = nullptr;
    return ChatCommands::Result::Success;
}

ChatCommands::Result __cdecl Reply(const PluginContext*, const char* text) noexcept {
    std::printf("  chat: %s\n", text);
    g_said += std::string(text) + "\n";
    return ChatCommands::Result::Success;
}

ChatCommands::Result __cdecl Post(const PluginContext*, const char* text) noexcept {
    std::printf("  chat, later: %s\n", text);
    g_posted += text;
    return ChatCommands::Result::Success;
}

Threads::Result __cdecl RunNow(const PluginContext* context, Threads::Callback callback, void* user) noexcept {
    callback(context, user);
    return Threads::Result::Success;
}

Config::Result __cdecl Write(const PluginContext*, const char* key, Config::ValueType, const Config::Value* value) noexcept {
    g_saved = std::string(key) + (value->boolean ? "=true" : "=false");
    return Config::Result::Success;
}

ServiceQueryResult __cdecl Query(const PluginContext*, ServiceId id, uint32_t, const void** out) noexcept {
    static SharedEventService events{};
    events.serviceSize = SharedEventServiceSize;
    events.registerGroundItemLabelListener = &AddLabel;
    events.unregisterGroundItemLabelListener = &RemoveLabel;
    static const ItemService items{.serviceSize = sizeof(ItemService), .serviceVersion = ItemService::AbiVersion};
    static const StatService stats{.serviceSize = sizeof(StatService), .serviceVersion = StatService::AbiVersion};
    static InputService input{};
    input.serviceSize = sizeof(input);
    input.registerWorldActionListener = &AddClick;
    input.unregisterListener = &RemoveClick;
    static const UnitService units{};
    static ChatCommandService chat{};
    chat.serviceSize = ChatCommandServiceSize;
    chat.serviceVersion = ChatCommandService::AbiVersion;
    chat.registerCommand = &AddCommand;
    chat.unregisterCommand = &RemoveCommand;
    chat.reply = &Reply;
    chat.postLocalLine = &Post;
    static ThreadService threads{};
    threads.serviceSize = offsetof(ThreadService, runOnUiThread) + sizeof(threads.runOnUiThread);
    threads.serviceVersion = ThreadService::AbiVersion;
    threads.runOnUiThread = &RunNow;
    if (id == SharedEventService::Id) *out = &events;
    else if (id == ItemService::Id) *out = &items;
    else if (id == StatService::Id) *out = &stats;
    else if (id == InputService::Id) *out = &input;
    else if (id == UnitService::Id) *out = &units;
    else if (g_hasChat && id == ChatCommandService::Id) *out = &chat;
    else if (g_hasChat && id == ThreadService::Id) *out = &threads;
    else return ServiceQueryResult::Unavailable;
    return ServiceQueryResult::Success;
}

// Types `/filter <args>`; the answer has to hold `reply`, and the last saved setting has to be `saved`.
bool Typed(const PluginContext& context, const char* args, const char* reply, const char* saved) {
    g_said.clear();
    g_saved.clear();
    g_command(&context, args, nullptr);
    if (g_said.find(reply) != std::string::npos && g_saved == saved) return true;
    std::printf("  FAIL /filter %s: saved '%s'\n", args, g_saved.c_str());
    return false;
}

bool CommandWorks(const PluginContext& context) {
    if (!g_command) {
        std::printf("  FAIL /filter is not registered\n");
        return false;
    }
    bool ok = Typed(context, "off", "Loot filter: off", "loot-filter.enabled=false");
    ok &= Typed(context, "on", "Loot filter: off. No filter is in use", "loot-filter.enabled=true");
    ok &= Typed(context, "", "Loot filter", "loot-filter.enabled=false");
    ok &= Typed(context, "sound off", "Drop Sounds: off", "loot-filter.drop_sounds=false");
    ok &= Typed(context, "status", "Drop Sounds: off", "");
    ok &= Typed(context, "bogus", "Usage: /filter", "");
    ok &= Typed(context, "reload", "Loading", "");
    Sleep(600);  // the worker answers
    if (g_posted.find("cannot be used") == std::string::npos) {
        std::printf("  FAIL /filter reload gave no result\n");
        ok = false;
    }
    return ok;
}

// The child: load the plugin, let its worker run, then return from main as the game does.
int Child(const std::string& mode, const char* dll) {
    g_hasChat = mode == "chat";
    if (mode != "refused") BuildImage();  // without an image the signatures miss and the plugin stays off
    static PluginApi api{};
    api.apiSize = PluginApiFullSize;
    api.logInfo = api.logWarn = api.logError = &Log;
    api.checkExpectedBytes = &SameBytes;
    api.installInlineHook = &Hook;
    api.queryService = &Query;
    api.writeConfigValue = &Write;
    static PluginContext context{};
    context.contextSize = sizeof(context);
    context.abiVersion = D2RL_PLUGIN_ABI_VERSION;
    context.api = &api;
    context.exeBase = reinterpret_cast<uintptr_t>(g_image.data());
    context.pluginId = "loot-filter";
    context.pluginConfigPath = L"loot_exit_check-no-such-file.toml";

    const HMODULE module = LoadLibraryA(dll);
    if (!module) return NotReady;
    const auto load = reinterpret_cast<LoadPluginFn>(GetProcAddress(module, "D2RLoaderLoadPlugin"));
    const auto unload = reinterpret_cast<UnloadPluginFn>(GetProcAddress(module, "D2RLoaderUnloadPlugin"));
    if (!load || !unload || !load(&context) || g_ready == (mode == "refused")) return NotReady;
    Sleep(400);  // past one poll of the worker
    if (mode == "exit" && g_noCommand != 1) return CommandFailed;  // one line, and the rest works
    if (mode == "chat") {
        const bool works = CommandWorks(context);
        unload();
        if (!works || g_command) return CommandFailed;
    }
    if (mode == "unload") unload();
    std::fflush(stdout);
    return 0;
}

DWORD Run(const char* mode, const char* dll) {
    char self[MAX_PATH]{};
    GetModuleFileNameA(nullptr, self, MAX_PATH);
    std::string line = std::string("\"") + self + "\" --child " + mode + " \"" + dll + "\"";
    STARTUPINFOA start{};
    start.cb = sizeof(start);
    PROCESS_INFORMATION child{};
    if (!CreateProcessA(self, line.data(), nullptr, nullptr, TRUE, 0, nullptr, nullptr, &start, &child)) return NotReady;
    DWORD code = WAIT_TIMEOUT;
    if (WaitForSingleObject(child.hProcess, 30000) == WAIT_OBJECT_0) {
        GetExitCodeProcess(child.hProcess, &code);
    } else {
        TerminateProcess(child.hProcess, WAIT_TIMEOUT);
    }
    CloseHandle(child.hThread);
    CloseHandle(child.hProcess);
    return code;
}
}  // namespace

int main(int argc, char** argv) {
    if (argc == 4 && std::string(argv[1]) == "--child") {
        SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
        return Child(argv[2], argv[3]);
    }
    const char* dll = argc == 2 ? argv[1] : LOOT_FILTER_DLL;
    int failed = 0;
    for (const char* mode : {"exit", "unload", "refused", "chat"}) {
        std::printf("%s:\n", mode);
        std::fflush(stdout);
        const DWORD code = Run(mode, dll);
        std::printf("%s %s: exit code 0x%08lX\n", code == 0 ? "PASS" : "FAIL", mode, code);
        if (code != 0) ++failed;
    }
    return failed;
}
