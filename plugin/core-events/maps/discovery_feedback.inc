// Included by Core Events. Post on the recipient's UI thread after persistence.
#include "discovery_feedback_text.h"

namespace discovery_feedback {
namespace chat = D2RL::ChatCommands;
using Context = D2RL::PluginContext;
using PostLine = chat::Result (__cdecl*)(const Context*, const char*) noexcept;
using PlaySound = void (*)(int, void*, int, int, char) noexcept;

#include "discovery_feedback_keys.h"

static const D2RL::LocalizationService* strings{};
static PostLine postLine{};
static PlaySound playSound{};

static void install(const Context* ctx) noexcept {
    const D2RL::ChatCommandService* service{};
    // Loader 1.4.1 appends postLocalLine to ABI 1. The Core pin's SDK still
    // declares the original prefix, so require the documented appended field.
    constexpr size_t postOffset = offsetof(D2RL::ChatCommandService, reply) + sizeof(chat::ReplyFn);
    static_assert(postOffset == 32);
    if(ctx->QueryService(&service) == D2RL::ServiceQueryResult::Success &&
       D2RL::HasChatCommandServiceField(service, postOffset + sizeof(PostLine))) {
        std::memcpy(&postLine, reinterpret_cast<const std::byte*>(service) + postOffset, sizeof(postLine));
    }
    if(ctx->QueryService(&strings) != D2RL::ServiceQueryResult::Success ||
       !D2RL::HasLocalizationServiceField(strings, D2RL::LocalizationServiceRequiredSize) ||
       !strings->getStringByKey) strings = nullptr;

    // Same signature and UI-thread call convention as Core UI hotkeys.
    uint64_t playRva = 0;
    constexpr auto soundEntry = "40 55 56 57 41 56 41 57 48 8d 6c 24 d1 48 81 ec 00 01 00 00 48 8b 05 ?? ?? ?? ?? 48 33 c4 48 89 45 0f 83 3d";
    if(sigscan::ScanUnique(ctx->exeBase, soundEntry, 0, &playRva) == 1)
        playSound = reinterpret_cast<PlaySound>(ctx->exeBase + playRva);
    plog::Info("Grail feedback ready chat=%d localization=%d sound=%d", int(postLine != nullptr),
               int(strings != nullptr), playSound ? discoverySound : 0);
}

static std::string lookup(const Context* ctx, const char* key) {
    if(!strings) return {};
    char text[chat::MaxReplyBytes + 1]{};
    uint32_t need{};
    if(strings->getStringByKey(ctx, key, text, sizeof(text), &need) != D2RL::Localization::Result::Success)
        return {};
    return text;
}

static bool show(const Context* ctx, unsigned category, unsigned identity) noexcept {
    if(!postLine) return false;
    try {
        const std::span<const char* const> names = category == 0 ? std::span<const char* const>(uniqueKeys)
            : category == 1 ? std::span<const char* const>(setKeys) : std::span<const char* const>(recipeKeys);
        if(identity >= names.size() || !*names[identity]) return false;
        const auto name = lookup(ctx, (std::string("d2r:") + names[identity]).c_str());
        if(name.empty()) return false;

        // Use the short translated label only. It carries no Chronicle credit.
        const auto text = message(lookup(ctx, "d2r:ChronicleFilterDiscovered"),name);
        return postLine(ctx, text.c_str()) == chat::Result::Success;
    } catch(...) {
        return false;
    }
}
}  // namespace discovery_feedback
