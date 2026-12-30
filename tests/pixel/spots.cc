// Inspect only the central scrolling list in a raw RGBA Android screenshot.
// No screenshots or pixel coordinates are printed or stored by this tool.
#include "scan.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct Stats {
    uint32_t pixels, dark, bright, blackDot, whiteDot;
    uint32_t digest;
};
struct Pixel { uint8_t r, g, b, a; };
static unsigned sum(const Pixel &p) { return p.r + p.g + p.b; }

static Stats inspect(const Pixel *p,int w,int h) {
    Stats s{};
    s.digest=2166136261u;
    const int delta[]={-1,1,-w,w,-w-1,-w+1,w-1,w+1};
    for(int y=h*23/100;y<h*92/100;y++){
        for(int x=w/40;x<w*19/20;x++){
            auto c=p+y*w+x;
            unsigned q=sum(*c);
            ++s.pixels;
            s.digest=(s.digest^(c->r|(c->g<<8)|(c->b<<16)))*16777619u;
            if(q<18)++s.dark;
            if(q>690)++s.bright;
            if(q<60 && sum(c[-1])>630){
                bool isolated=true;
                for(int d:delta)if(sum(c[d])<=630){isolated=false;break;}
                s.blackDot+=isolated;
            }else if(q>725 && sum(c[-1])<275){
                bool isolated=true;
                for(int d:delta)if(sum(c[d])>=275){isolated=false;break;}
                s.whiteDot+=isolated;
            }
        }
    }
    return s;
}


// Compare the three-row scanner against the independent full-frame
// reference on the CPU. Padded 8- and 10-bit input must agree.
static int testStrides(int w,int h,int stride) {
    Pixel* original=(Pixel*)malloc(sizeof(Pixel)*size_t(w)*h);
    uint32_t* padded=(uint32_t*)malloc(sizeof(uint32_t)*size_t(stride)*h);
    if(!original||!padded){free(original);free(padded);return 1;}
    uint32_t r=19;
    for(int y=0;y<h;y++)for(int x=0;x<w;x++){
        r=r*1664525u+1013904223u;
        Pixel c={(uint8_t)r,(uint8_t)(r>>8),(uint8_t)(r>>16),(uint8_t)(r>>24)};
        if(x<w/3)c=(r%97==0)?Pixel{255,255,255,128}:Pixel{0,0,0,255};
        if(x>=w*2/3)c=(r%67==0)?Pixel{0,0,0,255}:Pixel{255,255,255,32};
        original[y*w+x]=c;
    }
    const auto ref=inspect(original,w,h);
    int result=0;
    uint32_t change=0;
    for(int ten=0;ten<=1;ten++) {
        memset(padded,0x91,sizeof(uint32_t)*size_t(stride)*h);
        for(int y=0;y<h;y++)for(int x=0;x<w;x++){
            Pixel c=original[y*w+x];
            if(!ten)memcpy(padded+y*stride+x,&c,4);
            else padded[y*stride+x]=uint32_t(c.r)<<2|uint32_t(c.g)<<12|
                uint32_t(c.b)<<22|0xc0300c03u;
        }
        auto s=pixel_scan::inspect(padded,w,h,stride,ten);
        if(s.pixels!=ref.pixels||s.dark!=ref.dark||s.bright!=ref.bright||
           s.blackDot!=ref.blackDot||s.whiteDot!=ref.whiteDot||
           (ten&&s.change!=change))result=1;
        change=s.change;
    }
    free(padded);
    free(original);
    return result;
}

static int check() {
    constexpr Pixel white={255,255,255,255},black={0,0,0,255};
    Pixel p[80*80];
    for(unsigned i=0;i<80*80;i++)p[i]=i%80<40 ? black : white;
    auto a=inspect(p,80,80);
    p[30*80+5]=white;p[30*80+70]=black;
    p[11]=white;p[65]=black; // outside the list
    auto b=inspect(p,80,80);
    p[31*80+6]=white;p[30*80+69]=black;
    auto c=inspect(p,80,80);
    if(a.blackDot || a.whiteDot || b.blackDot!=1 || b.whiteDot!=1 ||
       c.blackDot || c.whiteDot || b.digest==a.digest || b.pixels!=4070 ||
       b.dark!=a.dark || b.bright!=a.bright)return 1;
    if(testStrides(80,80,80)||testStrides(107,283,121)||testStrides(1344,2992,1408)||
       pixel_scan::inspect(p,80,80,79).pixels||pixel_scan::inspect(p,79,80,80).pixels)return 1;
    puts("spots OK: both polarities, neighbours, crop, row padding, RGB8 and RGB10");
    return 0;
}

int main(int argc,char **argv){
    if(argc==2 && !strcmp(argv[1],"--check"))return check();
    if(argc!=1)return 2;
    uint32_t header[4];
    if(fread(header,sizeof(header),1,stdin)!=1)return 3;
    const auto w=header[0],h=header[1],format=header[2];
    if(w<80 || h<80 || w>4096 || h>8192 || (format!=1 && format!=2)){
        fprintf(stderr,"unexpected raw frame %ux%u format %u\n",w,h,format);
        return 4;
    }
    size_t n=size_t(w)*h;
    Pixel *p=(Pixel*)malloc(sizeof(Pixel)*n);
    if(!p)return 5;
    if(fread(p,sizeof(Pixel),n,stdin)!=n || fgetc(stdin)!=EOF || ferror(stdin)){
        free(p);return 6;
    }
    auto s=inspect(p,w,h);
    printf("%ux%u pixels=%u dark=%u bright=%u blackDot=%u whiteDot=%u digest=%08x\n",
           w,h,s.pixels,s.dark,s.bright,s.blackDot,s.whiteDot,s.digest);
    free(p);
    return 0;
}
