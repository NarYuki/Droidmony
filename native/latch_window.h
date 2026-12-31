// SurfaceControl may batch multiple submissions into one latch. The callback
// timestamp, not the arrival time of a UI timer, defines these windows.
#pragma once
#include "../protocol/disp.h"
struct LatchWindow {
    static constexpr u64 second=1000000000;
    static constexpr u32 slots=256;
    u64 epoch=0,at[slots]={};
    u32 head=0,count=0;

    void reset(u64 session){
        epoch=session; head=count=0;
    }
    bool add(u64 session,u64 stamp){
        if(!stamp||session<epoch)return false;
        if(session>epoch)reset(session);
        if(count&&stamp<=at[(head+slots-1)%slots])return false;
        at[head]=stamp;
        head=(head+1)%slots;
        if(count<slots)++count;
        return true;
    }

    // One second of unique latches, the last 100 ms, and the longest
    // interval without a latch in that second, including ongoing idle time.
    // Before the first observation no part of the interval is inferred.
    struct Sample { u32 fps,recent,gapMs; };
    Sample sample(u64 now) const {
        Sample s{};
        u64 next=now,longest=0;
        const u64 start=now>second?now-second:0;
        for(u32 i=0;i<count;i++){
            const u64 stamp=at[(head+slots-1-i)%slots];
            if(stamp>now)continue;
            const u64 gap=next-(stamp<start?start:stamp);
            if(gap>longest)longest=gap;
            if(stamp<=start)break;
            ++s.fps;
            if(now-stamp<second/10)++s.recent;
            next=stamp;
        }
        s.gapMs=(u32)((longest+500000)/1000000);
        return s;
    }
};
