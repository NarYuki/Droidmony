// The fences of drivers/syncsource.h on the phone itself, without HarmonyOS. Needs a GPU of Qualcomm; run by adb shell.
//   $NDKBIN/aarch64-linux-android31-clang++ -static-libstdc++ -Idrivers tests/syncsource.cc -o build/syncsource && adb push build/syncsource /data/local/tmp/ && adb shell /data/local/tmp/syncsource
#include "syncsource.h"
#include <dirent.h>
#include <poll.h>
#include <stdio.h>
static int bad; static void is(const char*w,bool ok){ printf("%s %s\n",ok?"ok  ":"BAD ",w); bad+=!ok; }
static bool over(int fd){ pollfd p={fd,POLLIN,0}; return poll(&p,1,0)==1&&(p.revents&POLLIN); }
static int files(){ int n=0; DIR*d=opendir("/proc/self/fd"); while(readdir(d))n++; closedir(d); return n; }
int main(){ int g=open("/dev/kgsl-3d0",O_RDWR|O_CLOEXEC); is("open",g>=0); struct { uint64_t s; uint32_t id,pad; } t={0,0,0}; printf("     timelines: %s\n",ioctl(g,_IOC(3,9,0x58,16),&t)?strerror(errno):"yes");
  static SyncSource k; is("start",ss_start(k,g)); int before=files();
  int a=ss_fence(k,g,1),b=ss_fence(k,g,1),c=ss_fence(k,g,2),d=ss_fence(k,g,3); is("four files",a>=0&&b>=0&&c>=0&&d>=0&&a!=b); is("all open",!over(a)&&!over(b)&&!over(c)&&!over(d));
  close(a); is("closing a copy does not finish it",!over(b)); ss_done(k,g,1); is("1 is finished",over(b)); is("2 is not",!over(c)); ss_done(k,g,3); is("2 and 3 at once",over(c)&&over(d)); close(b); close(c); close(d); is("no file is left",files()==before);
  int e=ss_fence(k,g,4); close(e); ss_done(k,g,4); is("a copy closed before",files()==before);
  int first=ss_fence(k,g,5); for(uint64_t s=6;s<=300;s++)close(ss_fence(k,g,s)); is("the oldest is let go",over(first)); is("no more than 256",files()<=before+257); close(first); ss_done(k,g,300); is("and all are closed",files()==before);
  bool ok=true; for(uint64_t s=301;s<20301;s++){ int f=ss_fence(k,g,s); ok&=f>=0&&!over(f); ss_done(k,g,s); ok&=over(f); close(f); } is("20000 pictures",ok&&files()==before); return bad!=0; }
