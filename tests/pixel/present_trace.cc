// Optional instrumentation for a local test build. Records only numeric
// frame IDs and timestamps, with no coordinates, screen data or file I/O.
// Use the transaction's present fence, not its previous-buffer release fence.
#include <android/log.h>
#include <android/surface_control.h>
#include <android/sync.h>
#include <errno.h>
#include <poll.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <time.h>
#include <unistd.h>

namespace {
struct Record {
    uint64_t session,seq,latch;
    int fd;
};

constexpr unsigned slots=64;
Record pending[slots];
unsigned head,tail;
pthread_mutex_t mutex=PTHREAD_MUTEX_INITIALIZER;
pthread_cond_t changed=PTHREAD_COND_INITIALIZER;
pthread_once_t once=PTHREAD_ONCE_INIT;
bool started;

uint64_t timestamp(int fd){
    if(fd<0)return 0;
    pollfd p{fd,POLLIN,0};
    int status;
    do status=poll(&p,1,100);while(status<0&&errno==EINTR);
    auto* info=(status==1&&(p.revents&POLLIN))?sync_file_info(fd):nullptr;
    close(fd);
    if(!info)return 0;
    uint64_t time=0;
    if(info->status==1){
        auto* list=sync_get_fence_info(info);
        for(uint32_t i=0;i<info->num_fences;i++)
            if(list[i].timestamp_ns>time)time=list[i].timestamp_ns;
    }
    sync_file_info_free(info);
    return time;
}

void* consume(void*){
    char rows[3200];
    size_t bytes=0;
    // Batch log writes. Never wait for a fence on the compositor callback.
    for(;;){
        Record sample{};
        pthread_mutex_lock(&mutex);
        while(head==tail){
            if(!bytes){pthread_cond_wait(&changed,&mutex);continue;}
            timespec deadline{};
            clock_gettime(CLOCK_REALTIME,&deadline);
            deadline.tv_nsec+=120000000;
            if(deadline.tv_nsec>=1000000000){deadline.tv_nsec-=1000000000;deadline.tv_sec++;}
            if(pthread_cond_timedwait(&changed,&mutex,&deadline))break;
        }
        bool idle=head==tail;
        if(!idle)sample=pending[tail++%slots];
        pthread_mutex_unlock(&mutex);
        if(!idle){
            auto time=timestamp(sample.fd);
            auto ll=[](uint64_t x){return static_cast<unsigned long long>(x);};
            int wrote=snprintf(rows+bytes,sizeof(rows)-bytes,"%llu,%llu,%llu,%llu ",
                ll(sample.session),ll(sample.seq),ll(sample.latch),ll(time));
            if(wrote>0&&size_t(wrote)<sizeof(rows)-bytes)bytes+=wrote;
        }
        if(bytes&&(idle||bytes>sizeof(rows)-96)){
            __android_log_write(ANDROID_LOG_INFO,"PixelPresent",rows);
            bytes=0;
        }
    }
}
void launch(){
    pthread_t thread;
    if(!pthread_create(&thread,nullptr,consume,nullptr)){
        pthread_detach(thread);
        started=true;
    }
}
}

extern "C" void pixel_present_trace(void* opaque,uint64_t epoch,uint64_t seq){
    pthread_once(&once,launch);
    if(!started)return;
    auto* stats=static_cast<ASurfaceTransactionStats*>(opaque);
    int fd=ASurfaceTransactionStats_getPresentFenceFd(stats);
    auto latch=ASurfaceTransactionStats_getLatchTime(stats);
    pthread_mutex_lock(&mutex);
    if(head-tail<slots){
        pending[head++%slots]={epoch,seq,latch>0?uint64_t(latch):0,fd};
        pthread_cond_signal(&changed);
    }else if(fd>=0)close(fd); // a missing sequence invalidates this measurement
    pthread_mutex_unlock(&mutex);
}
