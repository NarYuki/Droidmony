#include "../native/latch_window.h"
#include <cassert>
#include <cstdio>

int main(){
    LatchWindow w;
    const u64 sec=w.second,ms=sec/1000;
    assert(!w.sample(sec).fps && !w.add(1,0));
    for(u64 i=0;i<=480;i++){
        const u64 t=sec+i*sec/120;
        assert(w.add(1,t));
        assert(!w.add(1,t) && !w.add(1,t-1));
    }
    auto s=w.sample(5*sec);
    assert(s.fps==120 && s.recent==12 && s.gapMs==8);
    s=w.sample(5*sec+200*ms);
    assert(s.fps==96 && !s.recent && s.gapMs==200);
    assert(w.add(1,5*sec+250*ms));
    s=w.sample(5*sec+250*ms);
    assert(s.fps==91 && s.recent==1 && s.gapMs==250);
    s=w.sample(7*sec);
    assert(!s.fps && !s.recent && s.gapMs==1000);
    assert(w.add(2,8*sec) && !w.add(1,9*sec));
    s=w.sample(8*sec+ms);
    assert(s.fps==1 && s.recent==1 && s.gapMs==1);
    w.reset(3);
    assert(!w.add(2,10*sec) && !w.sample(10*sec).gapMs);
    puts("Latch window: duplicate, delayed, stalled and old-session callbacks OK");
}
