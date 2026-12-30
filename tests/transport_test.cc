#include "../drivers/vkbridge/transport.h"
#include <cassert>
#include <cstdio>
#include <sys/wait.h>
#include <time.h>

static uint64_t stamp(){
    timespec t{};clock_gettime(CLOCK_MONOTONIC,&t);
    return t.tv_sec*1000000000ull+t.tv_nsec;
}

int main(){
    // Real cross-process memfd, socket fallback, and descriptor ownership.
    int region=sharedPages("vk-transport-test",wireBytes);
    assert(region>=0);
    int s[2];assert(!socketpair(AF_UNIX,SOCK_SEQPACKET|SOCK_CLOEXEC,0,s));
    auto*b=(uint8_t*)mmap(nullptr,wireBytes,PROT_READ|PROT_WRITE,MAP_SHARED,region,0);
    assert(b!=MAP_FAILED);
    auto& x=exchangeAt(b);
    // Check the fast path without relying on scheduler timing.
    Packet p{protocol,128,22,44};
    Files f;
    assert(x.request.send(s[0],p,f)&&x.request.state==Mailbox::Posted);
    assert(x.request.receive(s[1],p,f)&&p.transfer==44);
    assert(x.response.send(s[1],{protocol-1,0,0,0},f));
    assert(!x.response.receive(s[0],p,f));
    constexpr unsigned n=100000;
    auto pid=fork();
    assert(pid>=0);
    if(!pid){
        close(s[0]);close(region);
        for(unsigned i=1;i<=n;i++){
            assert(x.request.receive(s[1],p,f));
            assert(p.bytes==24 && p.result==i && *(uint32_t*)b==i && p.transfer==i+1);
            assert(f.count==(i%367==0));
            if(f.count){
                struct stat st{};
                assert(!fstat(f.fds[0],&st) && st.st_size==wireBytes);
                assert(fcntl(f.fds[0],F_GETFD)&FD_CLOEXEC);
            }
            if(i%5009==0)usleep(200);
            *(uint32_t*)b=~i;
            assert(x.response.send(s[1],{protocol,8,i+1,i+3},f));
            f.release();
        }
        close(s[1]);_exit(0);
    }
    close(s[1]);
    auto begin=stamp();
    for(unsigned i=1;i<=n;i++){
        if(i%367==0)assert(f.put(region));
        if(i%1013==0)usleep(80);
        *(uint32_t*)b=i;
        assert(x.request.send(s[0],{protocol,24,i,i+1},f));
        f.count=0;
        assert(x.response.receive(s[0],p,f));
        assert(p.result==i+1 && p.transfer==i+3 && *(uint32_t*)b==~i);
        assert(f.count==(i%367==0));f.release();
    }
    auto end=stamp();
    assert(!x.response.receive(s[0],p,f));
    int status;
    assert(waitpid(pid,&status,0)==pid && WIFEXITED(status) && WEXITSTATUS(status)==0);
    munmap(b,wireBytes);close(region);close(s[0]);
    printf("Vulkan IPC OK: %u round trips, %u fd pairs, idle and disconnect, %.2f us/round trip\n",
           n,n/367,(end-begin)/(1000.*n));
}
