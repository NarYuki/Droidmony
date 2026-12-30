// Print an Android CLOCK_MONOTONIC marker in SurfaceFlinger's time base.
// /proc/uptime uses boot time and includes time spent suspended.
#include <stdio.h>
#include <time.h>
int main(){
    timespec now{};
    if(clock_gettime(CLOCK_MONOTONIC,&now))return 1;
    printf("%lld\n",(long long)now.tv_sec*1000000000ll+now.tv_nsec);
    return 0;
}
