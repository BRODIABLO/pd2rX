#include "exit.cpp"
#include <cassert>
#include <cstdio>

namespace {
const char* prompt;
const char* localized;
bool shown, hasSprite, dialogOpen=true, promptShown=true, assetReady=true;
bool queueAvailable=true;
int loads{};
Widgets::Rect textBox=ordinaryPrompt;
bool canMove=true;
Threads::Callback nextUpdate{};
}
int main() {
    WidgetService widgets{};
    LocalizationService loc{};
    ThreadService thread{};
    ui=&widgets;
    strings=&loc;
    threads=&thread;
    thread.runOnUiThread=[](const PluginContext*,Threads::Callback callback,void*) noexcept {
        if (!queueAvailable) return Threads::Result::Busy;
        assert(!nextUpdate);
        nextUpdate=callback;
        return Threads::Result::Success;
    };
    widgets.findPanel=[](const PluginContext*,const char* name,Handle* h) noexcept {
        assert(!strcmp(name,"ConfirmationModal")); *h=1; return ok;
    };
    widgets.findWidget=[](const PluginContext*,Handle,const char* name,Handle* h) noexcept {
        *h=!strcmp(name,"Frame") ? 2 : !strcmp(name,"Prompt") ? 3 : !strcmp(name,"QuitIllustration") ? 4 : 0;
        assert(*h);
        return ok;
    };
    widgets.getText=[](const PluginContext*,Handle h,char* text,uint32_t n,uint32_t*) noexcept {
        assert(h==3);
        if (!prompt) return Widgets::Result::Unavailable;
        strcpy_s(text,n,prompt);
        return ok;
    };
    loc.getStringByKey=[](const PluginContext*,const char* key,char* text,uint32_t n,uint32_t*) noexcept {
        assert(!strcmp(key,"d2r:QuitGameConfirmation"));
        if (!localized) return Localization::Result::NotFound;
        strcpy_s(text,n,localized);
        return Localization::Result::Success;
    };
    widgets.getWidgetState=[](const PluginContext*,Handle h,Widgets::State* st) noexcept {
        st->visible=h==4 ? shown : h==3 ? promptShown : dialogOpen;
        return ok;
    };
    widgets.getWidgetRect=[](const PluginContext*,Handle h,Widgets::Rect* box) noexcept {
        if (h==3) { *box=textBox; return ok; }
        assert(h==4); *box=hasSprite ? artBox : Widgets::Rect{}; return ok;
    };
    widgets.setWidgetRect=[](const PluginContext*,Handle h,const Widgets::Rect* box) noexcept {
        assert(h==3);
        if (!canMove) return Widgets::Result::Unavailable;
        textBox=*box;
        return ok;
    };
    widgets.setImageSprite=[](const PluginContext*,Handle h,const char* name,const Widgets::Rect* box) noexcept {
        assert(h==4 && box->width==504 && box->height==176);
        if (*name) {
            assert(!strcmp(name,"ProjectMenu/QuitDemon"));
            if (!assetReady) return Widgets::Result::Unavailable;
            ++loads;
        }
        hasSprite=*name!=0;
        return ok;
    };
    widgets.setWidgetVisible=[](const PluginContext*,Handle h,bool show) noexcept {
        assert(h==4 && (!show || hasSprite)); shown=show; return ok;
    };
    auto update=[](bool expect){
        schedule(nullptr,nullptr,nullptr);
        schedule(nullptr,nullptr,nullptr);
        assert(nextUpdate);
        nextUpdate(nullptr,nullptr);
        nextUpdate=nullptr;
        assert(shown==expect && hasSprite==expect);
        assert(sameBounds(textBox,expect ? quitPrompt : ordinaryPrompt));
    };
    queueAvailable=false; schedule(nullptr,nullptr,nullptr);
    assert(!pending.load() && !nextUpdate);
    queueAvailable=true;
    localized="Voulez-vous quitter le jeu ?";
    prompt="Discard settings?"; update(false);
    prompt=localized; update(true); update(true); assert(loads==1);
    prompt="Confirm deletion?"; update(false);
    prompt=localized; update(true);
    dialogOpen=false; update(false);
    dialogOpen=true; prompt="Apply or discard?"; update(false);
    prompt=localized; update(true);
    promptShown=false; update(false);
    promptShown=true; assetReady=false; update(false);
    assetReady=true; canMove=false; update(false);
    canMove=true; update(true);
    prompt=nullptr; update(false);
    prompt="Quit?"; localized=nullptr; update(false);
    prompt=localized="@QuitGameConfirmation"; update(false);
    prompt=localized="d2r:QuitGameConfirmation"; update(false);
    prompt=localized="QuitGameConfirmation"; update(false);
    prompt=localized=""; update(false);
    puts("PASS UI queue, localized exit, settings, deletion, hide/reopen, unavailable content and unresolved keys");
}
