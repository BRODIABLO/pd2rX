// Ruff Loot Filter at game exit: D2RLoader ends the process without calling D2RLoaderUnloadPlugin, so the DLL must also
// leave cleanly while its worker thread runs (BRODIABLO/Diablo#1932). Loads the built DLL over a stand-in game image, in
// a child process per case. Two more cases give it real files: filter names outside the Windows code page, and files that
// another program holds open. On a game image with another stamp the plugin must ask the loader for nothing.
// loot_exit_check [dll] checks another build.
#include "image_gate.h"
#include "labels.h"

#include <D2RLPlugin/api.h>
#include <D2RLPlugin/chat_commands.h>
#include <winioctl.h>

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace {
using namespace D2RL;
namespace L = RuffLootFilter::Labels;

constexpr DWORD NotReady = 100;
constexpr DWORD CommandFailed = 101;
bool g_ready = false;
bool g_hasChat = false;
int g_asked = 0;                   // services, hooks and listeners the plugin asked for
int g_noCommand = 0;               // log lines about a missing /filter
ChatCommands::Callback g_command = nullptr;
std::string g_said, g_posted, g_saved;
std::vector<std::uint8_t> g_image(0x8000);
std::mutex g_logMutex;
std::string g_log;  // every log line so far
Config::ConfigChangedListener g_onConfig{};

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

void BuildHeader(DWORD stamp) {
    auto* dos = reinterpret_cast<IMAGE_DOS_HEADER*>(g_image.data());
    dos->e_magic = IMAGE_DOS_SIGNATURE;
    dos->e_lfanew = 0x80;
    auto* nt = reinterpret_cast<IMAGE_NT_HEADERS64*>(g_image.data() + 0x80);
    nt->Signature = IMAGE_NT_SIGNATURE;
    nt->FileHeader.NumberOfSections = 1;
    nt->FileHeader.TimeDateStamp = stamp;
    nt->FileHeader.SizeOfOptionalHeader = sizeof(IMAGE_OPTIONAL_HEADER64);
    nt->OptionalHeader.SizeOfImage = static_cast<DWORD>(g_image.size());
    auto* text = IMAGE_FIRST_SECTION(nt);
    text->VirtualAddress = 0x1000;
    text->Misc.VirtualSize = 0x6000;
    text->Characteristics = IMAGE_SCN_MEM_EXECUTE;
}

void BuildCode() {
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
    {
        std::lock_guard lock(g_logMutex);
        g_log += std::string(message) + "\n";
    }
    if (std::strstr(message, "Ready")) g_ready = true;
    if (std::strstr(message, "No /filter chat command")) ++g_noCommand;
}

bool __cdecl SameBytes(const PluginContext*, uint64_t rva, const void* expected, uint32_t size) noexcept {
    return rva + size <= g_image.size() && std::memcmp(g_image.data() + rva, expected, size) == 0;
}

bool __cdecl Hook(const PluginContext*, const InlineHookRegistration*) noexcept {
    ++g_asked;
    return true;
}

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

Config::Result __cdecl Listen(const PluginContext*, const Config::ConfigChangedListener* listener,
                              Config::ListenerHandle* handle) noexcept {
    ++g_asked;
    g_onConfig = *listener;
    *handle = 1;
    return Config::Result::Success;
}

Config::Result __cdecl StopListening(const PluginContext*, Config::ListenerHandle) noexcept { return Config::Result::Success; }

ServiceQueryResult __cdecl Query(const PluginContext*, ServiceId id, uint32_t, const void** out) noexcept {
    ++g_asked;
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

// --- Real files ---

namespace fs = std::filesystem;
constexpr char Rules[] = R"("version":3,"rules":[{"show":{"conditions":{"code":"r01"}}}]})";

struct Files {
    fs::path root = fs::temp_directory_path() / ("loot_exit_check_" + std::to_string(GetCurrentProcessId()));
    fs::path toml = root / "config" / "loot-filter.toml";
    Files() { fs::create_directories(root / "config" / "filter"); }
    ~Files() {
        std::error_code ec;
        fs::remove_all(root, ec);
    }
    fs::path Filter(const wchar_t* name) const { return root / "config" / "filter" / name; }
    static void Write(const fs::path& file, const std::string& text) { std::ofstream(file, std::ios::binary | std::ios::trunc) << text; }
    // The worker may try loot-filter.toml again at any time, and takes a missing or empty one as the defaults. So nobody
    // else can open it during the write, and it gets its new size last: it is never missing, and never empty once it
    // had text.
    void Choose(const std::string& name, const char* more = "") const {
        const std::string text = "[loot-filter]\nselected_filter = \"" + name + "\"\n" + more;
        HANDLE handle = INVALID_HANDLE_VALUE;
        for (int i = 0; i < 100 && handle == INVALID_HANDLE_VALUE; ++i) {  // refused while the worker reads it
            if (i) Sleep(20);
            handle = CreateFileW(toml.c_str(), GENERIC_WRITE, 0, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        }
        DWORD bytes = 0;
        const bool ok = handle != INVALID_HANDLE_VALUE &&
                        WriteFile(handle, text.data(), static_cast<DWORD>(text.size()), &bytes, nullptr) &&
                        bytes == text.size() && SetEndOfFile(handle);
        if (handle != INVALID_HANDLE_VALUE) CloseHandle(handle);
        if (!ok) std::printf("  FAIL could not write loot-filter.toml\n");
    }
};

// Another program that lets nobody else open the file.
struct Held {
    HANDLE handle;
    explicit Held(const fs::path& file)
        : handle(CreateFileW(file.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr)) {
        if (handle == INVALID_HANDLE_VALUE) std::printf("  FAIL could not hold a file\n");
    }
    ~Held() { CloseHandle(handle); }
};

int Logged(const std::string& text) {
    std::lock_guard lock(g_logMutex);
    int count = 0;
    for (auto at = g_log.find(text); at != g_log.npos; at = g_log.find(text, at + 1)) ++count;
    return count;
}

bool Appears(const std::string& text) {
    for (int i = 0; i < 40; ++i, Sleep(100)) {
        if (Logged(text)) return true;
    }
    std::printf("  FAIL not logged: %s\n", text.c_str());
    return false;
}

bool Expect(bool ok, const char* what) {
    if (!ok) std::printf("  FAIL %s\n", what);
    return ok;
}

void Changed(const PluginContext& context) {
    if (g_onConfig.callback) g_onConfig.callback(&context, nullptr, g_onConfig.userData);
}

constexpr char Star[] = "\xE2\x98\x85star.json", Cyrillic[] = "\xD0\xA4\xD0\xB8.json", Chinese[] = "\xE8\xBF\x87.json",
               Accent[] = "caf\xC3\xA9.json";

void WriteNames(const Files& files) {
    files.Write(files.Filter(L"\u2605star.json"), std::string(R"({"name":"Same",)") + Rules);
    files.Write(files.Filter(L"\u0424\u0438.json"), std::string("{") + Rules);
    files.Write(files.Filter(L"\u8FC7.json"), R"({"version":3,"rules":[{"sh)");
    files.Write(files.Filter(L"caf\u00E9.json"), std::string("{") + Rules);
}

// At start with such a name chosen, then each other one while playing.
bool NamesWork(const PluginContext& context, const Files& files) {
    bool ok = Appears(std::string("Loaded ") + Star);
    for (const char* name : {Cyrillic, Accent, "plain.json"}) {
        files.Choose(name);
        Changed(context);
        ok &= Appears(std::string("Loaded ") + name);
    }
    files.Choose(Chinese);
    Changed(context);
    return Appears(std::string(Chinese) + " not loaded: Invalid JSON") && ok;
}

// The names turn up while playing: a settings change must still arrive.
bool LateNamesWork(const PluginContext& context, const Files& files) {
    WriteNames(files);
    files.Choose(Star);
    Changed(context);
    return Appears(std::string("Loaded ") + Star);
}

bool HeldFilesWork(const PluginContext& context, const Files& files) {
    bool ok = Appears("Loaded plain.json: 1 rules");
    const auto plain = files.Filter(L"plain.json");
    {
        files.Write(plain, R"({"version":3,"rules":[{"show":{"conditions":{"code":"r01"}}},{"show":{"conditions":{"code":"r02"}}}]})");
        const Held held(plain);
        Sleep(3500);
        ok &= Expect(Logged("plain.json not loaded") == 1 && Logged("LOOT_RULES_REFUSED") == 1, "one log line for a held filter");
    }
    ok &= Appears("Reloaded plain.json: 2 rules");
    {
        const Held held(files.Filter(L"other.json"));
        files.Choose("other.json", "drop_sounds = false\n");
        Changed(context);
        ok &= Appears("other.json not loaded");
    }
    ok &= Appears("oaded other.json: 1 rules");

    ok &= Typed(context, "status", "Drop Sounds: off", "");
    {
        files.Choose("plain.json", "drop_sounds = true\nlight_beams = false\n");
        const Held held(files.toml);
        Changed(context);
        Sleep(2500);
        ok &= Typed(context, "status", "Drop Sounds: off", "");
        ok &= Expect(Logged("cannot be used") == 0, "a held loot-filter.toml does not mean the defaults");
        ok &= Expect(Logged("loot-filter.toml cannot be read") == 1, "one log line for a held loot-filter.toml");
    }
    Sleep(2000);
    ok &= Typed(context, "status", "Drop Sounds: on", "") && Typed(context, "status", "Light Beams: off", "");
    fs::remove(files.toml);
    Changed(context);
    Sleep(600);
    return Typed(context, "status", "Light Beams: on", "") && ok;  // no file: the defaults
}

// A loot-filter.toml too large for memory makes the read throw. Sparse: it takes no disk space.
bool WriteHugeSettings(const fs::path& file) {
    const HANDLE handle = CreateFileW(file.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (handle == INVALID_HANDLE_VALUE) return false;
    DWORD bytes = 0;
    LARGE_INTEGER size{};
    size.QuadPart = 15LL << 40;
    const bool ok = DeviceIoControl(handle, FSCTL_SET_SPARSE, nullptr, 0, nullptr, 0, &bytes, nullptr) &&
                    SetFilePointerEx(handle, size, nullptr, FILE_BEGIN) && SetEndOfFile(handle);
    CloseHandle(handle);
    return ok;
}

// The settings threw at start: the log does not blame the player's file, and the next try works.
bool FailedStartWorks(const Files& files) {
    bool ok = Expect(Logged("The settings were not applied.") == 1, "the settings did not throw at start");
    ok &= Expect(Logged("switched off in loot-filter.toml") == 0, "Ready says switched off after a failure");
    ok &= Expect(Logged("Ready, but its settings are not applied yet.") == 1, "Ready says the settings are not applied");
    files.Choose("plain.json");
    return Appears("Loaded plain.json: 1 rules") && ok;
}

// The image has every signature and the player's files are there, so only the stamp can keep the plugin off. The service
// queries come before every listener, settings row and /filter; the worker would log the filter it loads.
bool OtherImageStaysOff() {
    std::lock_guard lock(g_logMutex);
    bool ok = Expect(g_asked == 0, "it asked for a service, a hook or a listener");
    ok &= Expect(!g_command, "/filter is registered");
    ok &= Expect(g_log.find("Off: game image") != g_log.npos && g_log.find('\n') == g_log.size() - 1, "one log line, about the image");
    return ok;
}

// The child: load the plugin, let its worker run, then return from main as the game does.
int Child(const std::string& mode, const char* dll) {
    const bool real = mode == "names" || mode == "late-names" || mode == "held" || mode == "throws" || mode == "off" ||
                      mode == "other-image";
    g_hasChat = mode == "chat" || real;
    BuildHeader(image_gate::GameStamp + (mode == "other-image" ? 1 : 0));
    if (mode != "refused") BuildCode();  // without code the signatures miss and the plugin stays off
    static PluginApi api{};
    api.apiSize = PluginApiFullSize;
    api.logInfo = api.logWarn = api.logError = &Log;
    api.checkExpectedBytes = &SameBytes;
    api.installInlineHook = &Hook;
    api.queryService = &Query;
    api.writeConfigValue = &Write;
    api.registerConfigChangedListener = &Listen;
    api.unregisterConfigChangedListener = &StopListening;
    static PluginContext context{};
    context.contextSize = sizeof(context);
    context.abiVersion = D2RL_PLUGIN_ABI_VERSION;
    context.api = &api;
    context.exeBase = reinterpret_cast<uintptr_t>(g_image.data());
    context.pluginId = "loot-filter";
    context.pluginConfigPath = L"loot_exit_check-no-such-file.toml";
    std::unique_ptr<Files> files;
    if (real) {
        files = std::make_unique<Files>();
        files->Write(files->Filter(L"plain.json"), std::string(R"({"name":"Same",)") + Rules);
        files->Write(files->Filter(L"other.json"), std::string("{") + Rules);
        files->Choose(mode == "names" ? Star : "plain.json");
        if (mode == "names") WriteNames(*files);
        if (mode == "off") files->Choose("plain.json", "enabled = false\n");
        if (mode == "throws" && !WriteHugeSettings(files->toml)) return NotReady;
        context.pluginConfigPath = files->toml.c_str();
        context.modDirectory = L"" PD2RX_ROOT "/files";
    }

    const HMODULE module = LoadLibraryA(dll);
    if (!module) return NotReady;
    const auto load = reinterpret_cast<LoadPluginFn>(GetProcAddress(module, "D2RLoaderLoadPlugin"));
    const auto unload = reinterpret_cast<UnloadPluginFn>(GetProcAddress(module, "D2RLoaderUnloadPlugin"));
    if (!load || !unload || !load(&context)) return NotReady;
    if (mode != "other-image" && g_ready == (mode == "refused")) return NotReady;
    if (mode == "refused" && !Logged("Off: a label hook was not installed.")) return NotReady;  // not for its stamp
    Sleep(400);  // past one poll of the worker
    if (mode == "exit" && g_noCommand != 1) return CommandFailed;  // one line, and the rest works
    if (mode == "chat") {
        const bool works = CommandWorks(context);
        unload();
        if (!works || g_command) return CommandFailed;
    }
    if (real) {
        const bool works = mode == "names"    ? NamesWork(context, *files)
                           : mode == "held"   ? HeldFilesWork(context, *files)
                           : mode == "throws" ? FailedStartWorks(*files)
                           : mode == "off"    ? Expect(Logged("Ready, switched off in loot-filter.toml.") == 1, "Ready says switched off")
                           : mode == "other-image" ? OtherImageStaysOff()
                                              : LateNamesWork(context, *files);
        unload();
        if (!works) return CommandFailed;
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
    for (const char* mode : {"exit", "unload", "refused", "chat", "names", "late-names", "held", "throws", "off", "other-image"}) {
        std::printf("%s:\n", mode);
        std::fflush(stdout);
        const DWORD code = Run(mode, dll);
        std::printf("%s %s: exit code 0x%08lX\n", code == 0 ? "PASS" : "FAIL", mode, code);
        if (code != 0) ++failed;
    }
    return failed;
}
