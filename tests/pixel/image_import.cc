// Exercise the real Vulkan entry point with a CPU-only fake driver. In
// particular, Zink imports a filled NV12 image as R8 and RG8 sub-images.
#include <cassert>
#include <cstdio>
#include "vulkan/icd.cc"

extern "C" int HiLogPrint(int,int,unsigned,const char*,const char*,...){ return 0; }
static VkDeviceSize expectedPitch,expectedOffset;
static unsigned expectedPlanes,seen;
static const VkImageCreateInfo *passthrough;
static VkResult VKAPI_CALL create(VkDevice,const VkImageCreateInfo*ci,
                                  const VkAllocationCallbacks*,VkImage *out){
    unsigned layouts=0,externals=0;
    for(auto*p=(const VkBaseInStructure*)ci->pNext;p;p=p->pNext){
        if(p->sType==VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_IMAGE_CREATE_INFO){
            ++externals;
            auto*e=(const VkExternalMemoryImageCreateInfo*)p;
            assert(e->handleTypes==VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT);
        }else if(p->sType==VK_STRUCTURE_TYPE_IMAGE_DRM_FORMAT_MODIFIER_EXPLICIT_CREATE_INFO_EXT){
            ++layouts;
            auto*m=(const VkImageDrmFormatModifierExplicitCreateInfoEXT*)p;
            assert(m->drmFormatModifierPlaneCount==expectedPlanes);
            auto& plane=m->pPlaneLayouts[expectedPlanes-1];
            assert(plane.rowPitch==expectedPitch&&plane.offset==expectedOffset);
        }
    }
    assert(externals==1&&layouts==unsigned(expectedPlanes!=0));
    if(passthrough)assert(ci==passthrough);
    *out=(VkImage)(uintptr_t)(0x1234+seen++);
    return VK_SUCCESS;
}
static PFN_vkVoidFunction VKAPI_CALL lookup(VkDevice,const char*n){
    assert(!strcmp(n,"vkCreateImage"));
    return (PFN_vkVoidFunction)create;
}
int main(){
    active_backend=msh_gpu::Backend::Android;
    tu_gdpa=lookup;
    VkExternalMemoryImageCreateInfo ex{VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_IMAGE_CREATE_INFO,
        nullptr,VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT};
    VkSubresourceLayout plane{921600,0,1280,0,0};
    VkImageDrmFormatModifierExplicitCreateInfoEXT mod{
        VK_STRUCTURE_TYPE_IMAGE_DRM_FORMAT_MODIFIER_EXPLICIT_CREATE_INFO_EXT,&ex,0,1,&plane};
    VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,&mod};
    ci.imageType=VK_IMAGE_TYPE_2D;
    ci.extent={640,360,1};
    ci.format=VK_FORMAT_R8G8_UNORM;
    ci.tiling=VK_IMAGE_TILING_DRM_FORMAT_MODIFIER_EXT;
    ci.mipLevels=ci.arrayLayers=1;
    ci.samples=VK_SAMPLE_COUNT_1_BIT;
    ci.usage=VK_IMAGE_USAGE_SAMPLED_BIT;
    VkImage image;
    passthrough=&ci;
    expectedPlanes=1; expectedPitch=1280; expectedOffset=921600;
    assert(x_vkCreateImage(nullptr,&ci,nullptr,&image)==VK_SUCCESS);
    assert(mod.pNext==&ex&&plane.offset==921600);

    // Reversed order, with a padded stride and a nonzero sub-allocation.
    ci.pNext=&ex; ex.pNext=&mod; mod.pNext=nullptr;
    plane.rowPitch=expectedPitch=1536;
    plane.offset=expectedOffset=1536*544+4096;
    ci.extent={640,268,1};
    assert(x_vkCreateImage(nullptr,&ci,nullptr,&image)==VK_SUCCESS);
    assert(ex.pNext==&mod&&mod.pNext==nullptr);

    // Linear images are also standard Vulkan, with no modifier to synthesize.
    ex.pNext=nullptr; ci.tiling=VK_IMAGE_TILING_LINEAR;
    expectedPlanes=0;
    assert(x_vkCreateImage(nullptr,&ci,nullptr,&image)==VK_SUCCESS);

    // The native OHOS path must still generate its two-plane layout.
    VkExternalFormatOHOS oh{VK_STRUCTURE_TYPE_EXTERNAL_FORMAT_OHOS,&ex,24};
    ex.handleTypes=VK_EXTERNAL_MEMORY_HANDLE_TYPE_OH_NATIVE_BUFFER_BIT_OHOS;
    ci.pNext=&oh; ci.extent={1280,719,1}; ci.format=VK_FORMAT_UNDEFINED;
    ci.tiling=VK_IMAGE_TILING_OPTIMAL;
    passthrough=nullptr;
    expectedPlanes=2; expectedPitch=1280; expectedOffset=921600;
    assert(x_vkCreateImage(nullptr,&ci,nullptr,&image)==VK_SUCCESS);
    Pic p{};
    assert(pic_get((u64)image,&p,true)&&p.fmt==24&&!p.own);
    assert(oh.pNext==&ex&&seen==4);

    // Impeller imports its decoded video output with the OHOS SDK's
    // alternate bit. Keep the queried row pitch on a padded RGB10 surface.
    ci.pNext=&ex; ci.extent={1920,1080,1};
    ci.format=VK_FORMAT_A2B10G10R10_UNORM_PACK32;
    asked={1920,1080,8192};
    ex.handleTypes=0x2000;
    expectedPlanes=1; expectedPitch=8192; expectedOffset=0;
    assert(x_vkCreateImage(nullptr,&ci,nullptr,&image)==VK_SUCCESS);
    assert(pic_get((u64)image,&p,true)&&!p.own);
    assert(ex.handleTypes==0x2000&&!ex.pNext);
    assert(!ohos_buffer_type(0x2000|VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT));
    active_backend=msh_gpu::Backend::PanVK;
    assert(!ohos_buffer_type(0x2000));
    assert(ohos_buffer_type(VK_EXTERNAL_MEMORY_HANDLE_TYPE_OH_NATIVE_BUFFER_BIT_OHOS));
    puts("Vulkan image import ok");
}
