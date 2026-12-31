// Exercise the same packet exchange as the HarmonyOS video driver.
// Generate colour patches in memory; no camera, user files or network.
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "video.h"
#include "yuv.h"

namespace {
constexpr int frames = 12, extra = 12;
struct Unit { void* data; size_t len; i64_ pts; bool config; };
struct Picture {
    int w,h,color,depth,stride,fd;
    u64 uv,size;
    u8* image;
    bool init(int width,int height,int format){
        w=width;h=height;color=format;
        depth=color>=35?2:1;
        stride=(w*depth+255)&~255;
        uv=(u64)stride*h;
        size=uv+uv/2;
        fd=(int)syscall(SYS_memfd_create,"colour patches",MFD_CLOEXEC);
        if(fd<0||ftruncate(fd,(off_t)size))return false;
        image=(u8*)mmap(nullptr,size,PROT_READ|PROT_WRITE,MAP_SHARED,fd,0);
        return image!=MAP_FAILED;
    }
    void describe(VMsg& q){
        q.w=w;q.h=h;q.color=color;q.stride=stride;q.uv=uv;q.size=size;
    }
    int patch(int x,int y,int n)const{
        int band=(x/(w/4)+n)%4;
        if(y<h)return 46+band*46+(y<h/2?0:14);
        bool u=bool(x&1)==(color==25||color==36);
        return u?(band&1?88:168):(band&2?101:153);
    }
    void generate(int n)const{
        memset(image,0xab,size);
        for(int y=0;y<h*3/2;y++)for(int x=0;x<w;x++){
            auto p=image+y*stride+x*depth;
            p[depth-1]=(u8)patch(x,y,n);
            if(depth==2)p[0]=(n&3)*64;
        }
    }
    bool compare(int n,unsigned& peak,size_t& count)const{
        for(int y=0;y<h*3/2;y++){
            const auto* row=image+y*stride;
            for(int x=w*depth;x<stride;x++)if(row[x]!=0xa5)return false;
            if(y<8||abs(y-h/2)<8||abs(y-h)<8||y>=h*3/2-8)continue;
            for(int x=0;x<w;x++){
                if(x%(w/4)<8||x%(w/4)>=w/4-8)continue;
                unsigned d=abs(int(row[x*depth+depth-1])-patch(x,y,n));
                if(d>peak)peak=d;
                count++;
            }
        }
        return true;
    }
    void clear(){
        munmap(image,size);close(fd);
    }
};
static bool talk(Vid& stream,VMsg& message,int fd=-1){
    if(!stream.ask(message,fd)){puts("no codec response");return false;}
    if(message.status<0||message.err){
        printf("op %u status %d codec %d format %u %dx%d\n",
            message.op,message.status,message.err,message.color,message.w,message.h);
        return false;
    }
    return true;
}
static bool finish(Vid& stream){
    VMsg close{};close.op=V_CLOSE;
    bool result=talk(stream,close);
    stream.shut();
    return result;
}
static i64_ timestamp(int frame){return 1000000+frame*33333;}
}

int main(int argc,char** argv){
    setvbuf(stdout,nullptr,_IONBF,0);
    if(argc!=3&&argc!=5)return 1;
    int codec=atoi(argv[1]),color=atoi(argv[2]);
    int w=argc==5?atoi(argv[3]):640,h=argc==5?atoi(argv[4]):360;
    if(codec<0||codec>2||(color!=24&&color!=25&&color!=35&&color!=36)||
       w<256||w>3072||w%8||h<128||h>3072||h%2)return 1;
    Picture picture{};
    if(!picture.init(w,h,color))return 2;
    if(codec==2){
        picture.generate(2);
        int rc=sampleVideo(w,h,color,picture.stride,picture.size,picture.image);
        picture.clear();
        return rc;
    }
    Vid enc;
    if(!enc.open_(codec|2))return 3;
    VMsg set{};set.op=V_SET;set.color=color;set.w=w;set.h=h;
    set.stride=30;set.uv=30u<<16;set.size=7500000;
    if(!talk(enc,set))return 4;
    Unit units[frames+extra]{};
    int length=0,submitted=0,encoded=0,config=0;
    for(int j=0;j<500;j++){
        if(submitted<frames){
            picture.generate(submitted);
            VMsg in{};in.op=V_IN;picture.describe(in);in.pts=timestamp(submitted);
            if(!talk(enc,in,picture.fd))return 5;
            if(in.status!=VS_BUSY)submitted++;
        }
        VMsg out{};out.op=V_OUT;out.wait=1;out.eos=submitted==frames;
        if(!talk(enc,out))return 6;
        if(out.status==VS_END)break;
        if(out.status!=VS_PIC)continue;
        if(length==frames+extra||!out.size||out.size>enc.cap)return 7;
        auto& u=units[length++];
        u.data=malloc(out.size);u.len=out.size;u.pts=out.pts;u.config=out.flags&2;
        if(!u.data)return 8;
        memcpy(u.data,enc.m,u.len);
        if(u.config)config++;else encoded++;
    }
    if(!finish(enc)||encoded!=frames){printf("sent %d encoded %d header %d\n",submitted,encoded,config);return 9;}
    Vid dec;
    if(!dec.open_(codec))return 10;
    int sent=0,returned=0;
    bool end=false;
    unsigned mask=0,peak=0;size_t count=0;
    for(int j=0;j<500;j++){
        if(sent<length){
            auto& u=units[sent];
            if(!dec.data(u.data,u.len))return 11;
            VMsg in{};in.op=V_IN;in.color=color;in.w=w;in.h=h;
            in.flags=u.config?0x80:0;in.size=u.len;in.pts=u.pts;
            if(!talk(dec,in))return 12;
            if(in.status!=VS_BUSY){free(u.data);sent++;}
        }
        VMsg out{};out.op=V_OUT;out.wait=1;out.eos=sent==length;picture.describe(out);
        memset(picture.image,0xa5,picture.size);
        if(!talk(dec,out,picture.fd))return 13;
        if(out.status==VS_END){end=true;break;}
        if(out.status!=VS_PIC)continue;
        int i=0;
        while(i<frames&&timestamp(i)!=out.pts)++i;
        if(i==frames||out.w!=w||out.h!=h||(mask&(1u<<i)))return 14;
        if(!picture.compare(i,peak,count))return 15;
        if(returned==0){
            int test=sampleVideo(w,h,color,picture.stride,picture.size,picture.image);
            if(test)return test;
        }
        mask|=1u<<i;
        returned++;
    }
    if(!finish(dec))return 16;
    picture.clear();
    printf("Video %s %dx%d format %d: %d headers, %d encoded, %d decoded, "
           "%zu patch samples, peak delta %u, EOS %d\n",
           codec?"HEVC":"AVC",w,h,color,config,encoded,returned,count,peak,end);
    return returned==frames&&end&&peak<=10?0:17;
}
