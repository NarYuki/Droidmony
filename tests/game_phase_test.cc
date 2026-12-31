#include "../runtime/game_phase.h"
#include <atomic>
#include <cassert>
#include <cerrno>
#include <cstdio>
#include <linux/futex.h>
#include <sys/syscall.h>
#include <thread>
#include <unistd.h>

using namespace msh_game;

static void parcel(){
  unsigned char b[72]={0,1};
  constexpr char name[]="ohos.appexecfwk.AppScheduler";
  b[8]=sizeof(name)-1;
  for(unsigned i=0;i<sizeof(name);++i)b[12+2*i]=name[i];
  auto match=[&](unsigned code=0,unsigned flags=1,unsigned uid=5523,
                 unsigned size=72,unsigned objects=0){
    return AppPhase::lifecycle(code,flags,uid,size,objects,b);
  };
  assert(match() && match(1));
  assert(!match(2) && !match(1,0) && !match(1,1,5524));
  assert(!match(1,1,5523,71) && !match(0,1,5523,73));
  assert(!match(0,1,5523,72,8));
  assert(!AppPhase::lifecycle(1,1,5523,72,0,nullptr));
  for(unsigned i=8;i<70;++i){
    b[i]^=1;
    assert(!match());
    b[i]^=1;
  }
}

static void transitions(){
  AppPhase app{};
  auto reject=[](unsigned*,unsigned,unsigned long){assert(false);};
  assert(!app.transition(1,8,true) && !app.current());
  app.transition(0,8,false);
  app.transition(0,8,true);
  assert(!app.current());
  app.transition(1,8,false);
  app.transition(1,9,true);
  app.transition(1,8,true);
  assert(!app.current());
  assert(!app.transition(1,8,false));
  assert(!app.transition(1,8,true) && app.current()==1);
  assert(!app.transition(1,8,true) && app.current()==1);
  assert(app.wait(0,interval,reject)==1 && app.wait(1,0,reject)==1);
  assert(app.wait(1,interval+1,reject)==1 && app.wait(0x100000001ul,10,reject)==1);
  assert(app.transition(2,8,true) && app.current()==2);
  app.transition(1,8,false);
  app.transition(1,8,true);
  assert(app.wait(1,interval,reject)==3);
  assert(app.wait(3,interval,[&](unsigned *w,unsigned v,unsigned long ns){
    assert(w==&app.word && v==3 && ns==interval);
    assert(app.transition(1,8,false));
  })==4);
  assert(app.wait(4,interval,reject)==4);
  app.word=0x7fffffff;
  assert(app.transition(1,8,false) && app.current()==0);
}

static void pacing(){
  FrameGate gate{};
  unsigned long time=5000000000ul,delay=0;
  int response=0;
  unsigned calls=0;
  auto tick=[&](){
    gate.pace([&]{return time;},[&](unsigned last,unsigned long ns){
      assert(last==gate.phase);
      delay=ns;
      ++calls;
      time+=ns;
      return response;
    });
  };
  tick();
  assert(!delay && !gate.phase && calls==1);
  response=1;
  tick();
  assert(!delay && gate.phase==1);
  time+=settle-1;
  tick();
  assert(!delay);
  time+=10000000;
  tick();
  assert(delay==interval-10000000);
  time+=interval+1;
  tick();
  assert(!delay);
  time-=1000; // clock went backwards
  tick();
  assert(!delay);
  response=2; // the wait received a wake
  tick();
  assert(!gate.phase);
  tick();
  assert(!delay);
  response=3;tick();
  response=5;tick();
  assert(gate.entered==time && gate.phase==5);
  response=-1;tick();
  assert(!gate.phase && !delay);
}

// Exercise both sides of the kernel value check. The foreground may arrive
// after the userspace check but before FUTEX_WAIT has actually parked.
static void wake_all(){
  AppPhase app{};
  app.transition(1,9,false);
  app.transition(1,9,true);
  std::atomic<unsigned> ready{0};
  auto wait=[&]{
    auto r=app.wait(1,interval,[&](unsigned *word,unsigned expected,unsigned long ns){
      timespec timeout{0,(long)ns};
      ++ready;
      long v=syscall(SYS_futex,word,FUTEX_WAIT,expected,&timeout,0,0);
      assert(!v || (v<0 && errno==EAGAIN));
    });
    assert(r==2);
  };
  std::thread first(wait),second(wait);
  while(ready!=2)std::this_thread::yield();
  assert(app.transition(1,9,false));
  assert(syscall(SYS_futex,&app.word,FUTEX_WAKE,0x7fffffff,0,0,0)>=0);
  first.join();second.join();
}

int main(){
  parcel();
  transitions();
  pacing();
  wake_all();
  puts("Game phase, queue pacing and foreground wake passed");
}
