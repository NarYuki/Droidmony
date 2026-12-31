// Vulkan instance layer for the Pixel OHOS window system.
// Godot swaps a rotated surface extent only on first creation. OHOS can
// report the logical landscape extent again on resize. Keeping a matching
// landscape image and letting the compositor rotate it avoids a clipped,
// double-rotated blit when the swapchain is recreated.
#define VK_NO_PROTOTYPES
#include <vulkan/vulkan.h>
#include <vulkan/vk_layer.h>
#include <pthread.h>
#include <string.h>
#include <stdlib.h>
#include "game_engine.h"
#define PUB extern "C" __attribute__((visibility("default"))) VKAPI_ATTR
PUB PFN_vkVoidFunction VKAPI_CALL vkGetInstanceProcAddr(VkInstance,const char*);

namespace {
struct Dispatch {
  VkInstance instance;
  void *key;
  PFN_vkGetInstanceProcAddr gipa;
  PFN_vkDestroyInstance destroy;
  PFN_vkGetPhysicalDeviceSurfaceCapabilitiesKHR query;
  PFN_vkGetPhysicalDeviceSurfaceCapabilities2KHR query2;
  bool rotate;
  Dispatch *next;
};

static pthread_mutex_t lock=PTHREAD_MUTEX_INITIALIZER;
static Dispatch *instances;

// Dispatchable physical devices share the instance dispatch table.
static void *key(const void *handle){
  void *value=nullptr;
  if(handle)memcpy(&value,handle,sizeof(value));
  return value;
}
static Dispatch *find(void *dispatch){
  pthread_mutex_lock(&lock);
  auto *p=instances;
  while(p&&p->key!=dispatch)p=p->next;
  pthread_mutex_unlock(&lock);
  return p;
}

static void presentation(VkSurfaceCapabilitiesKHR &caps){
  if(caps.currentExtent.width>caps.currentExtent.height && caps.currentExtent.width!=UINT32_MAX &&
     caps.currentExtent.height && (caps.supportedTransforms&VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR) &&
     (caps.currentTransform==VK_SURFACE_TRANSFORM_ROTATE_90_BIT_KHR ||
      caps.currentTransform==VK_SURFACE_TRANSFORM_ROTATE_270_BIT_KHR))
    caps.currentTransform=VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR;
}
static VkResult VKAPI_CALL query(VkPhysicalDevice p,VkSurfaceKHR s,VkSurfaceCapabilitiesKHR *out){
  auto *i=find(key(p));
  if(!i||!i->query)return VK_ERROR_EXTENSION_NOT_PRESENT;
  auto r=i->query(p,s,out);
  if(r==VK_SUCCESS&&i->rotate&&s)presentation(*out);
  return r;
}
static VkResult VKAPI_CALL query2(VkPhysicalDevice p,const VkPhysicalDeviceSurfaceInfo2KHR *s,VkSurfaceCapabilities2KHR *out){
  auto *i=find(key(p));
  if(!i||!i->query2)return VK_ERROR_EXTENSION_NOT_PRESENT;
  auto r=i->query2(p,s,out);
  if(r==VK_SUCCESS&&i->rotate&&s->surface)presentation(out->surfaceCapabilities);
  return r;
}

static VkResult VKAPI_CALL create(const VkInstanceCreateInfo *c,const VkAllocationCallbacks *a,VkInstance *out){
  auto *link=(VkLayerInstanceCreateInfo*)c->pNext;
  while(link&&(link->sType!=VK_STRUCTURE_TYPE_LOADER_INSTANCE_CREATE_INFO ||
               link->function!=VK_LAYER_LINK_INFO))link=(VkLayerInstanceCreateInfo*)link->pNext;
  if(!link||!link->u.pLayerInfo)return VK_ERROR_INITIALIZATION_FAILED;
  auto next=link->u.pLayerInfo->pfnNextGetInstanceProcAddr;
  link->u.pLayerInfo=link->u.pLayerInfo->pNext;
  if(!next)return VK_ERROR_INITIALIZATION_FAILED;
  auto fn=(PFN_vkCreateInstance)next(VK_NULL_HANDLE,"vkCreateInstance");
  if(!fn)return VK_ERROR_INITIALIZATION_FAILED;
  auto *d=(Dispatch*)calloc(1,sizeof(Dispatch));
  if(!d)return VK_ERROR_OUT_OF_HOST_MEMORY;
  VkResult r=fn(c,a,out);
  if(r!=VK_SUCCESS){free(d);return r;}
  d->instance=*out;
  d->key=key(*out);
  d->gipa=next;
  d->destroy=(PFN_vkDestroyInstance)next(*out,"vkDestroyInstance");
  const char *gpu=getenv("MSH_PIXEL_GPU");
  d->rotate=gpu&&!strcmp(gpu,"android")&&isGodot(c->pApplicationInfo);
  if(d->rotate){
    d->query=(PFN_vkGetPhysicalDeviceSurfaceCapabilitiesKHR)next(*out,"vkGetPhysicalDeviceSurfaceCapabilitiesKHR");
    d->query2=(PFN_vkGetPhysicalDeviceSurfaceCapabilities2KHR)next(*out,"vkGetPhysicalDeviceSurfaceCapabilities2KHR");
  }
  pthread_mutex_lock(&lock);
  d->next=instances;instances=d;
  pthread_mutex_unlock(&lock);
  return r;
}
static void VKAPI_CALL destroy(VkInstance i,const VkAllocationCallbacks *a){
  if(!i)return;
  pthread_mutex_lock(&lock);
  auto **slot=&instances;
  while(*slot&&(*slot)->instance!=i)slot=&(*slot)->next;
  auto *p=*slot;
  if(p)*slot=p->next;
  pthread_mutex_unlock(&lock);
  if(p){p->destroy(i,a);free(p);}
}
}

// Instance layer only. The loader builds the device chain without this layer.
PUB PFN_vkVoidFunction VKAPI_CALL vkGetInstanceProcAddr(VkInstance i,const char *n){
  if(!n)return nullptr;
  if(!strcmp(n,"vkGetInstanceProcAddr"))return (PFN_vkVoidFunction)vkGetInstanceProcAddr;
  if(!strcmp(n,"vkCreateInstance"))return (PFN_vkVoidFunction)create;
  if(!i)return nullptr;
  auto *d=find(key(i));
  if(!d)return nullptr;
  if(!strcmp(n,"vkDestroyInstance"))return (PFN_vkVoidFunction)destroy;
  if(d->query&&!strcmp(n,"vkGetPhysicalDeviceSurfaceCapabilitiesKHR"))return (PFN_vkVoidFunction)query;
  if(d->query2&&!strcmp(n,"vkGetPhysicalDeviceSurfaceCapabilities2KHR"))return (PFN_vkVoidFunction)query2;
  return d->gipa(i,n);
}
