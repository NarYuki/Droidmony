// SPDX-License-Identifier: AGPL-3.0-only
#include "../../../native/desktop_geometry.h"
#include "../../../native/rotation.h"
#include <cassert>
int main(){
  DesktopMode mode{3840,2160,60,160};
  assert(mode.valid()&&desktopCanPrepare(mode,0,0,-1,-1));
  assert(!desktopCanPrepare(mode,0,0,3,-1)); // connected guest before first frame
  assert(!desktopCanPrepare(mode,1,0,-1,-1)); // running guest
  assert(!desktopCanPrepare(mode,0,2,-1,-1)); // retained layers
  assert(!desktopCanPrepare(mode,0,0,-1,3));
  assert((mode.pack()>>48)==3840&&((mode.pack()>>32)&65535)==2160&&((mode.pack()>>16)&65535)==60);
  assert((DesktopMode{7680,4320,60,160}.pack())==0);
  Viewport v;v.fit(mode.w,mode.h,3840,2160,0);assert(v.scale==1.0&&v.top==0&&v.left==0);
  auto r=v.place({0,0,3840,2160});assert(r.r==3840&&r.b==2160);
  v.fit(mode.w,mode.h,2672,1200,0);assert(v.scale<1&&v.left>0); // phone fallback doesn't change source
}
