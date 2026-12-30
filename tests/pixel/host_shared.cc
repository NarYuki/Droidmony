// Exercise CPU->GPU and GPU->CPU on cached shared pages through Vulkan.
#include <vulkan/vulkan.h>
#include <stdio.h>
#include <time.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <fcntl.h>
#include <unistd.h>
#define OK(expr) do {auto r=(expr); if(r!=VK_SUCCESS){printf("failed %d at %d %s\n",int(r),__LINE__,#expr);return 2;}}while(0)
static long long timestamp(){
    timespec ts;clock_gettime(CLOCK_MONOTONIC,&ts);
    return ts.tv_sec*1000000000ll+ts.tv_nsec;
}
int main(){
    VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
    app.apiVersion=VK_API_VERSION_1_3;
    VkInstanceCreateInfo ic{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
    ic.pApplicationInfo=&app;
    VkInstance in;
    OK(vkCreateInstance(&ic,nullptr,&in));
    uint32_t n=1;
    VkPhysicalDevice gpu;
    OK(vkEnumeratePhysicalDevices(in,&n,&gpu));
    float priority=1;
    VkDeviceQueueCreateInfo qci{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
    qci.queueCount=1;qci.pQueuePriorities=&priority;
    VkDeviceCreateInfo dc{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
    const char *exts[]={"VK_EXT_external_memory_host"};
    dc.enabledExtensionCount=1;dc.ppEnabledExtensionNames=exts;
    dc.queueCreateInfoCount=1;dc.pQueueCreateInfos=&qci;
    VkDevice device;
    OK(vkCreateDevice(gpu,&dc,nullptr,&device));
    auto ptrprop=(PFN_vkGetMemoryHostPointerPropertiesEXT)vkGetDeviceProcAddr(device,"vkGetMemoryHostPointerPropertiesEXT");
    if(!ptrprop)return 3;
    VkQueue queue;
    vkGetDeviceQueue(device,0,0,&queue);
    VkCommandPoolCreateInfo pci{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
    VkCommandPool pool;
    OK(vkCreateCommandPool(device,&pci,nullptr,&pool));
    VkCommandBufferAllocateInfo cai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
    cai.commandPool=pool;cai.commandBufferCount=1;
    VkCommandBuffer cmd;
    OK(vkAllocateCommandBuffers(device,&cai,&cmd));
    VkCommandBufferBeginInfo cb{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    OK(vkBeginCommandBuffer(cmd,&cb));
    VkExternalMemoryBufferCreateInfo ext{VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_BUFFER_CREATE_INFO};
    ext.handleTypes=VK_EXTERNAL_MEMORY_HANDLE_TYPE_HOST_ALLOCATION_BIT_EXT;
    VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,&ext};
    const size_t bytes=16u<<20;
    bi.size=bytes;bi.usage=VK_BUFFER_USAGE_TRANSFER_SRC_BIT|VK_BUFFER_USAGE_TRANSFER_DST_BIT|
        VK_BUFFER_USAGE_VERTEX_BUFFER_BIT|VK_BUFFER_USAGE_INDEX_BUFFER_BIT|VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT|
        VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
    VkBuffer b;
    OK(vkCreateBuffer(device,&bi,nullptr,&b));
    VkMemoryRequirements mr{};
    vkGetBufferMemoryRequirements(device,b,&mr);
    printf("bits=%x bytes=%llu alignment=%llu\n",mr.memoryTypeBits,
        (unsigned long long)mr.size,(unsigned long long)mr.alignment);
    if(mr.size>bytes)return 4;
    int fd=syscall(SYS_memfd_create,"vk-test",3u);
    if(fd<0||ftruncate(fd,bytes)||fcntl(fd,F_ADD_SEALS,F_SEAL_SHRINK|F_SEAL_GROW|F_SEAL_SEAL))return 5;
    void*host=mmap(nullptr,bytes,PROT_READ|PROT_WRITE,MAP_SHARED,fd,0);
    auto*guest=(uint32_t*)mmap(nullptr,bytes,PROT_READ|PROT_WRITE,MAP_SHARED,fd,0);
    if(host==MAP_FAILED||guest==MAP_FAILED)return 6;
    VkMemoryHostPointerPropertiesEXT pp{VK_STRUCTURE_TYPE_MEMORY_HOST_POINTER_PROPERTIES_EXT};
    OK(ptrprop(device,VK_EXTERNAL_MEMORY_HANDLE_TYPE_HOST_ALLOCATION_BIT_EXT,host,&pp));
    if(!(pp.memoryTypeBits&mr.memoryTypeBits))return 7;
    VkImportMemoryHostPointerInfoEXT imp{VK_STRUCTURE_TYPE_IMPORT_MEMORY_HOST_POINTER_INFO_EXT};
    imp.handleType=VK_EXTERNAL_MEMORY_HANDLE_TYPE_HOST_ALLOCATION_BIT_EXT;
    imp.pHostPointer=host;
    VkMemoryAllocateInfo ma{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,&imp};
    ma.memoryTypeIndex=__builtin_ctz(pp.memoryTypeBits&mr.memoryTypeBits);ma.allocationSize=bytes;
    VkDeviceMemory mem;
    OK(vkAllocateMemory(device,&ma,nullptr,&mem));
    OK(vkBindBufferMemory(device,b,mem,0));
    void*mapped=nullptr;
    OK(vkMapMemory(device,mem,0,bytes,0,&mapped));
    printf("mapped type=%d same alias=%d\n",ma.memoryTypeIndex,mapped==host);
    VkBufferCopy region{0,bytes/2,bytes/2};
    vkCmdCopyBuffer(cmd,b,b,1,&region);
    VkMemoryBarrier barrier{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
    barrier.srcAccessMask=VK_ACCESS_TRANSFER_WRITE_BIT;barrier.dstAccessMask=VK_ACCESS_HOST_READ_BIT;
    vkCmdPipelineBarrier(cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_HOST_BIT,0,1,&barrier,0,nullptr,0,nullptr);
    OK(vkEndCommandBuffer(cmd));
    VkSubmitInfo sub{VK_STRUCTURE_TYPE_SUBMIT_INFO};
    sub.commandBufferCount=1;sub.pCommandBuffers=&cmd;
    VkMappedMemoryRange range{VK_STRUCTURE_TYPE_MAPPED_MEMORY_RANGE};
    range.memory=mem;range.size=bytes;
    unsigned wrong=0;
    long long flush=0,submit=0,inv=0;
    for(unsigned k=0;k<12;k++){
        for(unsigned i=0;i<bytes/8;i++)guest[i]=i^(0x47656996*k);
        auto a=timestamp();OK(vkFlushMappedMemoryRanges(device,1,&range));auto c=timestamp();
        OK(vkQueueSubmit(queue,1,&sub,VK_NULL_HANDLE));
        OK(vkQueueWaitIdle(queue));auto d=timestamp();
        OK(vkInvalidateMappedMemoryRanges(device,1,&range));auto e=timestamp();
        for(unsigned i=0;i<bytes/8;i++)wrong+=guest[bytes/8+i]!=(i^(0x47656996*k));
        if(k>1){flush+=c-a;submit+=d-c;inv+=e-d;}
    }
    printf("12 roundtrips wrong=%u average flush, GPU copy + wait, invalidate us = %lld %lld %lld\n",
        wrong,flush/10000,submit/10000,inv/10000);
    vkUnmapMemory(device,mem);
    vkDestroyCommandPool(device,pool,nullptr);vkDestroyBuffer(device,b,nullptr);
    vkFreeMemory(device,mem,nullptr);
    munmap(guest,bytes);munmap(host,bytes);close(fd);
    vkDestroyDevice(device,nullptr);vkDestroyInstance(in,nullptr);
    return wrong?8:0;
}
