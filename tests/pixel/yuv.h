// Import a two-plane HarmonyOS image through the real guest ICD. The
// CPU writes a copy of a test picture only after the layout is established.
#pragma once
#define VK_NO_PROTOTYPES
#define VK_USE_PLATFORM_OHOS
#include <vulkan/vulkan.h>
#include "link.h"
#include "yuv.inc"

namespace {
static int sampleVideo(int w,int h,int color,int stride,size_t bytes,const u8* decoded){
    void* lib=dlopen("/vendor/lib64/passthrough/vulkan.msh.so",RTLD_NOW);
    if(!lib)return 40;
    auto get=(PFN_vkGetInstanceProcAddr)dlsym(lib,"vk_icdGetInstanceProcAddr");
    if(!get)return 41;
    VkInstance instance=nullptr;
    VkApplicationInfo ai{VK_STRUCTURE_TYPE_APPLICATION_INFO};
    ai.apiVersion=VK_API_VERSION_1_3;
    VkInstanceCreateInfo ic{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
    ic.pApplicationInfo=&ai;
#define INST(fn) ((PFN_##fn)get(instance,#fn))
#define DEV(fn) ((PFN_##fn)gd(device,#fn))
#define TRY(f) do { VkResult _r=(f); if(_r){printf("YUV line %d status %d\n",__LINE__,_r);return 42;} } while(0)
    TRY(INST(vkCreateInstance)(&ic,nullptr,&instance));
    auto gd=INST(vkGetDeviceProcAddr);
    VkPhysicalDevice gpu{};
    u32 count=1;
    TRY(INST(vkEnumeratePhysicalDevices)(instance,&count,&gpu));
    if(!count||!gd)return 43;
    VkPhysicalDeviceSamplerYcbcrConversionFeatures ycbcr{
        VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SAMPLER_YCBCR_CONVERSION_FEATURES};
    VkPhysicalDeviceFeatures2 f{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2,&ycbcr};
    INST(vkGetPhysicalDeviceFeatures2)(gpu,&f);
    if(!ycbcr.samplerYcbcrConversion){puts("YUV sampler unavailable");return 44;}
    float weight=1;
    VkDeviceQueueCreateInfo queueConfig{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,nullptr,0,0,1,&weight};
    const char* ext[]={"VK_OHOS_native_buffer","VK_OHOS_external_memory"};
    VkDeviceCreateInfo dc{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,&ycbcr,0,1,&queueConfig,0,nullptr,2,ext};
    VkDevice device;
    TRY(INST(vkCreateDevice)(gpu,&dc,nullptr,&device));
    VkQueue queue;
    DEV(vkGetDeviceQueue)(device,0,0,&queue);

    BufferHandle handle{};
    handle.width=w;handle.height=h;handle.format=color;handle.stride=stride;
    handle.size=(int)bytes;handle.usage=0x540;handle.fd=heap_alloc(bytes);
    if(handle.fd<0){perror("YUV allocation");return 45;}
    struct Native { VkStructureType type; const void* next; BufferHandle* h; };
    Native native{(VkStructureType)1000453001,nullptr,&handle};
    VkImageCreateInfo imageInfo{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,&native};
    imageInfo.imageType=VK_IMAGE_TYPE_2D;
    imageInfo.extent={(u32)w,(u32)h,1};
    imageInfo.mipLevels=imageInfo.arrayLayers=1;
    imageInfo.samples=VK_SAMPLE_COUNT_1_BIT;
    imageInfo.usage=VK_IMAGE_USAGE_SAMPLED_BIT;
    VkImage image{};
    TRY(DEV(vkCreateImage)(device,&imageInfo,nullptr,&image));
    VkExternalFormatOHOS external{VK_STRUCTURE_TYPE_EXTERNAL_FORMAT_OHOS,nullptr,(u64)color};
    VkSamplerYcbcrConversionCreateInfo cc{VK_STRUCTURE_TYPE_SAMPLER_YCBCR_CONVERSION_CREATE_INFO,&external};
    cc.ycbcrModel=VK_SAMPLER_YCBCR_MODEL_CONVERSION_YCBCR_709;
    cc.ycbcrRange=VK_SAMPLER_YCBCR_RANGE_ITU_NARROW;
    cc.xChromaOffset=cc.yChromaOffset=VK_CHROMA_LOCATION_MIDPOINT;
    cc.chromaFilter=VK_FILTER_NEAREST;
    VkSamplerYcbcrConversion conversion{};
    TRY(DEV(vkCreateSamplerYcbcrConversion)(device,&cc,nullptr,&conversion));
    VkSamplerYcbcrConversionInfo yc{VK_STRUCTURE_TYPE_SAMPLER_YCBCR_CONVERSION_INFO,nullptr,conversion};
    VkImageSubresourceRange range{VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
    VkImageViewCreateInfo vc{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,&yc};
    vc.image=image;vc.viewType=VK_IMAGE_VIEW_TYPE_2D;vc.subresourceRange=range;
    VkImageView view{};
    TRY(DEV(vkCreateImageView)(device,&vc,nullptr,&view));
    VkSamplerCreateInfo sc{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO,&yc};
    sc.addressModeU=sc.addressModeV=sc.addressModeW=VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    VkSampler sampler{};
    TRY(DEV(vkCreateSampler)(device,&sc,nullptr,&sampler));

    const size_t size=(size_t)w*h*4;
    VkBufferCreateInfo bc{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,nullptr,0,size,VK_BUFFER_USAGE_STORAGE_BUFFER_BIT};
    VkBuffer output;
    TRY(DEV(vkCreateBuffer)(device,&bc,nullptr,&output));
    VkMemoryRequirements req{};
    DEV(vkGetBufferMemoryRequirements)(device,output,&req);
    VkPhysicalDeviceMemoryProperties props{};
    INST(vkGetPhysicalDeviceMemoryProperties)(gpu,&props);
    u32 type=0;
    while(type<props.memoryTypeCount&&(!(req.memoryTypeBits&(1u<<type))||
          (props.memoryTypes[type].propertyFlags&6)!=6))++type;
    if(type>=props.memoryTypeCount||size>req.size)return 46;
    VkMemoryAllocateInfo alloc{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,nullptr,req.size,type};
    VkDeviceMemory memory;
    TRY(DEV(vkAllocateMemory)(device,&alloc,nullptr,&memory));
    TRY(DEV(vkBindBufferMemory)(device,output,memory,0));

    VkDescriptorSetLayoutBinding bindings[]={
        {0,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,1,VK_SHADER_STAGE_COMPUTE_BIT,&sampler},
        {1,VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,1,VK_SHADER_STAGE_COMPUTE_BIT,nullptr}};
    VkDescriptorSetLayoutCreateInfo ds{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO,nullptr,0,2,bindings};
    VkDescriptorSetLayout layout;
    TRY(DEV(vkCreateDescriptorSetLayout)(device,&ds,nullptr,&layout));
    VkPipelineLayoutCreateInfo plc{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,nullptr,0,1,&layout};
    VkPipelineLayout pl;
    TRY(DEV(vkCreatePipelineLayout)(device,&plc,nullptr,&pl));
    VkDescriptorPoolSize pools[]={{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,4},{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,1}};
    VkDescriptorPoolCreateInfo poolConfig{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO,nullptr,0,1,2,pools};
    VkDescriptorPool descriptors;
    TRY(DEV(vkCreateDescriptorPool)(device,&poolConfig,nullptr,&descriptors));
    VkDescriptorSetAllocateInfo allocate{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO,nullptr,descriptors,1,&layout};
    VkDescriptorSet set{};
    TRY(DEV(vkAllocateDescriptorSets)(device,&allocate,&set));
    VkDescriptorImageInfo source{sampler,view,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    VkDescriptorBufferInfo target{output,0,size};
    VkWriteDescriptorSet writes[]={
        {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,nullptr,set,0,0,1,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,&source},
        {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,nullptr,set,1,0,1,VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,nullptr,&target}};
    DEV(vkUpdateDescriptorSets)(device,2,writes,0,nullptr);
    VkShaderModuleCreateInfo moduleInfo{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,nullptr,0,sizeof(yuv_shader),yuv_shader};
    VkShaderModule shader;
    TRY(DEV(vkCreateShaderModule)(device,&moduleInfo,nullptr,&shader));
    VkComputePipelineCreateInfo pc{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
    pc.layout=pl;
    pc.stage={VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,nullptr,0,VK_SHADER_STAGE_COMPUTE_BIT,shader,"main"};
    VkPipeline pipeline;
    TRY(DEV(vkCreateComputePipelines)(device,VK_NULL_HANDLE,1,&pc,nullptr,&pipeline));

    VkCommandPoolCreateInfo ci{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
    VkCommandPool pool;
    TRY(DEV(vkCreateCommandPool)(device,&ci,nullptr,&pool));
    VkCommandBufferAllocateInfo ca{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,nullptr,pool,VK_COMMAND_BUFFER_LEVEL_PRIMARY,2};
    VkCommandBuffer cmd[2];
    TRY(DEV(vkAllocateCommandBuffers)(device,&ca,cmd));
    VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    VkImageMemoryBarrier barrier{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,nullptr,0,VK_ACCESS_HOST_WRITE_BIT,
        VK_IMAGE_LAYOUT_UNDEFINED,VK_IMAGE_LAYOUT_GENERAL,VK_QUEUE_FAMILY_IGNORED,VK_QUEUE_FAMILY_IGNORED,image,range};
    VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
    si.commandBufferCount=1;si.pCommandBuffers=cmd;
    TRY(DEV(vkBeginCommandBuffer)(cmd[0],&bi));
    DEV(vkCmdPipelineBarrier)(cmd[0],VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,VK_PIPELINE_STAGE_HOST_BIT,0,
            0,nullptr,0,nullptr,1,&barrier);
    TRY(DEV(vkEndCommandBuffer)(cmd[0]));
    TRY(DEV(vkQueueSubmit)(queue,1,&si,VK_NULL_HANDLE));
    TRY(DEV(vkQueueWaitIdle)(queue));
    void* dst=mmap(nullptr,bytes,PROT_WRITE|PROT_READ,MAP_SHARED,handle.fd,0);
    if(dst==MAP_FAILED)return 47;
    cpu_sync(handle.fd,false);
    memcpy(dst,decoded,bytes);
    cpu_sync(handle.fd,true);
    munmap(dst,bytes);

    auto c=cmd[1];
    si.pCommandBuffers=&c;
    TRY(DEV(vkBeginCommandBuffer)(c,&bi));
    barrier.srcAccessMask=VK_ACCESS_HOST_WRITE_BIT;barrier.dstAccessMask=VK_ACCESS_SHADER_READ_BIT;
    barrier.oldLayout=VK_IMAGE_LAYOUT_GENERAL;barrier.newLayout=VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    DEV(vkCmdPipelineBarrier)(c,VK_PIPELINE_STAGE_HOST_BIT,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,0,
            0,nullptr,0,nullptr,1,&barrier);
    DEV(vkCmdBindPipeline)(c,VK_PIPELINE_BIND_POINT_COMPUTE,pipeline);
    DEV(vkCmdBindDescriptorSets)(c,VK_PIPELINE_BIND_POINT_COMPUTE,pl,0,1,&set,0,nullptr);
    DEV(vkCmdDispatch)(c,(w+7)/8,(h+7)/8,1);
    VkMemoryBarrier ready{VK_STRUCTURE_TYPE_MEMORY_BARRIER,nullptr,VK_ACCESS_SHADER_WRITE_BIT,VK_ACCESS_HOST_READ_BIT};
    DEV(vkCmdPipelineBarrier)(c,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_PIPELINE_STAGE_HOST_BIT,0,
            1,&ready,0,nullptr,0,nullptr);
    TRY(DEV(vkEndCommandBuffer)(c));
    TRY(DEV(vkQueueSubmit)(queue,1,&si,VK_NULL_HANDLE));
    TRY(DEV(vkQueueWaitIdle)(queue));
    void* ptr=nullptr;
    TRY(DEV(vkMapMemory)(device,memory,0,req.size,0,&ptr));
    auto* rgb=(const u8*)ptr;
    unsigned wrong=0,maximum=0;
    bool ten=color==35||color==36,vu=color==25||color==36;
    auto read=[&](int x,int y)->float{
        auto p=decoded+(size_t)y*stride+x*(ten?2:1);
        return ten?p[1]+float(p[0]>>6)*0.25f:p[0];
    };
    // BT.709 limited range. Use actual codec output as the reference,
    // keeping encoder quantisation out of the conversion measurement.
    for(int y=0;y<h;y++)for(int x=0;x<w;x++){
        float luma=(read(x,y)-16)*255/219;
        float u=(read((x&~1)+vu,h+y/2)-128)*255/224;
        float v=(read((x&~1)+!vu,h+y/2)-128)*255/224;
        float expected[]={luma+1.5748f*v,luma-0.187324f*u-0.468124f*v,luma+1.8556f*u,255.f};
        auto actual=rgb+4*((size_t)y*w+x);
        unsigned delta=0;
        for(int k=0;k<4;k++){
            int value=expected[k]<0?0:expected[k]>255?255:int(expected[k]+0.5f);
            unsigned diff=abs(value-actual[k]);
            if(diff>delta)delta=diff;
        }
        if(delta>maximum)maximum=delta;
        if(delta>4)wrong++;
    }
    printf("YUV %dx%d format %d: %d sampled, peak RGB delta %u, %u above four\n",
            w,h,color,w*h,maximum,wrong);
    DEV(vkUnmapMemory)(device,memory);
    DEV(vkDestroyCommandPool)(device,pool,nullptr);
    DEV(vkDestroyPipeline)(device,pipeline,nullptr);
    DEV(vkDestroyShaderModule)(device,shader,nullptr);
    DEV(vkDestroyDescriptorPool)(device,descriptors,nullptr);
    DEV(vkDestroyPipelineLayout)(device,pl,nullptr);
    DEV(vkDestroyDescriptorSetLayout)(device,layout,nullptr);
    DEV(vkDestroyBuffer)(device,output,nullptr);
    DEV(vkFreeMemory)(device,memory,nullptr);
    DEV(vkDestroyImageView)(device,view,nullptr);
    DEV(vkDestroySampler)(device,sampler,nullptr);
    DEV(vkDestroySamplerYcbcrConversion)(device,conversion,nullptr);
    DEV(vkDestroyImage)(device,image,nullptr);
    close(handle.fd);
    DEV(vkDestroyDevice)(device,nullptr);
    INST(vkDestroyInstance)(instance,nullptr);
#undef TRY
#undef DEV
#undef INST
    return wrong?48:0;
}
}
