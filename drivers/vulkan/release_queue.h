// VK_OHOS_native_buffer passes only a queue on release. A process can run
// several Vulkan clients (e.g. a Flutter UI and Zink for its video player).
// The signal semaphore must belong to the queue's own logical device.
#pragma once
#include "game_pacing.h"
#include "game_engine.h"
#include <sys/prctl.h>
struct ReleaseQueue {
  VkQueue handle;
  VkDevice device;
  VkSemaphore ring[32];
  u32 cursor;
  PFN_vkQueueSubmit submit;
  PFN_vkCreateSemaphore create;
  PFN_vkGetSemaphoreFdKHR export_fd;
  PFN_vkDestroySemaphore destroy;
  PFN_vkQueueWaitIdle idle;
  bool game;
  msh_game::FrameGate gate;
  ReleaseQueue *next;
};
struct ReleaseDevice {
  VkDevice handle;
  VkPhysicalDevice physical;
  bool game;
  ReleaseQueue *queues;
  ReleaseDevice *next;
};
static ReleaseDevice *release_devices;
static Lock release_lock;

// vkbridge keys a physical device by instance. Do not tag the whole process:
// a second UI/video client can have its own instance, device and queues.
// Only remember a game on the single-GPU Android backend. An unknown
// enumeration path or a full table simply leaves that client unpaced.
static struct GameInstance {
  VkInstance instance;
  VkPhysicalDevice physical;
} games[8];
// Zink also backs WebView and ordinary video surfaces. Only opt in when the
// Vulkan instance itself is created on SDL's dedicated application thread.
static bool game_client(const VkApplicationInfo *app){
  if(isGodot(app))return true;
  if(!app || !app->pEngineName || strcmp(app->pEngineName,"mesa zink"))return false;
  char name[16]={};
  int saved=errno;
  bool game=!prctl(PR_GET_NAME,name,0ul,0ul,0ul) && !strcmp(name,"SDL_main");
  errno=saved;
  return game;
}
static void track_game(VkInstance instance,const VkApplicationInfo *app){
  if(!instance || !game_client(app))return;
  release_lock.lock();
  for(auto &g:games)if(!g.instance){g={instance,VK_NULL_HANDLE};break;}
  release_lock.unlock();
}
API VkResult x_vkEnumeratePhysicalDevices(VkInstance instance,u32 *count,VkPhysicalDevice *out){
  auto enumerate=(PFN_vkEnumeratePhysicalDevices)tu_gipa(instance,"vkEnumeratePhysicalDevices");
  VkResult result=enumerate(instance,count,out);
  if(result==VK_SUCCESS && out){
    release_lock.lock();
    for(auto &g:games)if(g.instance==instance)
      g.physical=*count==1?out[0]:VK_NULL_HANDLE;
    release_lock.unlock();
  }
  return result;
}
API void x_vkDestroyInstance(VkInstance instance,const VkAllocationCallbacks *alloc){
  if(!instance)return;
  release_lock.lock();
  for(auto &g:games)if(g.instance==instance)g={};
  release_lock.unlock();
  ((PFN_vkDestroyInstance)tu_gipa(instance,"vkDestroyInstance"))(instance,alloc);
}

static void pace_release(ReleaseQueue *q){
  if(!q->game)return;
  int saved=errno;
  q->gate.pace(now,[](unsigned phase,unsigned long ns){
    return prctl(msh_game::option,(unsigned long)phase,ns,0ul,0ul);
  });
  errno=saved;
}

// This ICD loads one backend. Resolve its shared trampolines using a live
// device. No global device handle is used as an argument to a Vulkan call.
static PFN_vkVoidFunction device_proc(const char *name) {
  release_lock.lock();
  auto f=tu_gdpa(release_devices?release_devices->handle:VK_NULL_HANDLE,name);
  release_lock.unlock();
  return f;
}

static bool add_device(VkDevice d,VkPhysicalDevice p) {
  auto *entry=(ReleaseDevice*)calloc(1,sizeof(ReleaseDevice));
  if(!entry)return false;
  entry->handle=d;
  entry->physical=p;
  release_lock.lock();
  for(const auto &g:games)if(p && g.physical==p){entry->game=true;break;}
  entry->next=release_devices;
  release_devices=entry;
  release_lock.unlock();
  return true;
}

static VkPhysicalDevice device_parent(VkDevice device) {
  VkPhysicalDevice result=VK_NULL_HANDLE;
  release_lock.lock();
  for(auto *d=release_devices;d;d=d->next)
    if(d->handle==device){result=d->physical;break;}
  release_lock.unlock();
  return result;
}

// The loader can ask for the same queue through either entry point. Queue
// lifetime is bounded by vkDestroyDevice, externally synchronized by Vulkan.
static ReleaseQueue *release_queue(VkQueue q,VkDevice owner=VK_NULL_HANDLE) {
  if(!q)return nullptr;
  ReleaseQueue *out=nullptr;
  release_lock.lock();
  for(auto *d=release_devices;d;d=d->next) {
    if(owner && owner!=d->handle)continue;
    for(auto *p=d->queues;p;p=p->next)if(p->handle==q){out=p;break;}
    if(!out && owner) {
      out=(ReleaseQueue*)calloc(1,sizeof(ReleaseQueue));
      if(out){
        out->handle=q;
        out->device=owner;
        out->game=d->game;
        out->submit=(PFN_vkQueueSubmit)tu_gdpa(owner,"vkQueueSubmit");
        out->create=(PFN_vkCreateSemaphore)tu_gdpa(owner,"vkCreateSemaphore");
        out->export_fd=(PFN_vkGetSemaphoreFdKHR)tu_gdpa(owner,"vkGetSemaphoreFdKHR");
        out->destroy=(PFN_vkDestroySemaphore)tu_gdpa(owner,"vkDestroySemaphore");
        out->idle=(PFN_vkQueueWaitIdle)tu_gdpa(owner,"vkQueueWaitIdle");
        out->next=d->queues;
        d->queues=out;
      }
    }
    if(out||owner)break;
  }
  release_lock.unlock();
  return out;
}

API void x_vkGetDeviceQueue(VkDevice d,u32 family,u32 index,VkQueue *q) {
  auto get=(PFN_vkGetDeviceQueue)tu_gdpa(d,"vkGetDeviceQueue");
  get(d,family,index,q);
  if(q && *q)release_queue(*q,d);
}
API void x_vkGetDeviceQueue2(VkDevice d,const VkDeviceQueueInfo2 *info,VkQueue *q) {
  auto get=(PFN_vkGetDeviceQueue2)tu_gdpa(d,"vkGetDeviceQueue2");
  if(!get){if(q)*q=VK_NULL_HANDLE;return;}
  get(d,info,q);
  if(q && *q)release_queue(*q,d);
}
static void blur_drop(VkDevice);
API void x_vkDestroyDevice(VkDevice device,const VkAllocationCallbacks *alloc) {
  if(!device)return;
  blur_drop(device);
  release_lock.lock();
  auto **at=&release_devices;
  while(*at && (*at)->handle!=device)at=&(*at)->next;
  ReleaseDevice *d=*at;
  if(d)*at=d->next;
  release_lock.unlock();
  if(d){
    while(d->queues){
      auto *p=d->queues;
      d->queues=p->next;
      // Vulkan requires outstanding operations on the device to have
      // completed before destroying it, including these internal signals.
      for(auto s:p->ring)if(s)
        p->destroy(device,s,nullptr);
      free(p);
    }
    free(d);
  }
  ((PFN_vkDestroyDevice)tu_gdpa(device,"vkDestroyDevice"))(device,alloc);
}
