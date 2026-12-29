// The front of the Vulkan driver (drivers/vulkan/icd.cc) with three devices in one process, as HarmonyOS' render_service has them: a picture's fence has to come from the device that drew it.
//   cc -shared -fPIC -w tests/mali_mock.c -o build/mock.so -ldl -lpthread; c++ -std=c++20 -w -Idrivers -Iprotocol -Ibuild/o/drivers -I$SYSROOT/vulkan tests/devices.cc -o build/devices -ldl; LD_PRELOAD=build/mock.so build/devices DRIVER
// DRIVER: PanVK built for the computer, from the source drivers/mali/mali.sh prepares and with its options for the tools, and -Dpanfrost-kmds=kbase (src/panfrost/vulkan/libvulkan_panfrost.so)
#include <dlfcn.h>
#include <initializer_list>
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <string.h>
static const char*driver; static void*open_it(const char*n,int f){ return dlopen(strstr(n,"/passthrough/")?driver:n,f); }
#define dlopen open_it
#include "vulkan/icd.cc"
extern "C" int HiLogPrint(int,int,unsigned,const char*,const char*f,...){ return 0; }
#define T(x) do{ bool ok=(x); printf("%s %s\n",ok?"OK  ":"FAIL",#x); fflush(stdout); bad|=!ok; }while(0)
#define G(n) ((PFN_##n)x_vkGetDeviceProcAddr(d,#n))
struct One { VkDevice d; VkQueue q; };
static bool make(VkPhysicalDevice p,One&o){ float f=1; VkDeviceQueueCreateInfo q={VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,nullptr,0,0,1,&f}; VkDeviceCreateInfo c={VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,nullptr,0,1,&q}; if(x_vkCreateDevice(p,&c,nullptr,&o.d))return false; VkDevice d=o.d; G(vkGetDeviceQueue)(d,0,0,&o.q); return o.q; }
static bool release(One&o,int times){ for(int i=0;i<times;i++){ int fd=-7; if(x_vkQueueSignalReleaseImageOHOS(o.q,0,nullptr,VK_NULL_HANDLE,&fd)||fd==-7)return false; if(fd>=0)close(fd); } return true; }
// Work that waits for a semaphore nobody signals, which HarmonyOS submits: it has to run, also after a timeline made the driver put work off
static bool unsignalled(One&o){ VkDevice d=o.d; VkSemaphoreCreateInfo c={VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO}; VkSemaphoreTypeCreateInfo ty={VK_STRUCTURE_TYPE_SEMAPHORE_TYPE_CREATE_INFO,nullptr,VK_SEMAPHORE_TYPE_TIMELINE,0}; VkExportSemaphoreCreateInfo e={VK_STRUCTURE_TYPE_EXPORT_SEMAPHORE_CREATE_INFO,nullptr,VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_SYNC_FD_BIT}; VkSemaphore plain,shared,line; G(vkCreateSemaphore)(d,&c,nullptr,&plain); c.pNext=&e; G(vkCreateSemaphore)(d,&c,nullptr,&shared); c.pNext=&ty; G(vkCreateSemaphore)(d,&c,nullptr,&line); VkFenceCreateInfo fc={VK_STRUCTURE_TYPE_FENCE_CREATE_INFO}; VkFence f; G(vkCreateFence)(d,&fc,nullptr,&f); VkPipelineStageFlags st=VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;
  auto submit=[&](VkSemaphore w,u64 v){ VkTimelineSemaphoreSubmitInfo ti={VK_STRUCTURE_TYPE_TIMELINE_SEMAPHORE_SUBMIT_INFO,nullptr,1,&v}; VkSubmitInfo s={VK_STRUCTURE_TYPE_SUBMIT_INFO,v?&ti:nullptr,1,&w,&st}; return !G(vkQueueSubmit)(o.q,1,&s,f); }; auto done=[&]{ bool ok=!G(vkWaitForFences)(d,1,&f,VK_TRUE,2000000000); G(vkResetFences)(d,1,&f); return ok; };
  bool ok=true; for(auto w:{plain,shared})ok&=submit(w,0)&&done(); VkSemaphoreGetFdInfoKHR g={VK_STRUCTURE_TYPE_SEMAPHORE_GET_FD_INFO_KHR,nullptr,shared,VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_SYNC_FD_BIT}; int fd=-1; ok&=!G(vkGetSemaphoreFdKHR)(d,&g,&fd); if(fd>=0)close(fd);
  ok&=submit(line,1)&&G(vkGetFenceStatus)(d,f)==VK_NOT_READY; VkSemaphoreSignalInfo si={VK_STRUCTURE_TYPE_SEMAPHORE_SIGNAL_INFO,nullptr,line,1}; ok&=!G(vkSignalSemaphore)(d,&si)&&done(); for(auto w:{plain,shared})ok&=submit(w,0)&&done()&&release(o,3); G(vkDeviceWaitIdle)(d); for(auto s:{plain,shared,line})G(vkDestroySemaphore)(d,s,nullptr); G(vkDestroyFence)(d,f,nullptr); return ok; }
// Work that waits for a picture's fence from outside: handing it over takes no time, and it is done after the fence and not before
#include <sys/eventfd.h>
#include <time.h>
static double ms(){ timespec t; clock_gettime(CLOCK_MONOTONIC,&t); return t.tv_sec*1e3+t.tv_nsec/1e6; }
static bool fenced(One&o,int times){ VkDevice d=o.d; VkSemaphoreCreateInfo c={VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO}; VkSemaphore w; G(vkCreateSemaphore)(d,&c,nullptr,&w); VkFenceCreateInfo fc={VK_STRUCTURE_TYPE_FENCE_CREATE_INFO}; VkFence f; G(vkCreateFence)(d,&fc,nullptr,&f); VkCommandPoolCreateInfo pc={VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO}; VkCommandPool p; G(vkCreateCommandPool)(d,&pc,nullptr,&p); VkCommandBufferAllocateInfo ca={VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,nullptr,p,VK_COMMAND_BUFFER_LEVEL_PRIMARY,1}; VkCommandBuffer cb; G(vkAllocateCommandBuffers)(d,&ca,&cb);
  VkCommandBufferBeginInfo bi={VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,nullptr,VK_COMMAND_BUFFER_USAGE_SIMULTANEOUS_USE_BIT}; G(vkBeginCommandBuffer)(cb,&bi); VkMemoryBarrier mb={VK_STRUCTURE_TYPE_MEMORY_BARRIER,nullptr,VK_ACCESS_MEMORY_WRITE_BIT,VK_ACCESS_MEMORY_READ_BIT}; G(vkCmdPipelineBarrier)(cb,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,0,1,&mb,0,nullptr,0,nullptr); G(vkEndCommandBuffer)(cb); bool ok=true;
  for(int i=0;i<times&&ok;i++){ int e=eventfd(0,EFD_CLOEXEC); VkImportSemaphoreFdInfoKHR im={VK_STRUCTURE_TYPE_IMPORT_SEMAPHORE_FD_INFO_KHR,nullptr,w,VK_SEMAPHORE_IMPORT_TEMPORARY_BIT,VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_SYNC_FD_BIT,dup(e)}; ok&=!G(vkImportSemaphoreFdKHR)(d,&im); VkPipelineStageFlags st=VK_PIPELINE_STAGE_ALL_COMMANDS_BIT; VkSubmitInfo s={VK_STRUCTURE_TYPE_SUBMIT_INFO,nullptr,1,&w,&st,1,&cb}; double t=ms(); ok&=!G(vkQueueSubmit)(o.q,1,&s,f); t=ms()-t; ok&=t<20;
    ok&=G(vkWaitForFences)(d,1,&f,VK_TRUE,20000000)==VK_TIMEOUT; u64 one=1; ok&=write(e,&one,8)==8; close(e); ok&=!G(vkWaitForFences)(d,1,&f,VK_TRUE,2000000000); G(vkResetFences)(d,1,&f); if(!ok)printf("     picture %d, handed over in %.1f ms\n",i,t); }
  G(vkDeviceWaitIdle)(d); G(vkDestroyCommandPool)(d,p,nullptr); G(vkDestroySemaphore)(d,w,nullptr); G(vkDestroyFence)(d,f,nullptr); return ok; }
int main(int n,char**a){ bool bad=false; driver=a[1]; alarm(20); VkApplicationInfo app={VK_STRUCTURE_TYPE_APPLICATION_INFO}; app.apiVersion=VK_API_VERSION_1_2; VkInstanceCreateInfo c={VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO}; c.pApplicationInfo=&app; VkInstance i; T(!x_vkCreateInstance(&c,nullptr,&i)); VkPhysicalDevice p; u32 k=1; T(I(vkEnumeratePhysicalDevices)(i,&k,&p)>=0&&k==1);
  One o[3]={}; for(auto&x:o)T(make(p,x)); T(release(o[0],100)); T(release(o[1],100)); T(release(o[2],100)); T(release(o[0],1)&&release(o[2],1)&&release(o[1],1));
  T(fenced(o[2],50)); T(fenced(o[0],50)); T(unsignalled(o[1]));
  { VkDevice d=o[0].d; G(vkDestroyDevice)(d,nullptr); } T(release(o[1],40)&&release(o[2],40)); T(make(p,o[0])&&release(o[0],40)); for(auto&x:o){ VkDevice d=x.d; G(vkDestroyDevice)(d,nullptr); } T(make(p,o[0])&&release(o[0],3)); return bad; } // the first one gone, and all of them
