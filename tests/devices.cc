// The front of the Vulkan driver (drivers/vulkan/icd.cc) with three devices in one process, as HarmonyOS' render_service has them: a picture's fence has to come from the device that drew it.
//   cc -shared -fPIC -w tests/gpu/mock.c -o build/mock.so -ldl -lpthread; c++ -std=c++20 -w -Idrivers -Iprotocol -Ibuild/o/drivers -I$SYSROOT/vulkan tests/devices.cc -o build/devices -ldl; LD_PRELOAD=build/mock.so build/devices build/vulkan.panvk.host.so
#include <dlfcn.h>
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
int main(int n,char**a){ bool bad=false; driver=a[1]; alarm(20); VkInstanceCreateInfo c={VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO}; VkInstance i; T(!x_vkCreateInstance(&c,nullptr,&i)); VkPhysicalDevice p; u32 k=1; T(I(vkEnumeratePhysicalDevices)(i,&k,&p)>=0&&k==1);
  One o[3]={}; for(auto&x:o)T(make(p,x)); T(release(o[0],100)); T(release(o[1],100)); T(release(o[2],100)); T(release(o[0],1)&&release(o[2],1)&&release(o[1],1));
  { VkDevice d=o[0].d; G(vkDestroyDevice)(d,nullptr); } T(release(o[1],40)&&release(o[2],40)); T(make(p,o[0])&&release(o[0],40)); for(auto&x:o){ VkDevice d=x.d; G(vkDestroyDevice)(d,nullptr); } T(make(p,o[0])&&release(o[0],3)); return bad; } // the first one gone, and all of them
