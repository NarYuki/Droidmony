// inside HarmonyOS on the phone: shared memory as libutils makes it, and the Vulkan driver behind the system's loader with the device features DDGR asks for
#include "../drivers/link.h"
#define VK_NO_PROTOTYPES
#include <vulkan/vulkan.h>
#ifdef MSH_DDGR_TEST
#include "pixel/attachment.h"
#endif
int main(int argc,char**argv){ setvbuf(stdout,0,_IONBF,0); int f=open("/dev/ashmem",O_RDWR|O_CLOEXEC); char nm[256]="test"; printf("ashmem %d",f); int r=ioctl(f,_IOW(0x77,1,char[256]),nm); printf(" name %d/%d",r,r?errno:0); r=ioctl(f,_IOW(0x77,3,size_t),(size_t)131100); printf(" size %d/%d",r,r?errno:0); r=ioctl(f,_IO(0x77,4),0); printf(" get %d",r); void*p=mmap(0,131100,3,1,f,0); printf(" map %s\n",p==MAP_FAILED?strerror(errno):"ok");
  int h=heap_alloc(1<<20); printf("dma heap %d %s\n",h,h<0?strerror(errno):""); printf("app %d, fences %d fd %d\n",up(),fences(),seq_fd(X,5)); int s=screen_alloc(1080,2340,12,0x540,4352,4352ull*2340); printf("screen buffer %d %s\n",s,s<0?strerror(errno):"");
  // Pass --icd to test the guest front before starting the rest of HarmonyOS.
  bool direct=argc>1&&!strcmp(argv[1],"--icd");
  void*l=dlopen(direct?"/vendor/lib64/passthrough/vulkan.msh.so":"libvulkan.so",RTLD_NOW);
  if(!direct&&!l)l=dlopen("/system/lib64/ndk/libvulkan.so",RTLD_NOW); printf("loader %s\n",l?"ok":dlerror()); if(!l)return 1; auto gi=(PFN_vkGetInstanceProcAddr)dlsym(l,direct?"vk_icdGetInstanceProcAddr":"vkGetInstanceProcAddr"); if(!gi)return 1; VkInstance in; VkApplicationInfo ai={VK_STRUCTURE_TYPE_APPLICATION_INFO}; ai.apiVersion=VK_API_VERSION_1_3; VkInstanceCreateInfo ic={VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO}; ic.pApplicationInfo=&ai; auto create=(PFN_vkCreateInstance)gi(0,"vkCreateInstance"); if(!create){ puts("driver unavailable"); return 1; }
  r=create(&ic,0,&in); printf("instance %d\n",r); if(r)return 1;
  #define G(n) ((PFN_##n)gi(in,#n))
  u32 n=1; VkPhysicalDevice pd; r=G(vkEnumeratePhysicalDevices)(in,&n,&pd); printf("devices %d: %u\n",r,n); if(r||!n)return 1; VkPhysicalDeviceProperties pp; G(vkGetPhysicalDeviceProperties)(pd,&pp); printf("%s api %u.%u.%u driver %x\n",pp.deviceName,pp.apiVersion>>22,pp.apiVersion>>12&1023,pp.apiVersion&4095,pp.driverVersion);
  u32 ne=0; G(vkEnumerateDeviceExtensionProperties)(pd,0,&ne,0); auto*e=(VkExtensionProperties*)calloc(ne,sizeof(VkExtensionProperties)); G(vkEnumerateDeviceExtensionProperties)(pd,0,&ne,e); int oh=0; for(u32 i=0;i<ne;i++)oh+=!!strstr(e[i].extensionName,"OHOS"); printf("%u extensions, %d of HarmonyOS\n",ne,oh);
  float q=1; VkDeviceQueueCreateInfo qc={VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,0,0,0,1,&q}; const char*x[]={"VK_OHOS_native_buffer","VK_OHOS_external_memory"}; VkDeviceCreateInfo dc={VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,0,0,1,&qc,0,0,2,x,0}; VkDevice d; r=G(vkCreateDevice)(pd,&dc,0,&d); printf("device %d\n",r); if(r)return r;
  // the GPU at work: an empty submission, a buffer filled, a picture cleared and copied out
  #define DV(n) ((PFN_##n)G(vkGetDeviceProcAddr)(d,#n))
  VkQueue qu; DV(vkGetDeviceQueue)(d,0,0,&qu); VkFenceCreateInfo fc={VK_STRUCTURE_TYPE_FENCE_CREATE_INFO}; VkFence fe; DV(vkCreateFence)(d,&fc,0,&fe); auto wait=[&](const char*n){ u64 t=now(); int w=DV(vkWaitForFences)(d,1,&fe,1,2000000000ull); printf("%s: wait %d after %llu us\n",n,w,(unsigned long long)(now()-t)/1000); DV(vkResetFences)(d,1,&fe); return w; };
  VkSubmitInfo si={VK_STRUCTURE_TYPE_SUBMIT_INFO}; r=DV(vkQueueSubmit)(qu,1,&si,fe); printf("empty submit %d\n",r); if(wait("empty"))return 1;
  VkCommandPoolCreateInfo pc={VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO}; VkCommandPool po; DV(vkCreateCommandPool)(d,&pc,0,&po); VkCommandBufferAllocateInfo ca={VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,0,po,VK_COMMAND_BUFFER_LEVEL_PRIMARY,4}; VkCommandBuffer cb[4]; DV(vkAllocateCommandBuffers)(d,&ca,cb); VkCommandBufferBeginInfo bi={VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO}; si.commandBufferCount=1;
  DV(vkBeginCommandBuffer)(cb[0],&bi); DV(vkEndCommandBuffer)(cb[0]); si.pCommandBuffers=cb; r=DV(vkQueueSubmit)(qu,1,&si,fe); printf("empty commands %d\n",r); if(wait("empty commands"))return 1;
  const u32 width=argc>3?(u32)atoi(argv[3]):257,height=argc>4?(u32)atoi(argv[4]):129;
  if(!width||!height||width>4096||height>4096)return 16;
  const u32 copyBytes=width*height*4>(1u<<20)?width*height*4:(1u<<20);
  VkBufferCreateInfo bc={VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,0,0,copyBytes,VK_BUFFER_USAGE_TRANSFER_DST_BIT}; VkBuffer bu; DV(vkCreateBuffer)(d,&bc,0,&bu); VkMemoryRequirements mr; DV(vkGetBufferMemoryRequirements)(d,bu,&mr);
  // Compare the immediately following query with an independent request.
  VkMemoryRequirements again{};
  auto same=[&](){return again.size==mr.size && again.alignment==mr.alignment &&
      again.memoryTypeBits==mr.memoryTypeBits && mr.size && mr.alignment && mr.memoryTypeBits;};
  DV(vkGetBufferMemoryRequirements)(d,bu,&again);
  if(!same())return 31;
  VkPhysicalDeviceMemoryProperties mp; G(vkGetPhysicalDeviceMemoryProperties)(pd,&mp); u32 ty=0; for(u32 i=0;i<mp.memoryTypeCount;i++){ printf("memory type %u: %x\n",i,mp.memoryTypes[i].propertyFlags); if((mr.memoryTypeBits>>i&1)&&(mp.memoryTypes[i].propertyFlags&6)==6){ ty=i; break; } } VkMemoryAllocateInfo ma={VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,0,mr.size,ty}; VkDeviceMemory me; DV(vkAllocateMemory)(d,&ma,0,&me); DV(vkBindBufferMemory)(d,bu,me,0); u32*mpd; DV(vkMapMemory)(d,me,0,VK_WHOLE_SIZE,0,(void**)&mpd); memset(mpd,0,1<<20);
  DV(vkBeginCommandBuffer)(cb[1],&bi); DV(vkCmdFillBuffer)(cb[1],bu,0,1<<20,0x12345678); DV(vkEndCommandBuffer)(cb[1]); si.pCommandBuffers=cb+1; DV(vkQueueSubmit)(qu,1,&si,fe); if(wait("fill"))return 1; printf("filled: %x %x\n",mpd[0],mpd[(1<<18)-1]); for(u32 i=0;i<(1<<18);i++)if(mpd[i]!=0x12345678)return 2;
  VkImageCreateInfo im={VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,0,0,VK_IMAGE_TYPE_2D,VK_FORMAT_R8G8B8A8_UNORM,{256,256,1},1,1,VK_SAMPLE_COUNT_1_BIT,VK_IMAGE_TILING_OPTIMAL,VK_IMAGE_USAGE_TRANSFER_DST_BIT|VK_IMAGE_USAGE_TRANSFER_SRC_BIT|VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT|VK_IMAGE_USAGE_INPUT_ATTACHMENT_BIT}; VkImage ig; DV(vkCreateImage)(d,&im,0,&ig); DV(vkGetImageMemoryRequirements)(d,ig,&mr);
  DV(vkGetImageMemoryRequirements)(d,ig,&again);
  if(!same())return 32;
  printf("buffer and image requirements match repeat queries\n"); ma.allocationSize=mr.size; if(!mr.memoryTypeBits)return 17; ty=ma.memoryTypeIndex=__builtin_ctz(mr.memoryTypeBits); VkDeviceMemory m2; DV(vkAllocateMemory)(d,&ma,0,&m2); DV(vkBindImageMemory)(d,ig,m2,0);
  DV(vkBeginCommandBuffer)(cb[2],&bi); VkImageSubresourceRange ra={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
  VkImageMemoryBarrier initial={VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,nullptr,0,VK_ACCESS_TRANSFER_WRITE_BIT,VK_IMAGE_LAYOUT_UNDEFINED,VK_IMAGE_LAYOUT_GENERAL,VK_QUEUE_FAMILY_IGNORED,VK_QUEUE_FAMILY_IGNORED,ig,ra};
  DV(vkCmdPipelineBarrier)(cb[2],VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,0,0,nullptr,0,nullptr,1,&initial); VkClearColorValue cl={{1,0.5f,0,1}}; DV(vkCmdClearColorImage)(cb[2],ig,VK_IMAGE_LAYOUT_GENERAL,&cl,1,&ra); VkMemoryBarrier b={VK_STRUCTURE_TYPE_MEMORY_BARRIER,0,VK_ACCESS_TRANSFER_WRITE_BIT,VK_ACCESS_TRANSFER_READ_BIT}; DV(vkCmdPipelineBarrier)(cb[2],VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,0,1,&b,0,0,0,0); VkBufferImageCopy co={0,0,0,{VK_IMAGE_ASPECT_COLOR_BIT,0,0,1},{0,0,0},{256,256,1}}; DV(vkCmdCopyImageToBuffer)(cb[2],ig,VK_IMAGE_LAYOUT_GENERAL,bu,1,&co); DV(vkEndCommandBuffer)(cb[2]); si.pCommandBuffers=cb+2; DV(vkQueueSubmit)(qu,1,&si,fe); if(wait("clear"))return 1; printf("cleared: %x %x\n",mpd[0],mpd[65535]); for(u32 i=0;i<65536;i++)if(mpd[i]!=0xff0080ff)return 3;
#ifdef MSH_DDGR_TEST
  {
    for(unsigned i=0;i<4;i++)
      if(attachment(G(vkGetDeviceProcAddr),d,qu,po,ig,256,256,bu,mpd,ty,i)) return 13;
  }
#endif
  if(!direct)return 0;

  // The phone's presentation path imports an OHOS handle as a linear DMA-BUF.
  // Use an odd width to check padded rows and exercise the actual release fd.
  const u32 stride=d_row(width*4,4);
  BufferHandle handle={};
  handle.width=width; handle.height=height; handle.format=12; handle.stride=stride;
  handle.size=stride*d_color_rows(height,pp.deviceType==VK_PHYSICAL_DEVICE_TYPE_CPU); handle.usage=0x540;
  const bool screen=argc>2&&!strcmp(argv[2],"--screen");
  handle.fd=screen?screen_alloc(width,height,handle.format,handle.usage,stride,handle.size):heap_alloc(handle.size);
  if(handle.fd<0){ perror("dma-buf"); return 4; }
  struct Native { VkStructureType type; const void *next; BufferHandle *h; };
  Native native={(VkStructureType)1000453001,nullptr,&handle};
  im.pNext=&native; im.extent={width,height,1};
  VkImage shared=VK_NULL_HANDLE;
  r=DV(vkCreateImage)(d,&im,nullptr,&shared); printf("shared image: %d\n",r);
  if(r)return 5;
  DV(vkGetImageMemoryRequirements)(d,shared,&mr);
  if(pp.deviceType==VK_PHYSICAL_DEVICE_TYPE_CPU && mr.size<(u64)stride*d_color_rows(height,true))return 15;
  initial.image=shared;
  auto cmd=cb[3];
  if(DV(vkBeginCommandBuffer)(cmd,&bi))return 6;
  DV(vkCmdPipelineBarrier)(cmd,VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,0,0,nullptr,0,nullptr,1,&initial);
  DV(vkCmdClearColorImage)(cmd,shared,VK_IMAGE_LAYOUT_GENERAL,&cl,1,&ra);
  VkMemoryBarrier host={VK_STRUCTURE_TYPE_MEMORY_BARRIER,nullptr,VK_ACCESS_TRANSFER_WRITE_BIT,VK_ACCESS_HOST_READ_BIT};
  DV(vkCmdPipelineBarrier)(cmd,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_HOST_BIT,0,1,&host,0,nullptr,0,nullptr);
  if(DV(vkEndCommandBuffer)(cmd))return 7;
  si.pCommandBuffers=&cmd;
  if(DV(vkQueueSubmit)(qu,1,&si,VK_NULL_HANDLE))return 8;
  auto release=(VkResult (*)(VkQueue,u32,const VkSemaphore*,VkImage,int*))G(vkGetDeviceProcAddr)(d,"vkQueueSignalReleaseImageOHOS");
  int sync=-1;
  if(!release||release(qu,0,nullptr,shared,&sync)!=VK_SUCCESS)return 9;
  printf("release fd: %d\n",sync);
  if(screen && sync<0) return 10;
  if(sync>=0){
    pollfd pfd={sync,POLLIN,0};
    if(poll(&pfd,1,3000)!=1||!(pfd.revents&POLLIN))return 10;
    close(sync);
  }
  auto data=(u32*)mmap(nullptr,handle.size,PROT_READ,MAP_SHARED,handle.fd,0);
  if(data==MAP_FAILED)return 11;
  cpu_sync(handle.fd,false);
  u32 wrong=0;
  for(u32 y=0;y<height;y++)for(u32 x=0;x<width;x++)wrong+=data[y*stride/4+x]!=0xff0080ff;
  cpu_sync(handle.fd,true);
  printf("shared image %ux%u, stride %u, %u wrong pixels\n",width,height,stride,wrong);
  munmap(data,handle.size);
#ifdef MSH_DDGR_TEST
  {
    for(unsigned i=0;i<4;i++)
      if(attachment(G(vkGetDeviceProcAddr),d,qu,po,shared,width,height,bu,mpd,ty,i)) return 14;
  }
#endif
  DV(vkDestroyImage)(d,shared,nullptr);
  close(handle.fd);
  return wrong?12:0;
}
