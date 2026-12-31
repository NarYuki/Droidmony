// Foreground display-timing helper. Only numeric CPU run time, run-queue
// latency and scheduling counts for threads of the running Pixel package.
// Usage: workload [--long] MAIN_PID TID ... > sample (1.6 or 8 seconds)
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
#include <time.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

using Ns=unsigned long long;
static constexpr unsigned limit=20, capacity=2000;
static constexpr Ns period=4000000ull;
struct Task { int file; Ns run,wait,count; };
struct Delta { unsigned runUs,waitUs,runs; };
struct Record { Ns time; Delta delta[limit]; };
static Record history[capacity];
static Ns clockNs(){
    timespec ts;
    clock_gettime(CLOCK_MONOTONIC,&ts);
    return (Ns)ts.tv_sec*1000000000+ts.tv_nsec;
}
static int number(const char* arg){
    char* end;
    long x=strtol(arg,&end,10);
    return x>0&&x<=(1<<22)&&!*end?(int)x:0;
}
int main(int argc,char** argv){
    unsigned samples=400;
    if(argc>1&&!strcmp(argv[1],"--long")){
        samples=capacity;
        --argc;++argv;
    }
    if(argc<3||argc>2+int(limit)||!number(argv[1]))return 2;
    unsigned n=argc-2;
    char path[72],data[160]{};
    snprintf(path,sizeof path,"/proc/%d",number(argv[1]));
    int dir=open(path,O_RDONLY|O_CLOEXEC|O_DIRECTORY);
    struct stat s;
    if(dir<0||fstat(dir,&s)||s.st_uid<10000)return 3;
    int fd=openat(dir,"cmdline",O_RDONLY|O_CLOEXEC);
    close(dir);
    if(fd<0||read(fd,data,sizeof data-1)<=0||
       strcmp(data,"moe.n4tsu.ash.pixel"))return 3;
    close(fd);
    auto owner=s.st_uid;
    Task task[limit]{};
    for(unsigned i=0;i<n;i++){
        int t=number(argv[i+2]);
        if(!t)return 4;
        snprintf(path,sizeof path,"/proc/%d",t);
        dir=open(path,O_RDONLY|O_CLOEXEC|O_DIRECTORY);
        if(dir<0||fstat(dir,&s)||s.st_uid!=owner)return 5;
        fd=openat(dir,"schedstat",O_RDONLY|O_CLOEXEC);
        close(dir);
        if(fd<0)return 5;
        task[i].file=fd;
    }
    Ns begin=clockNs();
    for(unsigned j=0;j<samples;j++){
        auto& r=history[j];
        r.time=clockNs();
        for(unsigned i=0;i<n;i++){
            auto& t=task[i];
            auto amount=pread(t.file,data,sizeof data-1,0);
            if(amount<=0)return 6;
            data[amount]=0;
            Ns a,b,c;
            if(sscanf(data,"%llu %llu %llu",&a,&b,&c)!=3)return 7;
            if(j)r.delta[i]={unsigned((a-t.run)/1000),unsigned((b-t.wait)/1000),
                               unsigned(c-t.count)};
            t.run=a;t.wait=b;t.count=c;
        }
        auto at=begin+(j+1)*period;
        timespec wake{long(at/1000000000),long(at%1000000000)};
        while(clock_nanosleep(CLOCK_MONOTONIC,TIMER_ABSTIME,&wake,nullptr)==EINTR){}
    }
    for(unsigned i=0;i<n;i++)close(task[i].file);
    for(unsigned i=0;i<samples;i++){
        const auto& r=history[i];
        printf("%llu",r.time);
        for(unsigned i=0;i<n;i++){
            auto d=r.delta[i];
            printf(" %u %u %u",d.runUs,d.waitUs,d.runs);
        }
        putchar('\n');
    }
    return 0;
}
