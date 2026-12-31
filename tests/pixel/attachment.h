// DDGR can reference a colour target as an input attachment even when the
// original OHOS usage did not request that view. Exercise the real input
// image on both the software driver and the Android bridge.
#pragma once
#include <pthread.h>
#include "all.vert.h"
#include "attachment.frag.h"

static int attachment(PFN_vkGetDeviceProcAddr proc, VkDevice d, VkQueue q,
                      VkCommandPool pool, VkImage input, uint32_t w, uint32_t h,
                      VkBuffer copy, uint32_t *pixels, uint32_t memType, unsigned passes) {
    const bool same = passes != 0;
    const bool overlap = passes > 1;
#define VK(n) reinterpret_cast<PFN_##n>(proc(d,#n))
#define CHECK(expr) do { VkResult result_=(expr); if(result_!=VK_SUCCESS) { \
    printf("attachment line %d: %d\n",__LINE__,result_); return 1; } } while(0)
    const VkFormat fmt=VK_FORMAT_R8G8B8A8_UNORM;
    const uint32_t count=same?1:2;
    const VkImageLayout general=VK_IMAGE_LAYOUT_GENERAL;
    VkImage images[2]={input,VK_NULL_HANDLE};
    VkDeviceMemory mem{};
    if (!same) {
        VkImageCreateInfo info{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
        info.imageType=VK_IMAGE_TYPE_2D;
        info.extent={w,h,1};
        info.mipLevels=info.arrayLayers=1;
        info.format=fmt;
        info.samples=VK_SAMPLE_COUNT_1_BIT;
        info.usage=VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
        CHECK(VK(vkCreateImage)(d,&info,nullptr,&images[1]));
        VkMemoryRequirements req{};
        VK(vkGetImageMemoryRequirements)(d,images[1],&req);
        if(!(req.memoryTypeBits&(1u<<memType)))return 2;
        VkMemoryAllocateInfo alloc{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,nullptr,req.size,memType};
        CHECK(VK(vkAllocateMemory)(d,&alloc,nullptr,&mem));
        CHECK(VK(vkBindImageMemory)(d,images[1],mem,0));
    }
    VkImageView views[2]{};
    VkAttachmentDescription att[2]{};
    for(uint32_t i=0;i<count;i++) {
        VkImageViewCreateInfo v{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        v.image=images[i];
        v.viewType=VK_IMAGE_VIEW_TYPE_2D;
        v.format=fmt;
        v.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
        CHECK(VK(vkCreateImageView)(d,&v,nullptr,&views[i]));
        att[i].format=fmt;
        att[i].samples=VK_SAMPLE_COUNT_1_BIT;
        att[i].loadOp=i?VK_ATTACHMENT_LOAD_OP_DONT_CARE:
            (overlap?VK_ATTACHMENT_LOAD_OP_CLEAR:VK_ATTACHMENT_LOAD_OP_LOAD);
        att[i].storeOp=VK_ATTACHMENT_STORE_OP_STORE;
        att[i].stencilLoadOp=VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        att[i].stencilStoreOp=VK_ATTACHMENT_STORE_OP_DONT_CARE;
        att[i].initialLayout=i?VK_IMAGE_LAYOUT_UNDEFINED:general;
        att[i].finalLayout=general;
    }
    VkDescriptorSetLayoutBinding bind{0,VK_DESCRIPTOR_TYPE_INPUT_ATTACHMENT,1,VK_SHADER_STAGE_FRAGMENT_BIT,nullptr};
    VkDescriptorSetLayoutCreateInfo lc{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,nullptr,0,1,&bind};
    VkDescriptorSetLayout layout{};
    CHECK(VK(vkCreateDescriptorSetLayout)(d,&lc,nullptr,&layout));
    VkDescriptorPoolSize size{bind.descriptorType,2};
    VkDescriptorPoolCreateInfo pc{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,nullptr,0,2,1,&size};
    VkDescriptorPool dp{};
    CHECK(VK(vkCreateDescriptorPool)(d,&pc,nullptr,&dp));
    VkDescriptorSetAllocateInfo alloc{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,nullptr,dp,1,&layout};
    VkDescriptorSet set{};
    CHECK(VK(vkAllocateDescriptorSets)(d,&alloc,&set));
    VkDescriptorImageInfo image{VK_NULL_HANDLE,views[0],general};
    VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,nullptr,set,0,0,1,bind.descriptorType,&image};
    if(passes==3){
        // Fill and spill the small packet batch on one thread. The
        // descriptor must survive the writer and be visible on another.
        VkDescriptorSet scratch{};
        CHECK(VK(vkAllocateDescriptorSets)(d,&alloc,&scratch));
        struct Task { PFN_vkUpdateDescriptorSets update; VkDevice device; const VkWriteDescriptorSet* write; VkDescriptorSet scratch; };
        Task t{VK(vkUpdateDescriptorSets),d,&write,scratch};
        pthread_t writer;
        if(pthread_create(&writer,nullptr,[](void* ptr)->void*{
            auto& t=*(Task*)ptr;
            auto dummy=*t.write;dummy.dstSet=t.scratch;
            for(int j=0;j<1399;++j)t.update(t.device,1,&dummy,0,nullptr);
            t.update(t.device,1,t.write,0,nullptr);
            return nullptr;
        },&t))return 99;
        if(pthread_join(writer,nullptr))return 99;
        printf("descriptor batch: 1400 cross-thread writes\n");
    }else VK(vkUpdateDescriptorSets)(d,1,&write,0,nullptr);
    VkPipelineLayoutCreateInfo pli{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,nullptr,0,1,&layout};
    VkPipelineLayout pl{};
    CHECK(VK(vkCreatePipelineLayout)(d,&pli,nullptr,&pl));

    VkAttachmentReference src{0,general},dst{count-1,general};
    VkSubpassDescription pass{};
    pass.pipelineBindPoint=VK_PIPELINE_BIND_POINT_GRAPHICS;
    if(same) pass.flags=VK_SUBPASS_DESCRIPTION_RASTERIZATION_ORDER_ATTACHMENT_COLOR_ACCESS_BIT_EXT;
    pass.inputAttachmentCount=pass.colorAttachmentCount=1;
    pass.pInputAttachments=&src;
    pass.pColorAttachments=&dst;
    VkRenderPassCreateInfo rpi{VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO,nullptr,0,count,att,1,&pass};
    VkRenderPass rp{};
    CHECK(VK(vkCreateRenderPass)(d,&rpi,nullptr,&rp));
    VkFramebufferCreateInfo fbci{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO,nullptr,0,rp,count,views,w,h,1};
    VkFramebuffer fb{};
    CHECK(VK(vkCreateFramebuffer)(d,&fbci,nullptr,&fb));
    if(passes==3 && getenv("MSH_TEST_RENDERER")){
        // Each replacement is used below. The direct bridge gives every
        // new object a different token, so equal tokens prove real reuse.
        VkImageViewCreateInfo v{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        v.image=images[0];v.viewType=VK_IMAGE_VIEW_TYPE_2D;v.format=fmt;
        v.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
        auto oldView=views[0];
        auto oldFrame=fb;
        for(unsigned i=0;i<600;i++){
            VK(vkDestroyFramebuffer)(d,fb,nullptr);
            VK(vkDestroyImageView)(d,views[0],nullptr);
            CHECK(VK(vkCreateImageView)(d,&v,nullptr,&views[0]));
            CHECK(VK(vkCreateFramebuffer)(d,&fbci,nullptr,&fb));
            if(fb!=oldFrame||views[0]!=oldView){
                printf("renderer pool mismatch %u\n",i);return 1;
            }
        }
        image.imageView=views[0];
        VK(vkUpdateDescriptorSets)(d,1,&write,0,nullptr);
        puts("renderer pool: 600 views + 600 framebuffers");
        // Rapidly retire independent resources from alternating threads.
        // Resources here are never submitted. Check fence status, resource
        // queries, reuse of table slots and explicit device-idle boundaries.
        struct Retirement {
            PFN_vkGetDeviceProcAddr get;
            VkDevice d;
            int r;
        };
        Retirement stress[2]={{proc,d,0},{proc,d,0}};
        auto recycle=[](void* arg)->void*{
            auto& job=*static_cast<Retirement*>(arg);
            auto proc=job.get;
            auto d=job.d;
            VkFenceCreateInfo f{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO,nullptr,VK_FENCE_CREATE_SIGNALED_BIT};
            VkSemaphoreCreateInfo s{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
            VkBufferCreateInfo b{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
            b.size=128;b.usage=VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
            VkImageCreateInfo k{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
            k.imageType=VK_IMAGE_TYPE_2D;k.extent={32,32,1};k.mipLevels=k.arrayLayers=1;
            k.format=VK_FORMAT_R8G8B8A8_UNORM;k.samples=VK_SAMPLE_COUNT_1_BIT;
            k.usage=VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
            for(unsigned j=0;j<64;j++){
                VkFence fence{};
                VkSemaphore sem{};
                VkBuffer buf{};
                VkImage img{};
                VkMemoryRequirements m{};
                if(VK(vkCreateFence)(d,&f,nullptr,&fence)||!fence||
                   VK(vkGetFenceStatus)(d,fence)||VK(vkCreateSemaphore)(d,&s,nullptr,&sem)||!sem||
                   VK(vkCreateBuffer)(d,&b,nullptr,&buf)||!buf){job.r=1;return nullptr;}
                VK(vkGetBufferMemoryRequirements)(d,buf,&m);
                if(m.size<b.size||!m.memoryTypeBits||VK(vkCreateImage)(d,&k,nullptr,&img)||!img){
                    job.r=2;return nullptr;
                }
                VK(vkGetImageMemoryRequirements)(d,img,&m);
                if(m.size<4096||!m.memoryTypeBits){job.r=3;return nullptr;}
                VK(vkDestroyImage)(d,img,nullptr);
                VK(vkDestroyBuffer)(d,buf,nullptr);
                VK(vkDestroySemaphore)(d,sem,nullptr);
                VK(vkDestroyFence)(d,fence,nullptr);
            }
            return nullptr;
        };
        pthread_t task;
        if(pthread_create(&task,nullptr,recycle,stress))return 3;
        recycle(stress+1);
        if(pthread_join(task,nullptr)||stress[0].r||stress[1].r)return 4;
        CHECK(VK(vkDeviceWaitIdle)(d));
        puts("renderer retire: 512 objects, two threads");
    }
    VkPipelineShaderStageCreateInfo stages[2]{};
    for(unsigned i=0;i<2;i++){
        VkShaderModuleCreateInfo sm{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
        sm.pCode=i?sh_attachment:sh_all;
        sm.codeSize=i?sizeof(sh_attachment):sizeof(sh_all);
        stages[i].sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        stages[i].stage=i?VK_SHADER_STAGE_FRAGMENT_BIT:VK_SHADER_STAGE_VERTEX_BIT;
        stages[i].pName="main";
        CHECK(VK(vkCreateShaderModule)(d,&sm,nullptr,&stages[i].module));
    }
    VkViewport vp{0,0,float(w),float(h),0,1};
    VkRect2D rect{{0,0},{w,h}};
    VkPipelineViewportStateCreateInfo vs{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO,nullptr,0,1,&vp,1,&rect};
    VkPipelineVertexInputStateCreateInfo vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
    ia.topology=VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
    rs.lineWidth=1;
    VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
    ms.rasterizationSamples=VK_SAMPLE_COUNT_1_BIT;
    VkPipelineColorBlendAttachmentState color{};
    color.colorWriteMask=15;
    VkPipelineColorBlendStateCreateInfo blend{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
    if(same) blend.flags=VK_PIPELINE_COLOR_BLEND_STATE_CREATE_RASTERIZATION_ORDER_ATTACHMENT_ACCESS_BIT_EXT;
    blend.attachmentCount=1;
    blend.pAttachments=&color;
    VkGraphicsPipelineCreateInfo pi{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
    pi.stageCount=2; pi.pStages=stages;
    pi.pVertexInputState=&vi; pi.pInputAssemblyState=&ia;
    pi.pViewportState=&vs; pi.pRasterizationState=&rs;
    pi.pMultisampleState=&ms; pi.pColorBlendState=&blend;
    pi.layout=pl; pi.renderPass=rp;
    VkPipeline pipeline{};
    CHECK(VK(vkCreateGraphicsPipelines)(d,VK_NULL_HANDLE,1,&pi,nullptr,&pipeline));

    VkCommandBufferAllocateInfo ca{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,nullptr,pool,VK_COMMAND_BUFFER_LEVEL_PRIMARY,1};
    VkCommandBuffer cmd{};
    CHECK(VK(vkAllocateCommandBuffers)(d,&ca,&cmd));
    VkCommandBufferBeginInfo start{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    CHECK(VK(vkBeginCommandBuffer)(cmd,&start));
    auto barrier=[&](VkAccessFlags from,VkAccessFlags to,VkPipelineStageFlags a,VkPipelineStageFlags b){
        VkMemoryBarrier m{VK_STRUCTURE_TYPE_MEMORY_BARRIER,nullptr,from,to};
        VK(vkCmdPipelineBarrier)(cmd,a,b,0,1,&m,0,nullptr,0,nullptr);
    };
    barrier(VK_ACCESS_MEMORY_WRITE_BIT,VK_ACCESS_INPUT_ATTACHMENT_READ_BIT,
            VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
    VkRenderPassBeginInfo begin{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO,nullptr,rp,fb,rect};
    VkClearValue clear{};
    clear.color={{1,0.5f,0,1}};
    if (overlap) {
        begin.clearValueCount=1;
        begin.pClearValues=&clear;
    }
    VK(vkCmdBeginRenderPass)(cmd,&begin,VK_SUBPASS_CONTENTS_INLINE);
    VK(vkCmdBindPipeline)(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,pipeline);
    VK(vkCmdBindDescriptorSets)(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,pl,0,1,&set,0,nullptr);
    // Each overlapping triangle swaps red and blue. A whole tile composed
    // from the last triangle alone has the wrong parity, as does a stale read.
    VK(vkCmdDraw)(cmd,3,overlap?passes:1,0,0);
    VK(vkCmdEndRenderPass)(cmd);
    barrier(VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,VK_ACCESS_TRANSFER_READ_BIT,
            VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT);
    VkBufferImageCopy region{0,0,0,{VK_IMAGE_ASPECT_COLOR_BIT,0,0,1},{0,0,0},{w,h,1}};
    VK(vkCmdCopyImageToBuffer)(cmd,images[count-1],general,copy,1,&region);
    barrier(VK_ACCESS_TRANSFER_WRITE_BIT,VK_ACCESS_HOST_READ_BIT,
            VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_HOST_BIT);
    CHECK(VK(vkEndCommandBuffer)(cmd));
    VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
    submit.commandBufferCount=1; submit.pCommandBuffers=&cmd;
    memset(pixels,0,w*h*4);
    CHECK(VK(vkQueueSubmit)(q,1,&submit,VK_NULL_HANDLE));
    CHECK(VK(vkQueueWaitIdle)(q));
    unsigned wrong=0;
    uint32_t expected=overlap&&passes%2==0 ? 0xff0080ffu : 0xffff8000u;
    for(unsigned i=0;i<w*h;i++)wrong+=pixels[i]!=expected;
    printf("subpass %ux%u %s x%u: %08x, %u wrong pixels\n",w,h,
           same?"in-place":"two targets",overlap?passes:1,pixels[0],wrong);
    VK(vkFreeCommandBuffers)(d,pool,1,&cmd);
    VK(vkDestroyPipeline)(d,pipeline,nullptr);
    for(auto &st:stages)VK(vkDestroyShaderModule)(d,st.module,nullptr);
    VK(vkDestroyFramebuffer)(d,fb,nullptr);
    VK(vkDestroyRenderPass)(d,rp,nullptr);
    VK(vkDestroyPipelineLayout)(d,pl,nullptr);
    VK(vkDestroyDescriptorPool)(d,dp,nullptr);
    VK(vkDestroyDescriptorSetLayout)(d,layout,nullptr);
    for(uint32_t i=0;i<count;i++)VK(vkDestroyImageView)(d,views[i],nullptr);
    if (!same) {
        VK(vkDestroyImage)(d,images[1],nullptr);
        VK(vkFreeMemory)(d,mem,nullptr);
    }
    return wrong!=0;
#undef CHECK
#undef VK
}
