// Exercise the actual shared library in an isolated guest, without needing
// a running system ability manager or the HarmonyOS shell.
#include "../drivers/display/pixel_gralloc.cc"

static int check(Buffers &api, unsigned w, unsigned h, unsigned fmt, u64 usage) {
    BufferHandle *p=nullptr;
    AllocInfo info{w,h,usage,fmt,0};
    if (api.AllocMem(info,p) || !p) return 1;
    if (p->reserveFds!=1 || p->reserveInts!=1 || p->reserve[0]==p->fd ||
        p->reserve[1]!=msh_buffer::tag) return 2;
    if (gpu_backend()==msh_gpu::Backend::Lavapipe &&
        (p->height!=(int)h || p->size<(u64)p->stride*d_color_rows(h,true))) return 12;
    auto *pixels=static_cast<u8*>(api.Mmap(*p));
    if (!pixels) return 3;
    pixels[0]=0xad;
    pixels[p->size-1]=0xde;
    if (api.FlushCache(*p)) return 4;
    u8 data[16]={0xff,0x32,0xab,0x1e};
    Vec<u8> v{data,data+4,data+16};
    for (unsigned i=0;i<15;i++) {
        data[3]=u8(i);
        if (api.SetMetadata(*p,i,v)) return 5;
    }
    // Simulate handle cloning and destruction in the client.
    auto *copy=static_cast<BufferHandle*>(calloc(1,sizeof(BufferHandle)+2*sizeof(int)));
    if (!copy) return 6;
    memcpy(copy,p,sizeof(BufferHandle)+2*sizeof(int));
    copy->virAddr=nullptr;
    copy->fd=dup(p->fd);
    copy->reserve[0]=dup(p->reserve[0]);
    if (copy->fd<0 || copy->reserve[0]<0) return 7;
    u8 out[16]={};
    Vec<u8> result{out,out,out+16};
    for (unsigned i=0;i<15;i++) {
        if (api.GetMetadata(*copy,i,result) || result.size()!=4 || out[0]!=0xff ||
            out[1]!=0x32 || out[2]!=0xab || out[3]!=i) return 8;
    }
    u32 keys[15]{};
    Vec<u32> list{keys,keys,keys+15};
    if (api.ListMetadataKeys(*copy,list) || list.size()!=15 || keys[0]!=0 || keys[14]!=14) return 9;
    if (api.EraseMetadataKey(*copy,1) || api.GetMetadata(*p,1,result)!=UNSUPPORTED) return 10;
    if (api.InvalidateCache(*p) || pixels[0]!=0xad || pixels[p->size-1]!=0xde) return 11;
    close(copy->fd); close(copy->reserve[0]); free(copy);
    api.Unmap(*p);
    api.FreeMem(*p);
    return 0;
}

// Run the real OHOS composer against native/screen.cc. Alternate between
// buffers only after the Android transaction has returned the previous one.
static int present(Buffers &api,bool marks,bool scroll) {
    void *so = dlopen("/vendor/lib64/libdisplay_composer_vdi_impl.z.so", RTLD_NOW|RTLD_LOCAL);
    if (!so) { printf("composer: %s\n", dlerror()); return 30; }
    struct Mode { int w,h; u32 rate; int id; };
    auto init = reinterpret_cast<int(*)(u32)>(dlsym(so, "InitDisplay"));
    auto modes = reinterpret_cast<int(*)(u32,Vec<Mode>&)>(dlsym(so, "GetDisplaySupportedModes"));
    auto set = reinterpret_cast<int(*)(u32,const BufferHandle&,int)>(dlsym(so, "SetDisplayClientBuffer"));
    auto commit = reinterpret_cast<int(*)(u32,int&)>(dlsym(so, "Commit"));
    auto release = reinterpret_cast<int(*)(u32,Vec<u32>&,Vec<int>&)>(dlsym(so, "GetDisplayReleaseFence"));
    if (!init || !modes || !set || !commit || !release || init(0)) return 31;
    Mode mode{};
    Vec<Mode> v{&mode,&mode,&mode+1};
    if (modes(0,v) || v.size()!=1 || mode.w<8 || mode.h<8) return 32;
    printf("composer %dx%d %u Hz\n", mode.w, mode.h, mode.rate);
    // Keep the visible bottom edge odd so the storage has three padded rows.
    const int h=((mode.h-1)&~3)+1;
    AllocInfo info{(u32)mode.w,(u32)h,1u<<10,12,0};
    // Six buffers make it possible to check both ordered release and
    // pipelining. Only redraw the two narrow strips that move every frame.
    constexpr unsigned count=6, total=360;
    BufferHandle *pair[count]{};
    for (auto &p : pair) if (api.AllocMem(info,p) || !p || !api.Mmap(*p)) return 33;
    constexpr u32 colors[] = {0xff27201b,0xffbaad24,0xff5696ec,0xffede6db};
    u32 ids[64];
    int fds[64];
    Vec<u32> layers{ids,ids,ids+64};
    Vec<int> fences{fds,fds,fds+64};
    int ticket[total];unsigned async=0;
    auto wait=[](int fd){
        if(fd<0)return true;
        pollfd p{fd,POLLIN,0};
        int n;
        do n=poll(&p,1,2000);while(n<0&&errno==EINTR);
        close(fd);
        return n==1&&p.revents==POLLIN;
    };
    u64 start=now();
    for (u32 i=0; i<total; ++i) {
        if(i>=count-1 && !wait(ticket[i-count+1]))return 37;
        auto &p = *pair[i%count];
        u8 value[] = {u8(i)};
        Vec<u8> data{value,value+1,value+1};
        if (api.SetMetadata(p,1,data) || api.InvalidateCache(p)) return 34;
        auto edge=[&](int j){return (u32(mode.w)*j+89)/90;};
        for (int y=0;y<h;y++) {
            u32 *line=(u32*)((u8*)p.virAddr+(size_t)y*p.stride);
            if(scroll){
                // 5 cycles of 35 shifts in each direction and a repeated
                // frame at each turning point. Use a low contrast pattern.
                int phase=i%72;
                int shift=(phase<36?phase:71-phase)*7;
                unsigned n=unsigned((y+4096-shift)/6)*47663u;
                unsigned grey=138+((n^(n>>5)^(n>>13))&31u);
                if(i<count)for(int x=0;x<mode.w;x++)line[x]=0xff909090;
                for(int x=0;x<mode.w/3;x++)line[x]=0xff000000u+0x10101u*grey;
                continue;
            }
            int band=y*4/h;
            if(i<count){
                for(int x=0;x<mode.w;x++)line[x]=colors[band];
            }else{
                auto old=(i-count)%90;
                for(u32 x=edge(old);x<edge(old+1);x++)line[x]=colors[band];
            }
            if(marks && mode.w>=720 && h>=480){
                // The moving strip stays clear of each marked pixel on
                // the selected frames. Erase old marks on buffer reuse.
                if(y==h*24/100)line[mode.w*15/100]=i%9?colors[band]:0xffffffff;
                if(y==h*85/100)line[mode.w*70/100]=i%12?colors[band]:0xff000000;
            }
            for(u32 x=edge(i%90);x<edge(i%90+1);x++)line[x]=0xffffffff;
        }
        if (api.FlushCache(p) || set(0,p,-1)) return 35;
        int fence=-1;
        if (commit(0,fence) || release(0,layers,fences)) {
            printf("commit failed at %u\n",i);
            return 36;
        }
        ticket[i]=fence;
        if(fence>=0)++async;
        for(u32 j=0;j<fences.size();j++)if(fences.b[j]>=0)close(fences.b[j]);
        if(i==59)start=now();
    }
    for(unsigned j=total-count+1;j<total;j++)if(!wait(ticket[j]))return 38;
    printf("%u frames acknowledged by Android, %u fences, final 300 incl. drain %llu us\n",total,async,(unsigned long long)((now()-start)/1000));
    for (auto p:pair) { api.Unmap(*p); api.FreeMem(*p); }
    return 0;
}

int main(int argc,char**argv) {
    setvbuf(stdout,nullptr,_IONBF,0);
    const char* lib="/vendor/lib64/passthrough/indirect/libdisplay_buffer_vdi_impl.z.so";
    void *l=dlopen(lib,RTLD_NOW|RTLD_LOCAL);
    if (!l) { printf("dlopen: %s\n",dlerror()); return 20; }
    auto create=reinterpret_cast<Buffers*(*)()>(dlsym(l,"CreateDisplayBufferVdi"));
    auto destroy=reinterpret_cast<void(*)(Buffers*)>(dlsym(l,"DestroyDisplayBufferVdi"));
    if (!create || !destroy) return 21;
    Buffers *api=create();
    if (!api) return 22;
    if (argc>1 && !strcmp(argv[1],"--screen") && !up()) return 23;
    unsigned formats[]={12,11,3,34,39};
    for (unsigned fmt:formats) {
        int rc=check(*api,1008,2244,fmt,1u<<10);
        printf("1008x2244 fmt=%u status=%d\n",fmt,rc);
        if (rc) return rc;
        if ((rc=check(*api,257,129,fmt,3))) return rc;
    }
    if (argc>2 && !strcmp(argv[2],"--present")) {
        if (int rc=present(*api,argc>3 && !strcmp(argv[3],"--marks"),
                           argc>3 && !strcmp(argv[3],"--scroll"))) return rc;
    }
    destroy(api);
    puts("gralloc OK: allocated, mapped, cloned, enumerated, erased, freed");
    return 0;
}
