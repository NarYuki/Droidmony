// Runs as an ordinary Android child with its own Vulkan loader. The peer
// sends typed IDs. It never supplies native handles, addresses or callbacks.
#include "wire.h"
#include <android/log.h>
#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <unordered_map>
#include <vector>
#include <pthread.h>
#include <stdio.h>
#include <time.h>
#include <sys/prctl.h>
#include <sys/resource.h>

#define LOG(...) __android_log_print(ANDROID_LOG_INFO,"PixelVk",__VA_ARGS__)
#define WARN(...) __android_log_print(ANDROID_LOG_WARN,"PixelVk",__VA_ARGS__)
#include "cache.h"
#include "handles.h"
static CompositorCache cache;
static bool extension(const char*,bool);

struct ReadGuard {
    pthread_rwlock_t* l;
    explicit ReadGuard(pthread_rwlock_t& m):l(&m){pthread_rwlock_rdlock(l);}
    ~ReadGuard(){pthread_rwlock_unlock(l);}
};
struct WriteGuard {
    pthread_rwlock_t* l;
    explicit WriteGuard(pthread_rwlock_t& m):l(&m){pthread_rwlock_wrlock(l);}
    ~WriteGuard(){pthread_rwlock_unlock(l);}
};

struct Object {
    uint64_t value;
    Kind kind;
    VkInstance instance;
    VkDevice device;
    uint64_t pool;
};
static pthread_rwlock_t objectLock=PTHREAD_RWLOCK_INITIALIZER;
static std::atomic<uint64_t> dispatchGeneration{1};
static HandleTable<Object> objects;
static void dropChildren(Kind kind,uint64_t pool,VkDevice d,VkInstance i){
    WriteGuard guard(objectLock);
    objects.drop([&](const Object& o){
        return o.instance==i && (!d||o.device==d) &&
               (kind==K_Unknown || (o.kind==kind&&o.pool==pool));
    });
}
static Kind objectKind(VkObjectType t){
    switch(t){
        case VK_OBJECT_TYPE_INSTANCE:return K_Instance;
        case VK_OBJECT_TYPE_PHYSICAL_DEVICE:return K_PhysicalDevice;
        case VK_OBJECT_TYPE_DEVICE:return K_Device;
        case VK_OBJECT_TYPE_QUEUE:return K_Queue;
        case VK_OBJECT_TYPE_SEMAPHORE:return K_Semaphore;
        case VK_OBJECT_TYPE_COMMAND_BUFFER:return K_CommandBuffer;
        case VK_OBJECT_TYPE_FENCE:return K_Fence;
        case VK_OBJECT_TYPE_DEVICE_MEMORY:return K_DeviceMemory;
        case VK_OBJECT_TYPE_BUFFER:return K_Buffer;
        case VK_OBJECT_TYPE_IMAGE:return K_Image;
        case VK_OBJECT_TYPE_EVENT:return K_Event;
        case VK_OBJECT_TYPE_QUERY_POOL:return K_QueryPool;
        case VK_OBJECT_TYPE_BUFFER_VIEW:return K_BufferView;
        case VK_OBJECT_TYPE_IMAGE_VIEW:return K_ImageView;
        case VK_OBJECT_TYPE_SHADER_MODULE:return K_ShaderModule;
        case VK_OBJECT_TYPE_PIPELINE_CACHE:return K_PipelineCache;
        case VK_OBJECT_TYPE_PIPELINE_LAYOUT:return K_PipelineLayout;
        case VK_OBJECT_TYPE_RENDER_PASS:return K_RenderPass;
        case VK_OBJECT_TYPE_PIPELINE:return K_Pipeline;
        case VK_OBJECT_TYPE_DESCRIPTOR_SET_LAYOUT:return K_DescriptorSetLayout;
        case VK_OBJECT_TYPE_SAMPLER:return K_Sampler;
        case VK_OBJECT_TYPE_DESCRIPTOR_POOL:return K_DescriptorPool;
        case VK_OBJECT_TYPE_DESCRIPTOR_SET:return K_DescriptorSet;
        case VK_OBJECT_TYPE_FRAMEBUFFER:return K_Framebuffer;
        case VK_OBJECT_TYPE_COMMAND_POOL:return K_CommandPool;
        case VK_OBJECT_TYPE_SAMPLER_YCBCR_CONVERSION:return K_SamplerYcbcrConversion;
        case VK_OBJECT_TYPE_DESCRIPTOR_UPDATE_TEMPLATE:return K_DescriptorUpdateTemplate;
        case VK_OBJECT_TYPE_PRIVATE_DATA_SLOT:return K_PrivateDataSlot;
        default:return K_Unknown;
    }
}

struct Pages {
    int fd=-1;
    uint64_t size=0;
    void*cpu=MAP_FAILED;
    bool make(uint64_t n){
        if(!n||n>(2ull<<30))return false;
        size=n;
        fd=sharedPages("msh-mapped",n);
        if(fd<0)return false;
        cpu=mmap(nullptr,n,PROT_READ|PROT_WRITE,MAP_SHARED,fd,0);
        return cpu!=MAP_FAILED;
    }
    ~Pages(){
        if(cpu!=MAP_FAILED)munmap(cpu,size);
        if(fd>=0)close(fd);
    }
};
// G715 exports four native memory types. Two extra buffer-only views use
// page-aligned, cached, imported host allocations. Keep image memory native.
static constexpr unsigned cached=4, coherent=5, nativeCached=2;
struct Allocation {
    VkDevice device=VK_NULL_HANDLE;
    uint64_t size=0,alignedSize=0,offset=0,length=0,pagePad=0,gpuMapOffset=0;
    uint32_t type=0;
    bool gpuWrite=false;
    bool emulateCoherent=false;
    bool hostMapped=false;
    bool guestMapped=false;
    bool inActiveAuto=false;
    void*gpu=nullptr;
    void*hostPtr=nullptr;
    std::unique_ptr<Pages> pages;
    bool direct() const {return type==cached||type==coherent;}
    bool automatic() const {return type==coherent||type==0||emulateCoherent;}
    void copy(bool upload,VkDeviceSize start=0,VkDeviceSize bytes=VK_WHOLE_SIZE){
        if(direct()||!gpu||!pages||start>=offset+length)return;
        auto end=bytes>size-start?size:start+bytes;
        auto from=std::max(start,offset),to=std::min(end,offset+length);
        if(from>=to)return;
        auto*a=(uint8_t*)pages->cpu+pagePad+(from-offset);
        auto*b=(uint8_t*)gpu+(from-gpuMapOffset);
        if(upload)memcpy(b,a,to-from);else memcpy(a,b,to-from);
    }
};
struct BufferInfo {
    VkDevice device=VK_NULL_HANDLE;
    bool gpuWrite=false;
    bool external=false;
};
struct DeviceInfo {
    VkDeviceSize nonCoherentAtomSize=64;
    VkDeviceSize minMemoryMapAlignment=64;
    std::vector<VkDeviceMemory> activeAuto;
};
static bool bufferGpuWritable(const VkBufferCreateInfo* info){
    if(!info)return true;
    constexpr VkBufferUsageFlags writeBits=
        VK_BUFFER_USAGE_TRANSFER_DST_BIT|
        VK_BUFFER_USAGE_STORAGE_BUFFER_BIT|
        VK_BUFFER_USAGE_STORAGE_TEXEL_BUFFER_BIT|
        VK_BUFFER_USAGE_TRANSFORM_FEEDBACK_BUFFER_BIT_EXT|
        VK_BUFFER_USAGE_TRANSFORM_FEEDBACK_COUNTER_BUFFER_BIT_EXT|
        VK_BUFFER_USAGE_ACCELERATION_STRUCTURE_STORAGE_BIT_KHR|
        VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT;
    for(auto* q=(const VkBaseInStructure*)info->pNext;q;q=q->pNext){
        if(q->sType==VK_STRUCTURE_TYPE_BUFFER_USAGE_FLAGS_2_CREATE_INFO_KHR){
            auto* u2=(const VkBufferUsageFlags2CreateInfoKHR*)q;
            constexpr uint64_t knownReadOnly=
                VK_BUFFER_USAGE_2_TRANSFER_SRC_BIT_KHR|
                VK_BUFFER_USAGE_2_UNIFORM_TEXEL_BUFFER_BIT_KHR|
                VK_BUFFER_USAGE_2_UNIFORM_BUFFER_BIT_KHR|
                VK_BUFFER_USAGE_2_INDEX_BUFFER_BIT_KHR|
                VK_BUFFER_USAGE_2_VERTEX_BUFFER_BIT_KHR|
                VK_BUFFER_USAGE_2_INDIRECT_BUFFER_BIT_KHR|
                VK_BUFFER_USAGE_2_CONDITIONAL_RENDERING_BIT_EXT;
            return (u2->usage & ~knownReadOnly)!=0;
        }
    }
    return (info->usage&writeBits)!=0;
}
static VkMappedMemoryRange alignMappedRange(VkDeviceMemory mem,VkDeviceSize off,VkDeviceSize len,
                                            VkDeviceSize allocSize,VkDeviceSize atom){
    VkMappedMemoryRange r{VK_STRUCTURE_TYPE_MAPPED_MEMORY_RANGE};
    r.memory=mem;
    if(!atom)atom=1;
    VkDeviceSize end=(len==VK_WHOLE_SIZE||len>allocSize-off)?allocSize:(off+len);
    VkDeviceSize begin=off-(off%atom);
    VkDeviceSize rem=end%atom;
    if(rem){
        VkDeviceSize pad=atom-rem;
        end=(pad>allocSize-end)?allocSize:(end+pad);
    }
    r.offset=begin;
    r.size=(end>=allocSize)?VK_WHOLE_SIZE:(end-begin);
    return r;
}
static std::mutex memoryLock;
static std::condition_variable syncCv;
static uint32_t syncInFlight=0;
static std::atomic<uint32_t> activeAutoCount{0};
static std::atomic<uint32_t> activeIndirectCount{0};
static std::unordered_map<VkDeviceMemory,Allocation> allocations;
static std::unordered_map<VkBuffer,BufferInfo> buffers;
static std::unordered_map<VkDevice,DeviceInfo> deviceInfos;
static std::unordered_map<VkDevice,PFN_vkGetMemoryHostPointerPropertiesEXT> hostPtrProcs;

static VkDeviceSize deviceAtomLocked(VkDevice d){
    auto it=deviceInfos.find(d);
    return it!=deviceInfos.end()?it->second.nonCoherentAtomSize:64;
}
static void addActiveAutoLocked(VkDevice d,VkDeviceMemory mem,Allocation& a){
    if(a.inActiveAuto)return;
    deviceInfos[d].activeAuto.push_back(mem);
    a.inActiveAuto=true;
    activeAutoCount.fetch_add(1,std::memory_order_release);
}
static void removeActiveAutoLocked(VkDevice d,VkDeviceMemory mem,Allocation& a){
    if(!a.inActiveAuto)return;
    auto it=deviceInfos.find(d);
    if(it!=deviceInfos.end()){
        auto& v=it->second.activeAuto;
        for(size_t i=0;i<v.size();++i)if(v[i]==mem){
            v[i]=v.back();v.pop_back();break;
        }
    }
    a.inActiveAuto=false;
    activeAutoCount.fetch_sub(1,std::memory_order_release);
}

// Reuse recently freed page-aligned host memfds within the same process to avoid
// repeated memfd_create/ftruncate/mmap/munmap + zero-page-fault churn on transient
// staging buffers (bounded best-fit within 25% or 64 KiB waste).
static constexpr size_t kPagePoolMaxItems = 48;
static constexpr uint64_t kPagePoolMaxEach = 4ull << 20;
static constexpr uint64_t kPagePoolMaxBytes = 24ull << 20;
static std::vector<std::unique_ptr<Pages>> pagePool;
static uint64_t pagePoolBytes = 0;

static std::unique_ptr<Pages> acquirePages(uint64_t size){
    {
        std::lock_guard guard(memoryLock);
        uint64_t maxCap=std::max<uint64_t>(size+(uint64_t(64)<<10),size+(size>>2));
        size_t best=pagePool.size();
        for(size_t i=0;i<pagePool.size();++i){
            uint64_t ps=pagePool[i]->size;
            if(ps>=size && ps<=maxCap){
                if(best==pagePool.size()||ps<pagePool[best]->size){
                    best=i;
                    if(ps==size)break;
                }
            }
        }
        if(best<pagePool.size()){
            auto p=std::move(pagePool[best]);
            pagePool[best]=std::move(pagePool.back());
            pagePool.pop_back();
            pagePoolBytes-=p->size;
            return p;
        }
    }
    auto p=std::make_unique<Pages>();
    if(!p->make(size))return nullptr;
    return p;
}

static void recyclePages(std::unique_ptr<Pages> p){
    if(!p||p->fd<0||p->cpu==MAP_FAILED||p->size>kPagePoolMaxEach)return;
    std::lock_guard guard(memoryLock);
    if(pagePool.size()>=kPagePoolMaxItems||pagePoolBytes+p->size>kPagePoolMaxBytes)return;
    pagePoolBytes+=p->size;
    pagePool.push_back(std::move(p));
}

#if PIXEL_VK_STATS
// Optional performance diagnostics. Timings, counts and API names only.
static uint64_t nanos(){
    timespec t; clock_gettime(CLOCK_MONOTONIC,&t);
    return (uint64_t)t.tv_sec*1000000000ull+t.tv_nsec;
}
struct Metrics {
    uint64_t start=nanos(),cpu=0,sync=0,bytes=0,traffic=0;
    unsigned fast=0,packets=0,commands=0,submits=0,copies=0,fastBatches=0;
    struct Op {unsigned count;uint64_t total;};
    Op ops[OP_Count]{};
    unsigned singles[OP_Count]{};
    void account(uint64_t begin,uint32_t b) {
        uint64_t now=nanos();
        cpu+=now-begin;traffic+=b;++packets;
        if(now-start<900000000ull)return;
        if(commands>120||submits>10){
            char list[670]={};
            if(packets>4000){
                size_t n=0;
                for(unsigned k=0;k<13 && n+58<sizeof(list);k++){
                    unsigned best=0;
                    for(unsigned i=1;i<OP_Count;i++)if(singles[i]>singles[best])best=i;
                    if(!best)break;
                    n+=snprintf(list+n,sizeof(list)-n," %.42s/%u",opNames[best],singles[best]);
                    singles[best]=0;
                }
                LOG("single %u%s",packets,list);
            }
            size_t len=0;
            for(unsigned k=0;k<9 && len+74<sizeof(list);++k){
                unsigned best=0;
                for(unsigned i=1;i<OP_Count;i++)
                    if(k<5 ? ops[i].total>ops[best].total : ops[i].count>ops[best].count)best=i;
                if(!best)break;
                len+=snprintf(list+len,sizeof(list)-len," %.42s:%u/%llu",opNames[best],
                    ops[best].count,(unsigned long long)(ops[best].total/1000));
                ops[best]={};
            }
            LOG("perf %llums pkt=%u KB=%llu cmds=%u submits=%u hostUs=%llu syncUs=%llu ranges=%u MB=%llu quick=%u fb=%u%s",
                (unsigned long long)((now-start)/1000000),packets,(unsigned long long)(traffic>>10),commands,submits,
                (unsigned long long)(cpu/1000),(unsigned long long)(sync/1000),copies,
                (unsigned long long)(bytes>>20),fast,fastBatches,list);
        }
        *this=Metrics{};
    }
};
#endif

struct Wire:Cursor {
#if PIXEL_VK_STATS
    Metrics metrics;
#endif
    struct Output {size_t offset,size;};
    struct Pointer {void*field;void*old;};
    struct Handles {uint64_t*addr;size_t count;Kind kind;uint32_t*bound;};
    std::vector<Output> outputs;
    std::vector<Pointer> pointers;
    std::vector<Handles> handles;
    std::vector<uint64_t> removed;
    std::vector<const char*> enabled;
    std::vector<VkMappedMemoryRange> syncRanges;
    VkDevice flushDevice=VK_NULL_HANDLE;
    std::vector<VkMappedMemoryRange> pendingFlushes;
    int64_t flushPending(){
        if(pendingFlushes.empty())return VK_SUCCESS;
        VkDevice d=flushDevice;
        flushDevice=VK_NULL_HANDLE;
        std::sort(pendingFlushes.begin(),pendingFlushes.end(),[](const VkMappedMemoryRange& x,const VkMappedMemoryRange& y){
            if(x.memory!=y.memory)return (uint64_t)x.memory<(uint64_t)y.memory;
            return x.offset<y.offset;
        });
        size_t out=0;
        for(size_t i=0;i<pendingFlushes.size();i++){
            auto r=pendingFlushes[i];
            if(out && pendingFlushes[out-1].memory==r.memory && !pendingFlushes[out-1].pNext && !r.pNext){
                auto& prev=pendingFlushes[out-1];
                if(prev.size==VK_WHOLE_SIZE)continue;
                if(prev.size<=UINT64_MAX-prev.offset){
                    uint64_t prevEnd=prev.offset+prev.size;
                    // Merge only overlapping or strictly adjacent ranges (never bridge unrequested gaps).
                    if(r.offset<=prevEnd){
                        if(r.size==VK_WHOLE_SIZE){prev.size=VK_WHOLE_SIZE;continue;}
                        if(r.size<=UINT64_MAX-r.offset){
                            uint64_t rEnd=r.offset+r.size;
                            if(rEnd>prevEnd)prev.size=rEnd-prev.offset;
                            continue;
                        }
                    }
                }
            }
            pendingFlushes[out++]=r;
        }
        VkResult res=vkFlushMappedMemoryRanges(d,(uint32_t)out,pendingFlushes.data());
        pendingFlushes.clear();
        return res;
    }
    uint8_t* shared=nullptr;
    VkInstance instance=nullptr;
    VkDevice device=nullptr;
    VkPhysicalDevice physical=nullptr;
    uint64_t parent=0;
    Files request,reply;
    unsigned taken=0,consumeMask=0;
    unsigned op=0;
    int*outFile=nullptr;
    uint64_t transfer=0;
    bool absolute=false;
    bool cacheHeld=false;
    VkExternalMemoryBufferCreateInfo hostBuffer{};
    VkImportMemoryHostPointerInfoEXT imported{};
    Allocation created;
    std::unique_ptr<Pages> freedPages;
    uint64_t packets=0,calls=0,submits=0;
    void begin(unsigned cmd){
        op=cmd;
        instance=nullptr;device=nullptr;physical=nullptr;parent=0;
        outputs.clear();pointers.clear();handles.clear();removed.clear();enabled.clear();
        consumeMask=0;outFile=nullptr;depth=0;cacheHeld=false;
        ++calls;
    }
    void beginFast(unsigned cmd){
        op=cmd;
        instance=nullptr;device=nullptr;physical=nullptr;parent=0;
        depth=0;
        ++calls;
    }
    void* block(void*field,size_t count,size_t stride,bool output){
        if(!more(field))return nullptr;
        if(!count){assign(field,nullptr);return nullptr;}
        if(!stride || count>capacity/stride){ok=false;return nullptr;}
        auto off=pos;
        auto size=count*stride;
        void*p=take(size);
        if(!p)return nullptr;
        // A pointer needs restoring only when it can be inside a block
        // that is copied back. Such a block was registered by its parent
        // before we reached this field. Input-only calls return no bytes.
        if(!outputs.empty())pointers.push_back({field,pointer(field)});
        assign(field,p);
        if(output)outputs.push_back({off,size});
        return p;
    }
    VkStructureType peek(void*){
        if(!ok || pos+sizeof(VkStructureType)>limit){ok=false;return VK_STRUCTURE_TYPE_MAX_ENUM;}
        return *reinterpret_cast<VkStructureType*>(base+pos);
    }
    bool skip(void*){ok=false;return false;}
    void string(void*field){
        if(!more(field))return;
        auto*n=(uint64_t*)take(8);
        if(!n||!*n||*n>65536){ok=false;return;}
        auto*s=(char*)block(field,*n,1,false);
        if(!s||s[*n-1])ok=false;
    }
    template<class T> void handle(T& h,Kind k,bool){
        if(!h||!ok)return;
        // Caller holds objectLock rdlock across all lookups in the argument tree.
        auto id=(uint64_t)h;
        auto*it=objects.get(id);
        if(!it||it->kind!=k){
            WARN("invalid %u id %llu in %s",unsigned(k),(unsigned long long)id,opNames[op]);
            ok=false;h=nullptr;return;
        }
        const auto&o=*it;
        if((instance && instance!=o.instance)||(device && o.device && device!=o.device)){
            ok=false;h=nullptr;return;
        }
        instance=o.instance;
        if(o.device)device=o.device;
        if(k==K_PhysicalDevice)physical=(VkPhysicalDevice)o.value;
        if((op==OP_FreeCommandBuffers&&k==K_CommandBuffer)||
           (op==OP_FreeDescriptorSets&&k==K_DescriptorSet))removeLater(id);
        h=(T)o.value;
    }
    void removeLater(uint64_t id){if(id)removed.push_back(id);}
    template<class T> void returnHandles(T*p,size_t n,Kind k,bool){
        memset(p,0,n*sizeof(T));
        handles.push_back({(uint64_t*)p,n,k,nullptr});
    }
    void group(uint32_t& count,VkPhysicalDevice*p){
        memset(p,0,sizeof(*p)*VK_MAX_DEVICE_GROUP_SIZE);
        handles.push_back({(uint64_t*)p,VK_MAX_DEVICE_GROUP_SIZE,K_PhysicalDevice,&count});
    }
    uint64_t newHandle(uint64_t value,Kind k){
        if(!value)return 0;
        if(k==K_PhysicalDevice || k==K_Queue){
            auto found=objects.find([&](const Object& o){
                return o.kind==k&&o.value==value&&o.instance==instance&&o.device==device;
            });
            if(found)return found;
        }
        auto id=objects.add(Object{value,k,k==K_Instance?(VkInstance)value:instance,
                                  k==K_Device?(VkDevice)value:device,parent});
        if(!id)ok=false;
        return id;
    }
    void inFd(int&fd,bool consume){
        if(fd<0)return;
        if(taken>=request.count){ok=false;return;}
        if(consume)consumeMask|=1u<<taken;
        fd=request.fds[taken++];
    }
    void outFd(void*field){
        outFile=(int*)block(field,1,sizeof(int),false);
        if(outFile)*outFile=-1;
    }
    uint64_t lastGeneration=0;
    VkDevice lastDevice=nullptr;
    VkInstance lastInstance=nullptr;
    PFN_vkVoidFunction procs[OP_Count]{};
    PFN_vkVoidFunction function(const char*name,const char*alias){
        // Vulkan dispatch pointers are valid for the requesting device
        // (or instance). Clear the per-channel table if the owner changes
        // or a handle might have been recycled on another channel.
        auto generation=dispatchGeneration.load(std::memory_order_acquire);
        if(generation!=lastGeneration || device!=lastDevice || instance!=lastInstance){
            memset(procs,0,sizeof procs);
            lastGeneration=generation;lastDevice=device;lastInstance=instance;
        }
        if(procs[op])return procs[op];
        auto find=[&](const char*s){
            return device?vkGetDeviceProcAddr(device,s):vkGetInstanceProcAddr(instance,s);
        };
        auto p=find(name);
        procs[op]=!p&&alias?find(alias):p;
        return procs[op];
    }
    int64_t missing(unsigned i){
        WARN("entry unavailable %s",opNames[i]);
        return VK_ERROR_EXTENSION_NOT_PRESENT;
    }
    VkResult extensions(VkPhysicalDevice gpu,const char*layer,uint32_t*n,VkExtensionProperties*dst){
        if(!n)return VK_ERROR_INITIALIZATION_FAILED;
        if(layer)return VK_ERROR_LAYER_NOT_PRESENT;
        auto enumerate=[&](uint32_t*p,VkExtensionProperties*e){
            return gpu?vkEnumerateDeviceExtensionProperties(gpu,nullptr,p,e):
                       vkEnumerateInstanceExtensionProperties(nullptr,p,e);
        };
        uint32_t count=0;
        auto r=enumerate(&count,nullptr);if(r)return r;
        std::vector<VkExtensionProperties> orig(count);
        if((r=enumerate(&count,orig.data())))return r;
        unsigned returned=0;
        for(auto& prop:orig)if(extension(prop.extensionName,gpu!=VK_NULL_HANDLE)){
            if(dst&&returned>=*n)return VK_INCOMPLETE;
            if(dst)dst[returned]=prop;
            ++returned;
        }
        *n=returned;
        return VK_SUCCESS;
    }
    void finish(int64_t r){
        if(!r){
            for(unsigned j=0;j<taken;j++)if(consumeMask&(1u<<j))request.fds[j]=-1;
            if(outFile&&*outFile>=0&&!reply.put(*outFile)){close(*outFile);ok=false;}
        }
        if(r!=VK_SUCCESS && r!=VK_INCOMPLETE && r!=VK_PIPELINE_COMPILE_REQUIRED){
            if(r<0 && r!=-11 && r!=VK_ERROR_OUT_OF_POOL_MEMORY && r!=VK_ERROR_FRAGMENTED_POOL)WARN("%s returned %lld",opNames[op],(long long)r);
            return;
        }
        if(!handles.empty()||!removed.empty()){
            WriteGuard guard(objectLock);
            for(auto id:removed)objects.erase(id);
            for(auto h:handles){
                size_t n=h.bound?std::min<size_t>(*h.bound,h.count):h.count;
                for(size_t j=0;j<n;j++)h.addr[j]=newHandle(h.addr[j],h.kind);
            }
        }
        // Keep the guest's pointer values unchanged, also in output pNext chains.
        for(auto&p:pointers)assign(p.field,p.old);
        for(auto&out:outputs)memcpy(shared+out.offset,base+out.offset,out.size);
    }
    VkResult map(VkDevice d,VkDeviceMemory mem,VkDeviceSize off,VkDeviceSize size,
                 VkMemoryMapFlags flags,const void* pNext){
        bool guestHasMapping=shared&&(exchangeAt(shared).map.flags&MapResult::Persistent)!=0;
        if(shared)exchangeAt(shared).map={};
        bool canPersist=false,alreadyHostMapped=false,reattachFd=false,isDirect=false,isCoherent=false,needInv=false;
        VkDeviceSize logicalSize=0,alignedSize=0,atom=64;
        uint32_t memType=0;
        int dupFd=-1;
        {
            std::unique_lock guard(memoryLock);
            auto it=allocations.find(mem);
            if(it==allocations.end())return VK_ERROR_MEMORY_MAP_FAILED;
            auto&a=it->second;
            if(a.device!=d||a.guestMapped||off>=a.size)return VK_ERROR_MEMORY_MAP_FAILED;
            if(size==VK_WHOLE_SIZE)size=a.size-off;
            if(!size||size>a.size-off)return VK_ERROR_MEMORY_MAP_FAILED;
            atom=deviceAtomLocked(d);
            isDirect=a.direct();
            isCoherent=(a.type==coherent);
            logicalSize=a.size;
            alignedSize=a.alignedSize?a.alignedSize:a.size;
            memType=a.type;
            canPersist=isDirect&&!flags&&!pNext;
            alreadyHostMapped=canPersist&&a.hostMapped;
            if(alreadyHostMapped){
                if(!guestHasMapping){
                    // Previous guest mmap failed or guest lacks cached mapping: resend fd.
                    dupFd=fcntl(a.pages->fd,F_DUPFD_CLOEXEC,3);
                    if(dupFd<0)return VK_ERROR_TOO_MANY_OBJECTS;
                    reattachFd=true;
                }
                a.offset=off;a.length=size;a.guestMapped=true;a.gpu=a.hostPtr;
                if(isCoherent)addActiveAutoLocked(d,mem,a);
                needInv=isCoherent&&(a.gpuWrite||reattachFd);
                if(needInv)++syncInFlight;
            }else if(canPersist){
                dupFd=fcntl(a.pages->fd,F_DUPFD_CLOEXEC,3);
                if(dupFd<0)return VK_ERROR_TOO_MANY_OBJECTS;
                // Reserve mapping in progress while releasing memoryLock for driver call.
                a.guestMapped=true;
                ++syncInFlight;
            }else{
                // Non-direct or non-zero flags/pNext: standard per-map path.
                if(isDirect&&a.hostMapped){
                    syncCv.wait(guard,[]{return syncInFlight==0;});
                    it=allocations.find(mem);
                    if(it==allocations.end()||it->second.device!=d||it->second.guestMapped)
                        return VK_ERROR_MEMORY_MAP_FAILED;
                    auto&a2=it->second;
                    if(a2.hostMapped){
                        a2.hostMapped=false;a2.hostPtr=nullptr;a2.gpu=nullptr;
                        vkUnmapMemory(d,mem);
                    }
                }
                auto&aCur=allocations.at(mem);
                uint64_t pad=isDirect?0u:(off&4095ull);
                if(!isDirect){
                    aCur.pages=std::make_unique<Pages>();
                    if(size>(2ull<<30)-pad||!aCur.pages->make(size+pad))return VK_ERROR_OUT_OF_HOST_MEMORY;
                }
                int f=fcntl(aCur.pages->fd,F_DUPFD_CLOEXEC,3);
                if(f<0){if(!isDirect)aCur.pages.reset();return VK_ERROR_TOO_MANY_OBJECTS;}
                VkDeviceSize mapOff=off,mapLen=size;
                if(aCur.emulateCoherent){
                    // Ensure native vkMapMemory covers the full atom-aligned range
                    // used by flush/invalidate (VUID-VkMappedMemoryRange-memory-00684).
                    auto mr=alignMappedRange(mem,off,size,aCur.size,atom);
                    mapOff=mr.offset;
                    mapLen=(mr.size==VK_WHOLE_SIZE)?(aCur.size-mr.offset):mr.size;
                }
                void*p=nullptr;
                VkResult r=VK_SUCCESS;
                if(pNext){
                    auto fn2=(PFN_vkMapMemory2KHR)vkGetDeviceProcAddr(d,"vkMapMemory2");
                    if(!fn2)fn2=(PFN_vkMapMemory2KHR)vkGetDeviceProcAddr(d,"vkMapMemory2KHR");
                    if(!fn2){close(f);if(!isDirect)aCur.pages.reset();return VK_ERROR_EXTENSION_NOT_PRESENT;}
                    VkMemoryMapInfoKHR mi{VK_STRUCTURE_TYPE_MEMORY_MAP_INFO_KHR,pNext,flags,mem,mapOff,mapLen};
                    r=fn2(d,&mi,&p);
                }else{
                    r=vkMapMemory(d,mem,mapOff,mapLen,flags,&p);
                }
                if(r||!reply.put(f)){
                    close(f);
                    if(!r)vkUnmapMemory(d,mem);
                    if(!isDirect)aCur.pages.reset();
                    return r?r:VK_ERROR_MEMORY_MAP_FAILED;
                }
                aCur.offset=off;aCur.length=size;aCur.pagePad=pad;aCur.gpuMapOffset=mapOff;aCur.gpu=p;aCur.guestMapped=true;
                if(!isDirect)activeIndirectCount.fetch_add(1,std::memory_order_release);
                if(aCur.automatic())addActiveAutoLocked(d,mem,aCur);
                if(isCoherent){
                    auto range=alignMappedRange(mem,off,size,alignedSize,atom);
                    vkInvalidateMappedMemoryRanges(d,1,&range);
                }else{
                    if(aCur.emulateCoherent){
                        auto range=alignMappedRange(mem,off,size,aCur.size,atom);
                        vkInvalidateMappedMemoryRanges(d,1,&range);
                    }
                    aCur.copy(false);
                }
                transfer=size;absolute=isDirect;
                return VK_SUCCESS;
            }
        }
        if(alreadyHostMapped){
            if(reattachFd&&!reply.put(dupFd)){
                close(dupFd);
                std::lock_guard guard(memoryLock);
                auto it=allocations.find(mem);
                if(it!=allocations.end()){
                    removeActiveAutoLocked(d,mem,it->second);
                    it->second.guestMapped=false;
                }
                if(needInv&&--syncInFlight==0)syncCv.notify_all();
                return VK_ERROR_MEMORY_MAP_FAILED;
            }
            if(needInv){
                auto range=alignMappedRange(mem,off,size,alignedSize,atom);
                vkInvalidateMappedMemoryRanges(d,1,&range);
                std::lock_guard guard(memoryLock);
                if(--syncInFlight==0)syncCv.notify_all();
            }
            if(shared){
                exchangeAt(shared).map={logicalSize,alignedSize,memType,
                    MapResult::Persistent|(isCoherent?MapResult::Coherent:0u)};
            }
            transfer=reattachFd?alignedSize:0;absolute=true;
            return VK_SUCCESS;
        }
        // First map of a persistent direct() allocation: map full alignedSize once.
        void*p=nullptr;
        auto r=vkMapMemory(d,mem,0,alignedSize,0,&p);
        if(r||!reply.put(dupFd)){
            close(dupFd);
            if(!r)vkUnmapMemory(d,mem);
            std::lock_guard guard(memoryLock);
            auto it=allocations.find(mem);
            if(it!=allocations.end())it->second.guestMapped=false;
            if(--syncInFlight==0)syncCv.notify_all();
            return r?r:VK_ERROR_MEMORY_MAP_FAILED;
        }
        if(isCoherent){
            // First map may be a readback mapped after completion wait; invalidate.
            auto range=alignMappedRange(mem,off,size,alignedSize,atom);
            vkInvalidateMappedMemoryRanges(d,1,&range);
        }
        {
            std::lock_guard guard(memoryLock);
            auto it=allocations.find(mem);
            if(it!=allocations.end()){
                auto&a=it->second;
                a.hostMapped=true;a.hostPtr=p;a.gpu=p;
                a.offset=off;a.length=size;a.guestMapped=true;
                if(isCoherent)addActiveAutoLocked(d,mem,a);
            }
            if(--syncInFlight==0)syncCv.notify_all();
        }
        if(shared){
            exchangeAt(shared).map={logicalSize,alignedSize,memType,
                MapResult::Persistent|(isCoherent?MapResult::Coherent:0u)};
        }
        transfer=alignedSize;absolute=true;
        return VK_SUCCESS;
    }
    VkResult unmapCommon(VkDevice d,VkDeviceMemory mem,VkMemoryUnmapFlagsKHR flags,const void* pNext,bool isV2){
        bool persistent=false,needFlush=false,callNativeUnmap=false;
        VkMappedMemoryRange flRange{};
        {
            std::unique_lock guard(memoryLock);
            auto it=allocations.find(mem);
            if(it==allocations.end())return VK_SUCCESS;
            auto&a=it->second;
            if(a.device!=d)return VK_SUCCESS;
            removeActiveAutoLocked(d,mem,a);
            VkDeviceSize atom=deviceAtomLocked(d);
            VkDeviceSize alignedSize=a.alignedSize?a.alignedSize:a.size;
            if(a.direct()&&a.hostMapped&&!flags&&!pNext){
                persistent=true;
                needFlush=(a.type==coherent&&a.guestMapped);
                if(needFlush){
                    flRange=alignMappedRange(mem,a.offset,a.length,alignedSize,atom);
                    ++syncInFlight;
                }
                a.guestMapped=false;
            }else{
                syncCv.wait(guard,[]{return syncInFlight==0;});
                it=allocations.find(mem);
                if(it==allocations.end()||it->second.device!=d)return VK_SUCCESS;
                auto&a2=it->second;
                alignedSize=a2.alignedSize?a2.alignedSize:a2.size;
                if(a2.type==coherent&&a2.gpu){
                    auto range=alignMappedRange(mem,a2.offset,a2.length,alignedSize,atom);
                    vkFlushMappedMemoryRanges(a2.device,1,&range);
                }else if(a2.automatic()){
                    a2.copy(true);
                    if(a2.emulateCoherent&&a2.gpu){
                        auto range=alignMappedRange(mem,a2.offset,a2.length,a2.size,atom);
                        vkFlushMappedMemoryRanges(a2.device,1,&range);
                    }
                }
                callNativeUnmap=(a2.hostMapped||a2.gpu!=nullptr);
                if(!a2.direct()&&a2.guestMapped)activeIndirectCount.fetch_sub(1,std::memory_order_release);
                a2.gpu=nullptr;a2.hostPtr=nullptr;a2.hostMapped=false;a2.guestMapped=false;a2.pagePad=0;
                if(!a2.direct())a2.pages.reset();
            }
        }
        if(persistent){
            if(needFlush){
                vkFlushMappedMemoryRanges(d,1,&flRange);
                std::lock_guard guard(memoryLock);
                if(--syncInFlight==0)syncCv.notify_all();
            }
            return VK_SUCCESS;
        }
        if(!callNativeUnmap)return VK_SUCCESS;
        if(isV2){
            auto fn2=(PFN_vkUnmapMemory2KHR)vkGetDeviceProcAddr(d,"vkUnmapMemory2");
            if(!fn2)fn2=(PFN_vkUnmapMemory2KHR)vkGetDeviceProcAddr(d,"vkUnmapMemory2KHR");
            if(fn2){
                VkMemoryUnmapInfoKHR ui{VK_STRUCTURE_TYPE_MEMORY_UNMAP_INFO_KHR,pNext,flags,mem};
                return fn2(d,&ui);
            }
        }
        vkUnmapMemory(d,mem);
        return VK_SUCCESS;
    }
    void unmap(VkDevice d,VkDeviceMemory mem,VkMemoryUnmapFlagsKHR flags,const void* pNext){
        unmapCommon(d,mem,flags,pNext,false);
    }
    VkResult unmap2(VkDevice d,const VkMemoryUnmapInfoKHR* info){
        return unmapCommon(d,info->memory,info->flags,info->pNext,true);
    }
    void normalizeRanges(VkDevice d,uint32_t n,VkMappedMemoryRange*p){
        if(!n||!p)return;
        std::lock_guard guard(memoryLock);
        VkDeviceSize atom=deviceAtomLocked(d);
        for(unsigned j=0;j<n;j++){
            auto it=allocations.find(p[j].memory);
            if(it==allocations.end()||!it->second.direct())continue;
            auto&a=it->second;
            VkDeviceSize alignedSize=a.alignedSize?a.alignedSize:a.size;
            VkDeviceSize off=p[j].offset;
            if(off>=alignedSize)continue;
            VkDeviceSize sz=p[j].size;
            // Logical allocation tail (e.g. 100 bytes inside 4096 alignedSize) must be
            // aligned up to nonCoherentAtomSize on the host allocation (VUID-01390).
            if(sz==VK_WHOLE_SIZE){
                VkDeviceSize lim=(a.guestMapped&&off>=a.offset&&off<a.offset+a.length)
                    ?(a.offset+a.length):a.size;
                sz=(off<lim)?(lim-off):0;
            }
            auto nr=alignMappedRange(p[j].memory,off,sz,alignedSize,atom);
            p[j].offset=nr.offset;
            p[j].size=nr.size;
        }
    }
    void ranges(bool upload,uint32_t n,const VkMappedMemoryRange*p){
        if(!activeIndirectCount.load(std::memory_order_acquire))return;
        std::lock_guard guard(memoryLock);
        for(unsigned j=0;j<n;j++){
            auto it=allocations.find(p[j].memory);
            if(it!=allocations.end()&&!it->second.direct())it->second.copy(upload,p[j].offset,p[j].size);
        }
    }
    // A coherent buffer requested by the caller uses type 2 internally.
    // Maintain its cache at queue boundaries. Explicitly flushed buffers
    // use the exact ranges requested by the original Vulkan client.
    void sync(bool upload){
        if(!activeAutoCount.load(std::memory_order_acquire))return;
#if PIXEL_VK_STATS
        auto begin=nanos();
#endif
        syncRanges.clear();
        bool entered=false;
        {
            std::lock_guard guard(memoryLock);
            auto dit=deviceInfos.find(device);
            if(dit==deviceInfos.end()||dit->second.activeAuto.empty())return;
            auto atom=dit->second.nonCoherentAtomSize;
            for(auto mem:dit->second.activeAuto){
                auto it=allocations.find(mem);
                if(it==allocations.end())continue;
                auto&a=it->second;
                if(!a.guestMapped||!a.automatic())continue;
                if(!upload && a.direct() && !a.gpuWrite)continue;
#if PIXEL_VK_STATS
                ++metrics.copies;metrics.bytes+=a.length;
#endif
                if(a.direct()){
                    VkDeviceSize alignedSize=a.alignedSize?a.alignedSize:a.size;
                    syncRanges.push_back(alignMappedRange(mem,a.offset,a.length,alignedSize,atom));
                }else{
                    if(!upload&&a.emulateCoherent){
                        auto range=alignMappedRange(mem,a.offset,a.length,a.size,atom);
                        vkInvalidateMappedMemoryRanges(device,1,&range);
                    }
                    a.copy(upload);
                    if(upload&&a.emulateCoherent){
                        syncRanges.push_back(alignMappedRange(mem,a.offset,a.length,a.size,atom));
                    }
                }
            }
            if(!syncRanges.empty()){
                ++syncInFlight;
                entered=true;
            }
        }
        if(entered){
            if(upload)vkFlushMappedMemoryRanges(device,(uint32_t)syncRanges.size(),syncRanges.data());
            else vkInvalidateMappedMemoryRanges(device,(uint32_t)syncRanges.size(),syncRanges.data());
            std::lock_guard guard(memoryLock);
            if(--syncInFlight==0)syncCv.notify_all();
        }
#if PIXEL_VK_STATS
        metrics.sync+=nanos()-begin;
#endif
    }
};
#include "walk.inc"

// Validate every handle in a single argument tree against the same
// table state. Release the lock before any driver call or GPU wait.
template<class T> static bool decode(Wire& w,T& args){
    ReadGuard guard(objectLock);
    walk(w,args,false);
    return w.ok;
}

template<class T> static void before(Wire&,T&){}
template<class T> static void after(Wire&,T&,int64_t){}
static void clamp(VkPhysicalDeviceProperties& p){
    p.apiVersion=std::min(p.apiVersion,(uint32_t)VK_API_VERSION_1_3);
}
static void after(Wire&,AGetPhysicalDeviceProperties&a,int64_t){clamp(*a.pProperties);}
static void after(Wire&,AGetPhysicalDeviceProperties2&a,int64_t){clamp(a.pProperties->properties);}
static void adjust(VkPhysicalDeviceMemoryProperties&p){
    if(p.memoryTypeCount!=cached)return;
    p.memoryTypes[cached]=p.memoryTypes[nativeCached];
    p.memoryTypes[coherent]=p.memoryTypes[0];
    p.memoryTypeCount=coherent+1;
}
static void after(Wire&,AGetPhysicalDeviceMemoryProperties&a,int64_t){adjust(*a.pMemoryProperties);}
static void after(Wire&,AGetPhysicalDeviceMemoryProperties2&a,int64_t){adjust(a.pMemoryProperties->memoryProperties);}
static void before(Wire&w,ACreateDevice&a){
    VkPhysicalDeviceMemoryProperties p{};
    vkGetPhysicalDeviceMemoryProperties(a.physicalDevice,&p);
    VkPhysicalDeviceExternalMemoryHostPropertiesEXT hp{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_EXTERNAL_MEMORY_HOST_PROPERTIES_EXT};
    VkPhysicalDeviceProperties2 p2{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2,&hp};
    vkGetPhysicalDeviceProperties2(a.physicalDevice,&p2);
    LOG("physical device %s %u types host alignment %llu atom %llu",p2.properties.deviceName,
        p.memoryTypeCount,(unsigned long long)hp.minImportedHostPointerAlignment,
        (unsigned long long)p2.properties.limits.nonCoherentAtomSize);
    if(p.memoryTypeCount!=cached||!hp.minImportedHostPointerAlignment||hp.minImportedHostPointerAlignment>4096||
       p.memoryTypes[nativeCached].propertyFlags!=11||p.memoryTypes[0].propertyFlags!=7){
        w.ok=false;return;
    }
    auto*c=const_cast<VkDeviceCreateInfo*>(a.pCreateInfo);
    for(unsigned j=0;j<c->enabledExtensionCount;j++){
        auto*name=c->ppEnabledExtensionNames[j];
        if(!name||!extension(name,true)){
            WARN("unsupported extension %.100s",name?name:"(null)");w.ok=false;return;
        }
        w.enabled.push_back(name);
    }
    w.enabled.push_back(VK_EXT_EXTERNAL_MEMORY_HOST_EXTENSION_NAME);
    c->enabledExtensionCount=w.enabled.size();
    c->ppEnabledExtensionNames=w.enabled.data();
}
static void after(Wire&,ACreateDevice&a,int64_t r){
    if(!r&&a.pDevice&&*a.pDevice){
        VkPhysicalDeviceProperties props{};
        vkGetPhysicalDeviceProperties(a.physicalDevice,&props);
        {
            std::lock_guard guard(memoryLock);
            auto& di=deviceInfos[*a.pDevice];
            di.nonCoherentAtomSize=props.limits.nonCoherentAtomSize?props.limits.nonCoherentAtomSize:64;
            di.minMemoryMapAlignment=props.limits.minMemoryMapAlignment?props.limits.minMemoryMapAlignment:64;
        }
        cache.start(a.physicalDevice,*a.pDevice);
    }
}
static void before(Wire&,ADestroyDevice&a){
    cache.stop(a.device);
    std::unique_lock guard(memoryLock);
    syncCv.wait(guard,[]{return syncInFlight==0;});
    auto dit=deviceInfos.find(a.device);
    if(dit!=deviceInfos.end()){
        if(!dit->second.activeAuto.empty())
            activeAutoCount.fetch_sub((uint32_t)dit->second.activeAuto.size(),std::memory_order_release);
        deviceInfos.erase(dit);
    }
    hostPtrProcs.erase(a.device);
    for(auto it=allocations.begin();it!=allocations.end();){
        if(it->second.device==a.device){
            if(!it->second.direct()&&it->second.guestMapped)
                activeIndirectCount.fetch_sub(1,std::memory_order_release);
            it=allocations.erase(it);
        }else ++it;
    }
    for(auto it=buffers.begin();it!=buffers.end();){
        if(it->second.device==a.device)it=buffers.erase(it);else ++it;
    }
    pagePool.clear();
    pagePoolBytes=0;
}
static void after(Wire&,ACreatePipelineCache&a,int64_t r){
    if(!r&&a.pPipelineCache&&a.pCreateInfo)cache.add(a.device,*a.pPipelineCache,*a.pCreateInfo);
}
static void before(Wire&,ADestroyPipelineCache&a){cache.remove(a.device,a.pipelineCache);}
static void before(Wire&w,ACreateGraphicsPipelines&a){w.cacheHeld=cache.use(a.device,a.pipelineCache);}
static void after(Wire&w,ACreateGraphicsPipelines&a,int64_t r){cache.finish(a.device,a.pipelineCache,!r,w.cacheHeld);w.cacheHeld=false;}
static void before(Wire&w,ACreateComputePipelines&a){w.cacheHeld=cache.use(a.device,a.pipelineCache);}
static void after(Wire&w,ACreateComputePipelines&a,int64_t r){cache.finish(a.device,a.pipelineCache,!r,w.cacheHeld);w.cacheHeld=false;}
static void translatePrivateHandle(Wire&w,VkObjectType type,uint64_t& handle){
    if(!handle)return;
    Kind k=objectKind(type);
    if(k==K_Unknown){w.ok=false;handle=0;return;}
    ReadGuard guard(objectLock);
    auto*it=objects.get(handle);
    if(!it||it->kind!=k||it->instance!=w.instance||(it->device&&it->device!=w.device)){
        w.ok=false;handle=0;return;
    }
    handle=it->value;
}
static void before(Wire&w,ASetPrivateData&a){translatePrivateHandle(w,a.objectType,a.objectHandle);}
static void before(Wire&w,AGetPrivateData&a){translatePrivateHandle(w,a.objectType,a.objectHandle);}
static void before(Wire&w,ACreateInstance&a){
    auto*c=const_cast<VkInstanceCreateInfo*>(a.pCreateInfo);
    for(unsigned j=0;j<c->enabledExtensionCount;j++){
        auto*name=c->ppEnabledExtensionNames[j];
        if(!name||!extension(name,false)){w.ok=false;return;}
    }
    if(c->pApplicationInfo){
        auto*p=const_cast<VkApplicationInfo*>(c->pApplicationInfo);
        p->apiVersion=VK_API_VERSION_1_3;
    }
}
static bool external(const VkBufferCreateInfo*p){
    for(auto*q=(const VkBaseInStructure*)p->pNext;q;q=q->pNext)
        if(q->sType==VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_BUFFER_CREATE_INFO)return true;
    return false;
}
enum AllocChainKind { AllocPlain, AllocDedicatedOnly, AllocExternal };
static AllocChainKind classifyAllocChain(const VkMemoryAllocateInfo*c){
    bool dedicated=false;
    for(auto*q=(const VkBaseInStructure*)c->pNext;q;q=q->pNext){
        switch((int)q->sType){
            case VK_STRUCTURE_TYPE_MEMORY_DEDICATED_ALLOCATE_INFO: {
                auto*d=(const VkMemoryDedicatedAllocateInfo*)q;
                if(d->image!=VK_NULL_HANDLE||d->buffer!=VK_NULL_HANDLE)dedicated=true;
                break;
            }
            case VK_STRUCTURE_TYPE_IMPORT_MEMORY_FD_INFO_KHR:
            case VK_STRUCTURE_TYPE_EXPORT_MEMORY_ALLOCATE_INFO:
            case VK_STRUCTURE_TYPE_IMPORT_MEMORY_HOST_POINTER_INFO_EXT:
                return AllocExternal;
            default:break;
        }
    }
    return dedicated?AllocDedicatedOnly:AllocPlain;
}
static void hostTypes(VkMemoryRequirements&r){
    if(r.memoryTypeBits&(1u<<nativeCached))
        r.memoryTypeBits=(1u<<cached)|(1u<<coherent);
}
static void addHost(Wire&w,const VkBufferCreateInfo*info){
    if(external(info))return;
    auto*c=const_cast<VkBufferCreateInfo*>(info);
    w.hostBuffer={VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_BUFFER_CREATE_INFO,c->pNext,
                  VK_EXTERNAL_MEMORY_HANDLE_TYPE_HOST_ALLOCATION_BIT_EXT};
    c->pNext=&w.hostBuffer;
}
static void before(Wire&w,ACreateBuffer&a){addHost(w,a.pCreateInfo);}
static void before(Wire&w,AGetDeviceBufferMemoryRequirements&a){addHost(w,a.pInfo->pCreateInfo);}
// Return the exact native allocation constraints with a successful create.
// Only plain objects qualify. In particular never ask about disjoint images
// or storage backed by an Android hardware buffer before binding it.
static void after(Wire&w,ACreateBuffer&a,int64_t result){
    auto& out=exchangeAt(w.shared).requirements;
    out.kind=RequirementResult::None;
    if(result||!a.pBuffer||!*a.pBuffer||!a.pCreateInfo)return;
    bool isExt=(a.pCreateInfo->pNext!=&w.hostBuffer);
    {
        std::lock_guard guard(memoryLock);
        buffers[*a.pBuffer]={a.device,bufferGpuWritable(a.pCreateInfo),isExt};
    }
    if(isExt||a.pCreateInfo->flags||w.hostBuffer.pNext)return;
    VkMemoryRequirements m{};
    vkGetBufferMemoryRequirements(a.device,*a.pBuffer,&m);
    hostTypes(m);
    out={m.size,m.alignment,m.memoryTypeBits,RequirementResult::Buffer};
}
static void before(Wire&,ADestroyBuffer&a){
    if(!a.buffer)return;
    std::lock_guard guard(memoryLock);
    buffers.erase(a.buffer);
}
static bool isBufferExternal(VkBuffer b){
    std::lock_guard guard(memoryLock);
    auto it=buffers.find(b);
    return it!=buffers.end()&&it->second.external;
}
static void markBufferMemory(VkBuffer b,VkDeviceMemory mem){
    if(!mem)return;
    auto it=allocations.find(mem);
    if(it==allocations.end()||it->second.gpuWrite)return;
    auto bi=buffers.find(b);
    if(bi==buffers.end()||bi->second.gpuWrite)it->second.gpuWrite=true;
}
static void after(Wire&,ABindBufferMemory&a,int64_t r){
    if(r)return;
    std::lock_guard guard(memoryLock);
    markBufferMemory(a.buffer,a.memory);
}
static void after(Wire&,ABindBufferMemory2&a,int64_t r){
    if(r||!a.pBindInfos)return;
    std::lock_guard guard(memoryLock);
    for(uint32_t i=0;i<a.bindInfoCount;i++)
        markBufferMemory(a.pBindInfos[i].buffer,a.pBindInfos[i].memory);
}
static void after(Wire&,ABindImageMemory&a,int64_t r){
    if(r||!a.memory)return;
    std::lock_guard guard(memoryLock);
    auto it=allocations.find(a.memory);
    if(it!=allocations.end())it->second.gpuWrite=true;
}
static void after(Wire&,ABindImageMemory2&a,int64_t r){
    if(r||!a.pBindInfos)return;
    std::lock_guard guard(memoryLock);
    for(uint32_t i=0;i<a.bindInfoCount;i++){
        auto it=allocations.find(a.pBindInfos[i].memory);
        if(it!=allocations.end())it->second.gpuWrite=true;
    }
}
static void after(Wire&w,ACreateImage&a,int64_t result){
    auto& out=exchangeAt(w.shared).requirements;
    out.kind=RequirementResult::None;
    if(result||!a.pImage||!*a.pImage||!a.pCreateInfo||a.pCreateInfo->flags||a.pCreateInfo->pNext)return;
    VkMemoryRequirements m{};
    vkGetImageMemoryRequirements(a.device,*a.pImage,&m);
    out={m.size,m.alignment,m.memoryTypeBits,RequirementResult::Image};
}
static void after(Wire&w,AGetDeviceBufferMemoryRequirements&a,int64_t){
    if(a.pInfo&&a.pInfo->pCreateInfo&&a.pInfo->pCreateInfo->pNext==&w.hostBuffer)
        hostTypes(a.pMemoryRequirements->memoryRequirements);
}
static void after(Wire&,AGetBufferMemoryRequirements&a,int64_t){
    if(!isBufferExternal(a.buffer))hostTypes(*a.pMemoryRequirements);
}
static void after(Wire&,AGetBufferMemoryRequirements2&a,int64_t){
    if(a.pInfo&&!isBufferExternal(a.pInfo->buffer))hostTypes(a.pMemoryRequirements->memoryRequirements);
}

static void before(Wire&w,AAllocateMemory&a){
    auto*c=const_cast<VkMemoryAllocateInfo*>(a.pAllocateInfo);
    auto&v=w.created;
    v=Allocation{};v.size=c->allocationSize;v.type=c->memoryTypeIndex;v.device=w.device;
    v.gpuWrite=(v.type!=coherent);
    if(!v.direct())return;
    auto chain=classifyAllocChain(c);
    if(chain!=AllocPlain){
        // VUID-02806: never combine host pointer import with dedicated or external chains.
        // hostTypes() verified nativeCached (type 2) is supported; use it directly and
        // emulate coherence when the guest chose virtual coherent (type 5).
        v.emulateCoherent=(v.type==coherent);
        c->memoryTypeIndex=nativeCached;
        v.type=nativeCached;
        v.gpuWrite=true;
        return;
    }
    uint64_t aligned=(v.size+4095)&~4095ull;
    if(!v.size||v.size>(2ull<<30)||!(v.pages=acquirePages(aligned))){
        w.ok=false;return;
    }
    v.alignedSize=aligned;
    PFN_vkGetMemoryHostPointerPropertiesEXT f=nullptr;
    {
        std::lock_guard guard(memoryLock);
        auto it=hostPtrProcs.find(w.device);
        if(it!=hostPtrProcs.end())f=it->second;
    }
    if(!f){
        f=(PFN_vkGetMemoryHostPointerPropertiesEXT)vkGetDeviceProcAddr(w.device,"vkGetMemoryHostPointerPropertiesEXT");
        if(f){
            std::lock_guard guard(memoryLock);
            hostPtrProcs[w.device]=f;
        }
    }
    VkMemoryHostPointerPropertiesEXT props{VK_STRUCTURE_TYPE_MEMORY_HOST_POINTER_PROPERTIES_EXT};
    if(!f||f(w.device,VK_EXTERNAL_MEMORY_HANDLE_TYPE_HOST_ALLOCATION_BIT_EXT,v.pages->cpu,&props)||
       !(props.memoryTypeBits&(1u<<nativeCached))){
        recyclePages(std::move(v.pages));
        w.ok=false;return;
    }
    w.imported={VK_STRUCTURE_TYPE_IMPORT_MEMORY_HOST_POINTER_INFO_EXT,c->pNext,
                VK_EXTERNAL_MEMORY_HANDLE_TYPE_HOST_ALLOCATION_BIT_EXT,v.pages->cpu};
    c->allocationSize=aligned;
    c->memoryTypeIndex=nativeCached;
    c->pNext=&w.imported;
}
static void after(Wire&w,AAllocateMemory&a,int64_t r){
    if(!r){
        std::lock_guard guard(memoryLock);
        allocations[*a.pMemory]=std::move(w.created);
    }else{
        recyclePages(std::move(w.created.pages));
        w.created=Allocation{};
    }
}
static void before(Wire&w,AFreeMemory&a){
    w.freedPages.reset();
    if(!a.memory)return;
    bool needUnmap=false;
    {
        std::unique_lock guard(memoryLock);
        syncCv.wait(guard,[]{return syncInFlight==0;});
        auto it=allocations.find(a.memory);
        if(it!=allocations.end()){
            auto&alloc=it->second;
            removeActiveAutoLocked(a.device,a.memory,alloc);
            if(!alloc.direct()&&alloc.guestMapped)
                activeIndirectCount.fetch_sub(1,std::memory_order_release);
            needUnmap=alloc.hostMapped;
            if(alloc.direct())w.freedPages=std::move(alloc.pages);
            allocations.erase(it);
        }
    }
    if(needUnmap)vkUnmapMemory(a.device,a.memory);
}
static void after(Wire&w,AFreeMemory&,int64_t){
    if(w.freedPages)recyclePages(std::move(w.freedPages));
}
static void before(Wire&w,AFlushMappedMemoryRanges&a){
    w.ranges(true,a.memoryRangeCount,a.pMemoryRanges);
    w.normalizeRanges(a.device,a.memoryRangeCount,const_cast<VkMappedMemoryRange*>(a.pMemoryRanges));
}
static void before(Wire&w,AInvalidateMappedMemoryRanges&a){
    w.normalizeRanges(a.device,a.memoryRangeCount,const_cast<VkMappedMemoryRange*>(a.pMemoryRanges));
}
static void after(Wire&w,AInvalidateMappedMemoryRanges&a,int64_t r){
    if(!r)w.ranges(false,a.memoryRangeCount,a.pMemoryRanges);
}
static void before(Wire&w,AQueueSubmit&a){
    ++w.submits;
    for(unsigned i=0;i<a.submitCount;i++)if(a.pSubmits&&a.pSubmits[i].commandBufferCount){w.sync(true);break;}
}
static void before(Wire&w,AQueueSubmit2&a){
    ++w.submits;
    for(unsigned i=0;i<a.submitCount;i++)if(a.pSubmits&&a.pSubmits[i].commandBufferInfoCount){w.sync(true);break;}
}
static void after(Wire&w,AGetFenceStatus&,int64_t r){if(!r)w.sync(false);}
static void after(Wire&w,AWaitForFences&,int64_t r){if(!r)w.sync(false);}
static void after(Wire&w,AWaitSemaphores&,int64_t r){if(!r)w.sync(false);}
static void after(Wire&w,ADeviceWaitIdle&,int64_t r){if(!r)w.sync(false);}
static void after(Wire&w,AQueueWaitIdle&,int64_t r){if(!r)w.sync(false);}
static void before(Wire&w,AAllocateCommandBuffers&a){w.parent=(uint64_t)a.pAllocateInfo->commandPool;}
static void before(Wire&w,AAllocateDescriptorSets&a){w.parent=(uint64_t)a.pAllocateInfo->descriptorPool;}
static void after(Wire&w,ADestroyCommandPool&a,int64_t){
    dropChildren(K_CommandBuffer,(uint64_t)a.commandPool,w.device,w.instance);
}
static void after(Wire&w,ADestroyDescriptorPool&a,int64_t){
    dropChildren(K_DescriptorSet,(uint64_t)a.descriptorPool,w.device,w.instance);
}
static void after(Wire&w,AResetDescriptorPool&a,int64_t r){
    if(!r)dropChildren(K_DescriptorSet,(uint64_t)a.descriptorPool,w.device,w.instance);
}
static void after(Wire&w,ADestroyDevice&,int64_t){
    ++dispatchGeneration;
    dropChildren(K_Unknown,0,w.device,w.instance);
}
static void after(Wire&w,ADestroyInstance&,int64_t){
    ++dispatchGeneration;
    dropChildren(K_Unknown,0,nullptr,w.instance);
}
#include "host.inc"

static bool deferFlushPast(uint32_t op){
    return op==OP_FlushMappedMemoryRanges||op==OP_UpdateDescriptorSets||
        op==OP_DestroyFramebuffer||op==OP_DestroyImageView||
        op==OP_DestroyBufferView||op==OP_DestroySampler||
        op==OP_FreeDescriptorSets||op==OP_DestroyShaderModule||
        op==OP_ResetCommandPool||op==OP_ResetCommandBuffer;
}

static bool run(Wire&w,int socket){
    Packet p{};
    auto& exchange=exchangeAt(w.shared);
#if PIXEL_VK_STATS
    if(!exchange.request.receive(socket,p,w.request,&w.metrics.fast))return false;
#else
    if(!exchange.request.receive(socket,p,w.request))return false;
#endif
    if(!p.bytes||p.bytes>capacity||p.bytes%8)return false;
#if PIXEL_VK_STATS
    auto begin=nanos();
#endif
    __atomic_thread_fence(__ATOMIC_ACQUIRE);
    // The input pages are shared. Work only on the validated private copy.
    memcpy(w.base,w.shared,p.bytes);
    w.pos=0;w.taken=0;w.transfer=0;w.absolute=false;
    int64_t result=failed;
    struct FastSlot { unsigned op; void* arg; VkInstance inst; VkDevice dev; };
    FastSlot fastBatch[64];
    while(w.pos<p.bytes && w.ok){
        w.limit=p.bytes;
        size_t start=w.pos;
        auto*c=(Command*)w.take(sizeof(Command));
        if(!c||!c->op||c->op>=OP_Count||c->bytes<sizeof(Command)||c->bytes%8||c->bytes>p.bytes-start){
            w.ok=false;break;
        }
        // Batch-decode up to 64 contiguous void vkCmd* calls under ONE rdlock,
        // then release objectLock before executing any Vulkan driver entry.
        if(isFastCmd(c->op)){
            if(!w.pendingFlushes.empty()){
                int64_t fr=w.flushPending();
                if(fr<0){result=fr;break;}
            }
            unsigned count=0;
            {
                ReadGuard guard(objectLock);
                w.limit=start+c->bytes;
                w.beginFast(c->op);
                void* arg=decodeFastCmd(w,c->op);
                if(!arg||w.pos!=w.limit){w.ok=false;result=failed;break;}
                fastBatch[count++]={c->op,arg,w.instance,w.device};
                while(count<64 && w.pos<p.bytes){
                    w.limit=p.bytes;
                    size_t nextStart=w.pos;
                    auto*nc=(Command*)w.take(sizeof(Command));
                    if(!nc||!nc->op||nc->op>=OP_Count||nc->bytes<sizeof(Command)||nc->bytes%8||nc->bytes>p.bytes-nextStart){
                        w.ok=false;break;
                    }
                    if(!isFastCmd(nc->op)){
                        w.pos=nextStart;
                        break;
                    }
                    w.limit=nextStart+nc->bytes;
                    w.beginFast(nc->op);
                    void* narg=decodeFastCmd(w,nc->op);
                    if(!narg||w.pos!=w.limit){w.ok=false;break;}
                    fastBatch[count++]={nc->op,narg,w.instance,w.device};
                }
            }
            if(!w.ok){result=failed;break;}
#if PIXEL_VK_STATS
            ++w.metrics.fastBatches;
#endif
            for(unsigned k=0;k<count;++k){
                auto& s=fastBatch[k];
                w.op=s.op;w.instance=s.inst;w.device=s.dev;
#if PIXEL_VK_STATS
                auto startOp=nanos();
#endif
                result=callFastCmd(w,s.op,s.arg);
#if PIXEL_VK_STATS
                auto& counter=w.metrics.ops[s.op];
                ++counter.count;
                counter.total+=nanos()-startOp;
                ++w.metrics.commands;
#endif
                if(result<0)break;
            }
            if(result<0)break;
            continue;
        }
        w.limit=start+c->bytes;w.begin(c->op);
#if PIXEL_VK_STATS
        auto startOp=nanos(),submitted=w.submits;
#endif
        if(c->op==OP_FlushMappedMemoryRanges){
            auto*fp=static_cast<AFlushMappedMemoryRanges*>(w.take(sizeof(AFlushMappedMemoryRanges)));
            if(!fp||!decode(w,*fp)){w.ok=false;result=failed;}
            else{
                w.ranges(true,fp->memoryRangeCount,fp->pMemoryRanges);
                if(fp->memoryRangeCount && fp->pMemoryRanges){
                    w.normalizeRanges(fp->device,fp->memoryRangeCount,
                                      const_cast<VkMappedMemoryRange*>(fp->pMemoryRanges));
                    result=(w.flushDevice && w.flushDevice!=fp->device)?w.flushPending():VK_SUCCESS;
                    if(result>=0){
                        w.flushDevice=fp->device;
                        for(uint32_t j=0;j<fp->memoryRangeCount;j++)
                            w.pendingFlushes.push_back(fp->pMemoryRanges[j]);
                    }
                }else result=VK_SUCCESS;
                w.finish(result);
            }
        }else{
            if(!w.pendingFlushes.empty() && !deferFlushPast(c->op)){
                int64_t fr=w.flushPending();
                if(fr<0){result=fr;break;}
            }
            result=execute(w,c->op);
        }
#if PIXEL_VK_STATS
        if(p.bytes==c->bytes)++w.metrics.singles[c->op];
        auto& counter=w.metrics.ops[c->op];
        ++counter.count;
        counter.total+=nanos()-startOp;
        ++w.metrics.commands;
        w.metrics.submits+=w.submits-submitted;
#endif
        if(w.pos!=w.limit)w.ok=false;
        if(result<0)break;
    }
    if(w.ok && result>=0 && !w.pendingFlushes.empty()){
        result=w.flushPending();
    }else{
        w.pendingFlushes.clear();
        w.flushDevice=VK_NULL_HANDLE;
    }
    if(!w.ok || w.taken!=w.request.count){
        WARN("rejected %s at %zu/%zu fds %u/%u",opNames[w.op],w.pos,w.limit,w.taken,w.request.count);
        result=failed;w.ok=false;
    }
    w.request.release();
    __atomic_thread_fence(__ATOMIC_RELEASE);
    bool sent=exchange.response.send(socket,{protocol,w.absolute?1u:0u,result,w.transfer},w.reply);
    w.reply.release();
#if PIXEL_VK_STATS
    w.metrics.account(begin,p.bytes);
#endif
    ++w.packets;
    return sent&&w.ok;
}
struct Channel {int socket;int region;};
static std::atomic<unsigned> workers;
static void* serve(void*arg){
    std::unique_ptr<Channel> c((Channel*)arg);
    // Display work should have the same priority as the compositor.
    setpriority(PRIO_PROCESS,0,-8);
    Wire w;
    w.shared=(uint8_t*)mmap(nullptr,wireBytes,PROT_READ|PROT_WRITE,MAP_SHARED,c->region,0);
    close(c->region);
    w.base=(uint8_t*)mmap(nullptr,capacity,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);
    if(w.shared!=MAP_FAILED&&w.base!=MAP_FAILED)while(run(w,c->socket)){}
    w.request.release();w.reply.release();
    if(w.shared!=MAP_FAILED)munmap(w.shared,wireBytes);
    if(w.base!=MAP_FAILED)munmap(w.base,capacity);
    close(c->socket);
    --workers;
    return nullptr;
}
int main(int argc,char**argv){
    if(argc<3||argc>5||strcmp(argv[1],"--fd")||strcmp(argv[2],"3"))return 2;
    bool isRenderer=false;
    if(argc>=4){
        if(strcmp(argv[3],"--cache"))return 2;
        bool sharedBucket=false;
        if(argc==5){
            if(!strcmp(argv[4],"renderer"))isRenderer=true;
            else if(!strcmp(argv[4],"app"))sharedBucket=true;
            else return 2;
        }else{
            isRenderer=true;
        }
        struct stat st{};
        if(!fstat(4,&st)&&S_ISDIR(st.st_mode)&&st.st_uid==getuid()){
            fcntl(4,F_SETFD,FD_CLOEXEC);
            cache.configure(sharedBucket);
            cache.dir=4;
        }
    }
    prctl(PR_SET_NAME,"PixelVk",0,0,0);
    constexpr int ctrl=3;
    fcntl(ctrl,F_SETFD,FD_CLOEXEC);
    uint64_t caps=(isRenderer?capRenderer:0ull)|capAppPool;
    if(!sendPacket(ctrl,{protocol,0,0,caps},{}))return 3;
    Packet p{};
    Files files;
    while(receivePacket(ctrl,p,files)){
        if(files.count!=2||p.bytes!=capacity||workers>=128)break;
        int fd=files.fds[1];
        struct stat st{};
        int seals=fcntl(fd,F_GET_SEALS);
        if(seals<0||!(seals&F_SEAL_SHRINK)||!(seals&F_SEAL_GROW)||
           fstat(fd,&st)||!S_ISREG(st.st_mode)||st.st_size!=wireBytes)break;
        auto*c=new Channel{files.fds[0],fd};
        ++workers;
        pthread_t t;
        if(pthread_create(&t,nullptr,serve,c)){delete c;--workers;break;}
        files.count=0;pthread_detach(t);
    }
    files.release();
    cache.flushOnExit();
    _exit(0);
}
