// Exercise the same lifetime as the VDI, without any guest or screen.
#include "../drivers/display/fence_copies.h"
#include <assert.h>
#include <stdio.h>
#include <sys/eventfd.h>
#include <sys/resource.h>
using msh_gpu::FenceCopies;
int main(){
    rlimit limit{};
    assert(!getrlimit(RLIMIT_NOFILE,&limit));
    if(limit.rlim_cur>256){limit.rlim_cur=256;assert(!setrlimit(RLIMIT_NOFILE,&limit));}
    int source=eventfd(0,EFD_CLOEXEC);
    assert(source>=0);
    if(!FenceCopies::supported(source)){
        printf("No F_DUPFD_QUERY, synchronous display required on this kernel\n");
        close(source);
        return 0;
    }
    FenceCopies ring[16];
    int original[16];
    for(int& fd:original)fd=-1;
    for(unsigned i=0;i<100000;i++){
        unsigned n=i%16;
        FenceCopies& list=ring[n];
        if(original[n]>=0){list.retire(original[n]);close(original[n]);}
        int master=original[n]=eventfd(0,EFD_CLOEXEC);
        assert(master>=0);
        int first=list.issue(master),second=list.issue(master);
        assert(first>=0&&second!=first&&second>=0);
        int parcel=dup(first);
        assert(parcel>=0);
        if(i%7==0){
            close(first);
            assert(dup2(source,first)==first);
            list.retire(master);
            assert(fcntl(first,F_GETFD)>=0&&fcntl(second,F_GETFD)<0&&errno==EBADF);
            close(first);
        }
        assert(fcntl(parcel,F_GETFD)>=0);
        close(parcel);
    }
    for(unsigned n=0;n<16;n++){ring[n].retire(original[n]);close(original[n]);}
    int low=dup(source);
    assert(low>=0);close(low);
    for(int i=0;i<80;i++)assert(ring[0].issue(source)>=0);
    assert(ring[0].issue(source)<0);
    ring[0].retire(source);
    assert(dup(source)==low);
    close(low);
    close(source);
    puts("100000 frames under 256 fds, recycled numbers, live parcel copies and capacity OK");
    return 0;
}
