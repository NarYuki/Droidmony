// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
using DesktopBits=__UINT64_TYPE__;
struct DesktopMode {
  int w,h,hz,dpi;
  bool valid() const { return w>=2&&h>=2&&w<=8192&&h<=8192&&DesktopBits(w)*DesktopBits(h)<=16777216&&hz>0&&hz<=1000&&dpi>0&&dpi<=1000; }
  DesktopBits pack() const { return valid()?DesktopBits(w)<<48|DesktopBits(h)<<32|DesktopBits(hz)<<16|DesktopBits(dpi):0; }
};
// Only a new, stopped guest may publish a new display mode. Never advertise a different mode to a running composer.
static inline bool desktopCanPrepare(DesktopMode requested,DesktopBits frames,unsigned currentLayers,int composer,int otherComposer){
  return requested.valid()&&frames==0&&currentLayers==0&&composer<0&&otherComposer<0;
}
