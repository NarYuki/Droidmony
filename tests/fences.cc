// The fences of the display (drivers/link.h) on a computer, with a pretended Mali: MOCK=1 as in tests/gpu/host.sh
//   cc -shared -fPIC -w tests/gpu/mock.c -o build/mock.so -ldl -lpthread; c++ -std=c++20 -w -Idrivers -Iprotocol tests/fences.cc -o build/fences; LD_PRELOAD=build/mock.so build/fences
#include "link.h"
static int state(int f){ pollfd p={f,POLLIN,0}; return poll(&p,1,300); }
#define T(x) do{ bool ok=(x); printf("%s %s\n",ok?"OK  ":"FAIL",#x); bad|=!ok; }while(0)
int main(){ bool bad=false; T(fences()); int a=seq_fd(1),b=seq_fd(2),b2=seq_fd(2); T(a>=0&&b>=0&&b2>=0&&b!=b2); T(state(a)==0); seq_done(1); T(state(a)==1); T(state(b)==0&&state(b2)==0); seq_done(2); T(state(b)==1&&state(b2)==1); T(seq_fd(2)==-1);
  bool all=true; for(u64 f=3;f<5000;f++){ int x[12]; for(int&y:x)y=seq_fd(f); for(int y:x)all&=y>=0; seq_done(f); for(int y:x){ all&=state(y)==1; close(y); } } T(all); // twelve layers a frame, and no file is left behind
  int n=dup(0); T(n<20); int c=seq_fd(6000); seq_done(5999); T(state(c)==0); seq_done(7000); T(state(c)==1); return bad; }
