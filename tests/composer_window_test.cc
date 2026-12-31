// Linux host test. Use the real send/answer threads and a synthetic display.
// clang++ -std=c++17 -pthread -DSYSTEM_NEW -Idrivers -Iprotocol tests/composer_window_test.cc
#include "display/pixel_composer.cc"
#include <cassert>

static_assert(D_WIFI==17 && D_GPS==18 && D_FAILED==19 && D_VULKAN==20 && D_PENDING==21,
              "Pixel messages must follow the upstream Wi-Fi and GPS slots");
#include <sys/eventfd.h>
#include <thread>

extern "C" int HiLogPrint(int,int,unsigned,const char*,const char*,...){ return 0; }

static int host;
static BufferHandle target{};

static bool readable(int fd,int timeout=0){
    pollfd p{fd,POLLIN,0};
    int r=poll(&p,1,timeout);
    assert(fd>=0 && r>=0 && !(p.revents&(POLLERR|POLLHUP|POLLNVAL)));
    return r==1 && (p.revents&POLLIN);
}

static void reply(u32 type,u64 seq,int fd=-1){
    DMsg m{};
    m.type=type;
    m.seq=seq;
    assert(d_send(host,m,D_HEAD,&fd,fd>=0?1:0));
}

static int pending(u64 seq){
    DMsg m{};
    assert(readable(host,1500) && d_recv(host,m,nullptr));
    assert(m.type==D_SHOW && m.seq==seq);
    int fd=eventfd(0,EFD_CLOEXEC);
    assert(fd>=0);
    reply(D_PENDING,seq,fd);
    return fd;
}

static std::thread submit(int &fence,int expected=OK){
    int acquire=eventfd(1,EFD_CLOEXEC);
    assert(acquire>=0 && SetDisplayClientBuffer(0,target,acquire)==OK);
    std::thread thread([&fence,expected]{
        int exported=-1;
        assert(Commit(0,exported)==expected);
        if(expected==OK){
            // Only the borrowed VDI descriptor is retired at slot reuse.
            // An independent parcel copy must stay valid.
            fence=dup(exported);
            assert(fence>=0 && !readable(fence));
            close(exported);
        }else assert(exported==-1);
    });
    // Wait for this Commit to take its framebuffer, even when its slot is
    // blocked. A subsequent SetDisplayClientBuffer must not replace it.
    for(;;){
        pthread_mutex_lock(&M);
        bool taken=fbfence<0;
        pthread_mutex_unlock(&M);
        if(taken)return thread;
        std::this_thread::yield();
    }
}

int main(int argc,char**argv){
    alarm(10);
    int pair[2];
    assert(!socketpair(AF_UNIX,SOCK_SEQPACKET,0,pair));
    X.s=pair[0]; host=pair[1];
    target.fd=eventfd(0,EFD_CLOEXEC);
    assert(target.fd>=0);
    target.width=target.height=32; target.stride=128; target.size=4096; target.format=12;
    strict=pipelined=true;
    // Force the asynchronous branch even on hosts without F_DUPFD_QUERY.
    // This test retains and closes its own copies.
    checkedExport=canExport=true;
    pthread_t sender,reader;
    assert(!pthread_create(&sender,nullptr,show,nullptr));
    assert(!pthread_detach(sender));
    assert(!pthread_create(&reader,nullptr,answers,nullptr));

    int release[19]{},copy[19]{};
    for(unsigned i=1;i<=16;i++){
        auto task=submit(copy[i]);
        release[i]=pending(i);
        task.join();
    }
    // The send queue has drained. The timeline has signalled 1, but its
    // D_DONE packet is delayed. An out-of-order callback cannot replace it.
    assert(!eventfd_write(release[1],1) && readable(copy[1]));
    reply(D_DONE,4);
    auto a=submit(copy[17]);
    auto b=submit(copy[18]);
    assert(!readable(host,40));
    reply(D_DONE,1);
    release[17]=pending(17);
    assert(!readable(host,40) && !readable(copy[2]));
    assert(!eventfd_write(release[2],1));
    reply(D_DONE,2);
    release[18]=pending(18);
    a.join();
    b.join();

    // Disconnect or expire while waiting for slot 3. No frame 19 may be
    // submitted, and the compositor may not fabricate a signalled fence.
    int failed=-1;
    auto blocked=submit(failed,FAIL);
    assert(!readable(host,40));
    if(argc>1 && !strcmp(argv[1],"--timeout")){
        blocked.join();
        assert(shutdown(host,SHUT_WR)==0);
    }else{
        reply(D_FAILED,3);
        blocked.join();
    }
    assert(!pthread_join(reader,nullptr));
    assert(present.disconnected() && X.submits==18 && !readable(host));
    assert(Commit(0,failed)==FAIL && failed==-1);
    for(unsigned i=1;i<=18;i++){
        assert(readable(copy[i])==(i<=2));
        close(copy[i]);
        close(release[i]);
    }
    close(target.fd);
    close(host);
    close(X.s);
    puts("Composer window OK: two waiters, reordered release, ticket wrap and disconnect");
}
