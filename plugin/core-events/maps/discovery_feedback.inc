// Included by Core Events. Post on the recipient's UI thread after persistence.
#include "discovery_feedback_text.h"

#include <D2RLPlugin/sounds.h>

namespace discovery_feedback {
namespace chat = D2RL::ChatCommands;
using Context = D2RL::PluginContext;

#include "discovery_feedback_keys.h"

static const Context* owner{};
static const D2RL::LocalizationService* strings{};
static const D2RL::ChatCommandService* chatLines{};
static const D2RL::SoundService* sounds{};

// Null while the sound service is missing. The caller (discovery.inc) passes D2R's own play arguments: only the row counts.
static void (*playSound)(int,void*,int,int,char) noexcept {};

static void playRow(int row,void*,int,int,char) noexcept {
    const D2RL::Sounds::SoundRequest request{.structSize=D2RL::Sounds::SoundRequestSize,
        .kind=D2RL::Sounds::SoundKind::Row,.soundId=static_cast<uint32_t>(row),
        .source=D2RL::InvalidUnitHandle,.volume=1.0f};
    const auto result=sounds->playSound(owner,&request,nullptr);
    static std::atomic<bool> logged{};
    if(result!=D2RL::Sounds::Result::Success && !logged.exchange(true))
        plog::Warn("Grail feedback sound refused result=%u",static_cast<unsigned>(result));
}

static void install(const Context* ctx) noexcept {
    owner = ctx;
    if(ctx->QueryService(&chatLines) != D2RL::ServiceQueryResult::Success ||
       !D2RL::HasChatCommandServiceField(chatLines, D2RL::ChatCommandServicePostLocalLineFieldEnd)) chatLines = nullptr;
    if(ctx->QueryService(&strings) != D2RL::ServiceQueryResult::Success ||
       !D2RL::HasLocalizationServiceField(strings, D2RL::LocalizationServiceRequiredSize) ||
       !strings->getStringByKey) strings = nullptr;
    if(ctx->QueryService(&sounds) == D2RL::ServiceQueryResult::Success &&
       D2RL::HasSoundServiceField(sounds, D2RL::SoundServicePlaySoundFieldEnd)) playSound = playRow;
    plog::Info("Grail feedback ready chat=%d localization=%d sound=%d", int(chatLines != nullptr),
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

static bool showDrop(const Context* ctx) noexcept {
    if(!chatLines) return false;
    try {
        const auto text = dropMessage();
        return chatLines->postLocalLine(ctx, text.c_str()) == chat::Result::Success;
    } catch(...) {
        return false;
    }
}

static bool show(const Context* ctx, unsigned category, unsigned identity) noexcept {
    if(!chatLines) return false;
    try {
        const std::span<const char* const> names = category == 0 ? std::span<const char* const>(uniqueKeys)
            : category == 1 ? std::span<const char* const>(setKeys) : std::span<const char* const>(recipeKeys);
        if(identity >= names.size() || !*names[identity]) return false;
        const auto name = lookup(ctx, (std::string("d2r:") + names[identity]).c_str());
        if(name.empty()) return false;

        // Use the short translated label only. It carries no Chronicle credit.
        const auto text = message(lookup(ctx, "d2r:ChronicleFilterDiscovered"),name);
        return chatLines->postLocalLine(ctx, text.c_str()) == chat::Result::Success;
    } catch(...) {
        return false;
    }
}
}  // namespace discovery_feedback
