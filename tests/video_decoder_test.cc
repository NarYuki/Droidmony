// Feed format changes and byte buffers to the real decoder queue, without
// Android libraries. All picture storage and synchronization are in memory.
#include <cassert>
#include <climits>
#include <cstdio>
#include <cstring>
#include <sys/mman.h>
#include <unistd.h>
#include "../protocol/disp.h"

struct iovec { void* p; size_t n; };
struct msghdr { iovec* iov; size_t iovlen; void* control; size_t controllen; };
static ssize_t recvmsg(int,msghdr*,int){ assert(false); return -1; }
static ssize_t sendmsg(int,msghdr*,int){ assert(false); return -1; }
static void put(int,DMsg&,size_t,int){ assert(false); }
static int fakeStat(int fd,u64* st){ assert(fd==9); st[1]=1; return 0; }
#define fstat fakeStat
#define ioctl fakeIoctl
#define LOG(...) ((void)0)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wunused-variable"
#include "../native/video.h"
#pragma GCC diagnostic pop
#undef LOG
#undef ioctl
#undef fstat

struct MF {
    int w,h,stride,slice,fmt;
    bool crop=false;
    int l=0,t=0,r=0,b=0;
};
struct MC {
    MF formats[2];
    int step=0,released=0;
    u8 frames[2][128];
    int sizes[2];
};
static int syncs;
extern "C" int fakeIoctl(int fd,int,...){ assert(fd==9); ++syncs; return 0; }
extern "C" bool AMediaFormat_getInt32(MF* o,const char* key,int* out){
    if(!strcmp(key,"width"))*out=o->w;
    else if(!strcmp(key,"height"))*out=o->h;
    else if(!strcmp(key,"stride"))*out=o->stride;
    else if(!strcmp(key,"slice-height"))*out=o->slice;
    else if(!strcmp(key,"color-format")&&o->fmt)*out=o->fmt;
    else return false;
    return true;
}
extern "C" bool AMediaFormat_getRect(MF* o,const char* key,int* l,int* t,int* r,int* b){
    assert(!strcmp(key,"crop"));
    if(!o->crop)return false;
    *l=o->l;*t=o->t;*r=o->r;*b=o->b;
    return true;
}
extern "C" int AMediaFormat_delete(MF*){ return 0; }
extern "C" MF* AMediaCodec_getOutputFormat(MC* c){ return &c->formats[c->step/2]; }
extern "C" ssize_t AMediaCodec_dequeueOutputBuffer(MC* c,MInfo* info,long){
    if(c->step>=4)return -1;
    int i=c->step++/2;
    if(c->step%2)return -2;
    *info={0,c->sizes[i],100+i,0};
    return i;
}
extern "C" u8* AMediaCodec_getOutputBuffer(MC* c,size_t i,size_t* capacity){
    assert(i<2);
    *capacity=sizeof(c->frames[i]);
    return c->frames[i];
}
extern "C" int AMediaCodec_releaseOutputBuffer(MC* c,size_t i,bool render){
    assert(!render&&i==(size_t)c->released);
    ++c->released;
    return 0;
}
// v_do dispatches several operations. Only V_OUT is used in this test.
extern "C" MC* AMediaCodec_createDecoderByType(const char*){ assert(false); return nullptr; }
extern "C" MF* AMediaFormat_new(){ assert(false); return nullptr; }
extern "C" void AMediaFormat_setString(MF*,const char*,const char*){ assert(false); }
extern "C" void AMediaFormat_setInt32(MF*,const char*,int){ assert(false); }
extern "C" int AMediaCodec_configure(MC*,const MF*,void*,void*,u32){ assert(false); return -1; }
extern "C" int AMediaCodec_start(MC*){ assert(false); return -1; }
static int flushStatus;
extern "C" int AMediaCodec_flush(MC* c){ assert(c); return flushStatus; }
extern "C" ssize_t AMediaCodec_dequeueInputBuffer(MC*,long){ assert(false); return -1; }
extern "C" u8* AMediaCodec_getInputBuffer(MC*,size_t,size_t*){ assert(false); return nullptr; }
extern "C" int AMediaCodec_queueInputBuffer(MC*,size_t,long,size_t,u64,u32){ assert(false); return -1; }

static void playback(int firstSize){
    MC codec{};
    codec.formats[0]={8,8,8,0,21,true,2,2,7,5}; // visible 6x4, UV starts at 64
    codec.formats[1]={4,2,4,0,0};               // no format key
    codec.sizes[0]=firstSize;
    codec.sizes[1]=12;
    memset(codec.frames[0],17,64);
    memset(codec.frames[0]+64,40,32);
    codec.frames[0][64+8+2]=69;
    codec.frames[0][64+8+3]=188;
    memset(codec.frames[1],32,8);
    memset(codec.frames[1]+8,91,4);
    u8 dst[48];memset(dst,0xa5,sizeof dst);
    Video v{};
    v.c=&codec;v.on=true;v.requestedLayout=21;
    v.nmap=1;v.map[0]={1,dst,sizeof dst};
    auto request=[&](int w,int h){
        VMsg msg{};msg.op=V_OUT;msg.w=w;msg.h=h;msg.stride=8;msg.color=25;
        msg.uv=8*h;msg.size=sizeof dst;
        v_do(v,msg,9);
        return msg;
    };

    // Two different formats have already been queued when the guest resizes.
    syncs=0;
    VMsg small=request(4,2);
    assert(small.status==0&&small.ready==2&&small.w==6&&small.h==4);
    assert(v.s.w==4&&v.s.h==2&&codec.released==0&&syncs==0);
    VMsg first=request(6,4);
    assert(first.w==6&&first.h==4&&first.pts==100&&first.ready==1&&codec.released==1);
    if(firstSize==88){
        assert(first.status==VS_PIC&&syncs==2);
        assert(dst[0]==17&&dst[5]==17&&dst[6]==0xa5);
        assert(dst[32]==188&&dst[33]==69&&dst[45]==40&&dst[46]==0xa5);
    }else{
        assert(first.status<0&&syncs==0);
        for(auto b:dst)assert(b==0xa5);
    }
    VMsg second=request(4,2);
    assert(second.w==4&&second.h==2&&second.status==VS_PIC);
    assert(second.pts==101&&!second.ready&&codec.released==2);
    assert(dst[0]==32&&dst[16]==91);
}

int main(){
    Video enc{};
    MC codec{};
    assert(e_flush(enc)==0);
    enc.c=&codec;
    assert(e_flush(enc)<0);
    enc.on=enc.end_in=enc.end_out=true;
    flushStatus=-91;
    assert(e_flush(enc)<0&&enc.err==-91&&enc.end_in&&enc.end_out);
    flushStatus=0;
    assert(!e_flush(enc)&&!enc.err&&!enc.end_in&&!enc.end_out);
    playback(88);   // exact last visible byte in the cropped UV plane
    playback(87);   // insufficient data despite extra capacity in the pool
    playback(129);  // reported data exceeds the actual buffer
    MF missing{8,4,0,0,0};
    assert(v_format(&missing,54).fmt==54);
    MF bad{8,4,0,0,21,true,INT_MIN,0,INT_MAX,3};
    assert(!v_format(&bad,21).w);
    bad.l=0; assert(!v_format(&bad,21).w);
    assert(!v_format(nullptr,21).w);
    puts("Video decoder: cropped UV, format change, resize retry, release and truncation OK");
}
