// Synthetic MediaCodec byte buffers. No codec, GPU or device required.
#include <cassert>
#include <climits>
#include <cstdio>
#include <cstring>
#include <vector>
#include "../protocol/disp.h"
#include "../native/video_yuv.h"

static VMsg output(int w,int h,u32 color,int stride){
    VMsg m{};
    m.w=w;m.h=h;m.color=color;m.stride=stride;
    m.uv=(u64)stride*((h+1)&~1);
    m.size=m.uv+(u64)stride*((h+1)/2);
    return m;
}

// Build cropped test patches at their known physical positions. Check every
// byte, including guard bytes, destination pitch padding and P010 low bits.
static void patch(Shape g,int stride,int slice,u32 color){
    const bool planar=g.fmt==19||g.fmt==20,ten=color==35||color==36,vu=color==25||color==36;
    const int b=ten?2:1,cols=(g.w+1)/2,rows=(g.h+1)/2;
    const int pitch=planar?(stride+1)/2:stride;
    const int uStart=stride*slice+g.y/2*pitch+g.x/2*(planar?1:2*b);
    const int vStart=uStart+(planar?pitch*((slice+1)/2):b);
    const int end=vStart+(rows-1)*pitch+(cols-1)*(planar?1:2*b)+b;
    VMsg m=output(g.w,g.h,color,cols*2*b+12);
    m.size-=12; // Neither source nor destination includes last-row padding.
    std::vector<u8> src(end,0xee),dst(m.size+16,0xa5),expected(dst);
    for(int y=0;y<g.h;y++)for(int x=0;x<g.w*b;x++){
        u8 luma=(u8)((x+y*7)*64+(x%2?13:0));
        src[(g.y+y)*stride+g.x*b+x]=luma;
        expected[y*m.stride+x]=luma;
    }
    for(int y=0;y<rows;y++)for(int x=0;x<cols;x++){
        int at=y*pitch+x*(planar?1:2*b);
        size_t out=m.uv+y*m.stride+x*2*b;
        for(int k=0;k<b;k++){
            u8 u=ten&&!k?64:(u8)(64+(x+y)%25);
            u8 v=ten&&!k?192:(u8)(160+(2*x+y)%37);
            src[uStart+at+k]=u;src[vStart+at+k]=v;
            expected[out+(vu?b:0)+k]=u;expected[out+(vu?0:b)+k]=v;
        }
    }
    YuvPlan plan{};
    assert(!v_plan(g,m,src.size()-1,plan));
    VMsg shortDst=m;--shortDst.size;
    assert(!v_plan(g,shortDst,src.size(),plan));
    assert(v_plan(g,m,src.size(),plan));
    v_copy_pixels(plan,src.data(),dst.data());
    assert(dst==expected);
}

int main(){
    for(u32 color:{24u,25u}){
        patch({720,1280,0,0,768,0,21,720,1280},768,1280,color);
        patch({720,1280,16,0,768,1280,21,736,1280},768,1280,color);
        patch({7,5,4,2,16,12,19,12,10},16,12,color);
        patch({7,5,4,2,16,12,20,12,10},16,12,color);
        patch({7,5,4,2,16,12,39,12,10},16,12,color);
        patch({7,5,4,2,0,0,21,12,10},12,10,color);
        patch({7,5,4,2,13,11,19,12,10},13,11,color);
        patch({8,6,0,0,0,0,21},8,6,color);
    }
    for(u32 color:{35u,36u}){
        patch({720,1280,0,0,768,1280,54,720,1280},1536,1280,color);
        patch({720,1280,0,0,1536,0,54,720,1280},1536,1280,color);
        patch({7,5,4,2,0,0,54,12,10},24,10,color);
        patch({1,48,0,0,2,54,54,1,48},4,54,color);
    }

    YuvPlan p{};
    Shape g{6,4,2,2,8,6,21,8,6};
    VMsg m=output(6,4,24,8);
    assert(v_plan(g,m,72,p));
    auto invalid=[&](Shape s){ assert(!v_plan(s,m,72,p)); };
    Shape a=g;a.x=3;invalid(a);
    a=g;a.y=3;invalid(a);
    a=g;a.x=-1;invalid(a);
    a=g;a.h=0;invalid(a);
    a=g;a.slice=5;invalid(a);
    a=g;a.stride=7;invalid(a);
    a=g;a.fmt=54;invalid(a);
    a=g;a.fmt=0x123456;invalid(a);
    a=g;a.fmt=0x7f420888;invalid(a);
    a=g;a.fmt=0;invalid(a);
    a=g;a.codedW=0;a.x=INT_MAX;invalid(a);
    VMsg bad=m;bad.uv=31;assert(!v_plan(g,bad,72,p));
    bad=m;bad.uv=~u64(0);assert(!v_plan(g,bad,72,p));
    bad=m;bad.stride=5;assert(!v_plan(g,bad,72,p));
    bad=m;bad.color=35;assert(!v_plan(g,bad,72,p));
    bad=m;bad.color=12;assert(!v_plan(g,bad,72,p));
    Shape p010{6,4,2,2,16,6,54,8,6};
    bad=output(6,4,35,13);assert(!v_plan(p010,bad,144,p));
    bad=output(6,4,35,16);++bad.uv;assert(!v_plan(p010,bad,144,p));
    puts("Video YUV: 720x1280, crop, zero slice, truncated planes, NV12/NV21, I420 and P010 OK");
}
