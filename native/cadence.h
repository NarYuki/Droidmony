// One timestamp per Android refresh. This function is also exercised with
// a simulated clock on the build host. Inputs and outputs are nanoseconds.
#pragma once
namespace msh_display {
using Time = unsigned long long;
struct Schedule { Time target, desired, wait; };
static inline Schedule schedule(Time now,Time beat,Time period,Time last,int hz,bool async,Time displayPeriod=0){
    if(!beat||!period||now>beat+1000000000ull)return {};
    if(async&&hz>0){
        Time ideal=1000000000ull/(unsigned)hz;
        // A pair of callbacks can straddle a missed tick or a mode
        // change. Use Android's actual cadence for the queued display.
        // Before the first mode notification, tolerate clock drift but
        // reject callback intervals that are too long or too short.
        if(displayPeriod>=4000000ull && displayPeriod<=25000000ull)
            period=displayPeriod;
        else if(period>ideal+ideal/64 || period<ideal-ideal/64)
            period=ideal;
    }
    const auto align=[&](Time t){return beat+(t>beat?(t-beat+period-1)/period:0)*period;};
    // Reserve 17/32 of a refresh (4.43 ms at 120 Hz) for the compositor
    // while moving. Keep the longer startup margin after an idle period.
    bool moving=last&&now<last+period;
    Time earliest=now+(async?period*(moving?33:44)/32:period*3/4);
    Time target=align(earliest);
    if(async && moving && last<=now+3*period){
        // Keep adjacent targets a refresh apart even if a late callback
        // changes the observed phase. Track gradual drift within 1/32
        // of a refresh per frame and allow whole skipped refreshes.
        Time next=last+period;
        if(next<earliest)next+=((earliest-next+period-1)/period)*period;
        Time phase=align(next-period/2);
        Time step=period/32;
        target=phase>next+step ? next+step : phase+step<next ? next-step : phase;
        if(target<earliest)target=earliest;
    }else if(target<last+period/2)target+=period*((last+period/2-target)/period+1);
    Time wait=0;
    if(async){
        // Bound the queue without moving a newer frame ahead of an older
        // one. Reset the phase after an incompatible mode change.
        if(target>now+period*4)target=align(earliest);
        Time horizon=now+period*5/2;
        if(target>horizon)wait=target-horizon;
    }else if(target>earliest+period*3)target=earliest;
    return {target,target-period/2,wait};
}

// SurfaceFlinger can only apply the queue policy after it has committed
// the first transaction for that layer. Reserve separate display slots
// during that transition, then let the compositor time each queued frame.
// The caller still limits the lead via Schedule::wait, even in auto mode.
struct DisplayQueue {
    unsigned startup=0;
    bool active=false;
    bool configure(bool next,bool newLayer){
        bool changed=next!=active;
        active=next;
        if(!active)startup=0;
        else if(changed||newLayer)startup=3;
        return changed;
    }
    Time requested(Time desired){
        if(!active)return desired;
        if(!startup)return 0;
        if(desired)--startup;
        return desired;
    }
};
}
