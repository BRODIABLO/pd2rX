#include <D2RLPlugin/api.h>
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <atomic>
#include <cstring>
#include <cstdio>
#include "config.h"
extern "C" IMAGE_DOS_HEADER __ImageBase;
using namespace D2RL;
namespace {
constexpr PluginInfo info{
 .infoSize=PluginInfoSize, .abiVersion=D2RL_PLUGIN_ABI_VERSION,
 .id="cathedral-flight", .name="Cathedral Flight", .version="0.2.0",
 .author="RuffnecKk", .description="Shows ravens over the marked cathedral creation scene.",
 .flags=PluginFlags::Client
};
const WidgetService* widgets{};
const ThreadService* threads{};
const OverlayService* overlay{};
Overlay::CallbackHandle handle{};
std::atomic<bool> pending{false};
std::atomic<long long> fresh{}, origin{};
long long hz{};
long long ticks() noexcept {
 LARGE_INTEGER t{};
 QueryPerformanceCounter(&t);
 return t.QuadPart;
}
struct Run { uint16_t x,y,w; uint8_t h,a; };
static_assert(sizeof(Run)==8);
struct Track {
 const unsigned char* data{};
 unsigned count{};
 unsigned word(unsigned i) const noexcept {
  unsigned value;
  std::memcpy(&value,data+4*i,4);
  return value;
 }
 Run at(unsigned i) const noexcept {
  Run r;
  std::memcpy(&r,data+8+4*count+8*i,8);
  return r;
 }
 bool read(unsigned id,unsigned n) noexcept {
  HMODULE mod=reinterpret_cast<HMODULE>(&__ImageBase);
  auto res=FindResourceA(mod,MAKEINTRESOURCEA(id),MAKEINTRESOURCEA(10));
  if(!res)return false;
  auto bytes=SizeofResource(mod,res);
  auto ref=LoadResource(mod,res);
  if(!ref || bytes<8+4*n)return false;
  data=static_cast<const unsigned char*>(LockResource(ref));
  count=n;
  if(!data || word(0)!=n || word(1)!=0 || 8+4*n+8ull*word(n+1)!=bytes)return false;
  for(unsigned i=1;i<=n;++i)if(word(i+1)-word(i)>300 || word(i+1)<word(i))return false;
  for(unsigned i=0;i<word(n+1);++i) {
   Run r=at(i);
   if(!r.a || !r.w || !r.h || r.x+r.w>1920 || r.y+r.h>1200)return false;
  }
  return true;
 }
 // Tracks are 3840 by 2160 pixels. The creation layout is centred and scales with the client height.
 bool draw(const PluginContext* ctx,const Overlay::Frame* f,uint64_t sample,unsigned& submitted) const noexcept {
  unsigned i=1+unsigned(sample%count);
  const float s=f->screenHeight/2160.f, ox=f->screenWidth/2-1920.f*s;
  Overlay::FilledRectangleRequest req{};
  req.structSize=sizeof(req);
  req.canvas=f->canvas;
  for(unsigned j=word(i),end=word(i+1);j<end;++j) {
   auto r=at(j);
   req.rect={ox+r.x*s,r.y*s,ox+(r.x+r.w)*s,(r.y+r.h)*s};
   req.color={4.f/255,6.f/255,10.f/255,r.a/255.f};
   if(overlay->drawFilledRectangle(ctx,&req)!=Overlay::Result::Success)return false;
   ++submitted;
  }
  return true;
 }
};
Track flock,luna;
int state(const PluginContext* ctx, Widgets::WidgetHandle& h, Widgets::WidgetHandle parent, const char* name) noexcept {
 if (!h) {
  auto r=parent? widgets->findWidget(ctx,parent,name,&h):widgets->findPanel(ctx,name,&h);
  if(r!=Widgets::Result::Success) return -int(r);
 }
 Widgets::State s{};
 auto r=widgets->getWidgetState(ctx,h,&s);
 return r==Widgets::Result::Success? int(s.visible)+2*int(s.enabled): -100-int(r);
}

std::atomic<unsigned> delay{};
void ui(const PluginContext* ctx,void*) noexcept {
 static Widgets::WidgetHandle panel{},gate{},first{};
 // Retry transient widget creation and stale handles only during this visit.
 static constexpr unsigned maxAttempts=60;
 static unsigned lookups{},dismissals{},entries{};
 static bool cleared=false;
 const auto t=ticks();
 int p=state(ctx,panel,0,"CharacterCreatePanel");
 if(p>0 && (p&1)) {
  if(!origin.load() && lookups<maxAttempts) {
   ++lookups;
   if(state(ctx,gate,panel,"MC5Reveal")>=0 && state(ctx,first,panel,"MC5_0_0")>=0) {
    delay.store(entries ? warmDelay : coldDelay);
    ++entries;
    origin.store(t);
    LogInfoF(ctx,"ENTRY qpc=%lld attempts=%u",t,lookups);
   } else {
    gate=first=0;
   }
  }
  if(origin.load() && !cleared && dismissals<maxAttempts && t-origin.load()>hz/2) {
   ++dismissals;
   if(gate || state(ctx,gate,panel,"MC5Reveal")>=0)
    cleared=widgets->setWidgetVisible(ctx,gate,false)==Widgets::Result::Success;
   if(!cleared)gate=0;
  }
  if(origin.load())fresh.store(t);
 } else {
  if(p<0)panel=0;
  gate=first=0;
  lookups=dismissals=0;
  cleared=false;
  fresh.store(0);
  origin.store(0);
 }
 pending.store(false);
}
void render(const PluginContext* ctx,const Overlay::Frame* f,void*) noexcept {
 const auto t=ticks();
 const auto stamp=fresh.exchange(0);
 const auto start=origin.load();
 if(!pending.exchange(true)) {
  if(threads->runOnUiThread(ctx,ui,nullptr)!=Threads::Result::Success) {
   pending.store(false);
   return;
  }
 }
 if(!f || f->structSize<sizeof(*f) || !f->canvas || !(f->screenWidth>0) || !(f->screenHeight>0) ||
    !stamp || !start || stamp<start || t<stamp || t-stamp>hz/40 || origin.load()!=start)return;
 const uint64_t raw=uint64_t(t-start)*120/hz;
 const uint64_t sample=raw>delay.load()?raw-delay.load():0;
 unsigned submitted{};
 if(flock.draw(ctx,f,sample,submitted))luna.draw(ctx,f,sample,submitted);

}
}
D2RL_PLUGIN_EXPORT auto D2RLoaderGetPluginInfo() noexcept -> const PluginInfo* { return &info; }
D2RL_PLUGIN_EXPORT auto D2RLoaderLoadPlugin(const PluginContext* ctx) noexcept -> bool {
 if(!ctx || ctx->QueryService(&overlay)!=ServiceQueryResult::Success ||
    ctx->QueryService(&threads)!=ServiceQueryResult::Success ||
    ctx->QueryService(&widgets)!=ServiceQueryResult::Success ||
    !HasOverlayServiceField(overlay,OverlayServiceRequiredSize) ||
    !HasThreadServiceField(threads,ThreadServiceRequiredSize) ||
    !HasWidgetServiceField(widgets,WidgetServiceGetWidgetStateFieldEnd) ||
    !overlay->registerFrameCallback || !overlay->drawFilledRectangle || !threads->runOnUiThread ||
    !widgets->setWidgetVisible || !widgets->findPanel || !widgets->findWidget || !widgets->getWidgetState) return false;
 LARGE_INTEGER freq{};
 if(!QueryPerformanceFrequency(&freq) || !flock.read(2101,2400) || !luna.read(2102,1440))return false;
 hz=freq.QuadPart;
 Overlay::CallbackRegistration reg{sizeof(reg),0,Overlay::Phase::AfterGameUi,0,render,nullptr};
 auto r=overlay->registerFrameCallback(ctx,&reg,&handle);
 LogInfoF(ctx,"FLIGHT frequency=%lld registration=%u",hz,unsigned(r));
 return r==Overlay::Result::Success;
}
D2RL_PLUGIN_EXPORT void D2RLoaderUnloadPlugin() noexcept {}
