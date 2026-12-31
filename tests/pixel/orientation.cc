// Exercise the actual instance layer, including interleaved consumers and
// the native surface size seen by a game after swapchain recreation.
#include <cassert>
#include <initializer_list>
#include <cstdio>
#include "vulkan/orientation.cc"

struct Object { void *dispatch; };
static Object tab[3],gpu[3];
static unsigned created,deleted;
static bool fail;

static VkResult VKAPI_CALL nextCreate(const VkInstanceCreateInfo*,const VkAllocationCallbacks*,VkInstance *out){
    assert(created<3);
    tab[created].dispatch=gpu[created].dispatch=&tab[created];
    *out=(VkInstance)&tab[created++];
    return VK_SUCCESS;
}
static void VKAPI_CALL nextDestroy(VkInstance,const VkAllocationCallbacks*){++deleted;}
static VkResult VKAPI_CALL nextQuery(VkPhysicalDevice,VkSurfaceKHR,VkSurfaceCapabilitiesKHR *out){
    if(fail)return VK_ERROR_SURFACE_LOST_KHR;
    out->currentExtent={2992,1240};
    out->supportedTransforms=VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR|VK_SURFACE_TRANSFORM_ROTATE_90_BIT_KHR;
    out->currentTransform=VK_SURFACE_TRANSFORM_ROTATE_90_BIT_KHR;
    return VK_SUCCESS;
}
static VkResult VKAPI_CALL nextQuery2(VkPhysicalDevice d,const VkPhysicalDeviceSurfaceInfo2KHR *s,
                                     VkSurfaceCapabilities2KHR *out){
    return nextQuery(d,s->surface,&out->surfaceCapabilities);
}
static PFN_vkVoidFunction VKAPI_CALL nextLookup(VkInstance,const char *name){
#define PROC(n,f) if(!strcmp(name,#n))return (PFN_vkVoidFunction)f
    PROC(vkCreateInstance,nextCreate);
    PROC(vkDestroyInstance,nextDestroy);
    PROC(vkGetPhysicalDeviceSurfaceCapabilitiesKHR,nextQuery);
    PROC(vkGetPhysicalDeviceSurfaceCapabilities2KHR,nextQuery2);
#undef PROC
    return nullptr;
}
static VkInstance openLayer(const char *engine){
    VkApplicationInfo info{VK_STRUCTURE_TYPE_APPLICATION_INFO};
    info.pEngineName=engine;
    VkLayerInstanceLink layer{};
    layer.pfnNextGetInstanceProcAddr=nextLookup;
    VkLayerInstanceCreateInfo link{VK_STRUCTURE_TYPE_LOADER_INSTANCE_CREATE_INFO};
    link.function=VK_LAYER_LINK_INFO;link.u.pLayerInfo=&layer;
    VkInstanceCreateInfo c{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,&link};
    c.pApplicationInfo=&info;
    VkInstance out;
    auto run=(PFN_vkCreateInstance)vkGetInstanceProcAddr(nullptr,"vkCreateInstance");
    assert(run && run(&c,nullptr,&out)==VK_SUCCESS && !link.u.pLayerInfo);
    return out;
}
int main(){
    setenv("MSH_PIXEL_GPU","android",1);
    VkInstance game=openLayer("Godot Engine");
    VkInstance ui=openLayer("UI");
    setenv("MSH_PIXEL_GPU","lvp",1);
    VkInstance other=openLayer("Godot Engine");
    auto p=(VkPhysicalDevice)&gpu[0];
    auto s=(VkSurfaceKHR)(uintptr_t)1;
    auto get=(PFN_vkGetPhysicalDeviceSurfaceCapabilitiesKHR)
        vkGetInstanceProcAddr(game,"vkGetPhysicalDeviceSurfaceCapabilitiesKHR");
    VkSurfaceCapabilitiesKHR c{};
    assert(get && get(p,s,&c)==VK_SUCCESS);
    assert(c.currentExtent.width==2992 && c.currentExtent.height==1240);
    assert(c.currentTransform==VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR);
    c.currentTransform=VK_SURFACE_TRANSFORM_ROTATE_270_BIT_KHR;
    c.supportedTransforms=VK_SURFACE_TRANSFORM_ROTATE_270_BIT_KHR;
    presentation(c);
    assert(c.currentTransform==VK_SURFACE_TRANSFORM_ROTATE_270_BIT_KHR);
    c.supportedTransforms|=VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR;
    c.currentExtent={1240,2992};
    presentation(c);
    assert(c.currentTransform==VK_SURFACE_TRANSFORM_ROTATE_270_BIT_KHR);
    c.currentExtent={2992,1240};
    presentation(c);
    assert(c.currentTransform==VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR);
    auto get2=(PFN_vkGetPhysicalDeviceSurfaceCapabilities2KHR)
        vkGetInstanceProcAddr(game,"vkGetPhysicalDeviceSurfaceCapabilities2KHR");
    VkSurfaceCapabilities2KHR caps{VK_STRUCTURE_TYPE_SURFACE_CAPABILITIES_2_KHR};
    VkPhysicalDeviceSurfaceInfo2KHR info{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SURFACE_INFO_2_KHR,nullptr,s};
    assert(get2 && get2(p,&info,&caps)==VK_SUCCESS);
    assert(caps.surfaceCapabilities.currentTransform==VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR);
    fail=true;
    c.currentTransform=VK_SURFACE_TRANSFORM_ROTATE_90_BIT_KHR;
    assert(get(p,s,&c)==VK_ERROR_SURFACE_LOST_KHR);
    assert(c.currentTransform==VK_SURFACE_TRANSFORM_ROTATE_90_BIT_KHR);
    for(VkInstance i: {other,ui,game}){
        if(i!=game)assert(vkGetInstanceProcAddr(i,"vkGetPhysicalDeviceSurfaceCapabilitiesKHR")== (PFN_vkVoidFunction)nextQuery);
        assert(!vkGetInstanceProcAddr(i,"vkNotSupported"));
        ((PFN_vkDestroyInstance)vkGetInstanceProcAddr(i,"vkDestroyInstance"))(i,nullptr);
    }
    assert(deleted==3&&!instances);
    puts("OHOS surface rotation: Godot, ordinary client, software driver, resize and errors OK");
}
