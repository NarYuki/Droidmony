// Run the real OMX decoder worker with a local peer in place of MediaCodec.
#include <cassert>
#include "../drivers/video/omx.cc"

extern "C" int HiLogPrint(int,int,unsigned,const char*,const char*,...){ return 0; }

static int pictureFd(int bytes){
    int fd=(int)syscall(SYS_memfd_create,"omx-test",MFD_CLOEXEC);
    assert(fd>=0&&!ftruncate(fd,bytes));
    return fd;
}

static VMsg request(int peer,u32 op){
    VMsg msg{};
    assert(recv(peer,&msg,sizeof msg,0)==sizeof msg);
    assert(msg.op==op);
    return msg;
}

static void timeoutRejectsLateReply(){
    int pair[2];
    assert(!socketpair(AF_UNIX,SOCK_SEQPACKET,0,pair));
    Vid v;
    v.fd=pair[0];
    timeval limit{0,30000};
    assert(!setsockopt(v.fd,SOL_SOCKET,SO_RCVTIMEO,&limit,sizeof limit));
    VMsg query{};query.op=V_OUT;
    assert(!v.ask(query));
    auto late=request(pair[1],V_OUT);
    late.status=VS_PIC;
    // A response from the stalled request must not answer the next one.
    send(pair[1],&late,sizeof late,MSG_NOSIGNAL);
    assert(!v.ask(query));
    VMsg flush{};flush.op=V_FLUSH;
    assert(!v.ask(flush));
    v.shut();close(pair[1]);
}

static void outputFormat(int port,int format){
    int pair[2];
    assert(!socketpair(AF_UNIX,SOCK_SEQPACKET,0,pair));
    Comp c{};
    c.v.fd=pair[0];
    c.port[1].color=port;
    int stride=port>=35?1536:768;
    BufferHandle b{pictureFd(stride*1920),720,stride,1280,stride*1920,format};
    VMsg reply{};
    reply.op=V_OUT;reply.status=VS_PIC;
    assert(send(pair[1],&reply,sizeof reply,0)==sizeof reply);
    assert(c.picture(&b,false,false).status==VS_PIC);
    auto msg=request(pair[1],V_OUT);
    assert(msg.color==(u32)format&&msg.stride==stride&&msg.uv==(u64)stride*1280);
    c.v.shut();
    close(b.fd);close(pair[1]);
}

struct State {
    int done[2];
    Hdr* pending=nullptr;
    unsigned changes=0,returned=0;
    static u32 event(Comp*c,void*app,u32 e,u32 a,u32 b,void*){
        auto& s=*(State*)app;
        if(e==evPort){
            assert(a==1&&++s.changes==1);
            // Synchronous re-entry while the worker is outside its mutex.
            assert(c_command(c,cDisable,1,nullptr)==OK);
        }else if(e==evDone){
            assert(a==cDisable&&b==1&&s.returned==1);
            assert(write(s.done[1],"d",1)==1);
        }
        return OK;
    }
    static u32 filled(Comp*c,void*app,Hdr*h){
        auto& s=*(State*)app;
        assert(h==s.pending&&!h->filled);
        s.pending=nullptr;
        ++s.returned;
        return c_free(c,1,h);
    }
};

static Comp* worker(int&peer,void*app,Calls cb,bool encoder=false){
    int pair[2];
    assert(!socketpair(AF_UNIX,SOCK_SEQPACKET,0,pair));
    peer=pair[1];
    auto*c=new Comp{};
    c->k=&kinds[encoder?2:0];c->st=Executing;c->v.fd=pair[0];
    c->app=app;c->cb=cb;
    pthread_condattr_t attr;
    assert(!pthread_condattr_init(&attr));
    assert(!pthread_condattr_setclock(&attr,CLOCK_MONOTONIC));
    assert(!pthread_cond_init(&c->cv,&attr));
    assert(!pthread_condattr_destroy(&attr));
    c->port[1].enabled=1;c->port[1].count=1;c->port[1].color=24;
    return c;
}

static void startWorker(Comp*c){
    assert(!pthread_create(&c->th,nullptr,[](void*p)->void*{
        ((Comp*)p)->work();return nullptr;
    },c));
}

static void transientFormat(){
    Comp c{};
    c.k=&kinds[0];
    c.set_size(1,1280,536);
    c.shape({VS_NONE,0,1,1280,544});
    assert(!c.changing&&c.port[1].h==536&&!c.crop[1]);
    c.shape({VS_NONE,1,1,1280,536});
    assert(!c.changing&&c.crop[1]==536);
    c.shape({VS_NONE,1,0,1280,544});
    assert(c.changing&&c.port[1].h==544&&c.crop[1]==544);
}

static void backpressure(bool busy){
    int peer;
    auto*c=worker(peer,nullptr,{});
    int shm=c->v.shm(4096);
    assert(shm>=0);close(shm);
    c->port[0].enabled=1;
    c->ready=busy?0:3;
    u8 data[16]={};
    Hdr input{},output{};
    input.buf=data; input.alloc=input.filled=sizeof data;
    BufferHandle bh{pictureFd(768*540),640,768,360,768*540,24};
    output.buf=(u8*)&bh;
    assert(c_empty(c,&input)==OK);
    startWorker(c);
    if(busy){
        auto q=request(peer,V_IN);
        q.status=VS_BUSY;q.ready=1;
        assert(send(peer,&q,sizeof q,0)==sizeof q);
    }
    // No polling while the consumer owns all output buffers. The worker
    // must still wake on a returned header without needing another input.
    pollfd fd{peer,POLLIN,0};
    assert(poll(&fd,1,60)==0);
    assert(c_fill(c,&output)==OK);
    assert(poll(&fd,1,1000)==1);
    request(peer,V_OUT);
    assert(OMX_FreeHandle(c)==OK);
    close(bh.fd); close(peer);
}

static void decoder(bool resize,bool announced=false){
    int peer;
    State state{};
    assert(!pipe(state.done));
    BufferHandle image{pictureFd(768*540),640,768,360,768*540,24};
    auto*c=worker(peer,&state,{State::event,nullptr,State::filled});
    c->set_size(1,announced?720:image.width,announced?1280:image.height);
    c->inflight=1;
    assert(c_buf(c,&state.pending,1,nullptr,sizeof image,(u8*)&image)==OK);
    assert(c_fill(c,state.pending)==OK);
    startWorker(c);
    auto msg=request(peer,V_OUT);
    if(resize){
        // The old output is too small. No input or additional wakeup follows.
        msg.w=720;msg.h=1280;msg.status=VS_NONE;msg.ready=1;msg.inflight=0;
        assert(send(peer,&msg,sizeof msg,0)==sizeof msg);
        pollfd fd{state.done[0],POLLIN,0};
        assert(poll(&fd,1,2000)==1&&(fd.revents&POLLIN));
    }
    // For the second case the peer holds the request and never answers.
    // FreeHandle must interrupt the receive before joining the worker.
    assert(OMX_FreeHandle(c)==OK);
    if(resize)assert(state.changes==1&&state.returned==1&&!state.pending);
    free(state.pending);
    close(image.fd);close(peer);close(state.done[0]);close(state.done[1]);
}

struct Commands {
    int peer,notifications[2];
    Hdr* pending=nullptr;
    unsigned returned=0;
    u32 command;
    Comp*c;
    explicit Commands(u32 cmd):command(cmd){
        assert(!pipe(notifications));
        c=worker(peer,this,{event,nullptr,filled},cmd==cState);
    }
    static u32 event(Comp*,void*app,u32 e,u32 a,u32 b,void*){
        auto&s=*(Commands*)app;
        assert(e==evError||(e==evDone&&a==s.command&&b==(a==cState?u32(Pause):1u)));
        assert(write(s.notifications[1],&e,sizeof e)==sizeof e);
        return OK;
    }
    static u32 filled(Comp*c,void*app,Hdr*h){
        auto&s=*(Commands*)app;
        // Returning a buffer can synchronously submit it again. Draining
        // the new submission in the same command would loop indefinitely.
        assert(h==s.pending&&++s.returned==1);
        u32 r=c_fill(c,h);
        if(s.command==cDisable)assert(r!=OK);
        if(r==OK)return OK;
        s.pending=nullptr;
        return c_free(c,1,h);
    }
    void expect(u32 expected){
        pollfd p{notifications[0],POLLIN,0};
        assert(poll(&p,1,1500)==1&&(p.revents&POLLIN));
        u32 e;
        assert(read(p.fd,&e,sizeof e)==sizeof e&&e==expected);
    }
    void finish(){
        assert(OMX_FreeHandle(c)==OK);
        // Includes spurious command-complete callbacks during shutdown.
        pollfd p{notifications[0],POLLIN,0};
        assert(!poll(&p,1,0));
        free(pending);
        close(peer);close(notifications[0]);close(notifications[1]);
    }
};

static void requeueDuringReturn(u32 command){
    Commands s(command);
    assert(c_buf(s.c,&s.pending,1,nullptr,0,nullptr)==OK);
    assert(c_fill(s.c,s.pending)==OK);
    assert(c_command(s.c,command,1,nullptr)==OK);
    startWorker(s.c);
    if(command==cFlush){
        auto q=request(s.peer,V_FLUSH);
        assert(send(s.peer,&q,sizeof q,0)==sizeof q);
    }
    s.expect(evDone);
    s.finish();
    assert(s.returned==1);
}

enum FlushFailure { Disconnect, CodecError, Stop };
static void failedFlush(FlushFailure failure){
    Commands s(cFlush);
    assert(c_command(s.c,cFlush,1,nullptr)==OK);
    startWorker(s.c);
    auto q=request(s.peer,V_FLUSH);
    if(failure==Disconnect)assert(!shutdown(s.peer,SHUT_RDWR));
    if(failure==CodecError){
        q.status=-1;
        assert(send(s.peer,&q,sizeof q,0)==sizeof q);
    }
    if(failure!=Stop)s.expect(evError);
    s.finish();
}

static void commandDuringEncoderSetup(){
    Commands s(cState);
    s.c->set=true;
    s.c->key=true;
    startWorker(s.c);
    auto q=request(s.peer,V_SET);
    // No input buffer or second wakeup follows the key-frame request.
    assert(c_command(s.c,cState,Pause,nullptr)==OK);
    assert(send(s.peer,&q,sizeof q,0)==sizeof q);
    s.expect(evDone);
    s.finish();
}

static void encoderControls(){
    // The Mate X7 asks for constant quality and B pictures before recording.
    Comp c{};
    c.k=&kinds[2];
    c.set_size(0,1920,1080);
    c.port[0].rate=30u<<16;
    u32 setting[]={16,0,28,28};
    assert(c_set(&c,0x6fa00005,setting)==OK&&c.even);
    assert(c_set(&c,0x6fa0000e,setting)==OK);
    assert(c.bitrate>4900000&&c.bitrate<5100000);
    assert(c_set(&c,0x6fa00028,setting)==OK);
    c.k=&kinds[0];
    assert(c_set(&c,0x6fa00028,setting)==BadIndex);
}

int main(){
    transientFormat();
    encoderControls();
    alarm(8);
    backpressure(false);
    backpressure(true);
    decoder(true);
    decoder(true,true);
    decoder(false);
    timeoutRejectsLateReply();
    outputFormat(24,25);
    outputFormat(35,36);
    requeueDuringReturn(cDisable);
    requeueDuringReturn(cFlush);
    failedFlush(Disconnect);
    failedFlush(CodecError);
    failedFlush(Stop);
    commandDuringEncoderSetup();
    alarm(0);
    puts("OMX worker: port change, requeue, flush failures, shutdown, encoder wakeup and output formats OK");
}
