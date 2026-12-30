// Android Vulkan pipeline cache for container workers. Only the Android
// launcher attaches the directory fd. Cache bytes never cross the guest wire.
#pragma once
#include <vulkan/vulkan.h>
#include <zlib.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
#include <pthread.h>
#include <errno.h>
#include <cstdio>
#include <cstring>
#include <time.h>
#include <atomic>
#include <condition_variable>
#include <mutex>
#include <vector>

struct CompositorCache {
    static constexpr size_t limit=16u<<20;
    static constexpr uint64_t idleQuiesceNs=8000000000ull;
    const char* file="renderer-v1.bin";
    const char* lockName=nullptr;
    const char* tmpPrefix=".renderer";
    bool sharedBucket=false;
    struct Header {
        uint32_t magic,driver,size,checksum;
    };
    // mutex protects small metadata only; never held across Vulkan cache
    // merge/serialize or disk I/O so vkCreateGraphicsPipelines never stalls.
    // snapshotMutex serializes access to `archive` and disk writes.
    std::mutex mutex;
    std::mutex snapshotMutex;
    std::condition_variable useCv;
    int dir=-1;
    int lockFd=-1;
    VkDevice device{};
    VkPipelineCache implicit{},archive{},seed{};
    VkPhysicalDeviceProperties gpu{};
    std::vector<VkPipelineCache> tracked;
    bool started=false,stopping=false,saveOnStop=false;
    unsigned activeUsers=0;
    uint64_t dirtyGen=0,savedGen=0;
    uint64_t lastCompiled=0;
    unsigned restored=0;
    uint32_t previousSize=0,previousSum=0;
    int64_t lastDiskMtimeNs=0;
    off_t lastDiskSize=0;
    std::atomic<uint32_t> tmpSeq{0};

    void configure(bool shared){
        sharedBucket=shared;
        file=shared?"apps-v1.bin":"renderer-v1.bin";
        lockName=shared?".apps-v1.lock":nullptr;
        tmpPrefix=shared?".apps":".renderer";
    }
    static uint64_t nowNs(){
        timespec t{}; clock_gettime(CLOCK_MONOTONIC,&t);
        return (uint64_t)t.tv_sec*1000000000ull+(uint64_t)t.tv_nsec;
    }
    static bool transfer(int fd,void* data,size_t n,bool writing){
        auto* p=(unsigned char*)data;
        while(n){
            ssize_t k=writing?write(fd,p,n):read(fd,p,n);
            if(k<0&&errno==EINTR)continue;
            if(k<=0)return false;
            n-=k;p+=k;
        }
        return true;
    }
    bool compatible(const std::vector<unsigned char>& bytes,const VkPhysicalDeviceProperties& props)const {
        VkPipelineCacheHeaderVersionOne h{};
        if(bytes.size()<sizeof(h))return false;
        memcpy(&h,bytes.data(),sizeof(h));
        return h.headerSize==sizeof(h)&&h.headerVersion==VK_PIPELINE_CACHE_HEADER_VERSION_ONE&&
            h.vendorID==props.vendorID&&h.deviceID==props.deviceID&&
            !memcmp(h.pipelineCacheUUID,props.pipelineCacheUUID,VK_UUID_SIZE);
    }
    static int readExact(int fd,void* data,size_t n){
        auto* p=(unsigned char*)data;
        while(n){
            ssize_t k=read(fd,p,n);
            if(k<0&&errno==EINTR)continue;
            if(k<0)return -1;
            if(k==0)return 0;
            n-=k;p+=k;
        }
        return 1;
    }
    enum ArchiveStatus { ArchiveMissing, ArchiveOk, ArchiveCorrupt, ArchiveIoError };
    ArchiveStatus readArchive(std::vector<unsigned char>& bytes,const VkPhysicalDeviceProperties& props,
                              int64_t* mtimeOut=nullptr,off_t* sizeOut=nullptr){
        bytes.clear();
        int fd=openat(dir,file,O_RDONLY|O_CLOEXEC|O_NOFOLLOW|O_NONBLOCK);
        if(fd<0)return errno==ENOENT?ArchiveMissing:ArchiveIoError;
        struct stat s{};
        if(fstat(fd,&s)){close(fd);return ArchiveIoError;}
        Header h{};
        ArchiveStatus st=ArchiveCorrupt;
        if(S_ISREG(s.st_mode)&&s.st_uid==getuid()&&s.st_nlink==1){
            int hr=readExact(fd,&h,sizeof h);
            if(hr<0){close(fd);return ArchiveIoError;}
            if(hr>0&&h.magic==0x50435831&&h.driver==props.driverVersion&&
               h.size&&h.size<=limit&&s.st_size==off_t(sizeof h+h.size)){
                bytes.resize(h.size);
                int br=readExact(fd,bytes.data(),h.size);
                if(br<0){bytes.clear();close(fd);return ArchiveIoError;}
                if(br>0&&compatible(bytes,props)&&crc32(0,bytes.data(),h.size)==h.checksum){
                    st=ArchiveOk;
                    if(mtimeOut)*mtimeOut=(int64_t)s.st_mtim.tv_sec*1000000000ll+s.st_mtim.tv_nsec;
                    if(sizeOut)*sizeOut=s.st_size;
                }else bytes.clear();
            }
        }
        close(fd);
        return st;
    }
    bool writeArchiveLocked(const std::vector<unsigned char>& bytes,uint32_t driver){
        Header h{0x50435831,driver,uint32_t(bytes.size()),
                 uint32_t(crc32(0,bytes.data(),bytes.size()))};
        if(previousSize==h.size&&previousSum==h.checksum)return true;
        char tmp[64];
        snprintf(tmp,sizeof tmp,"%s-%d-%u.tmp",tmpPrefix,getpid(),++tmpSeq);
        int fd=openat(dir,tmp,O_CREAT|O_WRONLY|O_EXCL|O_NOFOLLOW|O_CLOEXEC,0600);
        if(fd<0)return false;
        bool ok=transfer(fd,&h,sizeof h,true)&&transfer(fd,(void*)bytes.data(),bytes.size(),true);
        struct stat st{};
        bool stated=ok&&!fstat(fd,&st);
        if(close(fd)||!ok||renameat(dir,tmp,dir,file)){
            unlinkat(dir,tmp,0);
            return false;
        }
        previousSize=h.size;previousSum=h.checksum;
        if(stated){
            lastDiskMtimeNs=(int64_t)st.st_mtim.tv_sec*1000000000ll+st.st_mtim.tv_nsec;
            lastDiskSize=st.st_size;
        }
#if PIXEL_VK_STATS
        LOG("cache %s saved %zu bytes",file,bytes.size());
#endif
        return true;
    }
    void snapshot(bool force=true){
        std::lock_guard snapGuard(snapshotMutex);
        VkDevice d{};
        VkPipelineCache arch{};
        VkPhysicalDeviceProperties props{};
        std::vector<VkPipelineCache> srcs;
        uint64_t gen=0;
        {
            std::lock_guard g(mutex);
            if(!device||dirtyGen==savedGen)return;
            if(stopping&&!force)return;
            if(!force&&lastCompiled&&nowNs()-lastCompiled<idleQuiesceNs)return;
            d=device;arch=archive;props=gpu;srcs=tracked;gen=dirtyGen;
            ++activeUsers;
        }
        bool ok=false;
        std::vector<unsigned char> bytes;
        if(arch&&!srcs.empty()&&!vkMergePipelineCaches(d,arch,(uint32_t)srcs.size(),srcs.data())){
            bool locked=false;
            bool canWrite=!sharedBucket;
            if(sharedBucket&&lockFd>=0){
                int fr;
                do fr=flock(lockFd,LOCK_EX); while(fr<0&&errno==EINTR);
                locked=(fr==0);
                canWrite=locked;
            }
            if(locked){
                // Merge any newer peer update before overwriting shared apps cache.
                struct stat st{};
                if(fstatat(dir,file,&st,AT_SYMLINK_NOFOLLOW)){
                    if(errno!=ENOENT)canWrite=false;
                }else if(S_ISREG(st.st_mode)){
                    int64_t mt=(int64_t)st.st_mtim.tv_sec*1000000000ll+st.st_mtim.tv_nsec;
                    if(mt!=lastDiskMtimeNs||st.st_size!=lastDiskSize){
                        std::vector<unsigned char> peer;
                        int64_t peerMt=0;off_t peerSz=0;
                        auto rst=readArchive(peer,props,&peerMt,&peerSz);
                        if(rst==ArchiveIoError){
                            canWrite=false;
                        }else if(rst==ArchiveOk&&!peer.empty()){
                            VkPipelineCacheCreateInfo ci{VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO};
                            ci.initialDataSize=peer.size();ci.pInitialData=peer.data();
                            VkPipelineCache tmp{};
                            if(vkCreatePipelineCache(d,&ci,nullptr,&tmp)){
                                canWrite=false;
                            }else{
                                VkResult mr=vkMergePipelineCaches(d,arch,1,&tmp);
                                vkDestroyPipelineCache(d,tmp,nullptr);
                                if(mr)canWrite=false;
                                else{lastDiskMtimeNs=peerMt;lastDiskSize=peerSz;}
                            }
                        }
                    }
                }else{
                    canWrite=false;
                }
            }
            size_t n=0;
            if(canWrite&&!vkGetPipelineCacheData(d,arch,&n,nullptr)&&n&&n<=limit){
                bytes.resize(n);
                if(!vkGetPipelineCacheData(d,arch,&n,bytes.data())){
                    bytes.resize(n);
                    if(compatible(bytes,props))ok=writeArchiveLocked(bytes,props.driverVersion);
                }
            }
            if(locked)flock(lockFd,LOCK_UN);
        }
        {
            std::lock_guard g(mutex);
            if(ok&&savedGen<gen)savedGen=gen;
            if(--activeUsers==0)useCv.notify_all();
        }
    }
    static void* writer(void*p){
        auto*self=(CompositorCache*)p;
        for(;;){ sleep(2); self->snapshot(false); }
    }
    // Called once on device creation, before the handle reaches the peer.
    void start(VkPhysicalDevice physical,VkDevice d,bool background=true){
        if(dir<0)return;
        {
            std::lock_guard g(mutex);
            if(device)return;
        }
        VkPhysicalDeviceProperties props{};
        vkGetPhysicalDeviceProperties(physical,&props);
        std::vector<unsigned char> initial;
        int64_t mtime=0;off_t sz=0;
        readArchive(initial,props,&mtime,&sz);
        VkPipelineCacheCreateInfo ci{VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO};
        ci.initialDataSize=initial.size();ci.pInitialData=initial.empty()?nullptr:initial.data();
        VkPipelineCache arch{},imp{},sd{};
        if(vkCreatePipelineCache(d,&ci,nullptr,&arch)){
            ci.initialDataSize=0;ci.pInitialData=nullptr;
            if(vkCreatePipelineCache(d,&ci,nullptr,&arch))return;
        }
        if(vkCreatePipelineCache(d,&ci,nullptr,&imp)){
            vkDestroyPipelineCache(d,arch,nullptr);return;
        }
        if(vkCreatePipelineCache(d,&ci,nullptr,&sd)){
            vkDestroyPipelineCache(d,imp,nullptr);vkDestroyPipelineCache(d,arch,nullptr);return;
        }
        int lfd=-1;
        if(sharedBucket&&lockName){
            lfd=openat(dir,lockName,O_CREAT|O_RDWR|O_NOFOLLOW|O_CLOEXEC,0600);
        }
        std::lock_guard snapGuard(snapshotMutex);
        std::lock_guard g(mutex);
        if(device){
            vkDestroyPipelineCache(d,sd,nullptr);
            vkDestroyPipelineCache(d,imp,nullptr);
            vkDestroyPipelineCache(d,arch,nullptr);
            if(lfd>=0)close(lfd);
            return;
        }
        gpu=props;
        archive=arch;implicit=imp;seed=sd;lockFd=lfd;
        restored=(unsigned)ci.initialDataSize;
        previousSize=restored;
        previousSum=restored?crc32(0,initial.data(),initial.size()):0;
        lastDiskMtimeNs=mtime;lastDiskSize=sz;
        device=d;stopping=false;dirtyGen=savedGen=0;lastCompiled=0;
        saveOnStop=background;
        tracked.clear();tracked.push_back(implicit);
#if PIXEL_VK_STATS
        LOG("cache %s restored %u bytes",file,restored);
#endif
        if(background&&!started){
            pthread_t t;
            if(!pthread_create(&t,nullptr,writer,this)){pthread_detach(t);started=true;}
        }
    }
    void add(VkDevice d,VkPipelineCache c,const VkPipelineCacheCreateInfo& info){
        if(dir<0||!c||info.flags||info.initialDataSize)return;
        VkPipelineCache sd{};
        {
            std::lock_guard g(mutex);
            if(d!=device||stopping||tracked.size()>=64)return;
            sd=seed;
            ++activeUsers;
        }
        // `seed` is immutable after start(); merging into newly created `c`
        // (not yet exposed to guest) never contends with snapshotMutex.
        bool merged=(sd&&!vkMergePipelineCaches(d,c,1,&sd));
        {
            std::lock_guard g(mutex);
            if(merged&&d==device&&!stopping&&tracked.size()<64)tracked.push_back(c);
            if(--activeUsers==0)useCv.notify_all();
        }
    }
    void remove(VkDevice d,VkPipelineCache c){
        if(dir<0||!c)return;
        bool found=false;
        {
            std::lock_guard g(mutex);
            if(d!=device)return;
            for(size_t j=1;j<tracked.size();j++)if(tracked[j]==c){
                tracked[j]=tracked.back();tracked.pop_back();
                found=true;break;
            }
        }
        if(!found)return;
        // Wait for any in-flight snapshot() reading `c` and fold `c` into `archive`.
        std::lock_guard snapGuard(snapshotMutex);
        VkPipelineCache arch{};
        {
            std::lock_guard g(mutex);
            if(d!=device)return;
            arch=archive;
        }
        if(arch&&!vkMergePipelineCaches(d,arch,1,&c)){
            std::lock_guard g(mutex);
            if(d==device)++dirtyGen;
        }
    }
    bool use(VkDevice d,VkPipelineCache& c){
        if(dir<0)return false;
        std::lock_guard g(mutex);
        if(device!=d||stopping)return false;
        ++activeUsers;
        if(!c)c=implicit;
        return true;
    }
    void finish(VkDevice d,VkPipelineCache c,bool ok,bool held=true){
        if(dir<0)return;
        std::lock_guard g(mutex);
        if(device!=d)return;
        if(ok&&c){++dirtyGen;lastCompiled=nowNs();}
        if(held&&activeUsers>0&&--activeUsers==0)useCv.notify_all();
    }
    void compiled(VkDevice d,VkPipelineCache c){finish(d,c,true,true);}
    void flushOnExit(){
        if(dir<0)return;
        snapshot(true);
    }
    void stop(VkDevice d){
        if(dir<0)return;
        bool needFlush=false;
        {
            std::unique_lock g(mutex);
            if(!device||device!=d)return;
            stopping=true;
            useCv.wait(g,[&]{return activeUsers==0;});
            needFlush=saveOnStop&&(dirtyGen!=savedGen);
        }
        if(needFlush)snapshot(true);
        std::lock_guard snapGuard(snapshotMutex);
        std::lock_guard g(mutex);
        if(!device||device!=d)return;
        if(seed)vkDestroyPipelineCache(d,seed,nullptr);
        if(implicit)vkDestroyPipelineCache(d,implicit,nullptr);
        if(archive)vkDestroyPipelineCache(d,archive,nullptr);
        if(lockFd>=0){close(lockFd);lockFd=-1;}
        seed=implicit=archive=nullptr;device=nullptr;stopping=false;
        dirtyGen=savedGen=0;tracked.clear();
    }
};
