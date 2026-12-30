// Runs out of process, without any guest, Surface or display.
#include "../../drivers/vkbridge/timeline.h"
#include "../../drivers/display/fence_copies.h"
#include <poll.h>
#include <stdio.h>
#include <chrono>
#include <atomic>
#include <thread>
static int64_t us(){
    using namespace std::chrono;
    return duration_cast<microseconds>(steady_clock::now().time_since_epoch()).count();
}
int main(int argc,char**){
    unsigned total=argc>1?48000:600;
    msh_gpu::FenceCopies copies[16];
    int original[16];
    for(int& fd:original)fd=-1;
    setvbuf(stdout,nullptr,_IONBF,0);
    DisplayTimeline t;
    if(!t.init()){puts("timeline not supported");t.closeDevice();return 1;}
    int64_t sum=0,worst=0,signal=0;
    for(unsigned j=1;j<=total;j+=3){
        pollfd fds[3]{};
        for(int k=0;k<3;k++){
            auto a=us();
            fds[k]={t.pending(j+k),POLLIN,0};
            auto d=us()-a;sum+=d;if(d>worst)worst=d;
            if(fds[k].fd<0){printf("missing fd at %d\n",j+k);return 3;}
            unsigned n=(j+k)&15;
            if(total>600){
                if(original[n]>=0){copies[n].retire(original[n]);close(original[n]);}
                int fd=original[n]=fds[k].fd;
                if(!msh_gpu::FenceCopies::supported(fd)){puts("No F_DUPFD_QUERY");return 7;}
                if(copies[n].issue(fd)<0||copies[n].issue(fd)<0)return 8;
            }
            if(poll(fds+k,1,0)){printf("early at %d\n",j+k);return 4;}
        }
        for(int k=0;k<3;k++){
            auto a=us();
            if(!t.signal(j+k)||poll(fds+k,1,500)!=1||fds[k].revents!=POLLIN)return 5;
            signal+=us()-a;
            if(total==600)close(fds[k].fd);
            if(k<2&&poll(fds+k+1,1,0))return 6;
        }
    }
    if(total>600)for(int n=0;n<16;n++){copies[n].retire(original[n]);close(original[n]);}
    printf("%u fences in order. export us avg=%lld worst=%lld, release us avg=%lld\n",
        total,(long long)(sum/total),(long long)worst,(long long)(signal/total));
    t.closeDevice();
    return 0;
}
