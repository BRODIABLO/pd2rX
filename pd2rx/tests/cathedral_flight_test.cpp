#include "flight.cpp"
#include <cassert>
int main() {
 using R = Widgets::Result;
 using H = Widgets::WidgetHandle;
 static int attempts=0, hides=0;
 static bool visible=true, missing=false, refuseHide=false;
 WidgetService service{};
 service.findPanel=[](const PluginContext*,const char*,H* h) noexcept { *h=1;return R::Success; };
 service.findWidget=[](const PluginContext*,H,const char*,H* h) noexcept {
  if(++attempts==1 || missing)return R::InvalidArgument;
  *h=2;return R::Success;
 };
 service.getWidgetState=[](const PluginContext*,H,Widgets::State* s) noexcept {s->visible=visible;return R::Success;};
 service.setWidgetVisible=[](const PluginContext*,H,bool) noexcept {
  return ++hides==1 || refuseHide ? R::InvalidArgument : R::Success;
 };
 widgets=&service;
 hz=10000000;
 ui(nullptr,nullptr);
 assert(!origin.load());
 ui(nullptr,nullptr);
 assert(origin.load());
 origin.store(ticks()-hz);
 for(int i=0;i<5;++i)ui(nullptr,nullptr);
 assert(hides==2);
 visible=false;ui(nullptr,nullptr);
 visible=true;missing=true;attempts=0;
 for(int i=0;i<500;++i)ui(nullptr,nullptr);
 assert(!origin.load() && attempts>1 && attempts<500);
 visible=false;ui(nullptr,nullptr);
 visible=true;missing=false;ui(nullptr,nullptr);
 assert(origin.load());
 hides=0;
 refuseHide=true;
 origin.store(ticks()-hz);
 for(int i=0;i<500;++i)ui(nullptr,nullptr);
 assert(hides==60);
 visible=false;ui(nullptr,nullptr);
 assert(!origin.load() && !fresh.load());
}
