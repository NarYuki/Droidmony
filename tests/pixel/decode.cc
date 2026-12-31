// Isolated CPU test of the same Android wire decoder as the worker.
// Substitute four validated Vulkan entry points. No GPU, display or guest.
#define main pixel_worker_main
#include "../../drivers/vkbridge/host.cc"
#undef main
#include <assert.h>

static constexpr uint64_t command=0x1200, pipelineValue=0x1300, layout=0x1400, descriptor=0x1500;
static auto group=(VkInstance)0x1000;
static auto gpu=(VkDevice)0x1100;
static thread_local unsigned visits[4];
static VKAPI_ATTR void VKAPI_CALL draw(VkCommandBuffer cmd,uint32_t n,uint32_t inst,uint32_t start,uint32_t first) {
    assert((uintptr_t)cmd==command&&n==3&&inst==1&&start==17&&first==0);
    visits[0]++;
}
static VKAPI_ATTR void VKAPI_CALL pipeline(VkCommandBuffer cmd,VkPipelineBindPoint point,VkPipeline obj) {
    assert((uintptr_t)cmd==command&&point==VK_PIPELINE_BIND_POINT_GRAPHICS&&(uintptr_t)obj==pipelineValue);
    visits[1]++;
}
static VKAPI_ATTR void VKAPI_CALL push(VkCommandBuffer cmd,VkPipelineLayout pl,VkShaderStageFlags flags,
                                      uint32_t begin,uint32_t size,const void* values) {
    assert((uintptr_t)cmd==command&&(uintptr_t)pl==layout&&flags==VK_SHADER_STAGE_VERTEX_BIT&&begin==0);
    auto* data=(const uint8_t*)values;
    assert(size==96&&data&&data[0]==0x3a&&data[95]==0x7b);
    visits[2]++;
}
static VKAPI_ATTR void VKAPI_CALL bindSets(VkCommandBuffer cmd,VkPipelineBindPoint point,VkPipelineLayout pl,
        uint32_t first,uint32_t count,const VkDescriptorSet* sets,uint32_t offsets,const uint32_t* indices) {
    assert((uintptr_t)cmd==command&&point==VK_PIPELINE_BIND_POINT_GRAPHICS&&(uintptr_t)pl==layout);
    assert(!first&&count==2&&sets&&(uintptr_t)sets[0]==descriptor&&(uintptr_t)sets[1]==descriptor+1);
    assert(offsets==1&&indices&&*indices==80);
    visits[3]++;
}
static long long ns() {
    timespec value{};
    clock_gettime(CLOCK_MONOTONIC,&value);
    return (long long)value.tv_sec*1000000000+value.tv_nsec;
}
struct Sample {
    VkCommandBuffer cmd;
    VkPipeline pipelineId;
    VkPipelineLayout pl;
    VkDescriptorSet desc[2];
    Sample(){
        auto create=[](uint64_t value,Kind kind){
            return objects.add(Object{value,kind,group,gpu,0});
        };
        cmd=(VkCommandBuffer)create(command,K_CommandBuffer);
        pipelineId=(VkPipeline)create(pipelineValue,K_Pipeline);
        pl=(VkPipelineLayout)create(layout,K_PipelineLayout);
        desc[0]=(VkDescriptorSet)create(descriptor,K_DescriptorSet);
        desc[1]=(VkDescriptorSet)create(descriptor+1,K_DescriptorSet);
    }
    void run(unsigned repeats) const {
        Wire w{};
        alignas(8) uint8_t scratch[256]{};
        w.base=scratch;
        w.lastInstance=group;
        w.lastDevice=gpu;
        w.lastGeneration=dispatchGeneration.load();
        w.procs[OP_CmdDraw]=(PFN_vkVoidFunction)draw;
        w.procs[OP_CmdBindPipeline]=(PFN_vkVoidFunction)pipeline;
        w.procs[OP_CmdPushConstants]=(PFN_vkVoidFunction)push;
        w.procs[OP_CmdBindDescriptorSets]=(PFN_vkVoidFunction)bindSets;
        auto run=[&](Op op,auto& a){
            static_assert(sizeof(a)<=sizeof(scratch)&&sizeof(a)%8==0);
            memcpy(scratch,&a,sizeof a);
            w.pos=0; w.limit=sizeof a;
            w.begin(op);
            auto code=execute(w,op);
            assert(w.ok&&!code&&w.pos==w.limit);
        };
        ACmdDraw drawing{cmd,3,1,17,0};
        ACmdBindPipeline binding{cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,pipelineId};
        struct Push {ACmdPushConstants args;uint8_t bytes[96];};
        Push constants{{cmd,pl,VK_SHADER_STAGE_VERTEX_BIT,0,96,(const void*)1},{}};
        constants.bytes[0]=0x3a;constants.bytes[95]=0x7b;
        struct Sets {ACmdBindDescriptorSets args; VkDescriptorSet ids[2]; uint32_t offset,padding;};
        Sets sets{{cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,pl,0,2,desc,1,(const uint32_t*)1},
                    {desc[0],desc[1]},80,0};
        memset(visits,0,sizeof(visits));
        for(unsigned i=0;i<repeats;i++){
            run(OP_CmdDraw,drawing);
            run(OP_CmdBindPipeline,binding);
            run(OP_CmdPushConstants,constants);
            run(OP_CmdBindDescriptorSets,sets);
        }
        for(auto n:visits)assert(n==repeats);
    }
};
static void* threaded(void* arg){
    ((const Sample*)arg)->run(20000);
    return nullptr;
}
// Nested outputs must retain guest pointers even if the parent was the
// first output in the call. Bytes outside outputs are never copied back.
static void nestedResults(){
    struct Pair {void* next;uint64_t number;};
    struct Message {void* root;Pair outer,inner;uint64_t tail;};
    Message actual{(void*)11,{(void*)12,1},{(void*)13,2},3};
    Message scratch=actual;
    Wire w{};
    w.shared=(uint8_t*)&actual;
    w.base=(uint8_t*)&scratch;
    w.pos=sizeof(void*);
    w.limit=sizeof(Message);
    w.begin(OP_GetPhysicalDeviceProperties2);
    auto* first=(Pair*)w.block(&scratch.root,1,sizeof(Pair),true);
    assert(first==&scratch.outer);
    auto* second=(Pair*)w.block(&first->next,1,sizeof(Pair),true);
    assert(second==&scratch.inner);
    auto* data=(uint64_t*)w.block(&second->next,1,sizeof(uint64_t),false);
    assert(data==&scratch.tail&&w.ok);
    first->number=40;second->number=50;*data=60;
    w.finish(VK_SUCCESS);
    assert(actual.root==(void*)11&&actual.outer.next==(void*)12&&actual.inner.next==(void*)13);
    assert(actual.outer.number==40&&actual.inner.number==50&&actual.tail==3);
}
static void rangeAndBatchChecks(const Sample& sample){
    // Verify VUID-00687/01390 nonCoherentAtomSize alignment.
    auto r1=alignMappedRange((VkDeviceMemory)1,65,32,4096,64);
    assert(r1.offset==64&&r1.size==64);
    auto r2=alignMappedRange((VkDeviceMemory)1,4033,63,4096,64);
    assert(r2.offset==4032&&r2.size==VK_WHOLE_SIZE);
    auto r3=alignMappedRange((VkDeviceMemory)1,128,VK_WHOLE_SIZE,4096,64);
    assert(r3.offset==128&&r3.size==VK_WHOLE_SIZE);
    // Verify normalizeRanges on logical 100-byte direct allocation inside 4096 alignedSize
    // and VK_WHOLE_SIZE clamped to current logical mapping [64, 128).
    {
        auto memSmall=(VkDeviceMemory)0x9001;
        auto memPart=(VkDeviceMemory)0x9002;
        {
            std::lock_guard g(memoryLock);
            deviceInfos[gpu].nonCoherentAtomSize=64;
            Allocation a1{};a1.device=gpu;a1.size=100;a1.alignedSize=4096;a1.type=cached;
            a1.guestMapped=true;a1.offset=0;a1.length=100;
            allocations[memSmall]=std::move(a1);
            Allocation a2{};a2.device=gpu;a2.size=4096;a2.alignedSize=4096;a2.type=cached;
            a2.guestMapped=true;a2.offset=64;a2.length=64;
            allocations[memPart]=std::move(a2);
        }
        Wire nw{};
        VkMappedMemoryRange rr[2]{
            {VK_STRUCTURE_TYPE_MAPPED_MEMORY_RANGE,nullptr,memSmall,0,100},
            {VK_STRUCTURE_TYPE_MAPPED_MEMORY_RANGE,nullptr,memPart,64,VK_WHOLE_SIZE},
        };
        nw.normalizeRanges(gpu,2,rr);
        assert(rr[0].offset==0&&rr[0].size==128);
        assert(rr[1].offset==64&&rr[1].size==64);
        std::lock_guard g(memoryLock);
        allocations.erase(memSmall);allocations.erase(memPart);deviceInfos.erase(gpu);
    }
    // Verify fast-batch decode+call over 70 contiguous vkCmd* in run().
    int fds[2];assert(!socketpair(AF_UNIX,SOCK_SEQPACKET|SOCK_CLOEXEC,0,fds));
    auto* shared=(uint8_t*)mmap(nullptr,wireBytes,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);
    auto* priv=(uint8_t*)mmap(nullptr,capacity,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);
    assert(shared!=MAP_FAILED&&priv!=MAP_FAILED);
    Wire w{};w.shared=shared;w.base=priv;
    w.lastInstance=group;w.lastDevice=gpu;w.lastGeneration=dispatchGeneration.load();
    w.procs[OP_CmdDraw]=(PFN_vkVoidFunction)draw;
    w.procs[OP_CmdBindPipeline]=(PFN_vkVoidFunction)pipeline;
    size_t pos=0;
    ACmdDraw drawing{sample.cmd,3,1,17,0};
    ACmdBindPipeline binding{sample.cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,sample.pipelineId};
    for(int i=0;i<70;i++){
        Command ch{OP_CmdDraw,uint32_t(sizeof(Command)+sizeof(ACmdDraw))};
        memcpy(shared+pos,&ch,sizeof ch);pos+=sizeof ch;
        memcpy(shared+pos,&drawing,sizeof drawing);pos+=sizeof drawing;
        Command cb{OP_CmdBindPipeline,uint32_t(sizeof(Command)+sizeof(ACmdBindPipeline))};
        memcpy(shared+pos,&cb,sizeof cb);pos+=sizeof cb;
        memcpy(shared+pos,&binding,sizeof binding);pos+=sizeof binding;
    }
    memset(visits,0,sizeof visits);
    auto& ex=exchangeAt(shared);
    Files none{};
    assert(ex.request.send(fds[0],{protocol,(uint32_t)pos,0,0},none));
    assert(run(w,fds[1]));
    Packet resp{};Files rf;
    assert(ex.response.receive(fds[0],resp,rf)&&resp.result==0&&!rf.count);
    assert(visits[0]==70&&visits[1]==70);
    munmap(shared,wireBytes);munmap(priv,capacity);close(fds[0]);close(fds[1]);
}
static void importedImageLayouts() {
    Wire w{};
    VkImageMemoryBarrier acquire{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
    acquire.oldLayout=VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
    acquire.newLayout=VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    walk(w,acquire,false);
    assert(w.ok && acquire.oldLayout==VK_IMAGE_LAYOUT_GENERAL);
    assert(acquire.newLayout==VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
    VkImageMemoryBarrier2 release{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
    release.oldLayout=VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    release.newLayout=VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
    walk(w,release,false);
    assert(w.ok && release.newLayout==VK_IMAGE_LAYOUT_GENERAL);
    assert(release.oldLayout==VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    VkAttachmentDescription attachment{};
    attachment.initialLayout=VK_IMAGE_LAYOUT_UNDEFINED;
    attachment.finalLayout=VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
    walk(w,attachment,false);
    assert(w.ok && attachment.finalLayout==VK_IMAGE_LAYOUT_GENERAL);
    assert(attachment.initialLayout==VK_IMAGE_LAYOUT_UNDEFINED);
}
int main(int argc,char**){
    importedImageLayouts();
    nestedResults();
    Sample sample;
    rangeAndBatchChecks(sample);
    sample.run(1000);
    pthread_t ids[3];
    for(auto& id:ids)assert(!pthread_create(&id,nullptr,threaded,&sample));
    for(auto& id:ids)assert(!pthread_join(id,nullptr));
    puts("Wire: mixed draws, handles and pointer chains on three channels OK");
    if(argc>1){
        for(int j=0;j<10;j++){
            auto begin=ns();
            sample.run(150000);
            printf("600000 decoded commands %lld us\n",(ns()-begin)/1000);
        }
    }
    return 0;
}
