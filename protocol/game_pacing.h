// Private to the Pixel ICD and the msh phone runtime. No pointers or guest
// parcel data cross this interface. A runtime without it leaves pacing off.
#pragma once
namespace msh_game {
// prctl(option, last observed phase, requested ns, 0, 0) returns a phase.
// Odd = hidden, even = visible or unknown. Never reuse a stale wait across
// foreground/background transitions, even if both arrive between frames.
constexpr int option=0x4d534701;
constexpr unsigned long interval=200000000; // background target, 5 Hz
constexpr unsigned long settle=300000000;   // let the outgoing animation finish

// One per externally synchronized Vulkan queue. Store actual completion time
// so that time spent doing work (or asleep for another reason) is credited.
struct FrameGate {
  unsigned phase;
  unsigned long entered,last;

  template<class Clock,class Request> void pace(Clock clock,Request request) {
    unsigned long delay=0;
    if(phase&1){
      auto t=clock();
      if(t>=entered && t-entered>=settle && t>=last && t-last<interval)
        delay=interval-(t-last);
    }
    int result=request(phase,delay);
    if(result<=0 || !(result&1)){phase=0;return;}
    last=clock();
    if(phase!=(unsigned)result){phase=(unsigned)result;entered=last;}
  }
};
}
