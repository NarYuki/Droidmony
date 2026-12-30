// Exercise vector icons with the guest's public NativeDrawing library.
// No compositor, user content, or system services are required.
#include <dlfcn.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
typedef struct {int32_t width,height,color,alpha;} ImageInfo;
typedef void *Handle;

static long long now(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC,&ts);
    return ts.tv_sec*1000000000LL+ts.tv_nsec;
}
int main(int argc, char **argv) {
    setvbuf(stdout,NULL,_IONBF,0);
    int w=argc>1?atoi(argv[1]):192;
    int h=argc>2?atoi(argv[2]):w;
    int reps=argc>3?atoi(argv[3]):1;
    if (w<64 || h<64 || w>2048 || h>4096 || reps<1 || reps>100) return 2;
    void *lib=dlopen("libnative_drawing_ndk.z.so",RTLD_NOW|RTLD_LOCAL);
    if (!lib) {puts(dlerror()); return 3;}
#define LOAD(t,n,...) t (*n)(__VA_ARGS__)=dlsym(lib,"OH_Drawing_" #n); if(!n){puts("missing " #n);return 4;}
    LOAD(int,ErrorCodeGet,void)
    LOAD(Handle,GpuContextCreate,void)
    LOAD(Handle,SurfaceCreateFromGpuContext,Handle,bool,ImageInfo)
    LOAD(Handle,SurfaceGetCanvas,Handle)
    LOAD(Handle,BrushCreate,void)
    LOAD(void,BrushSetAntiAlias,Handle,bool)
    LOAD(void,BrushSetColor,Handle,uint32_t)
    LOAD(void,CanvasClear,Handle,uint32_t)
    LOAD(void,CanvasAttachBrush,Handle,Handle)
    LOAD(void,CanvasDetachBrush,Handle)
    LOAD(Handle,PathCreate,void)
    LOAD(void,PathMoveTo,Handle,float,float)
    LOAD(void,PathLineTo,Handle,float,float)
    LOAD(void,PathClose,Handle)
    LOAD(void,CanvasDrawPath,Handle,Handle)
    LOAD(bool,CanvasReadPixels,Handle,ImageInfo*,void*,uint32_t,int32_t,int32_t)
    LOAD(void,PathDestroy,Handle)
    LOAD(void,BrushDestroy,Handle)
    LOAD(void,SurfaceDestroy,Handle)
    LOAD(void,GpuContextDestroy,Handle)
    puts("graphics library opened");
    long long start=now();
    Handle ctx=GpuContextCreate();
    printf("context %d (%d)\n", !!ctx,ErrorCodeGet());
    if(!ctx) return 5;
    ImageInfo info={w,h,4,2};
    Handle surface=SurfaceCreateFromGpuContext(ctx,true,info);
    printf("surface %d (%d)\n", !!surface, ErrorCodeGet());
    if(!surface) return 6;
    Handle canvas=SurfaceGetCanvas(surface);
    if(!canvas)return 7;
    Handle brush=BrushCreate(), path=PathCreate();
    if(!brush||!path)return 8;
    BrushSetAntiAlias(brush,true);
    BrushSetColor(brush,0xff000000);
    float x=w*.5f,y=h*.5f;
    PathMoveTo(path,x+9,y-24);
    PathLineTo(path,x+15,y-18);
    PathLineTo(path,x-3,y);
    PathLineTo(path,x+15,y+18);
    PathLineTo(path,x+9,y+24);
    PathLineTo(path,x-15,y);
    PathClose(path);
    uint32_t *pixels=calloc((size_t)w*h,4);
    if(!pixels)return 9;
    long long t=now();
    for(int n=0;n<reps;++n) {
        CanvasClear(canvas,0xffffffff);
        CanvasAttachBrush(canvas,brush);
        CanvasDrawPath(canvas,path);
        CanvasDetachBrush(canvas);
        if(!CanvasReadPixels(canvas,&info,pixels,4*w,0,0)) {
            printf("read error %d\n", ErrorCodeGet());
            return 10;
        }
        if(!n){ t=now();printf("first %.1f ms\n",(t-start)/1e6); }
    }
    if(reps>1)printf("mean %.2f ms\n",(now()-t)/1e6/(reps-1));
    unsigned errors=0,ink=0;
    for(int j=-26;j<26;++j) {
        char row[40]; int pos=0;
        for(int i=-18;i<18;++i) {
            uint32_t p=pixels[(h/2+j)*w+(w/2+i)];
            int yy=abs(2*j+1);
            int xx=2*i+1;
            int l=xx+30-yy, r=xx+6-yy;
            bool in=l>3&&r< -3&&xx+yy<63;
            bool out=l< -3||r>3||xx+yy>69;
            errors+=(in&&(p&255)>32)||(out&&(p&255)<223);
            ink+=(p&255)<128;
            if((i&1)==0)row[pos++]=(p&255)<128?'#':(p&255)<250?'+':'.';
        }
        row[pos]=0;
        if(j%3==0&&reps==1)puts(row);
    }
    printf("arrow %dx%d, %u dark, %u mismatches, corner=%08x, middle=%08x\n",w,h,ink,errors,pixels[(h/2-18)*w+w/2-9],pixels[(h/2)*w+w/2-9]);
    free(pixels);
    PathDestroy(path);
    BrushDestroy(brush);
    SurfaceDestroy(surface);
    GpuContextDestroy(ctx);
    return errors?11:0;
}
