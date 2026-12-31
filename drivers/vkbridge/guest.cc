// Vulkan ICD for the OHOS side of the Android bridge.
#define VK_NO_PROTOTYPES
#include "wire.h"
#include <vulkan/vk_icd.h>
#include "link.h"

struct Guard {
    pthread_mutex_t *m;
    Guard(pthread_mutex_t& mutex):m(&mutex){pthread_mutex_lock(m);}
    ~Guard(){pthread_mutex_unlock(m);}
};

struct Proxy {
    VK_LOADER_DATA loader;
    uint64_t token;
    Proxy *next;
    uint8_t* stream;
    uint32_t reserved,used;
    VkCommandPool pool;
};
static Proxy* proxies[2048];
static pthread_mutex_t proxyLock=PTHREAD_MUTEX_INITIALIZER;
static void* proxy(uint64_t token){
    if(!token)return nullptr;
    Guard g(proxyLock);
    auto& head=proxies[token%2048];
    for(auto*p=head;p;p=p->next)if(p->token==token)return p;
    auto*p=(Proxy*)calloc(1,sizeof(Proxy));
    if(!p)return nullptr;
    set_loader_magic_value(p);
    p->token=token;p->next=head;head=p;
    return p;
}
static void discardProxy(void*key){
    if(!key)return;
    auto*t=(Proxy*)key;
    Guard g(proxyLock);
    for(auto **p=&proxies[t->token%2048];*p;p=&(*p)->next)if(*p==t){
        *p=t->next;free(t->stream);free(t);return;
    }
}

static void discardPool(VkCommandPool pool){
    Guard g(proxyLock);
    for(auto&head:proxies)for(auto**at=&head;*at;){
        auto*p=*at;
        if(p->pool==pool){*at=p->next;free(p->stream);free(p);}
        else at=&p->next;
    }
}
static pthread_mutex_t connection=PTHREAD_MUTEX_INITIALIZER;
static int service=-1;
static pid_t creator,capOwner;
static uint64_t workerCaps;
static bool attach(int socket,int fd){
    Guard g(connection);
    auto self=getpid();
    if(service>=0&&creator!=self){close(service);service=-1;}
    if(service<0){
        int s=d_connect();
        if(s<0)return false;
        DMsg m{};m.type=D_VULKAN;m.seq=protocol;
        Packet reply{}; Files noFiles{};
        pollfd ready{s,POLLIN,0};
        if(!d_send(s,m,D_HEAD,nullptr,0) || poll(&ready,1,8000)<=0 ||
           !receivePacket(s,reply,noFiles) || reply.result!=0 || noFiles.count){
            noFiles.release();close(s);return false;
        }
        __atomic_store_n(&workerCaps,reply.transfer,__ATOMIC_RELEASE);
        __atomic_store_n(&capOwner,self,__ATOMIC_RELEASE);
        creator=self;service=s;
    }
    Files pair;pair.put(socket);pair.put(fd);
    return sendPacket(service,{protocol,capacity,0,0},pair);
}

template<class T> struct List {
    T* p=nullptr;
    uint32_t count=0,allocated=0;
    bool add(T obj) {
        if(count==allocated){
            auto n=allocated?allocated*2:16;
            if(n>524288)return false;
            auto*q=(T*)realloc(p,n*sizeof(T));
            if(!q)return false;
            p=q;allocated=n;
        }
        p[count++]=obj;
        return true;
    }
    void clear(){count=0;}
    void destroy(){free(p);}
};

// A DDGR frame writes dozens of small descriptor sets and recycles views.
// Keep the encoded, output-free calls in order across all recording threads.
struct PendingCalls {
    pthread_mutex_t lock=PTHREAD_MUTEX_INITIALIZER;
    pid_t owner=0;
    uint32_t pending=0;
    unsigned retirements=0;
    bool failed=false;
    alignas(8) uint8_t bytes[128u<<10];
    // Only void calls may precede a piggybacked request. The worker returns
    // one result per packet and stops at the first error.
    static bool delay(Op op){
        return op==OP_UpdateDescriptorSets||
            op==OP_DestroyFramebuffer||op==OP_DestroyImageView||
            op==OP_DestroyBufferView||op==OP_DestroySampler;
    }
    // The system renderer retires short-lived resources together after
    // submission has completed. Bound both memory pressure and deferred
    // lifetimes, and drain before the related memory or device is freed.
    static bool retired(Op op){
        return op==OP_DestroyImage||op==OP_DestroyBuffer||
            op==OP_DestroyFence||op==OP_DestroySemaphore||
            op==OP_DestroyShaderModule;
    }
    static bool independent(Op op){
        switch(op){
            case OP_CreateSampler:
            case OP_CreateRenderPass:case OP_CreateRenderPass2:case OP_CreateSemaphore:
            case OP_CreateBuffer:case OP_CreateImage:case OP_CreateFence:
            case OP_CreateDescriptorPool:
            case OP_GetFenceStatus:case OP_GetBufferMemoryRequirements:
            case OP_BeginCommandBuffer:
                return true;
            default:return false;
        }
    }
    // Fast, non-blocking CPU-side host calls that can safely piggyback
    // updates.bytes while holding updates.lock across submit() (zero cross-thread
    // race, zero extra IPC round trip). Excludes GPU-blocking calls.
    template<class T> static bool piggyback(Op op,const T& a){
        // The renderer alternates descriptor writes with very small
        // allocations and binds. Keep the VkResult-producing operation
        // last, and include its arrays in the 4 KiB tail allowance.
        if constexpr(__is_same(T,AAllocateDescriptorSets))
            return a.pAllocateInfo&&!a.pAllocateInfo->pNext&&
                a.pAllocateInfo->descriptorSetCount<=64;
        if constexpr(__is_same(T,AFreeDescriptorSets))
            return a.descriptorSetCount<=64;
        switch(op){
            case OP_BindBufferMemory:
            case OP_BindImageMemory:
            case OP_EndCommandBuffer:
            case OP_CreateImageView:
            case OP_CreateFramebuffer:
            case OP_UnmapMemory:
            case OP_UnmapMemory2:
                return true;
            default:return false;
        }
    }
};
static PendingCalls updates;

struct PendingHold {
    bool locked=false,piggybacked=false;
    void unlock(){
        if(locked){pthread_mutex_unlock(&updates.lock);locked=false;}
    }
    ~PendingHold(){unlock();}
};

struct Wire:Cursor {
    struct Copy {void* to;void* from;size_t size;};
    struct Result {uint64_t *values;size_t count;uint32_t *limit;};
    struct Restore {void* target;void* original;};
    List<Copy> outputs;
    List<Result> wrapped;
    List<Restore> skipped;
    Files request;
    unsigned consumeMask=0;
    int socketFd=-1, mapFd=-1;
    int *fdOutput=nullptr;
    uint64_t mapSize=0;
    pid_t owner=0;
    bool dead=false,absolute=false;
    // One-use, thread-local result for the exact newly created handle.
    // No lookup by parameters or driver-specific alignment assumptions.
    struct Recent {
        VkDevice device;
        uint64_t id;
        RequirementResult req;
        bool read(uint32_t kind,VkDevice d,uint64_t resource,VkMemoryRequirements* dst) const {
            if(!dst||kind!=req.kind||d!=device||resource!=id||!req.size||
               !req.alignment||!req.types)return false;
            *dst={req.size,req.alignment,req.types};
            return true;
        }
    } recent{};

    bool open(){
        int fd=sharedPages("msh-vk",wireBytes);
        if(fd<0)return false;
        int ends[2]={-1,-1};
        void* ptr=mmap(nullptr,wireBytes,PROT_READ|PROT_WRITE,MAP_SHARED,fd,0);
        bool success=ptr!=MAP_FAILED && !socketpair(AF_UNIX,SOCK_SEQPACKET|SOCK_CLOEXEC,0,ends)
            && attach(ends[1],fd);
        if(ends[1]>=0)close(ends[1]);
        close(fd);
        if(success){base=(uint8_t*)ptr;socketFd=ends[0];owner=getpid();return true;}
        if(ptr!=MAP_FAILED)munmap(ptr,wireBytes);
        if(ends[0]>=0)close(ends[0]);
        return false;
    }
    void destroy(){
        if(socketFd>=0)close(socketFd);
        if(mapFd>=0)close(mapFd);
        if(base)munmap(base,wireBytes);
        outputs.destroy();wrapped.destroy();skipped.destroy();
    }
    void* block(void* field,size_t count,size_t bytes,bool output){
        auto*original=pointer(field);
        if(!original||!count){assign(field,nullptr);return nullptr;}
        if(!bytes || count>capacity/bytes){ok=false;return nullptr;}
        size_t n=count*bytes;
        auto*p=take(n);if(!p)return nullptr;
        memcpy(p,original,n);
        if(output&&!outputs.add({original,p,n}))ok=false;
        return p;
    }
    VkStructureType peek(void*slot){return ((VkBaseInStructure*)pointer(slot))->sType;}
    bool skip(void*slot){
        auto*current=(VkBaseInStructure*)pointer(slot);
        if(!skipped.add({slot,current})){ok=false;return false;}
        assign(slot,current->pNext);
        return more(slot);
    }
    void string(void*slot){
        if(!more(slot))return;
        auto*s=(const char*)pointer(slot);
        size_t len=strnlen(s,65536)+1;
        if(len>65536){ok=false;return;}
        auto*n=(uint64_t*)take(8);
        if(n)*n=len;
        block(slot,len,1,false);
    }
    template<class T> void handle(T& h,Kind,bool dispatch){
        if(h && dispatch)h=(T)((Proxy*)h)->token;
    }
    template<class T> void returnHandles(T*p,size_t n,Kind,bool dispatch){
        if(dispatch&&!wrapped.add({(uint64_t*)p,n,nullptr}))ok=false;
        memset(p,0,n*sizeof(T));
    }
    void group(uint32_t& count,VkPhysicalDevice*p){
        if(!wrapped.add({(uint64_t*)p,VK_MAX_DEVICE_GROUP_SIZE,&count}))ok=false;
    }
    void inFd(int& fd,bool consume){
        if(fd<0)return;
        if(!request.put(fd)){ok=false;return;}
        if(consume)consumeMask|=1u<<(request.count-1);
    }
    void outFd(void* field){
        fdOutput=(int*)pointer(field);
        if(auto*p=(int*)block(field,1,sizeof(int),false))*p=-1;
    }
    void reset(){
        outputs.clear();wrapped.clear();skipped.clear();
        consumeMask=0;request.count=0;fdOutput=nullptr;
        pos=0;depth=0;ok=true;
    }
    // Holding updates.lock serializes only the small call batch itself. In
    // particular, it is never held over a queue submit or a GPU wait.
    bool flushLocked(){
        if(owner!=updates.owner){
            updates.owner=owner;
            updates.retirements=0;
            __atomic_store_n(&updates.pending,0,__ATOMIC_RELEASE);
            __atomic_store_n(&updates.failed,false,__ATOMIC_RELEASE);
        }
        if(__atomic_load_n(&updates.failed,__ATOMIC_ACQUIRE))return false;
        auto n=__atomic_load_n(&updates.pending,__ATOMIC_RELAXED);
        if(!n)return true;
        // Usually called before encoding the next request. If this flush
        // was triggered by a full stream, preserve the in-progress bytes.
        size_t bytes=pos<n?pos:n;
        auto* saved=bytes?(uint8_t*)malloc(bytes):nullptr;
        if(bytes&&!saved)return false;
        if(bytes)memcpy(saved,base,bytes);
        memcpy(base,updates.bytes,n);
        auto& exchange=exchangeAt(base);
        Packet response{};Files files;
        __atomic_thread_fence(__ATOMIC_RELEASE);
        bool sent=exchange.request.send(socketFd,{protocol,n,0,0},{}) &&
            exchange.response.receive(socketFd,response,files) &&
            !response.result&&!files.count;
        __atomic_thread_fence(__ATOMIC_ACQUIRE);
        files.release();
        if(bytes){memcpy(base,saved,bytes);free(saved);}
        updates.retirements=0;
        if(!sent){
            // Publish failed BEFORE clearing pending so concurrent drain() never misses it.
            __atomic_store_n(&updates.failed,true,__ATOMIC_RELEASE);
            __atomic_store_n(&updates.pending,0,__ATOMIC_RELEASE);
            return false;
        }
        __atomic_store_n(&updates.pending,0,__ATOMIC_RELEASE);
        return true;
    }
    bool drain(){
        if(!__atomic_load_n(&updates.pending,__ATOMIC_ACQUIRE)){
            if(__atomic_load_n(&updates.failed,__ATOMIC_ACQUIRE)&&updates.owner==owner)return false;
            return true;
        }
        Guard guard(updates.lock);
        return flushLocked();
    }
    int64_t defer(bool retirement){
        Guard guard(updates.lock);
        auto n=__atomic_load_n(&updates.pending,__ATOMIC_RELAXED);
        if(updates.owner!=owner||updates.failed||pos>sizeof(updates.bytes)-n||
           request.count||fdOutput||outputs.count){
            if(!flushLocked()){dead=true;reset();return failed;}
            n=0;
            if(pos>sizeof(updates.bytes)||request.count||fdOutput||outputs.count)return submit();
        }
        memcpy(updates.bytes+n,base,pos);
        __atomic_store_n(&updates.pending,uint32_t(n+pos),__ATOMIC_RELEASE);
        reset();
        if(retirement&&++updates.retirements>=8&&!flushLocked()){
            dead=true;return failed;
        }
        return 0;
    }
    int64_t submit(){
        if(!pos)return 0;
        if(!ok||dead){reset();return failed;}
        Packet response{};Files reply;
        __atomic_thread_fence(__ATOMIC_RELEASE);
        auto& exchange=exchangeAt(base);
        if(!exchange.request.send(socketFd,{protocol,(uint32_t)pos,0,0},request) ||
           !exchange.response.receive(socketFd,response,reply) || reply.count>1){
            reply.release();dead=true;reset();return failed;
        }
        __atomic_thread_fence(__ATOMIC_ACQUIRE);
        if(response.result==0){
            for(unsigned i=0;i<request.count;i++)if(consumeMask&(1u<<i))close(request.fds[i]);
        }
        if(fdOutput){
            *fdOutput=reply.count?reply.fds[0]:-1;reply.count=0;
        } else if(reply.count && response.transfer) {
            if(mapFd>=0)close(mapFd);
            mapFd=reply.fds[0];mapSize=response.transfer;absolute=response.bytes==1;reply.count=0;
        }
        reply.release();
        while(skipped.count){auto r=skipped.p[--skipped.count];assign(r.target,r.original);}
        if(response.result>=0){
            for(unsigned i=0;i<wrapped.count;i++){
                auto&r=wrapped.p[i];
                size_t n=r.limit && *r.limit<r.count?*r.limit:r.count;
                for(size_t j=0;j<n;j++)r.values[j]=(uint64_t)proxy(r.values[j]);
            }
            for(unsigned i=0;i<outputs.count;i++){
                auto&r=outputs.p[i];
                memcpy(r.to,r.from,r.size);
            }
        }
        reset();
        return response.result;
    }
};
#include "walk.inc"

static pthread_key_t key;
static pthread_once_t once=PTHREAD_ONCE_INIT;
static void closeWire(void*p){
    auto*w=(Wire*)p;
    w->destroy(); delete w;
}
static void makeKey(){pthread_key_create(&key,closeWire);}
static Wire* channel(bool recording=false){
    pthread_once(&once,makeKey);
    auto*w=(Wire*)pthread_getspecific(key);
    if(w&&!recording&&w->owner!=getpid()){closeWire(w);w=nullptr;pthread_setspecific(key,nullptr);}
    if(!w){
        w=new Wire;
        if(!w||!w->open()){delete w;return nullptr;}
        pthread_setspecific(key,w);
    }
    return w;
}

template<class T> static int64_t sendRaw(Wire*w,Op op,T& args,bool batch){
    bool retire=false;
    if constexpr(requires{args.pAllocator;}){
        retire=PendingCalls::retired(op)&&!args.pAllocator;
    }
    bool streamBuf=batch||op==OP_BeginCommandBuffer;
    bool delay=!streamBuf&&(retire||PendingCalls::delay(op));
    // A Vulkan command buffer may move from a recording thread to a
    // different submitter. Zink does this on every flush. Preserve its
    // ordering across that hand-off. The caller externally synchronizes
    // each buffer, so unrelated renderers do not share a global lock.
    Proxy* queue=nullptr;
    if constexpr(requires{args.commandBuffer;}){
        queue=(Proxy*)args.commandBuffer;
        if(!queue)return failed;
        if(op==OP_BeginCommandBuffer||op==OP_ResetCommandBuffer)queue->used=0;
    }
    size_t reserve=(op==OP_EndCommandBuffer&&queue)?queue->used:0;
    PendingHold hold;
    if(!streamBuf&&!delay&&!PendingCalls::independent(op)){
        if(__atomic_load_n(&updates.pending,__ATOMIC_ACQUIRE)&&PendingCalls::piggyback(op,args)){
            pthread_mutex_lock(&updates.lock);
            hold.locked=true;
            auto n=__atomic_load_n(&updates.pending,__ATOMIC_RELAXED);
            if(n){
                if(updates.owner==w->owner&&!updates.failed&&n+reserve+4096<=capacity){
                    memcpy(w->base,updates.bytes,n);
                    w->pos=n;
                    hold.piggybacked=true;
                }else{
                    bool ok=w->flushLocked();
                    hold.unlock();
                    if(!ok){w->dead=true;return failed;}
                }
            }else{
                bool failedState=updates.failed;
                hold.unlock();
                if(failedState){w->dead=true;return failed;}
            }
        }else if(!w->drain()){
            w->dead=true;return failed;
        }
    }
    if(op==OP_EndCommandBuffer&&queue&&queue->used){
        memcpy(w->base+w->pos,queue->stream,queue->used);w->pos+=queue->used;queue->used=0;
    }
    auto*cmd=(Command*)w->take(sizeof(Command));
    auto*a=(T*)w->take(sizeof(T));
    if(!a || !cmd){w->reset();return failed;}
    *a=args;
    walk(*w,*a,false);
    if(!w->ok){w->reset();w->dead=true;return failed;}
    cmd->op=op;
    cmd->bytes=w->pos-size_t((uint8_t*)cmd-w->base);
    if(delay)return w->defer(retire);
    if(streamBuf&&queue&&!w->request.count&&!w->outputs.count&&!w->fdOutput){
        // Input-only commands copied to queue->stream MUST keep their filtered
        // pNext chains intact inside w->base; never restore skipped pointers here.
        w->skipped.clear();
        if(queue->used+w->pos>(128u<<10)){
            if(!w->drain()){w->dead=true;w->reset();return failed;}
            int64_t code=0;
            if(queue->used){
                uint8_t*saved=(uint8_t*)malloc(w->pos);
                if(!saved){w->reset();return VK_ERROR_OUT_OF_HOST_MEMORY;}
                size_t n=w->pos;
                memcpy(saved,w->base,n);memcpy(w->base,queue->stream,queue->used);
                w->pos=queue->used;queue->used=0;
                w->skipped.clear();code=w->submit();
                memcpy(w->base,saved,n);w->pos=n;free(saved);
            }
            if(code<0){w->reset();return code;}
            if(w->pos>(128u<<10))return w->submit();
        }
        if(queue->used+w->pos>queue->reserved){
            uint32_t n=queue->reserved?queue->reserved:1024u;
            while(n<queue->used+w->pos)n*=2;
            auto*p=(uint8_t*)realloc(queue->stream,n);
            if(!p){w->reset();return VK_ERROR_OUT_OF_HOST_MEMORY;}
            queue->stream=p;queue->reserved=n;
        }
        memcpy(queue->stream+queue->used,w->base,w->pos);
        queue->used+=w->pos;
        w->reset();return 0;
    }
    auto res=w->submit();
    if(hold.piggybacked){
        // Only fatal transport death or device-lost poisons updates.failed;
        // recoverable trailing call errors (e.g. OOM on CreateFramebuffer) do not.
        if(w->dead||res==failed)__atomic_store_n(&updates.failed,true,__ATOMIC_RELEASE);
        updates.retirements=0;
        __atomic_store_n(&updates.pending,0,__ATOMIC_RELEASE);
        hold.unlock();
    }
    if constexpr(__is_same(T,AAllocateCommandBuffers)){
        if(!res){
            Guard g(proxyLock);
            for(unsigned j=0;j<args.pAllocateInfo->commandBufferCount;j++){
                auto*p=(Proxy*)args.pCommandBuffers[j];
                if(p)p->pool=args.pAllocateInfo->commandPool;
            }
        }
    }
    if constexpr(__is_same(T,ADestroyCommandPool)){
        if(!res&&args.commandPool)discardPool(args.commandPool);
    }
    if constexpr(__is_same(T,AFreeCommandBuffers)){
        for(unsigned j=0;j<args.commandBufferCount;j++)discardProxy(args.pCommandBuffers[j]);
    }
    return res;
}

#include "recycle.h"
// Collect evicted handles in a fixed inline buffer (RenderPool<512> holds at
// most 512 views + 512 framebuffers = 1024 entries), so eviction can never fail
// due to heap reallocation and destroy IPCs run AFTER unlocking recycleLock.
struct CollectRetire {
    struct Item { uint64_t h; uint8_t isFrame; };
    VkDevice dev=VK_NULL_HANDLE;
    uint32_t count=0;
    Item items[1024];
    void view(VkDevice d,VkImageView v){if(count<1024){dev=d;items[count++]={(uint64_t)v,0};}}
    void frame(VkDevice d,VkFramebuffer f){if(count<1024){dev=d;items[count++]={(uint64_t)f,1};}}
    void flush(Wire* w){
        for(uint32_t i=0;i<count;i++){
            auto& it=items[i];
            if(it.isFrame){
                ADestroyFramebuffer call{dev,(VkFramebuffer)it.h,nullptr};
                if(sendRaw(w,OP_DestroyFramebuffer,call,false))w->dead=true;
            }else{
                ADestroyImageView call{dev,(VkImageView)it.h,nullptr};
                if(sendRaw(w,OP_DestroyImageView,call,false))w->dead=true;
            }
        }
        count=0;
    }
};

struct DevicePoolSlot {
    VkDevice device=VK_NULL_HANDLE;
    bool closing=false;
    bool privateData=false;
    bool large=false;
    RenderPool<512>* big=nullptr;
    RenderPool<128>* small=nullptr;
    void reset(){
        delete big; delete small;
        big=nullptr; small=nullptr;
        device=VK_NULL_HANDLE; closing=false; privateData=false; large=false;
    }
};
static pthread_mutex_t recycleLock=PTHREAD_MUTEX_INITIALIZER;
static DevicePoolSlot poolSlots[4];
static pid_t poolOwner;

static DevicePoolSlot* findPoolSlotLocked(pid_t self,VkDevice d,bool create,bool isRenderer){
    if(poolOwner!=self){
        for(auto& s:poolSlots)s.reset();
        poolOwner=self;
    }
    DevicePoolSlot* empty=nullptr;
    for(auto& s:poolSlots){
        if(s.device==d)return &s;
        if(!s.device&&!empty)empty=&s;
    }
    if(!create||!empty)return nullptr;
    empty->device=d;empty->closing=false;empty->privateData=false;empty->large=isRenderer;
    if(isRenderer){empty->big=new RenderPool<512>();empty->big->device=d;}
    else{empty->small=new RenderPool<128>();empty->small->device=d;}
    return empty;
}

// Cache immutable plain vkGetPhysicalDeviceImageFormatProperties2 queries
// (no pNext on input or output), avoiding hundreds of redundant sync IPCs/sec
// during WebView/Skia/Zink image allocation bursts.
struct FormatQueryKey {
    VkPhysicalDevice gpu;
    VkFormat format;
    VkImageType type;
    VkImageTiling tiling;
    VkImageUsageFlags usage;
    VkImageCreateFlags flags;
    bool operator==(const FormatQueryKey& o)const{
        return gpu==o.gpu&&format==o.format&&type==o.type&&
               tiling==o.tiling&&usage==o.usage&&flags==o.flags;
    }
};
struct FormatQueryEntry {
    bool valid=false;
    FormatQueryKey key{};
    VkResult result=VK_SUCCESS;
    VkImageFormatProperties props{};
};
static pthread_mutex_t formatCacheLock=PTHREAD_MUTEX_INITIALIZER;
static pid_t formatCacheOwner=0;
static FormatQueryEntry formatCache[128];
static uint32_t formatCacheClock=0;

static bool lookupFormatCache(pid_t self,const FormatQueryKey& k,VkResult& res,VkImageFormatProperties& out){
    Guard g(formatCacheLock);
    if(formatCacheOwner!=self){
        memset(formatCache,0,sizeof formatCache);formatCacheOwner=self;formatCacheClock=0;
        return false;
    }
    for(auto& e:formatCache)if(e.valid&&e.key==k){
        res=e.result;
        if(res==VK_SUCCESS)out=e.props;
        return true;
    }
    return false;
}
static void storeFormatCache(pid_t self,const FormatQueryKey& k,VkResult res,const VkImageFormatProperties& props){
    if(res!=VK_SUCCESS&&res!=VK_ERROR_FORMAT_NOT_SUPPORTED)return;
    VkImageFormatProperties stored{};
    if(res==VK_SUCCESS)stored=props;
    Guard g(formatCacheLock);
    if(formatCacheOwner!=self){
        memset(formatCache,0,sizeof formatCache);formatCacheOwner=self;formatCacheClock=0;
    }
    for(auto& e:formatCache)if(e.valid&&e.key==k){e.result=res;e.props=stored;return;}
    for(auto& e:formatCache)if(!e.valid){e={true,k,res,stored};return;}
    formatCache[formatCacheClock++&127]={true,k,res,stored};
}

// Local private-data storage for guest-local DescriptorUpdateTemplate handles,
// plus dispatchable Proxy->token conversion for vkSetPrivateData/vkGetPrivateData.
struct LocalPriv {
    pid_t owner; VkDevice device; VkPrivateDataSlot slot; uint64_t handle; uint64_t data; LocalPriv* next;
};
static LocalPriv* localPrivs;
static pthread_mutex_t localPrivLock=PTHREAD_MUTEX_INITIALIZER;
static bool isDispatchableObjectType(VkObjectType t){
    return t==VK_OBJECT_TYPE_INSTANCE||t==VK_OBJECT_TYPE_PHYSICAL_DEVICE||
           t==VK_OBJECT_TYPE_DEVICE||t==VK_OBJECT_TYPE_QUEUE||
           t==VK_OBJECT_TYPE_COMMAND_BUFFER;
}
static void setLocalPriv(pid_t self,VkDevice d,VkPrivateDataSlot slot,uint64_t handle,uint64_t data){
    Guard g(localPrivLock);
    for(auto* p=localPrivs;p;p=p->next)
        if(p->owner==self&&p->device==d&&p->slot==slot&&p->handle==handle){p->data=data;return;}
    localPrivs=new LocalPriv{self,d,slot,handle,data,localPrivs};
}
static uint64_t getLocalPriv(pid_t self,VkDevice d,VkPrivateDataSlot slot,uint64_t handle){
    Guard g(localPrivLock);
    for(auto* p=localPrivs;p;p=p->next)
        if(p->owner==self&&p->device==d&&p->slot==slot&&p->handle==handle)return p->data;
    return 0;
}
static void clearLocalPrivSlot(pid_t self,VkDevice d,VkPrivateDataSlot slot){
    Guard g(localPrivLock);
    for(auto** p=&localPrivs;*p;){
        auto* q=*p;
        if(q->owner==self&&q->device==d&&(!slot||q->slot==slot)){*p=q->next;delete q;}
        else p=&q->next;
    }
}
static void clearLocalPrivHandle(pid_t self,VkDevice d,uint64_t handle){
    if(!handle)return;
    Guard g(localPrivLock);
    for(auto** p=&localPrivs;*p;){
        auto* q=*p;
        if(q->owner==self&&q->device==d&&q->handle==handle){*p=q->next;delete q;}
        else p=&q->next;
    }
}

struct Mapping {
    pid_t owner;
    VkDevice device;
    VkDeviceMemory memory;
    uint64_t mapSize;      // actual mmap length (for munmap)
    uint64_t logicalSize;  // logical VkDeviceMemory allocation size
    uint64_t mapOff;       // current logical map offset
    uint64_t mapLen;       // current logical map length
    uint32_t memoryType;
    bool persistent;
    bool coherent;
    bool mappedNow;
    void* ptr;
    Mapping* next;
};
static Mapping* mapped;
static pthread_mutex_t mapLock=PTHREAD_MUTEX_INITIALIZER;

static Mapping* findMappingLocked(pid_t self,VkDevice d,VkDeviceMemory mem){
    for(auto*m=mapped;m;m=m->next)
        if(m->owner==self&&m->device==d&&m->memory==mem)return m;
    return nullptr;
}
static void expandWholeMappedRanges(pid_t self,VkDevice d,uint32_t n,const VkMappedMemoryRange* src,
                                    VkMappedMemoryRange* dst,bool& copied){
    copied=false;
    if(!n||!src)return;
    for(uint32_t i=0;i<n;i++)if(src[i].size==VK_WHOLE_SIZE){copied=true;break;}
    if(!copied)return;
    memcpy(dst,src,n*sizeof(VkMappedMemoryRange));
    Guard g(mapLock);
    for(uint32_t i=0;i<n;i++)if(dst[i].size==VK_WHOLE_SIZE){
        if(auto* m=findMappingLocked(self,d,dst[i].memory)){
            if(m->persistent&&m->mappedNow&&dst[i].offset>=m->mapOff&&dst[i].offset<m->mapOff+m->mapLen)
                dst[i].size=(m->mapOff+m->mapLen)-dst[i].offset;
        }
    }
}

template<class T> static int64_t sendCall(Op op,T& a,bool batch){
    // Batch-only vkCmd calls already belong to a live command buffer.
    // Check the process at connection, recording boundaries and submit.
    auto*w=channel(batch);
    if(!w||w->dead)return failed;
    if constexpr(__is_same(T,AGetBufferMemoryRequirements)){
        if(w->recent.read(RequirementResult::Buffer,a.device,(uint64_t)a.buffer,a.pMemoryRequirements)){
            w->recent.req.kind=0;
            return 0;
        }
    }else if constexpr(__is_same(T,AGetImageMemoryRequirements)){
        if(w->recent.read(RequirementResult::Image,a.device,(uint64_t)a.image,a.pMemoryRequirements)){
            w->recent.req.kind=0;
            return 0;
        }
    }else if constexpr(__is_same(T,AGetPhysicalDeviceImageFormatProperties2)){
        if(a.pImageFormatInfo&&a.pImageFormatProperties&&
           !a.pImageFormatInfo->pNext&&!a.pImageFormatProperties->pNext){
            FormatQueryKey k{a.physicalDevice,a.pImageFormatInfo->format,a.pImageFormatInfo->type,
                a.pImageFormatInfo->tiling,a.pImageFormatInfo->usage,a.pImageFormatInfo->flags};
            VkResult cr=VK_SUCCESS;
            if(lookupFormatCache(w->owner,k,cr,a.pImageFormatProperties->imageFormatProperties))
                return cr;
            auto r=(VkResult)sendRaw(w,op,a,batch);
            storeFormatCache(w->owner,k,r,a.pImageFormatProperties->imageFormatProperties);
            return r;
        }
    }else if constexpr(__is_same(T,ASetPrivateData)){
        if(a.objectType==VK_OBJECT_TYPE_DESCRIPTOR_UPDATE_TEMPLATE){
            setLocalPriv(w->owner,a.device,a.privateDataSlot,a.objectHandle,a.data);
            return VK_SUCCESS;
        }
        if(isDispatchableObjectType(a.objectType)&&a.objectHandle)
            a.objectHandle=((Proxy*)a.objectHandle)->token;
    }else if constexpr(__is_same(T,AGetPrivateData)){
        if(a.objectType==VK_OBJECT_TYPE_DESCRIPTOR_UPDATE_TEMPLATE){
            if(a.pData)*a.pData=getLocalPriv(w->owner,a.device,a.privateDataSlot,a.objectHandle);
            return 0;
        }
        if(isDispatchableObjectType(a.objectType)&&a.objectHandle)
            a.objectHandle=((Proxy*)a.objectHandle)->token;
    }else if constexpr(__is_same(T,ADestroyPrivateDataSlot)){
        clearLocalPrivSlot(w->owner,a.device,a.privateDataSlot);
    }else if constexpr(__is_same(T,ADestroyDevice)){
        clearLocalPrivSlot(w->owner,a.device,VK_NULL_HANDLE);
    }else if constexpr(__is_same(T,AFlushMappedMemoryRanges)||__is_same(T,AInvalidateMappedMemoryRanges)){
        if(a.memoryRangeCount&&a.pMemoryRanges){
            bool anyWhole=false;
            for(uint32_t i=0;i<a.memoryRangeCount;i++)
                if(a.pMemoryRanges[i].size==VK_WHOLE_SIZE){anyWhole=true;break;}
            if(anyWhole){
                VkMappedMemoryRange stackRanges[16];
                VkMappedMemoryRange* buf=(a.memoryRangeCount<=16)?stackRanges:
                    (VkMappedMemoryRange*)malloc(a.memoryRangeCount*sizeof(VkMappedMemoryRange));
                if(!buf)return VK_ERROR_OUT_OF_HOST_MEMORY;
                bool copied=false;
                expandWholeMappedRanges(w->owner,a.device,a.memoryRangeCount,a.pMemoryRanges,buf,copied);
                auto orig=a.pMemoryRanges;
                if(copied)a.pMemoryRanges=buf;
                auto r=sendRaw(w,op,a,batch);
                a.pMemoryRanges=orig;
                if(buf!=stackRanges)free(buf);
                return r;
            }
        }
    }
    w->recent.req.kind=0;
    if constexpr(__is_same(T,ACreateBuffer)||__is_same(T,ACreateImage)){
        auto result=sendRaw(w,op,a,batch);
        if(!result&&a.pCreateInfo&&!a.pCreateInfo->flags&&!a.pCreateInfo->pNext){
            uint64_t id=0;
            if constexpr(__is_same(T,ACreateBuffer)){if(a.pBuffer)id=(uint64_t)*a.pBuffer;}
            else if(a.pImage)id=(uint64_t)*a.pImage;
            if(id)w->recent={a.device,id,exchangeAt(w->base).requirements};
        }
        return result;
    }
    constexpr bool privacy=__is_same(T,ACreatePrivateDataSlot)||__is_same(T,ASetPrivateData);
    if constexpr(privacy||__is_same(T,ACreateImageView)||__is_same(T,ACreateFramebuffer)||
        __is_same(T,ADestroyImageView)||__is_same(T,ADestroyFramebuffer)||
        __is_same(T,ADestroyImage)||__is_same(T,ADestroyRenderPass)||__is_same(T,ADestroyDevice)){
        uint64_t caps=(__atomic_load_n(&capOwner,__ATOMIC_ACQUIRE)==w->owner)?
            __atomic_load_n(&workerCaps,__ATOMIC_ACQUIRE):0ull;
        bool isRenderer=(caps&capRenderer)!=0;
        bool poolEnabled=isRenderer||((caps&capAppPool)!=0);
        if(poolEnabled&&a.device){
            CollectRetire retired{};
            if constexpr(privacy){
                {
                    Guard g(recycleLock);
                    if(auto* s=findPoolSlotLocked(w->owner,a.device,false,isRenderer)){
                        if(s->big)s->big->clear(retired);
                        if(s->small)s->small->clear(retired);
                        s->privateData=true;
                    }
                }
                retired.flush(w);
            }else if constexpr(__is_same(T,ACreateImageView)){
                if(!a.pAllocator&&a.pCreateInfo&&a.pView&&RenderPool<128>::plain(*a.pCreateInfo)){
                    bool hit=false,eligible=false;
                    {
                        Guard g(recycleLock);
                        if(auto* s=findPoolSlotLocked(w->owner,a.device,true,isRenderer)){
                            if(!s->closing&&!s->privateData){
                                eligible=true;
                                hit=s->big?s->big->lend(s->big->views,*a.pCreateInfo,a.pView):
                                           s->small->lend(s->small->views,*a.pCreateInfo,a.pView);
                            }
                        }
                    }
                    if(hit)return VK_SUCCESS;
                    auto r=sendRaw(w,op,a,batch);
                    if(!r&&eligible){
                        {
                            Guard g(recycleLock);
                            if(auto* s=findPoolSlotLocked(w->owner,a.device,false,isRenderer)){
                                if(!s->closing&&!s->privateData){
                                    if(s->big)s->big->add(retired,*a.pCreateInfo,*a.pView);
                                    else if(s->small)s->small->add(retired,*a.pCreateInfo,*a.pView);
                                }
                            }
                        }
                        retired.flush(w);
                    }
                    return r;
                }
            }else if constexpr(__is_same(T,ACreateFramebuffer)){
                if(!a.pAllocator&&a.pCreateInfo&&a.pFramebuffer&&RenderPool<128>::plain(*a.pCreateInfo)){
                    bool hit=false,eligible=false;
                    {
                        Guard g(recycleLock);
                        if(auto* s=findPoolSlotLocked(w->owner,a.device,true,isRenderer)){
                            if(!s->closing&&!s->privateData){
                                eligible=true;
                                hit=s->big?s->big->lend(s->big->frames,*a.pCreateInfo,a.pFramebuffer):
                                           s->small->lend(s->small->frames,*a.pCreateInfo,a.pFramebuffer);
                            }
                        }
                    }
                    if(hit)return VK_SUCCESS;
                    auto r=sendRaw(w,op,a,batch);
                    if(!r&&eligible){
                        {
                            Guard g(recycleLock);
                            if(auto* s=findPoolSlotLocked(w->owner,a.device,false,isRenderer)){
                                if(!s->closing&&!s->privateData){
                                    if(s->big)s->big->add(retired,*a.pCreateInfo,*a.pFramebuffer);
                                    else if(s->small)s->small->add(retired,*a.pCreateInfo,*a.pFramebuffer);
                                }
                            }
                        }
                        retired.flush(w);
                    }
                    return r;
                }
            }else if constexpr(__is_same(T,ADestroyFramebuffer)){
                bool kept=false;
                if(!a.pAllocator){
                    Guard g(recycleLock);
                    if(auto* s=findPoolSlotLocked(w->owner,a.device,false,isRenderer)){
                        if(!s->closing&&!s->privateData)
                            kept=s->big?s->big->retire(s->big->frames,a.framebuffer):
                                        (s->small&&s->small->retire(s->small->frames,a.framebuffer));
                    }
                }
                if(kept)return 0;
            }else if constexpr(__is_same(T,ADestroyImageView)){
                bool kept=false;
                {
                    Guard g(recycleLock);
                    if(auto* s=findPoolSlotLocked(w->owner,a.device,false,isRenderer)){
                        if(!a.pAllocator&&!s->closing&&!s->privateData)
                            kept=s->big?s->big->retire(s->big->views,a.imageView):
                                        (s->small&&s->small->retire(s->small->views,a.imageView));
                        if(!kept){
                            if(s->big)s->big->removeView(retired,a.imageView);
                            else if(s->small)s->small->removeView(retired,a.imageView);
                        }
                    }
                }
                if(kept)return 0;
                retired.flush(w);
            }else if constexpr(__is_same(T,ADestroyImage)){
                {
                    Guard g(recycleLock);
                    if(auto* s=findPoolSlotLocked(w->owner,a.device,false,isRenderer)){
                        if(s->big)s->big->removeImage(retired,a.image);
                        else if(s->small)s->small->removeImage(retired,a.image);
                    }
                }
                retired.flush(w);
            }else if constexpr(__is_same(T,ADestroyRenderPass)){
                {
                    Guard g(recycleLock);
                    if(auto* s=findPoolSlotLocked(w->owner,a.device,false,isRenderer)){
                        if(s->big)s->big->removePass(retired,a.renderPass);
                        else if(s->small)s->small->removePass(retired,a.renderPass);
                    }
                }
                retired.flush(w);
            }else if constexpr(__is_same(T,ADestroyDevice)){
                {
                    Guard g(recycleLock);
                    if(auto* s=findPoolSlotLocked(w->owner,a.device,false,isRenderer)){
                        s->closing=true;
                        if(s->big)s->big->clear(retired);
                        if(s->small)s->small->clear(retired);
                        s->reset();
                    }
                }
                retired.flush(w);
            }
        }
    }
    return w->dead?failed:sendRaw(w,op,a,batch);
}

template<class F> static VkResult mapShared(VkDevice d,VkDeviceMemory mem,uint64_t offset,uint64_t size,
                                            VkMemoryMapFlags flags,const void* pNext,void** out,F fn){
    if(!out)return VK_ERROR_MEMORY_MAP_FAILED;
    pid_t self=getpid();
    bool hasPersistent=false,isCoherent=false;
    uint64_t resolvedLen=size;
    void* cachedBase=nullptr;
    if(!flags&&!pNext){
        Guard g(mapLock);
        if(auto* m=findMappingLocked(self,d,mem)){
            if(m->persistent){
                if(m->mappedNow||offset>=m->logicalSize)return VK_ERROR_MEMORY_MAP_FAILED;
                uint64_t len=(size==VK_WHOLE_SIZE)?(m->logicalSize-offset):size;
                if(!len||len>m->logicalSize-offset)return VK_ERROR_MEMORY_MAP_FAILED;
                resolvedLen=len;
                if(!m->coherent){
                    // Non-coherent (cached=4) persistent mapping: 0-IPC repeat map!
                    m->mappedNow=true;m->mapOff=offset;m->mapLen=len;
                    *out=(uint8_t*)m->ptr+offset;
                    return VK_SUCCESS;
                }
                hasPersistent=true;isCoherent=true;cachedBase=m->ptr;
            }
        }
    }
    if(auto* w0=channel()){
        exchangeAt(w0->base).map.flags=(hasPersistent&&isCoherent)?MapResult::Persistent:0u;
    }
    if(hasPersistent&&isCoherent){
        // Coherent (type=5) persistent mapping: lightweight 0-fd mailbox IPC so
        // host stays 100% in sync across threads without SCM_RIGHTS or mmap.
        auto r=fn();
        if(r!=VK_SUCCESS)return r;
        {
            Guard g(mapLock);
            if(auto* m=findMappingLocked(self,d,mem)){
                m->mappedNow=true;m->mapOff=offset;m->mapLen=resolvedLen;
            }
        }
        *out=(uint8_t*)cachedBase+offset;
        return VK_SUCCESS;
    }
    auto r=fn();
    if(r!=VK_SUCCESS)return r;
    auto*w=channel();if(!w)return VK_ERROR_MEMORY_MAP_FAILED;
    MapResult mr=exchangeAt(w->base).map;
    if((mr.flags&MapResult::Persistent)&&w->mapFd>=0&&mr.alignedSize){
        auto*p=mmap(nullptr,mr.alignedSize,PROT_READ|PROT_WRITE,MAP_SHARED,w->mapFd,0);
        close(w->mapFd);w->mapFd=-1;w->mapSize=0;
        if(p==MAP_FAILED){
            // Roll back host logical mapping on guest mmap failure; next MapMemory
            // has !hasPersistent so host will resend the fd cleanly.
            AUnmapMemory u{d,mem};
            sendCall(OP_UnmapMemory,u,false);
            return VK_ERROR_MEMORY_MAP_FAILED;
        }
        uint64_t len=(size==VK_WHOLE_SIZE)?(mr.logicalSize-offset):size;
        auto*m=new Mapping{self,d,mem,mr.alignedSize,mr.logicalSize,offset,len,mr.memoryType,
                           true,(mr.flags&MapResult::Coherent)!=0,true,p,nullptr};
        {
            Guard g(mapLock);
            // Replace any stale entry for the same memory handle.
            for(auto**i=&mapped;*i;i=&(*i)->next)if((*i)->owner==self&&(*i)->device==d&&(*i)->memory==mem){
                auto*old=*i;*i=old->next;munmap(old->ptr,old->mapSize);delete old;break;
            }
            m->next=mapped;mapped=m;
        }
        *out=(uint8_t*)p+offset;
        return VK_SUCCESS;
    }
    if(w->mapFd<0||!w->mapSize)return VK_ERROR_MEMORY_MAP_FAILED;
    auto page=(uint64_t)sysconf(_SC_PAGESIZE);
    uint64_t at=w->absolute?offset:0;
    auto delta=w->absolute?(at%page):(offset&4095ull);
    auto*p=mmap(nullptr,w->mapSize+delta,PROT_READ|PROT_WRITE,MAP_SHARED,w->mapFd,w->absolute?(at-delta):0);
    close(w->mapFd); w->mapFd=-1;
    if(p==MAP_FAILED){
        AUnmapMemory u{d,mem};
        sendCall(OP_UnmapMemory,u,false);
        return VK_ERROR_MEMORY_MAP_FAILED;
    }
    auto*m=new Mapping{self,d,mem,w->mapSize+delta,w->mapSize,offset,w->mapSize,0,false,false,true,p,nullptr};
    {
        Guard g(mapLock);
        for(auto**i=&mapped;*i;i=&(*i)->next)if((*i)->owner==self&&(*i)->device==d&&(*i)->memory==mem){
            auto*old=*i;*i=old->next;munmap(old->ptr,old->mapSize);delete old;break;
        }
        m->next=mapped;mapped=m;
    }
    *out=(uint8_t*)p+delta;return VK_SUCCESS;
}
template<class F> static VkResult unmapShared(VkDevice d,VkDeviceMemory mem,
                                              VkMemoryUnmapFlagsKHR flags,const void* pNext,F fn){
    pid_t self=getpid();
    bool keepPersistent=false,skipIpc=false;
    {
        Guard g(mapLock);
        for(auto**i=&mapped;*i;i=&(*i)->next)if((*i)->owner==self&&(*i)->device==d&&(*i)->memory==mem){
            auto*m=*i;
            if(m->persistent&&!flags&&!pNext){
                m->mappedNow=false;
                keepPersistent=true;
                skipIpc=!m->coherent;
            }else{
                *i=m->next;
                munmap(m->ptr,m->mapSize);delete m;
            }
            break;
        }
    }
    if(skipIpc)return VK_SUCCESS;
    return fn();
}
static void freeShared(VkDevice d,VkDeviceMemory mem){
    if(!mem)return;
    pid_t self=getpid();
    Guard g(mapLock);
    for(auto**i=&mapped;*i;i=&(*i)->next)if((*i)->owner==self&&(*i)->device==d&&(*i)->memory==mem){
        auto*m=*i;*i=m->next;
        munmap(m->ptr,m->mapSize);delete m;return;
    }
}
static void freeDeviceShared(VkDevice d){
    if(!d)return;
    pid_t self=getpid();
    Guard g(mapLock);
    for(auto**i=&mapped;*i;){
        auto*m=*i;
        if(m->owner==self&&m->device==d){
            *i=m->next;munmap(m->ptr,m->mapSize);delete m;
        }else i=&(*i)->next;
    }
}

struct Entry {const char* name;PFN_vkVoidFunction proc;int level;};
#include "client.inc"
static PFN_vkVoidFunction lookup(const char*name,int level){
    if(!name)return nullptr;
    unsigned lo=0,hi=sizeof(procList)/sizeof(*procList);
    while(lo<hi){
        unsigned mid=(lo+hi)/2;int n=strcmp(procList[mid].name,name);
        if(!n)return procList[mid].level<=level?procList[mid].proc:nullptr;
        if(n<0)lo=mid+1;else hi=mid;
    }
    return nullptr;
}
static PFN_vkVoidFunction VKAPI_CALL deviceProc(VkDevice,const char*name){
    if(name&&!strcmp(name,"vkGetDeviceProcAddr"))return (PFN_vkVoidFunction)deviceProc;
    return lookup(name,2);
}
EXPORT PFN_vkVoidFunction vk_icdGetInstanceProcAddr(VkInstance instance,const char*name){
    if(!name)return nullptr;
    if(!strcmp(name,"vkGetInstanceProcAddr"))return (PFN_vkVoidFunction)vk_icdGetInstanceProcAddr;
    if(!strcmp(name,"vkGetDeviceProcAddr"))return (PFN_vkVoidFunction)deviceProc;
    return lookup(name,instance?2:0);
}
EXPORT PFN_vkVoidFunction vk_icdGetPhysicalDeviceProcAddr(VkInstance,const char*name){
    return lookup(name,1);
}
EXPORT VkResult vk_icdNegotiateLoaderICDInterfaceVersion(uint32_t*v){if(*v>5)*v=5;return VK_SUCCESS;}
