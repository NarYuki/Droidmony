// Host-side feature survey. Only the Android Vulkan loader is used.
#define VK_USE_PLATFORM_ANDROID_KHR
#include <vulkan/vulkan.h>
#include <android/hardware_buffer.h>
#include <sys/mman.h>
#include <cstdio>
extern "C" const void *AHardwareBuffer_getNativeHandle(const AHardwareBuffer*);
#include <cstring>

int main() {
    VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
    app.pApplicationName="Droidmony graphics test";
    app.apiVersion=VK_API_VERSION_1_3;
    VkInstanceCreateInfo info{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
    info.pApplicationInfo=&app;
    VkInstance instance{};
    VkResult status=vkCreateInstance(&info,nullptr,&instance);
    if(status) { printf("create instance: %d\n",status);return 1; }
    uint32_t n=1;
    VkPhysicalDevice gpu{};
    if (vkEnumeratePhysicalDevices(instance,&n,&gpu)<0 || !n)return 2;
    VkPhysicalDeviceProperties props{};
    vkGetPhysicalDeviceProperties(gpu,&props);
    printf("Android Vulkan %s api=%u.%u.%u vendor=%04x type=%d\n",props.deviceName,
        VK_VERSION_MAJOR(props.apiVersion),VK_VERSION_MINOR(props.apiVersion),
        VK_VERSION_PATCH(props.apiVersion),props.vendorID,props.deviceType);
    VkPhysicalDeviceMemoryProperties mem{};
    vkGetPhysicalDeviceMemoryProperties(gpu,&mem);
    for(unsigned i=0;i<mem.memoryTypeCount;i++)printf("memory %u heap=%d flags=%x\n",i,mem.memoryTypes[i].heapIndex,mem.memoryTypes[i].propertyFlags);
    VkExtensionProperties exts[512]{};
    n=512;
    status=vkEnumerateDeviceExtensionProperties(gpu,nullptr,&n,exts);
    if(status)return 3;
    printf("extensions %u\n",n);
    for(unsigned i=0;i<n;i++) {
        const char *s=exts[i].extensionName;
        if(strstr(s,"external")||strstr(s,"drm")||strstr(s,"rasterization_order")||
           strstr(s,"descriptor_buffer")||strstr(s,"push_descriptor")||strstr(s,"sync_fd")||
           strstr(s,"foreign")||strstr(s,"hardware_buffer")||strstr(s,"feedback_loop")||
           strstr(s,"local_read"))printf("%s\n",s);
    }
    const VkExternalMemoryHandleTypeFlagBits types[]={VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT,
        VK_EXTERNAL_MEMORY_HANDLE_TYPE_ANDROID_HARDWARE_BUFFER_BIT_ANDROID,
        VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_FD_BIT,VK_EXTERNAL_MEMORY_HANDLE_TYPE_HOST_ALLOCATION_BIT_EXT};
    for(auto type:types){
        VkPhysicalDeviceExternalBufferInfo b{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_EXTERNAL_BUFFER_INFO};
        b.usage=VK_BUFFER_USAGE_TRANSFER_DST_BIT|VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
        b.handleType=type;
        VkExternalBufferProperties out{VK_STRUCTURE_TYPE_EXTERNAL_BUFFER_PROPERTIES};
        vkGetPhysicalDeviceExternalBufferProperties(gpu,&b,&out);
        printf("buffer type=%x features=%x compatible=%x\n",type,
            out.externalMemoryProperties.externalMemoryFeatures,out.externalMemoryProperties.compatibleHandleTypes);
        for(int k=0;k<(type==VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT?3:2);k++){
            VkPhysicalDeviceExternalImageFormatInfo ext{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_EXTERNAL_IMAGE_FORMAT_INFO};
            ext.handleType=type;
            VkPhysicalDeviceImageDrmFormatModifierInfoEXT modifier{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_IMAGE_DRM_FORMAT_MODIFIER_INFO_EXT};
            modifier.drmFormatModifier=0;
            modifier.sharingMode=VK_SHARING_MODE_EXCLUSIVE;
            if(k==2)ext.pNext=&modifier;
            VkPhysicalDeviceImageFormatInfo2 i{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_IMAGE_FORMAT_INFO_2,&ext};
            i.format=VK_FORMAT_R8G8B8A8_UNORM;i.type=VK_IMAGE_TYPE_2D;
            i.tiling=k==2?VK_IMAGE_TILING_DRM_FORMAT_MODIFIER_EXT:k?VK_IMAGE_TILING_LINEAR:VK_IMAGE_TILING_OPTIMAL;
            i.usage=VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT|VK_IMAGE_USAGE_SAMPLED_BIT;
            VkExternalImageFormatProperties ep{VK_STRUCTURE_TYPE_EXTERNAL_IMAGE_FORMAT_PROPERTIES};
            VkImageFormatProperties2 p{VK_STRUCTURE_TYPE_IMAGE_FORMAT_PROPERTIES_2,&ep};
            status=vkGetPhysicalDeviceImageFormatProperties2(gpu,&i,&p);
            printf("image type=%x tiling=%d status=%d features=%x\n",type,k,status,ep.externalMemoryProperties.externalMemoryFeatures);
        }
    }
    VkPhysicalDeviceExternalMemoryHostPropertiesEXT hp{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_EXTERNAL_MEMORY_HOST_PROPERTIES_EXT};
    VkPhysicalDeviceProperties2 p2{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2,&hp};
    vkGetPhysicalDeviceProperties2(gpu,&p2);
    printf("host alignment %llu B, noncoherent atom %llu B\n",(unsigned long long)hp.minImportedHostPointerAlignment,(unsigned long long)props.limits.nonCoherentAtomSize);
    VkFormatProperties2 props2{VK_STRUCTURE_TYPE_FORMAT_PROPERTIES_2};
    VkDrmFormatModifierPropertiesListEXT mods{VK_STRUCTURE_TYPE_DRM_FORMAT_MODIFIER_PROPERTIES_LIST_EXT};
    props2.pNext=&mods;
    vkGetPhysicalDeviceFormatProperties2(gpu,VK_FORMAT_R8G8B8A8_UNORM,&props2);
    VkDrmFormatModifierPropertiesEXT supported[128]{};
    mods.drmFormatModifierCount=mods.drmFormatModifierCount>128?128:mods.drmFormatModifierCount;
    mods.pDrmFormatModifierProperties=supported;
    vkGetPhysicalDeviceFormatProperties2(gpu,VK_FORMAT_R8G8B8A8_UNORM,&props2);
    printf("RGBA8 modifiers %d\n",mods.drmFormatModifierCount);
    for(unsigned i=0;i<mods.drmFormatModifierCount && i<4;i++)printf("modifier=%llx planes=%u flags=%x\n",(unsigned long long)supported[i].drmFormatModifier,supported[i].drmFormatModifierPlaneCount,supported[i].drmFormatModifierTilingFeatures);
    float priority=1.0f;
    VkDeviceQueueCreateInfo qc{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
    qc.queueCount=1; qc.pQueuePriorities=&priority;
    const char *exts5[]={"VK_KHR_external_memory_fd","VK_EXT_external_memory_dma_buf","VK_EXT_external_memory_host","VK_ANDROID_external_memory_android_hardware_buffer"};
    VkDeviceCreateInfo dc{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
    dc.queueCreateInfoCount=1;dc.pQueueCreateInfos=&qc;
    dc.enabledExtensionCount=4;dc.ppEnabledExtensionNames=exts5;
    VkDevice device{};
    if(vkCreateDevice(gpu,&dc,nullptr,&device))return 5;
    auto ahbp=(PFN_vkGetAndroidHardwareBufferPropertiesANDROID)vkGetDeviceProcAddr(device,"vkGetAndroidHardwareBufferPropertiesANDROID");
    auto fdprop=(PFN_vkGetMemoryFdPropertiesKHR)vkGetDeviceProcAddr(device,"vkGetMemoryFdPropertiesKHR");
    auto ptrprop=(PFN_vkGetMemoryHostPointerPropertiesEXT)vkGetDeviceProcAddr(device,"vkGetMemoryHostPointerPropertiesEXT");
    if(!ahbp||!fdprop||!ptrprop)return 6;
    size_t bytes=1<<20;
    void *tmp=mmap(nullptr,bytes,PROT_READ|PROT_WRITE,MAP_ANONYMOUS|MAP_SHARED,-1,0);
    if(tmp!=MAP_FAILED){
        VkMemoryHostPointerPropertiesEXT p{VK_STRUCTURE_TYPE_MEMORY_HOST_POINTER_PROPERTIES_EXT};
        auto rs=ptrprop(device,VK_EXTERNAL_MEMORY_HANDLE_TYPE_HOST_ALLOCATION_BIT_EXT,tmp,&p);
        printf("Android host allocation: status=%d bits=%x\n",rs,p.memoryTypeBits);
        munmap(tmp,bytes);
    }
    for(unsigned k=0;k<3;k++){
        AHardwareBuffer_Desc desc{};
        desc.width=bytes;desc.height=1;desc.layers=1;
        desc.format=AHARDWAREBUFFER_FORMAT_BLOB;
        desc.usage=AHARDWAREBUFFER_USAGE_GPU_DATA_BUFFER;
        if(k==1)desc.usage|=AHARDWAREBUFFER_USAGE_CPU_WRITE_RARELY|AHARDWAREBUFFER_USAGE_CPU_READ_RARELY;
        if(k==2)desc.usage|=AHARDWAREBUFFER_USAGE_CPU_WRITE_OFTEN|AHARDWAREBUFFER_USAGE_CPU_READ_OFTEN;
        AHardwareBuffer *buf=nullptr;
        int rc=AHardwareBuffer_allocate(&desc,&buf);
        if(rc!=0) {printf("blob %u refused %d\n",k,rc);continue;}
        VkAndroidHardwareBufferPropertiesANDROID prop{VK_STRUCTURE_TYPE_ANDROID_HARDWARE_BUFFER_PROPERTIES_ANDROID};
        auto r=ahbp(device,buf,&prop);
        printf("Android blob %d: status=%d bits=%x size=%llu",k,r,prop.memoryTypeBits,(unsigned long long)prop.allocationSize);
        struct Nat {int version,fds,ints,slots[];};
        auto n=reinterpret_cast<const Nat*>(AHardwareBuffer_getNativeHandle(buf));
        if(n&&n->fds>=1){
            VkMemoryFdPropertiesKHR fdp{VK_STRUCTURE_TYPE_MEMORY_FD_PROPERTIES_KHR};
            auto st=fdprop(device,VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT,n->slots[0],&fdp);
            printf(" fd status=%d bits=%x",st,fdp.memoryTypeBits);
        }
        puts("");
        AHardwareBuffer_release(buf);
    }
    vkDestroyDevice(device,nullptr);
    vkDestroyInstance(instance,nullptr);
    return 0;
}
