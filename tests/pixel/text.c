// Pixel-only standalone text regression for the Pura 70 Pro+ test ROM.
// Use the ROM's own drawing libraries, fonts and public NativeDrawing APIs.
// The private RS context adapter is local to this short-lived test process.
// No APK, display, network, personal files or running guest OS needed.
#include <dlfcn.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
typedef struct {int32_t width,height,color,alpha;} ImageInfo;
typedef struct {int32_t color,alpha;} BitmapFormat;
typedef void *Handle;

typedef struct {unsigned face;const char* text;} Line;
static const Line lines[]={
    {0,"设置  显示和亮度  文字大小"},
    {0,"开启  关闭  上一步  下一步"},
    {0,"字体示例 測試 你好，世界！"},
    {0,"AaBb MmQq Ww Il 0123456789"},
    {0,"1344 × 2992   120 Hz   99.9%"},
    {0,"《》「」【】〈〉，。！？、“”"},
    {0,"+ − × ÷ = ≠ ≤ ≥ √ ∞ ± °C € ¥"},
    {0,"← ↑ → ↓ ↖ ↗ ↘ ↙ ◆ ○ ☆ ★"},
    {0,"123.45  (1+2) / 3  = 1.0"},
    {0,"Шрифт  Ωαβγ  テスト  漢字"},
    {1,"\U000f0000\U000f0001\U000f0002\U000f0003\U000f0010\U000f0040\U000f0100\U000f0063"},
    {1,"\U000f0112\U000f0114\U000f0270\U000f0301\U000f0380\U000f0400\U000f0700\U000f0800"},
    {2,"\U0001f600\U0001f4f1\U0001f308\U0001f34e\U0001f30d\U0001f680"},
};
enum {N=sizeof(lines)/sizeof(*lines)};

static int different(uint32_t px,uint32_t bg){
    for(int j=0;j<3;j++)if(abs((int)((px>>(8*j))&255)-(int)((bg>>(8*j))&255))>90)return 1;
    return 0;
}

// Raster and GPU anti-aliasing may differ at boundaries. Count strong
// foreground pixels with no corresponding ink within one pixel.
static unsigned unsupported(const uint32_t* a,const uint32_t* b,int w,int h,uint32_t bg){
    unsigned n=0;
    for(int y=1;y<h-1;y++)for(int x=1;x<w-1;x++){
        int p=y*w+x;
        if(!different(a[p],bg)||different(b[p],bg))continue;
        bool found=false;
        for(int u=-1;u<=1;u++)for(int v=-1;v<=1;v++)found|=different(b[p+u*w+v],bg);
        n+=!found;
    }
    return n;
}

// Draw each supported code point separately so that no glyph at the end
// of a line can be clipped. The font may leave some code points unmapped,
// especially in the private-use and emoji ranges. Report both counts.
static unsigned utf8(char out[5],uint32_t cp){
    unsigned n=cp<0x80?1:cp<0x800?2:cp<0x10000?3:4;
    out[n]=0;
    for(unsigned i=n-1;i;i--){
        out[i]=(char)(0x80|(cp&63));
        cp>>=6;
    }
    out[0]=(char)(cp|(n==1?0:n==2?0xc0:n==3?0xe0:0xf0));
    return n;
}
#define LOAD(t,n,...) t (*n)(__VA_ARGS__)=dlsym(lib,"OH_Drawing_" #n); if(!n){puts("missing " #n);return 4;}
#include "paragraph.h"

int main(int argc,char**argv){
    setvbuf(stdout,NULL,_IONBF,0);
    int w=argc>1?atoi(argv[1]):1344,h=argc>2?atoi(argv[2]):2992;
    int reps=argc>3?atoi(argv[3]):30,fs=argc>4?atoi(argv[4]):44;
    if(w<256||h<256||w>3072||h>4096||reps<4||reps>240||fs<12||fs>160)return 2;
    void *lib=dlopen("libnative_drawing_ndk.z.so",RTLD_NOW|RTLD_LOCAL);
    if (!lib) {puts(dlerror()); return 3;}
    LOAD(int,ErrorCodeGet,void)
    LOAD(Handle,SurfaceCreateFromGpuContext,Handle,bool,ImageInfo)
    LOAD(Handle,SurfaceGetCanvas,Handle)
    LOAD(Handle,BrushCreate,void)
    LOAD(void,BrushSetAntiAlias,Handle,bool)
    LOAD(void,BrushSetColor,Handle,uint32_t)
    LOAD(void,CanvasClear,Handle,uint32_t)
    LOAD(void,CanvasAttachBrush,Handle,Handle)
    LOAD(void,CanvasDetachBrush,Handle)
    LOAD(bool,CanvasReadPixels,Handle,ImageInfo*,void*,uint32_t,int32_t,int32_t)
    typedef struct { Handle x,owner,spare; } Shared;
    int mode=2;
    void *core=dlopen("lib2d_graphics.z.so",RTLD_NOW|RTLD_LOCAL);
    if(!core)return 22;
    int *drawing=dlsym(core,"_ZN4OHOS5Rosen7Drawing16SystemProperties17systemGpuApiType_E");
    void *rs=dlopen("librender_service_base.z.so",RTLD_NOW|RTLD_LOCAL);
    if(!rs||!core||!drawing) {puts("missing drawing dependencies"); return 22;}
    int *rsapi=dlsym(rs,"_ZN4OHOS5Rosen18RSSystemProperties17systemGpuApiType_E");
    Handle (*singleton)(const void*)=dlsym(rs,"_ZN4OHOS5Rosen15RsVulkanContext12GetSingletonERKNSt3__h12basic_stringIcNS2_11char_traitsIcEENS2_9allocatorIcEEEE");
    Shared (*get)(Handle,const void*)=dlsym(rs,"_ZN4OHOS5Rosen15RsVulkanContext17GetDrawingContextERKNSt3__h12basic_stringIcNS2_11char_traitsIcEENS2_9allocatorIcEEEE");
    if(!singleton||!rsapi||!get)return 23;
    printf("standalone RS %d/%d -> %d\n",*drawing,*rsapi,mode);
    *drawing=mode; *rsapi=mode;
    long emptyString[4]={0};
    Handle obj=singleton(emptyString);
    if(!obj)return 24;
    puts("VK manager loaded");
    Shared owner=get(obj,emptyString);
    Handle ctx=owner.x;
    printf("context %d (%d)\n", !!ctx,ErrorCodeGet());
    if(!ctx) return 5;
    ImageInfo info={w,h,4,2};
    Handle surface=SurfaceCreateFromGpuContext(ctx,true,info);
    printf("surface %d (%d)\n", !!surface, ErrorCodeGet());
    if(!surface) return 6;
    Handle canvas=SurfaceGetCanvas(surface);
    if(!canvas)return 7;
    Handle brush=BrushCreate();
    if(!brush)return 8;
    BrushSetAntiAlias(brush,true);
    LOAD(Handle,BitmapCreate,void)
    LOAD(void,BitmapBuild,Handle,uint32_t,uint32_t,const BitmapFormat*)
    LOAD(Handle,CanvasCreate,void)
    LOAD(void,CanvasBind,Handle,Handle)
    Handle bitmap=BitmapCreate(),raster=CanvasCreate();
    BitmapFormat format={4,2};
    if(!bitmap||!raster)return 9;
    BitmapBuild(bitmap,w,h,&format);
    CanvasBind(raster,bitmap);
    if(argc==6 && !strcmp(argv[5],"paragraph")) _exit(paragraphs(lib,raster,canvas,info,reps,fs));
    LOAD(uint32_t,FontTextToGlyphs,Handle,const char*,uint32_t,int,uint16_t*,int)
    LOAD(Handle,FontCreate,void)
    LOAD(void,FontSetTypeface,Handle,Handle)
    LOAD(void,FontSetTextSize,Handle,float)
    LOAD(Handle,TextBlobCreateFromString,const char*,Handle,int)
    LOAD(void,CanvasDrawTextBlob,Handle,Handle,float,float)
    Handle fonts[3]={FontCreate(),FontCreate(),FontCreate()};
    typedef struct {int weight,width,slant;} FontStyle;
    LOAD(Handle,FontMgrCreate,void)
    LOAD(Handle,FontMgrMatchFamilyStyleCharacter,Handle,const char*,FontStyle,const char**,int,int32_t)
    Handle fm=FontMgrCreate();
    if(!fm)return 29;
    const char *cn="zh-Hans", *sy="und-Zsym", *emoji="und-Zsye";
    FontStyle style={400,5,0};
    Handle faces[3]={FontMgrMatchFamilyStyleCharacter(fm,"HarmonyOS Sans SC",style,&cn,1,0x5b57),
        FontMgrMatchFamilyStyleCharacter(fm,"HM Symbol",style,&sy,1,0xf0001),
        FontMgrMatchFamilyStyleCharacter(fm,0,style,&emoji,1,0x1f600)};
    for(int i=0;i<3;i++){
        if(!faces[i]||!fonts[i]){printf("No font %d\n",i);return 19;}
        FontSetTypeface(fonts[i],faces[i]);FontSetTextSize(fonts[i],fs);
    }
    // A glyph atlas that substantially exceeds a single display-sized page.
    // No real text is taken from the device.
    if(argc==6){
        uint32_t lo=0,hi=0,face=0;
        if(!strcmp(argv[5],"cjk")){lo=0x4e00;hi=0x9fff;}
        if(!strcmp(argv[5],"tools")){lo=0x2000;hi=0x2bff;}
        if(!strcmp(argv[5],"symbol")){lo=0xf0000;hi=0xf3fff;face=1;}
        if(!strcmp(argv[5],"emoji")){lo=0x1f300;hi=0x1faff;face=2;}
        // Scan every nonzero Unicode scalar in each selected face. NUL
        // would terminate the UTF-8 input and surrogates cannot be encoded.
        if(!strcmp(argv[5],"sc-all")){lo=1;hi=0x10ffff;}
        if(!strcmp(argv[5],"symbol-all")){lo=1;hi=0x10ffff;face=1;}
        if(!strcmp(argv[5],"emoji-all")){lo=1;hi=0x10ffff;face=2;}
        int dx=fs*2+6,dy=fs*3/2+8,cols=(w-64)/dx,rows=(h-64)/dy;
        if(!lo||!cols||!rows)return 2;
        LOAD(void,TextBlobDestroy,Handle)
        Handle *grid=malloc(sizeof(*grid)*cols*rows);
        size_t bytes=(size_t)w*h*4;
        uint32_t *ref=malloc(bytes),*test=malloc(bytes),*first[2]={malloc(bytes),malloc(bytes)};
        if(!grid||!ref||!test||!first[0]||!first[1])return 21;
        unsigned scanned=0,page=0,mapped=0,changed=0,blank=0,maximum=0;
        uint64_t absent=0,extra=0,beyond=0;
        for(uint32_t cp=lo;cp<=hi;){
            int n=0;
            while(cp<=hi&&n<cols*rows){
                if(cp==0xd800){cp=0xe000;continue;}
                ++scanned;
                char ch[5];
                uint16_t glyph[2]={};
                unsigned length=utf8(ch,cp++);
                unsigned count=FontTextToGlyphs(fonts[face],ch,length,0,glyph,2);
                if(count!=1||!glyph[0])continue;
                grid[n]=TextBlobCreateFromString(ch,fonts[face],0);
                if(!grid[n])return 20;
                ++n;
            }
            if(!n)break;
            page++;mapped+=n;
            for(int frame=0;frame<reps;frame++){
                int phase=frame&1;
                uint32_t bg=phase?0xff111111:0xffffffff;
                BrushSetColor(brush,phase?0xfffcfcfc:0xff111111);
                for(int cpu=frame<2;cpu>=0;--cpu){
                    Handle use=cpu?raster:canvas;
                    CanvasClear(use,bg);
                    CanvasAttachBrush(use,brush);
                    for(int j=0;j<n;j++){
                        int x=15+(j%cols)*dx+phase*9;
                        int y=fs+11+(j/cols)*dy+phase*7;
                        CanvasDrawTextBlob(use,grid[j],x,y);
                    }
                    CanvasDetachBrush(use);
                    if(!CanvasReadPixels(use,&info,cpu?ref:test,4*w,0,0))return 10;
                }
                if(frame<2){
                    unsigned ink=0;
                    for(int j=0;j<w*h;j++){
                        ink+=different(ref[j],bg);
                        if(ref[j]==test[j])continue;
                        unsigned delta=0;
                        for(int a=0;a<32;a+=8){
                            unsigned d=abs((int)((ref[j]>>a)&255)-(int)((test[j]>>a)&255));
                            if(d>delta)delta=d;
                        }
                        if(delta>maximum)maximum=delta;
                        beyond+=delta>2;
                    }
                    if(!ink&&n>5)blank++;
                    absent+=unsupported(ref,test,w,h,bg);
                    extra+=unsupported(test,ref,w,h,bg);
                    memcpy(first[phase],test,bytes);
                }else if(memcmp(test,first[phase],bytes))changed++;
            }
            for(int j=0;j<n;j++)TextBlobDestroy(grid[j]);
        }
        int error=ErrorCodeGet();
        printf("grid %s %dpx %u of %u mapped %u pages %u frames max_d %u gt2 %llu absent %llu extra %llu blank %u changed %u error %d\n",
            argv[5],fs,mapped,scanned,page,page*reps,maximum,(unsigned long long)beyond,
            (unsigned long long)absent,(unsigned long long)extra,blank,changed,error);
        _exit((!mapped||absent||extra||changed||blank||error)?11:0);
    }
    Handle blobs[N]={};
    unsigned misses=0,glyphs=0;
    for(int i=0;i<N;i++){
        Handle f=fonts[lines[i].face];const char* s=lines[i].text;
        uint16_t ids[96]={};
        uint32_t n=FontTextToGlyphs(f,s,strlen(s),0,ids,96);
        if(!n||n>96)return 18;
        for(unsigned j=0;j<n;j++)if(!ids[j]){printf("missing glyph row=%d index=%u\n",i,j);misses++;}
        glyphs+=n;
        blobs[i]=TextBlobCreateFromString(s,f,0);
        if(!blobs[i])return 20;
    }
    printf("font %d px, %u glyphs, %u missing\n",fs,glyphs,misses);
    size_t bytes=(size_t)w*h*4;
    uint32_t*reference=malloc(bytes),*first[2]={malloc(bytes),malloc(bytes)},*px=malloc(bytes);
    if(!reference||!px||!first[0]||!first[1])return 21;
    unsigned changed=0,blank=0;
    uint64_t bad=0,diff=0;
    for(int frame=0;frame<reps;frame++){
        int phase=frame&1;
        uint32_t bg=phase?0xff111111:0xffffffff;
        BrushSetColor(brush,phase?0xfffcfcfc:0xff111111);
        for(int cpu=frame<2;cpu>=0;--cpu){
            Handle use=cpu?raster:canvas;
            CanvasClear(use,bg);
            CanvasAttachBrush(use,brush);
            for(int y=fs+5+phase*6,i=0;y<h-3;y+=fs*5/4+4,++i)
                CanvasDrawTextBlob(use,blobs[i%N],8+phase*19,y);
            CanvasDetachBrush(use);
            if(!CanvasReadPixels(use,&info,cpu?reference:px,4*w,0,0)){
                printf("read error %d CPU=%d\n",ErrorCodeGet(),cpu);return 10;
            }
        }
        if(frame<2){
            size_t ink=0,rasterInk=0,unequal=0,large=0;
            int maxd=0;
            for(int i=0;i<w*h;i++){
                ink+=different(px[i],bg);rasterInk+=different(reference[i],bg);
                if(px[i]==reference[i])continue;
                ++unequal;
                int delta=0;
                for(int c=0;c<4;++c){
                    int x=abs((int)((px[i]>>(8*c))&255)-(int)((reference[i]>>(8*c))&255));
                    if(delta<x)delta=x;
                }
                if(delta>maxd)maxd=delta;
                large+=delta>2;
            }
            unsigned absent=unsupported(reference,px,w,h,bg),extra=unsupported(px,reference,w,h,bg);
            printf("phase %d GPU %zu CPU %zu absent %u extra %u unequal %zu max_d %d gt2 %zu\n",phase,ink,rasterInk,absent,extra,unequal,maxd,large);
            if(ink<1000||rasterInk<1000||ink*100<rasterInk*98||ink*100>rasterInk*102)blank++;
            bad+=absent+extra;
            memcpy(first[phase],px,bytes);
        }else if(memcmp(first[phase],px,bytes)){
            changed++;
            for(int i=0;i<w*h;i++)diff+=first[phase][i]!=px[i];
        }
    }
    int error=ErrorCodeGet();
    printf("text %dx%d %d frames %u changed frames %llu pixel delta %llu masks error %d\n",
        w,h,reps,changed,(unsigned long long)diff,(unsigned long long)bad,error);
    // The test process owns the in-memory RS singleton until exit.
    _exit((changed||bad||blank||misses||error)?11:0);
}
