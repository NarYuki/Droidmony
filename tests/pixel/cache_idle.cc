// Exercise the real cache and writer using deterministic Vulkan doubles.
// No GPU, real pipeline bytes or external directories required.
#include "../../drivers/vkbridge/cache.h"
#include <cassert>
#include <cstdlib>
#include <future>
#include <thread>

using namespace std::chrono_literals;

struct VkPipelineCache_T { unsigned mask; };
struct Blob { VkPipelineCacheHeaderVersionOne header; unsigned mask; };
static VkPhysicalDevice physical=(VkPhysicalDevice)1;
static VkDevice device=(VkDevice)2;
static std::atomic<unsigned> live{},created{},imports{},merges{},writes{};
static std::atomic<bool> failImport{},failEmpty{},failMerge{},blockRead{},reading{};
static VkPipelineCacheCreateInfo empty{VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO};
static constexpr unsigned vendor=0x1001, gpuId=0x987;

VKAPI_ATTR void VKAPI_CALL vkGetPhysicalDeviceProperties(VkPhysicalDevice p,VkPhysicalDeviceProperties* out){
    assert(p==physical);
    *out={};
    out->vendorID=vendor;out->deviceID=gpuId;out->driverVersion=101;
}
VKAPI_ATTR VkResult VKAPI_CALL vkCreatePipelineCache(VkDevice d,const VkPipelineCacheCreateInfo* ci,
                                                      const VkAllocationCallbacks*,VkPipelineCache* out){
    assert(d==device);
    unsigned mask=0;
    if(ci->initialDataSize){
        assert(ci->initialDataSize==sizeof(Blob));
        ++imports;
        if(failImport.exchange(false))return VK_ERROR_OUT_OF_HOST_MEMORY;
        Blob b{};
        memcpy(&b,ci->pInitialData,sizeof b);mask=b.mask;
    }else if(failEmpty.exchange(false))return VK_ERROR_OUT_OF_HOST_MEMORY;
    *out=new VkPipelineCache_T{mask};
    ++created;++live;
    return VK_SUCCESS;
}
VKAPI_ATTR void VKAPI_CALL vkDestroyPipelineCache(VkDevice d,VkPipelineCache c,const VkAllocationCallbacks*){
    assert(d==device&&c&&live>0);
    delete c;--live;
}
VKAPI_ATTR VkResult VKAPI_CALL vkMergePipelineCaches(VkDevice d,VkPipelineCache dest,uint32_t n,
                                                      const VkPipelineCache* src){
    assert(d==device&&dest&&n);
    ++merges;
    if(failMerge.exchange(false))return VK_ERROR_OUT_OF_HOST_MEMORY;
    for(unsigned i=0;i<n;++i){
        assert(src[i]&&src[i]!=dest);
        dest->mask|=src[i]->mask;
    }
    return VK_SUCCESS;
}
VKAPI_ATTR VkResult VKAPI_CALL vkGetPipelineCacheData(VkDevice d,VkPipelineCache c,size_t* n,void* out){
    assert(d==device&&c);
    if(out){
        assert(*n==sizeof(Blob));
        if(blockRead){
            reading=true;
            while(blockRead)std::this_thread::yield();
            reading=false;
        }
        Blob b{{sizeof(VkPipelineCacheHeaderVersionOne),VK_PIPELINE_CACHE_HEADER_VERSION_ONE,
                vendor,gpuId,{}},c->mask};
        memcpy(out,&b,sizeof b);++writes;
    }
    *n=sizeof(Blob);
    return VK_SUCCESS;
}
static void compile(CompositorCache& ctl,unsigned bits,VkPipelineCache c=nullptr){
    assert(ctl.use(device,c)&&c);
    c->mask|=bits;
    ctl.compiled(device,c);
}
static void waitUntil(auto ready){
    auto end=std::chrono::steady_clock::now()+3s;
    while(!ready()){
        assert(std::chrono::steady_clock::now()<end);
        std::this_thread::sleep_for(1ms);
    }
}
static void due(CompositorCache& ctl){
    std::lock_guard g(ctl.mutex);
    // Wind the deadline back under lock instead of sleeping for eight seconds.
    ctl.lastCompiled=ctl.nowNs()-ctl.quietPeriod();
    ctl.nextRetry=0;
    ctl.writerCv.notify_one();
}
static VkPipelineCache add(CompositorCache& ctl){
    VkPipelineCache other{};
    assert(!vkCreatePipelineCache(device,&empty,nullptr,&other));
    ctl.add(device,other,empty);
    return other;
}
static void remove(CompositorCache& ctl,VkPipelineCache other){
    ctl.remove(device,other);
    vkDestroyPipelineCache(device,other,nullptr);
}

static void lazyRestore(int fd){
    CompositorCache ctl;
    ctl.dir=fd;
    ctl.start(physical,device,false);
    assert(!ctl.restored&&!ctl.archive&&live==1&&imports==0);
    auto cold=add(ctl);
    assert(!cold->mask&&!merges&&ctl.tracked.size()==2);
    compile(ctl,1);
    compile(ctl,2,cold);
    // Allocation failure leaves the generation pending. A later flush
    // must still include both the implicit cache and the guest cache.
    failEmpty=true;
    ctl.snapshot();
    assert(!ctl.archive&&ctl.savedGen<ctl.dirtyGen&&ctl.nextRetry);
    ctl.snapshot();
    assert(ctl.archive&&ctl.archive->mask==3&&ctl.savedGen==ctl.dirtyGen&&!ctl.nextRetry);
    remove(ctl,cold);
    ctl.stop(device);
    assert(!live);
    unsigned before=created;
    ctl.start(physical,device,false);
    assert(ctl.restored==sizeof(Blob)&&ctl.implicit->mask==3&&imports==1);
    assert(created==before+1&&live==1&&!ctl.archive);
    auto warm=add(ctl);
    assert(warm->mask==3&&imports==1&&!ctl.archive);
    compile(ctl,4,warm);
    remove(ctl,warm);
    assert(ctl.archive->mask==7);
    ctl.snapshot();
    ctl.stop(device);
    assert(!live);
    ctl.start(physical,device,false);
    assert(ctl.implicit->mask==7);
    failMerge=true;
    auto skipped=add(ctl);
    assert(!skipped->mask&&ctl.tracked.size()==1);
    compile(ctl,8,skipped);
    remove(ctl,skipped);
    assert(ctl.dirtyGen==0);
    ctl.stop(device);
    failImport=true;
    ctl.start(physical,device,false);
    assert(!ctl.restored&&!ctl.implicit->mask&&!ctl.previousSize&&!ctl.previousSum);
    ctl.stop(device);
    assert(!live);
}

static void writerLifecycle(int fd){
    CompositorCache ctl;
    ctl.dir=fd;
    ctl.start(physical,device);
    assert(ctl.started&&ctl.implicit->mask==7);
    {
        std::lock_guard g(ctl.mutex);
        assert(ctl.quietPeriod()==ctl.idleQuiesceNs);
        ctl.restored=10u<<20;
        assert(ctl.quietPeriod()==3*ctl.idleQuiesceNs);
    }
    unsigned before=writes;
    compile(ctl,8);
    ctl.snapshot(false);
    assert(writes==before);
    failMerge=true;
    due(ctl);
    waitUntil([&]{std::lock_guard g(ctl.mutex);return ctl.nextRetry!=0;});
    assert(writes==before);
    blockRead=true;
    due(ctl);
    waitUntil([]{return reading.load();});
    // A new generation must not be marked saved by an older snapshot.
    compile(ctl,16);
    blockRead=false;
    waitUntil([&]{std::lock_guard g(ctl.mutex);return ctl.savedGen==1&&!ctl.activeUsers;});
    assert(writes==before+1&&ctl.dirtyGen==2);
    due(ctl);
    waitUntil([&]{std::lock_guard g(ctl.mutex);return ctl.savedGen==2&&!ctl.activeUsers;});
    assert(writes==before+2);
    VkPipelineCache held{};
    assert(ctl.use(device,held));
    auto closing=std::async(std::launch::async,[&]{ctl.stop(device);});
    waitUntil([&]{std::lock_guard g(ctl.mutex);return ctl.stopping;});
    VkPipelineCache refused{};
    assert(!ctl.use(device,refused)&&!refused);
    held->mask|=32;
    ctl.compiled(device,held);
    closing.get();
    assert(!live&&writes==before+3);
    ctl.start(physical,device);
    assert(ctl.implicit->mask==63&&!ctl.archive);
    ctl.stop(device);
    assert(!live);
}

static void sharedWorkers(int fd){
    CompositorCache a,b;
    a.dir=b.dir=fd;
    a.configure(true);b.configure(true);
    a.restored=12u<<20;
    assert(a.quietPeriod()==a.idleQuiesceNs);
    a.start(physical,device,false);b.start(physical,device,false);
    compile(a,1);compile(b,2);
    a.snapshot();
    b.snapshot();
    assert(b.archive->mask==3);
    a.stop(device);b.stop(device);
    a.start(physical,device,false);
    assert(a.implicit->mask==3);
    a.stop(device);
    assert(!live);
    assert(!unlinkat(fd,a.file,0));
    assert(!unlinkat(fd,a.lockName,0));
}
int main(){
    char path[]="./pixel-cache-XXXXXX";
    assert(mkdtemp(path));
    int dir=open(path,O_RDONLY|O_DIRECTORY|O_CLOEXEC);
    assert(dir>=0);
    lazyRestore(dir);
    writerLifecycle(dir);
    sharedWorkers(dir);
    assert(!unlinkat(dir,"renderer-v1.bin",0));
    close(dir);
    assert(!rmdir(path));
    puts("Pipeline cache OK: single import, lazy archive, retries, concurrent compile/stop, peer merge");
}
