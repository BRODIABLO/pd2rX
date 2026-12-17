#include <D2RLPlugin/api.h>
#include <atomic>
#include <cstring>
using namespace D2RL;

namespace {
constexpr PluginInfo info{
    .infoSize=PluginInfoSize, .abiVersion=D2RL_PLUGIN_ABI_VERSION,
    .id="ruffneckk-pd2rx-exit-art", .name="pd2rX Exit Art",
    .version="0.2.0", .author="RuffnecKk",
    .description="Show the exit illustration only for the localized quit prompt.",
    .flags=PluginFlags::Client | PluginFlags::ModScopedOnly
};
const WidgetService* ui{};
const LocalizationService* strings{};
const ThreadService* threads{};
std::atomic_bool pending{};
using Handle=Widgets::WidgetHandle;
constexpr auto ok=Widgets::Result::Success;
constexpr Widgets::Rect artBox{370,142,504,176};
constexpr Widgets::Rect ordinaryPrompt{78,85,1076,170};
constexpr Widgets::Rect quitPrompt{84,19,1076,119};

Handle child(const PluginContext* ctx, Handle parent, const char* name) noexcept {
    Handle h{};
    return parent && ui->findWidget(ctx,parent,name,&h)==ok ? h : Widgets::InvalidHandle;
}

bool visible(const PluginContext* ctx, Handle handle) noexcept {
    Widgets::State state{};
    return handle && ui->getWidgetState(ctx,handle,&state)==ok && state.visible;
}

bool matches(const PluginContext* ctx, Handle prompt) noexcept {
    if (!visible(ctx,prompt)) return false;
    char actual[1024]{}, expected[1024]{};
    uint32_t bytes{};
    constexpr auto key="d2r:QuitGameConfirmation";
    return ui->getText(ctx,prompt,actual,sizeof actual,&bytes)==ok &&
        strings->getStringByKey(ctx,key,expected,sizeof expected,&bytes)==Localization::Result::Success &&
        expected[0] && expected[0]!='@' && std::strcmp(expected,key)!=0 &&
        std::strcmp(expected,"QuitGameConfirmation")!=0 && std::strcmp(actual,expected)==0;
}

bool sameBounds(const Widgets::Rect& a, const Widgets::Rect& b) noexcept {
    return a.x==b.x && a.y==b.y && a.width==b.width && a.height==b.height;
}

void refresh(const PluginContext* ctx, void*) noexcept {
    pending.store(false);
    Handle modal{};
    if (ui->findPanel(ctx,"ConfirmationModal",&modal)!=ok) return;
    const Handle frame=child(ctx,modal,"Frame");
    const Handle image=child(ctx,frame,"QuitIllustration");
    if (!image) return;
    const Handle prompt=child(ctx,frame,"Prompt");
    // Never set prompt text, actions, labels or focus. The layout starts with no sprite,
    // so a missing companion cannot expose quit artwork on an unrelated dialog.
    Widgets::Rect textBox{};
    const bool measured=prompt && ui->getWidgetRect(ctx,prompt,&textBox)==ok;
    bool compact=measured && sameBounds(textBox,quitPrompt);
    if (measured && visible(ctx,modal) && visible(ctx,frame) && matches(ctx,prompt)) {
        // Only reposition our own default layout. Leave other modal replacements alone.
        if (sameBounds(textBox,ordinaryPrompt)) compact=ui->setWidgetRect(ctx,prompt,&quitPrompt)==ok;
        Widgets::Rect box{};
        if (compact && visible(ctx,image) && ui->getWidgetRect(ctx,image,&box)==ok &&
            sameBounds(box,artBox)) return;
        if (compact && ui->setImageSprite(ctx,image,"ProjectMenu/QuitDemon",&artBox)==ok &&
            ui->setWidgetVisible(ctx,image,true)==ok) return;
    }
    // Re-read the live modal instead of reusing a previous operation's result.
    // On lookup failure also try to hide it, even if state could not be read.
    Widgets::State state{};
    if (ui->getWidgetState(ctx,image,&state)!=ok || state.visible) {
        ui->setWidgetVisible(ctx,image,false);
        ui->setImageSprite(ctx,image,"",&artBox);
    }
    if (compact) ui->setWidgetRect(ctx,prompt,&ordinaryPrompt);
}

void schedule(const PluginContext* ctx, const Overlay::Frame*, void*) noexcept {
    // Overlay v1 is AfterGameUi only. Queue at most one later root-widget update.
    if (!pending.exchange(true) &&
        threads->runOnUiThread(ctx,refresh,nullptr)!=Threads::Result::Success) pending.store(false);
}
}

D2RL_PLUGIN_EXPORT auto D2RLoaderGetPluginInfo() noexcept -> const PluginInfo* { return &info; }

D2RL_PLUGIN_EXPORT bool D2RLoaderLoadPlugin(const PluginContext* ctx) noexcept {
    const OverlayService* overlay{};
    pending.store(false);
    if (!ctx || ctx->QueryService(&ui)!=ServiceQueryResult::Success ||
        !HasWidgetServiceField(ui,WidgetServiceSetWidgetRectFieldEnd) || !ui->getText || !ui->setWidgetRect ||
        !ui->getWidgetState || !ui->getWidgetRect || !ui->findPanel || !ui->findWidget ||
        !ui->setWidgetVisible || !ui->setImageSprite ||
        ctx->QueryService(&strings)!=ServiceQueryResult::Success ||
        !HasLocalizationServiceField(strings,LocalizationServiceRequiredSize) || !strings->getStringByKey ||
        ctx->QueryService(&threads)!=ServiceQueryResult::Success ||
        !HasThreadServiceField(threads,ThreadServiceRequiredSize) || !threads->runOnUiThread ||
        ctx->QueryService(&overlay)!=ServiceQueryResult::Success ||
        !HasOverlayServiceField(overlay,OverlayServiceRequiredSize) || !overlay->registerFrameCallback) {
        LogWarn(ctx,"Exit art off: required UI, localization, thread or overlay service missing");
        return false;
    }
    const Overlay::CallbackRegistration cb{.structSize=Overlay::CallbackRegistrationSize,
        .phase=Overlay::Phase::AfterGameUi,.callback=schedule};
    Overlay::CallbackHandle hook{};
    if (overlay->registerFrameCallback(ctx,&cb,&hook)!=Overlay::Result::Success) {
        LogWarn(ctx,"Exit art off: overlay registration failed");
        return false;
    }
    LogInfo(ctx,"Exit art enabled for the localized quit prompt");
    return true;
}

D2RL_PLUGIN_EXPORT void D2RLoaderUnloadPlugin() noexcept {}
