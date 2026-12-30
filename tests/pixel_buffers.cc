// NDK smoke test for the NativeWindow allocations that native/screen.cc hands
// to the guest. No display, graphics context, or special permission needed.
#include "../protocol/disp.h"
#include "../drivers/display/metadata.h"
#include <android/hardware_buffer.h>
#include <stdio.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#include <stdint.h>

struct HandleData { int version,numFds,numInts,data[]; };
extern "C" const HandleData *AHardwareBuffer_getNativeHandle(const AHardwareBuffer*);

static bool probe(u32 w, u32 h, u32 fmt) {
    u32 bpp=d_bpp(fmt), stride=d_row(w*bpp,bpp);
    u64 need=u64(stride)*d_color_rows(h,true);
    AHardwareBuffer_Desc d{};
    d.width=stride/bpp;
    d.height=(need+stride-1)/stride;
    d.layers=1;
    d.format=d_android(fmt);
    d.usage=3|0x30|0x100|0x200|0x800;
    AHardwareBuffer* b=nullptr;
    int e=AHardwareBuffer_allocate(&d,&b);
    if(e){ printf("allocation %ux%u format %u failed %d\n",w,h,fmt,e); return false; }
    AHardwareBuffer_describe(b,&d);
    const auto *nh=AHardwareBuffer_getNativeHandle(b);
    int fd=nh && nh->numFds>0 ? nh->data[0] : -1;
    struct stat statbuf{};
    void *cpu=nullptr;
    bool ok=fd>=0 && d.stride*bpp==stride && !fstat(fd,&statbuf) &&
        statbuf.st_ino && lseek(fd,0,SEEK_END)>=(off_t)need;
    // Even if a graphics allocation has spare bytes, metadata must not use them.
    struct Handle { int fd; unsigned reserveFds, reserveInts; int reserve[2]; };
    Handle handle{fd,1,1,{msh_buffer::allocate_metadata(),msh_buffer::tag}};
    if(ok && !AHardwareBuffer_lock(b,AHARDWAREBUFFER_USAGE_CPU_WRITE_OFTEN,-1,nullptr,&cpu)){
        ((u8*)cpu)[0]=0x37;
        ((u8*)cpu)[stride*(h-1)+w*bpp-1]=0xb6;
        ok=!AHardwareBuffer_unlock(b,nullptr);
        auto mem=(u8*)mmap(nullptr,need,PROT_READ|PROT_WRITE,MAP_SHARED,fd,0);
        if(mem==MAP_FAILED)ok=false;
        else {
            ok=ok && mem[0]==0x37 && mem[stride*(h-1)+w*bpp-1]==0xb6;
            {
                msh_buffer::Mapping data(handle);
                if(data.m) data.m->e[0].key=42;
                else ok=false;
            }
            {
                msh_buffer::Mapping data(handle);
                ok=ok && data.m && data.m->e[0].key==42 && mem[0]==0x37 && mem[stride*(h-1)+w*bpp-1]==0xb6;
            }
            munmap(mem,need);
        }
    } else ok=false;
    printf("%ux%u fmt=%u stride=%u/%u fds=%d %s\n",w,h,fmt,d.stride*bpp,stride,nh?nh->numFds:0,ok?"OK":"FAIL");
    if(handle.reserve[0]>=0)close(handle.reserve[0]);
    AHardwareBuffer_release(b);
    return ok;
}

int main(){
    u32 formats[]={12,11,3,34,39};
    int failed=0;
    for(u32 fmt:formats){
        failed+=!probe(1008,2244,fmt);
        failed+=!probe(1344,2992,fmt);
        failed+=!probe(257,129,fmt);
    }
    return failed;
}
