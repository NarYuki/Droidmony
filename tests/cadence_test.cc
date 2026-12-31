#include "../native/cadence.h"
#include <cassert>
#include <cstdio>
using namespace msh_display;
int main(){
    constexpr Time l=8333333,b=10000000000ull;
    assert(!schedule(b,0,l,0,120,true).desired);
    assert(!schedule(b,b,0,0,120,true).desired);
    assert(!schedule(b+1000000001,b,l,0,120,true).desired);
    DisplayQueue q;
    assert(q.requested(b)==b);
    assert(q.configure(true,false));
    assert(!q.configure(true,false));
    assert(!q.requested(0));
    for(unsigned i=0;i<3;i++)assert(q.requested(b+i*l)==b+i*l);
    for(unsigned i=0;i<2048;i++)assert(!q.requested(b+i*l));
    assert(!q.configure(true,true));
    for(unsigned i=0;i<3;i++)assert(q.requested(b+i*l)==b+i*l);
    assert(!q.requested(b+3*l));
    assert(q.configure(false,false));
    for(unsigned i=0;i<100;i++)assert(q.requested(b+i*l)==b+i*l);
    Time previous=0,now=b;
    for(unsigned j=0;j<1200;++j){
        auto beat=b+(now-b)/l*l;
        auto s=schedule(now,beat,j%19?l:l*2,previous,120,true);
        assert(s.target>previous && s.target-s.desired==l/2);
        assert((s.target-b)%l==0 && s.desired>=now+l*17/32-1);
        assert(s.target<=now+s.wait+5*l/2);
        if(j)assert(s.target-previous==l);
        previous=s.target;
        now+=s.wait+l/5;  // the producer runs faster than the display
    }
    auto resume=schedule(now+100*l,now+100*l,l,previous,120,true);
    assert(resume.target>previous&&!resume.wait);
    for(int hz=60;hz<=120;hz+=30){
        auto n=1000000000ull/hz;
        assert(!schedule(b,b,n,0,hz,false).wait);
        auto first=schedule(b,b,n,0,hz,true);
        auto next=schedule(b+n,b+n,n,first.target,hz,true);
        assert(next.desired==first.desired+n);
        // Choose phases just above and below the minimum desired lead.
        // Moving frames keep their slot, the first idle frame needs another.
        auto time=b+n*15/16;
        auto moving=schedule(time,b,n,b+n,hz,true);
        auto idle=schedule(time,b,n,0,hz,true);
        assert(moving.target==b+n*2 && idle.target==b+n*3);
        assert(schedule(b+n*31/32+2,b,n,b+n,hz,true).target==b+3*n);
    }
    // The producer is on time but callbacks can shift around their
    // expected phase. No pair of adjacent targets can share a slot.
    constexpr Time actual=8328100;
    for(unsigned registered=0;registered<2;++registered){
        Time prev=0;
        for(unsigned i=0;i<7200;++i){
            Time tick=b+actual*i;
            Time jitter=i%39==0 ? 3000000 : i%31==0 ? 2100000 : i%2?0:4000;
            Time base=tick-jitter;
            Time gap=i%41==0 ? 10750000 : i%23==0 ? 6400000 : i%13==0 ? 24984300 : actual;
            auto s=schedule(tick+1000000,base,gap,prev,120,true,registered?actual:0);
            assert(s.desired>tick+6000000);
            if(prev){
                auto dt=s.target-prev;
                // Before the callback, invalid gaps select the exact
                // nominal 120 Hz period, 5233 ns longer on this panel.
                auto selected=registered || gap==actual ? actual : l;
                assert(dt>=selected-selected/32 && dt<=selected+selected/32);
            }
            prev=s.target;
        }
    }
    // Hold the app's requested mode at 120 while Android changes the
    // actual display rate. Ignore mode information for the legacy path.
    for(int hz=60;hz<=120;hz+=30){
        auto n=1000000000ull/hz;
        auto s=schedule(b,b,l,0,120,true,n);
        auto t=schedule(b+n,b+n,l,s.target,120,true,n);
        assert(t.target==s.target+n && t.desired==s.desired+n);
        assert(schedule(b,b,l,0,120,false,n).desired==schedule(b,b,l,0,120,false).desired);
    }
    puts("Cadence OK: 15600 queued frames, jitter, missed callbacks, idle and 60/90/120 Hz");
}
