// Real guest encoder with a small in-memory peer. No display or GPU required.
#include "../drivers/vkbridge/guest.cc"
#include <assert.h>
#include <time.h>

static constexpr unsigned token=0x212137;
struct Reply { Op first; VkResult result; Op tail=OP_Invalid; };
struct Reader {
    Wire* wire;
    int socket;
    unsigned draws=0,scissors=0,uploads=0,finished=0,transactions=0;
    const Reply* replies=nullptr;
    unsigned remaining=0;
    static void* run(void* context){
        auto& r=*static_cast<Reader*>(context);
        auto& transfer=exchangeAt(r.wire->base);
        for(;;){
            Packet pkt{};Files f;
            if(!transfer.request.receive(r.socket,pkt,f))break;
            assert(!f.count&&pkt.bytes&&pkt.bytes<=capacity);
            r.transactions++;
            if(r.replies){
                assert(r.remaining);
                const auto& reply=*r.replies++;
                --r.remaining;
                const auto* first=(const Command*)r.wire->base;
                assert(first->op==reply.first&&first->bytes<=pkt.bytes);
                if(reply.tail!=OP_Invalid){
                    assert(pkt.bytes-first->bytes>=sizeof(Command));
                    const auto* tail=(const Command*)(r.wire->base+first->bytes);
                    assert(tail->op==reply.tail&&tail->bytes==pkt.bytes-first->bytes);
                    if(tail->op==OP_AllocateDescriptorSets&&reply.result==VK_SUCCESS){
                        // Single output handle, after the allocation info and layout.
                        uint64_t set=0x2048;
                        memcpy(r.wire->base+pkt.bytes-sizeof(set),&set,sizeof(set));
                    }
                }else assert(first->bytes==pkt.bytes);
                assert(transfer.response.send(r.socket,{protocol,0,reply.result,0},f));
                continue;
            }
            unsigned at=0;
            while(at<pkt.bytes){
                const auto* cmd=(const Command*)(r.wire->base+at);
                assert(cmd->bytes>=sizeof(Command)+8&&cmd->bytes%8==0&&cmd->bytes<=pkt.bytes-at);
                const auto* args=(const uint8_t*)(cmd+1);
                uint64_t handle=0;
                memcpy(&handle,args,8);
                assert(handle==token);
                if(cmd->op==OP_CmdDraw){
                    auto& a=*(const ACmdDraw*)args;
                    assert(a.vertexCount==r.draws+1&&a.instanceCount==1);
                    r.draws++;
                }else if(cmd->op==OP_CmdSetScissor){
                    auto& a=*(const ACmdSetScissor*)args;
                    assert(a.scissorCount>0&&a.scissorCount<=10000);
                    assert(cmd->bytes==sizeof(*cmd)+sizeof(a)+a.scissorCount*sizeof(VkRect2D));
                    const auto* rects=(const VkRect2D*)(&a+1);
                    for(unsigned k=0;k<a.scissorCount;k++)assert(rects[k].extent.width==k+13);
                    r.scissors++;
                }else if(cmd->op==OP_CmdUpdateBuffer){
                    auto& a=*(const ACmdUpdateBuffer*)args;
                    assert(a.dataSize==65536&&cmd->bytes==sizeof(*cmd)+sizeof(a)+65536);
                    auto* data=(const uint8_t*)(&a+1);
                    for(unsigned k=0;k<65536;k++)assert(data[k]==uint8_t(k+r.uploads));
                    r.uploads++;
                }else if(cmd->op==OP_BeginCommandBuffer){
                    auto& a=*(const ABeginCommandBuffer*)args;
                    assert(a.pBeginInfo);
                    const auto* bi=(const VkCommandBufferBeginInfo*)(&a+1);
                    assert(bi->pNext==nullptr);
                }else if(cmd->op==OP_EndCommandBuffer){
                    r.finished++;
                    assert(at+cmd->bytes==pkt.bytes);
                }else assert(false);
                at+=cmd->bytes;
            }
            assert(at==pkt.bytes);
            assert(transfer.response.send(r.socket,{protocol,0,0,0},f));
        }
        return nullptr;
    }
};
static void create(Wire& w,Reader& r,pthread_t& id){
    int ends[2];
    assert(!socketpair(AF_UNIX,SOCK_SEQPACKET,0,ends));
    w.socketFd=ends[0];
    w.owner=getpid();
    w.base=(uint8_t*)mmap(nullptr,wireBytes,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);
    assert(w.base!=MAP_FAILED);
    r.wire=&w;r.socket=ends[1];
    assert(!pthread_create(&id,nullptr,Reader::run,&r));
}
// Exercise the generated entry points with a peer that checks packet boundaries
// and returns one result per packet, just like the worker.
template<unsigned N,class Test> static void withReplies(const Reply (&replies)[N],Test test){
    Wire w;
    Reader r{};
    r.replies=replies;r.remaining=N;
    pthread_t id;
    create(w,r,id);
    assert(!pthread_once(&once,makeKey));
    assert(!pthread_setspecific(key,&w));
    Proxy device{};device.token=token;
    test((VkDevice)&device);
    assert(!updates.pending&&!updates.failed&&!w.dead&&w.drain());
    assert(!pthread_setspecific(key,nullptr));
    assert(!shutdown(w.socketFd,SHUT_RDWR));
    assert(!pthread_join(id,nullptr));
    assert(!r.remaining);
    close(r.socket);
    w.destroy();
}
static void immediateErrors(){
    const Reply replies[]={
        {OP_ResetCommandPool,VK_ERROR_OUT_OF_HOST_MEMORY},
        {OP_CreateFramebuffer,VK_SUCCESS},
        {OP_ResetCommandBuffer,VK_ERROR_OUT_OF_DEVICE_MEMORY},
        {OP_FreeDescriptorSets,VK_ERROR_OUT_OF_HOST_MEMORY},
        {OP_FlushMappedMemoryRanges,VK_ERROR_OUT_OF_DEVICE_MEMORY}
    };
    withReplies(replies,[](VkDevice d){
        // A failed reset must reach its caller before the framebuffer is sent.
        assert(front_vkResetCommandPool(d,(VkCommandPool)1,0)==VK_ERROR_OUT_OF_HOST_MEMORY);
        VkFramebufferCreateInfo info{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
        VkFramebuffer frame{};
        assert(front_vkCreateFramebuffer(d,&info,nullptr,&frame)==VK_SUCCESS);
        Proxy q{};q.token=token;
        assert(front_vkResetCommandBuffer((VkCommandBuffer)&q,0)==VK_ERROR_OUT_OF_DEVICE_MEMORY);
        VkDescriptorSet set=(VkDescriptorSet)2;
        assert(front_vkFreeDescriptorSets(d,(VkDescriptorPool)3,1,&set)==VK_ERROR_OUT_OF_HOST_MEMORY);
        VkMappedMemoryRange range{VK_STRUCTURE_TYPE_MAPPED_MEMORY_RANGE,nullptr,(VkDeviceMemory)4,0,64};
        assert(front_vkFlushMappedMemoryRanges(d,1,&range)==VK_ERROR_OUT_OF_DEVICE_MEMORY);
    });
}
static void trailingError(){
    const Reply replies[]={
        {OP_DestroySampler,VK_ERROR_OUT_OF_DEVICE_MEMORY,OP_CreateFramebuffer},
        {OP_DestroySampler,VK_SUCCESS,OP_CreateFramebuffer}
    };
    withReplies(replies,[](VkDevice d){
        VkFramebufferCreateInfo info{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
        VkFramebuffer frame=(VkFramebuffer)7;
        front_vkDestroySampler(d,(VkSampler)1,nullptr);
        assert(updates.pending);
        assert(front_vkCreateFramebuffer(d,&info,nullptr,&frame)==VK_ERROR_OUT_OF_DEVICE_MEMORY);
        assert(frame==(VkFramebuffer)7&&!updates.pending&&!updates.failed);
        // A recoverable error must neither replay the previous void call nor
        // disable the next batch.
        front_vkDestroySampler(d,(VkSampler)2,nullptr);
        assert(front_vkCreateFramebuffer(d,&info,nullptr,&frame)==VK_SUCCESS);
    });
}
static void descriptorPackets(){
    const Reply replies[]={
        {OP_UpdateDescriptorSets,VK_ERROR_OUT_OF_POOL_MEMORY,OP_AllocateDescriptorSets},
        {OP_UpdateDescriptorSets,VK_SUCCESS,OP_AllocateDescriptorSets},
        {OP_UpdateDescriptorSets,VK_ERROR_OUT_OF_HOST_MEMORY,OP_FreeDescriptorSets},
        {OP_UpdateDescriptorSets,VK_ERROR_OUT_OF_DEVICE_MEMORY,OP_BindBufferMemory},
        {OP_UpdateDescriptorSets,VK_SUCCESS,OP_BindImageMemory},
        {OP_UpdateDescriptorSets,VK_SUCCESS},
        {OP_FreeDescriptorSets,VK_SUCCESS},
        {OP_UpdateDescriptorSets,VK_SUCCESS},
        {OP_AllocateDescriptorSets,VK_ERROR_OUT_OF_POOL_MEMORY}
    };
    withReplies(replies,[](VkDevice d){
        VkDescriptorSetLayout layouts[65]{};
        VkDescriptorSet sets[65]{};
        for(unsigned i=0;i<65;i++){
            layouts[i]=(VkDescriptorSetLayout)(uintptr_t)(10+i);
            sets[i]=(VkDescriptorSet)(uintptr_t)(100+i);
        }
        VkDescriptorSetAllocateInfo info{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,
                                           nullptr,(VkDescriptorPool)7,1,layouts};
        VkDescriptorBufferInfo buf{(VkBuffer)6,0,32};
        VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,nullptr,
            (VkDescriptorSet)9,0,0,1,VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,nullptr,&buf,nullptr};
        auto update=[&]{
            front_vkUpdateDescriptorSets(d,1,&write,0,nullptr);
            assert(updates.pending);
        };
        VkDescriptorSet out{};
        update();
        assert(front_vkAllocateDescriptorSets(d,&info,&out)==VK_ERROR_OUT_OF_POOL_MEMORY);
        assert(!updates.pending&&!updates.failed&&!out);
        update();
        assert(front_vkAllocateDescriptorSets(d,&info,&out)==VK_SUCCESS&&out==(VkDescriptorSet)0x2048);
        update();
        assert(front_vkFreeDescriptorSets(d,info.descriptorPool,1,&out)==VK_ERROR_OUT_OF_HOST_MEMORY);
        update();
        assert(front_vkBindBufferMemory(d,(VkBuffer)8,(VkDeviceMemory)16,0)==VK_ERROR_OUT_OF_DEVICE_MEMORY);
        update();
        assert(front_vkBindImageMemory(d,(VkImage)12,(VkDeviceMemory)14,0)==VK_SUCCESS);
        // Longer arrays still drain separately.
        update();
        assert(front_vkFreeDescriptorSets(d,info.descriptorPool,65,sets)==VK_SUCCESS);
        update();
        info.descriptorSetCount=65;
        assert(front_vkAllocateDescriptorSets(d,&info,sets)==VK_ERROR_OUT_OF_POOL_MEMORY);
    });
}
struct Commands {
    Wire* wire;
    VkCommandBuffer cmd;
    static void* record(void* ptr){
        auto& state=*static_cast<Commands*>(ptr);
        auto* w=state.wire;
        auto* base=w->base;
        for(unsigned j=0;j<2600;j++){
            ACmdDraw draw{state.cmd,j+1,1,0,0};
            assert(!sendRaw(w,OP_CmdDraw,draw,true));
            if(!(j%31)){
                VkRect2D rects[11]{};
                for(unsigned i=0;i<11;i++)rects[i].extent.width=13+i;
                ACmdSetScissor clip{state.cmd,0,11,rects};
                assert(!sendRaw(w,OP_CmdSetScissor,clip,true));
            }
            assert(w->base==base&&w->pos==0&&w->limit==capacity&&w->ok&&!w->dead);
        }
        return nullptr;
    }
};
static long long nowNs(){
    timespec ts{};
    clock_gettime(CLOCK_MONOTONIC,&ts);
    return (long long)ts.tv_sec*1000000000+ts.tv_nsec;
}
int main(int argc,char**){
    immediateErrors();
    trailingError();
    descriptorPackets();
    puts("Vulkan results: immediate errors and recoverable trailing error OK");
    Proxy q{};
    q.token=token;
    auto cmd=(VkCommandBuffer)&q;
    Wire w,local;
    Reader r{};
    pthread_t id,secondary;
    create(w,r,id);
    local.base=(uint8_t*)mmap(nullptr,wireBytes,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);
    assert(local.base!=MAP_FAILED);
    local.owner=w.owner;
    Commands group{&local,cmd};
    assert(!pthread_create(&secondary,nullptr,Commands::record,&group));
    assert(!pthread_join(secondary,nullptr));
    local.destroy();
    // Continue the same buffer on a different thread and force several
    // batches, including a single packet larger than the batch maximum.
    uint8_t bytes[65536];
    for(unsigned j=0;j<8;j++){
        for(unsigned k=0;k<sizeof bytes;k++)bytes[k]=uint8_t(k+j);
        ACmdUpdateBuffer a{cmd,(VkBuffer)1,0,sizeof bytes,bytes};
        assert(!sendRaw(&w,OP_CmdUpdateBuffer,a,true));
    }
    auto* rects=(VkRect2D*)calloc(10000,sizeof(VkRect2D));
    assert(rects);
    for(unsigned k=0;k<10000;k++)rects[k].extent.width=k+13;
    ACmdSetScissor clip{cmd,0,10000,rects};
    assert(!sendRaw(&w,OP_CmdSetScissor,clip,true));
    free(rects);
    ACmdDraw more{cmd,2601,1,0,0};
    assert(!sendRaw(&w,OP_CmdDraw,more,true));
    AEndCommandBuffer end{cmd};
    assert(!sendRaw(&w,OP_EndCommandBuffer,end,false));
    // Unknown pNext on streamed BeginCommandBuffer must stay filtered in queue->stream.
    VkBaseInStructure unknown{(VkStructureType)0x7ffffff0,nullptr};
    VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,&unknown,0,nullptr};
    ABeginCommandBuffer beginCmd{cmd,&bi};
    assert(!sendRaw(&w,OP_BeginCommandBuffer,beginCmd,false));
    assert(bi.pNext==&unknown);
    assert(!sendRaw(&w,OP_EndCommandBuffer,end,false));
    assert(!q.used&&!w.dead&&w.pos==0&&w.limit==capacity);
    assert(!shutdown(w.socketFd,SHUT_RDWR));
    assert(!pthread_join(id,nullptr));
    close(r.socket);
    assert(r.draws==2601&&r.scissors==85&&r.finished==2&&r.uploads==8&&r.transactions>=10);
    printf("Command recording: %u draws, %u clips, %u uploads, %u packets, thread handoff OK\n",
           r.draws,r.scissors,r.uploads,r.transactions);
    if(argc>2){
        VkRect2D rect{{0,0},{1344,2992}};
        VkDescriptorSet sets[]={(VkDescriptorSet)4,(VkDescriptorSet)5};
        VkBuffer buffers[]={(VkBuffer)10,(VkBuffer)11};
        VkDeviceSize offsets[]={0,192};
        uint32_t values[24]{};
        ACmdSetScissor clipped{cmd,0,1,&rect};
        ACmdBindPipeline pipe{cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,(VkPipeline)1};
        ACmdBindVertexBuffers vertices{cmd,0,2,buffers,offsets};
        ACmdBindDescriptorSets bindings{cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,(VkPipelineLayout)7,0,2,sets,0,nullptr};
        ACmdPushConstants push{cmd,(VkPipelineLayout)7,VK_SHADER_STAGE_VERTEX_BIT,0,96,values};
        for(int k=0;k<12;k++){
            auto start=nowNs();
            for(int i=0;i<3800;i++){
                q.used=0;
                for(int j=0;j<136;j++){
                    more.firstVertex=i+j;
                    values[0]=more.firstVertex;
                    assert(!sendRaw(&w,OP_CmdBindPipeline,pipe,true));
                    assert(!sendRaw(&w,OP_CmdSetScissor,clipped,true));
                    assert(!sendRaw(&w,OP_CmdBindDescriptorSets,bindings,true));
                    assert(!sendRaw(&w,OP_CmdBindVertexBuffers,vertices,true));
                    assert(!sendRaw(&w,OP_CmdPushConstants,push,true));
                    values[0]++;
                    assert(!sendRaw(&w,OP_CmdPushConstants,push,true));
                    assert(!sendRaw(&w,OP_CmdDraw,more,true));
                }
                __asm__ volatile("" : : "r"(q.stream) : "memory");
            }
            printf("3617600 UI calls %lld us\n",(nowNs()-start)/1000);
        }
    }else if(argc>1){
        VkRect2D rect{{0,0},{1344,2992}};
        ACmdSetScissor clipped{cmd,0,1,&rect};
        for(int k=0;k<6;k++){
            auto start=nowNs();
            for(int i=0;i<4000;i++){
                q.used=0;
                for(int j=0;j<500;j++){
                    more.firstVertex=i+j;
                    assert(!sendRaw(&w,OP_CmdDraw,more,true));
                    assert(!sendRaw(&w,OP_CmdSetScissor,clipped,true));
                }
                __asm__ volatile("" : : "r"(q.stream) : "memory");
            }
            printf("4000000 mixed calls %lld us\n",(nowNs()-start)/1000);
        }
    }
    free(q.stream);
    w.destroy();
    return 0;
}
