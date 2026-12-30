// Non-actuating capability test in a phone guest. Uses the platform
// vibrator agent's query only. It never starts or cancels an effect.
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <dlfcn.h>

int main(void){
    void* so=dlopen("/system/lib64/platformsdk/libvibrator_agent.z.so",RTLD_NOW|RTLD_LOCAL);
    if(!so){puts("TouchTest library absent");return 1;}
    int32_t (*query)(const char*,bool*)=dlsym(so,"IsSupportEffect");
    if(!query)return 2;
    const char* effect[]={"haptic.slide","haptic.long_press_light",
                          "haptic.long_press_medium","haptic.clock.timer"};
    unsigned available=0,ok=0;
    for(unsigned i=0;i<4;i++){
        bool yes=false;
        int rc=query(effect[i],&yes);
        if(rc==0)ok|=1<<i;
        if(rc==0&&yes)available|=1<<i;
        printf("TouchTest query=%u result=%d supported=%d\n",i,rc,yes?1:0);
        fflush(stdout);
    }
    return (ok&7)==7&&available==7?0:3;
}
