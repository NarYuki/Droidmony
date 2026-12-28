// What a port to Mali needs from the phone, asked as an ordinary app. Every stage runs in a process of its own (Stage.java) and appends to the report: OK, FAIL or plain facts, last "done".
// The kernel's interface (Arm's kbase, the kind with a command stream frontend: Valhall and newer) is written down here from its public header, as numbers and layouts only.
#include <jni.h>
#include <android/hardware_buffer.h>
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#define VK_NO_PROTOTYPES
#include <vulkan/vulkan.h>
#include <initializer_list>
#include "disp.h"
#include "vk.h"
#include <signal.h>
#include <ucontext.h>
static int out=-1;
void say(const char*f,...){ char b[1024]; va_list a; va_start(a,f); int n=vsnprintf(b,sizeof b-1,f,a); va_end(a); if(n>(int)sizeof b-2)n=sizeof b-2; b[n++]='\n'; (void)!write(out,b,(size_t)n); }
static bool check(bool ok,const char*what){ int e=errno; if(ok)say("OK   %s",what); else say("FAIL %s: %s",what,strerror(e)); return ok; }
static const u64 PAGE=(u64)sysconf(_SC_PAGESIZE);
// ---- kbase ----
struct Ver{ __UINT16_TYPE__ major,minor; }; struct Props{ u64 buf; u32 size,flags; }; struct Ddk{ u64 buf; u32 size,pad; };
union Alloc{ struct{ u64 va,commit,ext,flags; }in; struct{ u64 flags,gpu; }out; }; union AllocEx{ struct{ u64 va,commit,ext,flags,fixed,extra[3]; }in; struct{ u64 flags,gpu; }out; };
union Import{ struct{ u64 flags,handle; u32 type,pad; }in; struct{ u64 flags,gpu,pages; }out; };
union Iface{ struct{ u32 groups,streams; u64 gp,sp; }in; struct{ u32 version,features,groups,prfcnt,streams,instr; }out; };
union Group{ struct{ u64 tiler,fragment,compute; u8 cs_min,priority,tiler_max,fragment_max,compute_max,csi,pad[2]; u64 dvs; }in; struct{ u8 handle,pad[3]; u32 uid; }out; }; // as in versions 1.7 to 1.18
struct Kcpu{ u8 id,pad[7]; }; struct Enqueue{ u64 addr; u32 n; u8 id,pad[3]; }; struct Command{ u8 type,pad[7]; u64 info[2]; }; struct Wait{ u64 addr; u32 val,pad; }; struct Fence{ int fd,stream; };
static_assert(sizeof(Alloc)==32&&sizeof(AllocEx)==64&&sizeof(Import)==24&&sizeof(Iface)==24&&sizeof(Group)==40&&sizeof(Command)==24&&sizeof(Enqueue)==16);
#define K(d,n,t) _##d(0x80,n,t)
enum : u64 { CPU_RD=1,CPU_WR=2,GPU_RD=4,GPU_WR=8,CACHED=1<<12,SAME_VA=1<<13,CSF_EVENT=1<<19 };
static u32 minor_; // of the interface both sides know
static int gpu_open(bool talk){ int f=open("/dev/mali0",O_RDWR|O_CLOEXEC); if(talk||f<0)if(!check(f>=0,"open /dev/mali0"))return -1;
  Ver v={1,33}; int r=ioctl(f,K(IOWR,52,Ver),&v); if(r){ if(talk){ check(false,"version (interface with a command stream frontend)"); v={11,40}; if(!ioctl(f,K(IOWR,0,Ver),&v))say("     older kind of interface (job manager) %u.%u",v.major,v.minor); } close(f); return -1; } minor_=v.minor; if(talk)say("OK   kernel interface %u.%u",v.major,v.minor);
  u32 fl=0; r=ioctl(f,K(IOW,1,u32),&fl); if(talk||r)if(!check(!r,"context")){ close(f); return -1; }
  void*t=mmap(nullptr,PAGE,PROT_NONE,MAP_SHARED,f,(off_t)(3*PAGE)); if(talk||t==MAP_FAILED)check(t!=MAP_FAILED,"tracking page"); return f; }
// memory seen by both at the same address; 0 if refused
static void*gpu_mem(int f,u64 pages,u64 flags){ u64 at=0; if(minor_>=9){ AllocEx a; memset(&a,0,sizeof a); a.in.va=a.in.commit=pages; a.in.flags=flags; if(ioctl(f,K(IOWR,59,AllocEx),&a))return nullptr; at=a.out.gpu; } else { Alloc a; memset(&a,0,sizeof a); a.in.va=a.in.commit=pages; a.in.flags=flags; if(ioctl(f,K(IOWR,5,Alloc),&a))return nullptr; at=a.out.gpu; } void*p=mmap(nullptr,pages*PAGE,PROT_READ|PROT_WRITE,MAP_SHARED,f,(off_t)at); return p==MAP_FAILED?nullptr:p; }
static bool gpu_import(int f,int fd,const char*what){ Import i; memset(&i,0,sizeof i); i.in.flags=GPU_RD|GPU_WR; i.in.handle=(u64)&fd; i.in.type=2; int r=ioctl(f,K(IOWR,22,Import),&i); char b[160]; if(r)snprintf(b,sizeof b,"the GPU takes %s",what); else snprintf(b,sizeof b,"the GPU takes %s (%llu pages, flags %llx)",what,(unsigned long long)i.out.pages,(unsigned long long)i.out.flags); return check(!r,b); }
// the file of a fence that the kernel signals once *e is more than val. The kernel takes one command at a time
static int fence_after(int f,u8 queue,void*e,u32 val){ Wait w={(u64)e,val,0}; Command c; memset(&c,0,sizeof c); c.type=2; c.info[0]=(u64)&w; c.info[1]=1; Enqueue q={(u64)&c,1,queue,{}}; if(ioctl(f,K(IOW,47,Enqueue),&q))return -1; Fence fe={-1,-1}; memset(&c,0,sizeof c); c.type=0; c.info[0]=(u64)&fe; return ioctl(f,K(IOW,47,Enqueue),&q)?-1:fe.fd; }
static long us(const timespec&a){ timespec b; clock_gettime(CLOCK_MONOTONIC,&b); return (b.tv_sec-a.tv_sec)*1000000+(b.tv_nsec-a.tv_nsec)/1000; }
struct Reg{ u64 at; u32 size; u8 prio,pad[3]; }; union Bind{ struct{ u64 at; u8 group,index,pad[6]; }in; struct{ u64 map; }out; };
// The GPU's command processor writes a number to memory and says it is done, five times: queue, firmware, GPU, interrupt and fence in one. No shader, no picture.
static void job(int f,u8 group,u8 kq){ const u64 rw=CPU_RD|CPU_WR|GPU_RD|GPU_WR; u64*ring=(u64*)gpu_mem(f,16,rw|SAME_VA); volatile u32*e=(u32*)gpu_mem(f,1,rw|SAME_VA|CSF_EVENT); if(!check(ring&&e,"memory for work"))return; memset(ring,0,16*PAGE); e[0]=0; e[1]=0; e[16]=0;
  Reg r={(u64)ring,(u32)(16*PAGE),1,{}}; if(!check(!ioctl(f,K(IOW,36,Reg),&r),"queue"))return; Bind b; memset(&b,0,sizeof b); b.in.at=(u64)ring; b.in.group=group; if(!check(!ioctl(f,K(IOWR,39,Bind),&b),"queue in its group"))return;
  u8*io=(u8*)mmap(nullptr,3*PAGE,PROT_READ|PROT_WRITE,MAP_SHARED,f,(off_t)b.out.map); if(!check(io!=MAP_FAILED,"doorbell and pointers"))return; volatile u64*insert=(u64*)(io+PAGE),*extract=(u64*)(io+2*PAGE);
  auto move48=[](u64 reg,u64 v){ return 1ull<<56|reg<<48|v; }; auto move32=[](u64 reg,u64 v){ return 2ull<<56|reg<<48|v; };
  for(u32 i=0;i<5;i++){ u64*c=ring+8*i; c[0]=move48(66,(u64)(e+16)); c[1]=move32(64,0xcafe0000u+i); c[2]=21ull<<56|64ull<<48|66ull<<40|1u<<16; c[3]=3ull<<56|1u<<16; c[4]=move48(68,(u64)e); c[5]=move32(70,i+1); c[6]=38ull<<56|68ull<<40|70ull<<32; c[7]=0; // address, value, store, wait for it; address, count, set and signal
    int fd=fence_after(f,kq,(void*)e,i); if(!check(fd>=0,"fence of the work"))return; timespec t; clock_gettime(CLOCK_MONOTONIC,&t); __atomic_thread_fence(__ATOMIC_SEQ_CST); *insert=64ull*(i+1); __atomic_thread_fence(__ATOMIC_SEQ_CST); u64 k=(u64)ring; int z=ioctl(f,K(IOW,37,u64),&k); pollfd p={fd,POLLIN,0}; int n=poll(&p,1,3000); long d=us(t); bool ok=!z&&n==1&&e[0]==i+1&&!e[1]&&e[16]==0xcafe0000u+i; say("%s work %u by the GPU: fence after %ld us, wrote %x, count %u, error %u, read to %llu",ok?"OK  ":"FAIL",i,d,e[16],e[0],e[1],(unsigned long long)*extract); close(fd);
    if(!ok){ for(int j=0;j<4;j++){ pollfd q={f,POLLIN,0}; if(poll(&q,1,100)!=1)break; u32 v[64]={}; ssize_t g=read(f,v,sizeof v); if(g<=0)break; say("     told: kind %u, group %u, error %u: %08x %08x %08x %08x",v[0]&255,v[2]&255,v[4]&255,v[6],v[7],v[8],v[9]); } return; } usleep(20000); } }
static void st_gpu(){ say("\n== GPU"); int f=gpu_open(true); if(f<0)return; char d[256]={}; Ddk k={(u64)d,sizeof d-1,0}; int r=ioctl(f,K(IOW,13,Ddk),&k); if(r>=0)say("     kernel driver %s",d); else check(false,"driver's name");
  Props p={0,0,0}; int n=ioctl(f,K(IOW,3,Props),&p); if(!check(n>0,"properties"))return; u8*b=(u8*)calloc(1,(size_t)n); p={(u64)b,(u32)n,0}; if(!check(ioctl(f,K(IOW,3,Props),&p)>=0,"their values"))return;
  char line[900]; int ln=0; u64 id=0,cores=0; for(int i=0;i+4<=n;){ u32 key; memcpy(&key,b+i,4); i+=4; int sz=1<<(key&3); if(i+sz>n)break; u64 v=0; memcpy(&v,b+i,(size_t)sz); i+=sz; key>>=2; if(key==55)id=v; if(key==25)cores=v; if(v&&ln<860)ln+=snprintf(line+ln,sizeof line-(size_t)ln,"%u=%llx ",key,(unsigned long long)v); }
  if(id>>32){ say("     id %016llx: architecture %u.%u.%u, product %u, revision r%up%u, %d cores",(unsigned long long)id,(u32)(id>>56)&255,(u32)(id>>48)&255,(u32)(id>>40)&255,(u32)(id>>32)&255,(u32)(id>>16)&255,(u32)(id>>8)&255,__builtin_popcountll(cores)); }
  else say("     id %08llx: architecture %u.%u.%u, product %u, revision r%up%u, %d cores",(unsigned long long)id,(u32)id>>28,(u32)id>>24&15,(u32)id>>20&15,(u32)id>>16&15,(u32)id>>12&15,(u32)id>>4&255,__builtin_popcountll(cores));
  say("     properties %s",line); }
static void st_work(){ say("\n== Memory, queues and fences of the GPU"); int f=gpu_open(false); if(f<0)return;
  volatile u32*m=(u32*)gpu_mem(f,16,CPU_RD|CPU_WR|GPU_RD|GPU_WR|SAME_VA); if(check(m,"memory for CPU and GPU")){ m[0]=0x12345678; check(m[0]==0x12345678,"written and read back"); }
  Iface g; memset(&g,0,sizeof g); if(check(!ioctl(f,K(IOWR,51,Iface),&g),"firmware's interface"))say("     firmware %u.%u.%u, %u groups, %u streams",g.out.version>>24,g.out.version>>16&255,g.out.version&0xffff,g.out.groups,g.out.streams);
  // a group is what work is sent through; nothing is sent here. Its layout grew in version 1.19, the zeros behind it are right for that one too
  struct{ Group g; u8 more[72]; }q; memset(&q,0,sizeof q); static_assert(sizeof q==112); u64 all=0; { Props p={0,0,0}; int n=ioctl(f,K(IOW,3,Props),&p); if(n>0){ u8*b=(u8*)calloc(1,(size_t)n); p={(u64)b,(u32)n,0}; if(ioctl(f,K(IOW,3,Props),&p)>=0)for(int i=0;i+4<=n;){ u32 key; memcpy(&key,b+i,4); i+=4; int sz=1<<(key&3); if(i+sz>n)break; if(key>>2==25)memcpy(&all,b+i,(size_t)sz); i+=sz; } free(b); } }
  int cores=__builtin_popcountll(all); q.g.in.tiler=1; q.g.in.fragment=q.g.in.compute=all; q.g.in.cs_min=1; q.g.in.priority=1; q.g.in.tiler_max=1; q.g.in.fragment_max=q.g.in.compute_max=(u8)cores;
  int r; if(minor_>=19){ typedef decltype(q) Q; r=ioctl(f,K(IOWR,58,Q),&q); if(r)r=ioctl(f,K(IOWR,58,Group),&q.g); } else if(minor_>=7)r=ioctl(f,K(IOWR,58,Group),&q.g); else { struct Old{ u8 b[32]; }; r=ioctl(f,K(IOWR,42,Old),&q.g); } if(check(!r,"group of queues"))say("     group %u",q.g.out.handle);
  // a fence of the display driver: a file that is signalled when this side says so, without the GPU. On Adreno kgsl's timelines do that (drivers/link.h)
  volatile u32*e=(u32*)gpu_mem(f,1,CPU_RD|CPU_WR|GPU_RD|GPU_WR|SAME_VA|CSF_EVENT); if(!check(e,"memory for events"))return; Kcpu c; memset(&c,0,sizeof c); if(!check(!ioctl(f,K(IOR,45,Kcpu),&c),"queue of the kernel's side"))return;
  e[0]=0; e[1]=0; int fd[3]; for(u32 i=0;i<3;i++)fd[i]=fence_after(f,c.id,(void*)e,i); if(!check(fd[0]>=0&&fd[1]>=0&&fd[2]>=0,"three fences made ahead"))return;
  auto state=[&]{ int s=0; for(int i=0;i<3;i++){ pollfd p={fd[i],POLLIN,0}; if(poll(&p,1,0)==1)s|=1<<i; } return s; }; usleep(50000); int s=state(); say("%s none is signalled before its time (%d)",s==0?"OK  ":"FAIL",s);
  for(u32 i=0;i<3;i++){ timespec a; clock_gettime(CLOCK_MONOTONIC,&a); __atomic_store_n((u32*)e,i+1,__ATOMIC_SEQ_CST); int k=ioctl(f,_IO(0x80,44)); pollfd p={fd[i],POLLIN,0}; int z=poll(&p,1,1000); long d=us(a); s=state(); bool ok=!k&&z==1&&s==(2<<i)-1; say("%s fence %u signalled after %ld us (%d)",ok?"OK  ":"FAIL",i,d,s); }
  if(!r)job(f,q.g.out.handle,c.id); }
struct NH{ int version,numFds,numInts,data[]; };
static void st_buffers(){ say("\n== Buffers for the screen"); int f=gpu_open(false); auto handle=(const NH*(*)(const AHardwareBuffer*))dlsym(RTLD_DEFAULT,"AHardwareBuffer_getNativeHandle"); if(!handle)if(void*l=dlopen("libnativewindow.so",RTLD_NOW))handle=(decltype(handle))dlsym(l,"AHardwareBuffer_getNativeHandle"); if(!handle){ say("FAIL no way to the file of a buffer"); return; }
  // sizes of a screen, of this phone's and of windows; formats as in protocol/disp.h. Asked for as native/screen.cc does
  static const struct{ int w,h; u32 fmt; }ask[]={{1080,2340,12},{1260,2800,12},{1216,2640,12},{1440,3200,12},{1024,1024,12},{2048,1280,12},{512,512,12},{333,77,12},{1260,2800,34},{1260,2800,3},{1260,2800,39},{1260,2800,11}};
  for(auto&a:ask){ u32 bpp=d_bpp(a.fmt),st=d_row((u32)a.w*bpp,bpp); u64 size=(u64)st*(u32)a.h; AHardwareBuffer_Desc d; memset(&d,0,sizeof d); d.width=st/bpp; d.height=(u32)((((size+4095)&~4095ull)+D_META+st-1)/st); d.layers=1; d.format=d_android(a.fmt); d.usage=2|0x20|0x100|0x200|0x800; AHardwareBuffer*b=nullptr; int e=AHardwareBuffer_allocate(&d,&b);
    char n[96]; snprintf(n,sizeof n,"%dx%d format %u",a.w,a.h,a.fmt); if(e){ say("FAIL %s: %d",n,e); continue; } AHardwareBuffer_describe(b,&d); const NH*h=handle(b); u64 need=((size+4095)&~4095ull)+D_META; int fd=-1; off_t len=-1; // the picture's file is not the first one with every maker
    static bool said; for(int i=0;h&&i<h->numFds;i++){ off_t l=h->data[i]<0?-1:lseek(h->data[i],0,SEEK_END); if(!said)say("     handle: file %d of %d is number %d, %lld bytes",i,h->numFds,h->data[i],(long long)l); if(fd<0&&l>=(off_t)need){ fd=h->data[i]; len=l; } } said=true; u32 got=d.stride*bpp; say("%s %s: rows of %u bytes, wanted %u; file %lld bytes, needs %llu",got==st&&fd>=0?"OK  ":"FAIL",n,got,st,(long long)len,(unsigned long long)need); if(fd<0){ AHardwareBuffer_release(b); continue; }
    // is it really laid out in rows? Written through Android, read through the file
    void*p=nullptr; if(!AHardwareBuffer_lock(b,AHARDWAREBUFFER_USAGE_CPU_WRITE_OFTEN|AHARDWAREBUFFER_USAGE_CPU_READ_OFTEN,-1,nullptr,&p)){ u32 mark=0x51ab7e00u+(u32)a.w; memcpy((u8*)p+(size_t)got*5,&mark,4); AHardwareBuffer_unlock(b,nullptr); void*q=len>0?mmap(nullptr,(size_t)len,PROT_READ|PROT_WRITE,MAP_SHARED,fd,0):MAP_FAILED; if(q==MAP_FAILED)check(false,"  mapped through its file"); else { u32 v; memcpy(&v,(u8*)q+(size_t)got*5,4); if(v!=mark)say("FAIL   the file does not hold what was written (%x)",v); munmap(q,(size_t)len); } } else say("     cannot be locked by the CPU");
    if(f>=0&&(a.w==1260||a.w==333))gpu_import(f,fd,"it"); AHardwareBuffer_release(b); }
  int h=open("/dev/dma_heap/system",O_RDONLY|O_CLOEXEC); struct Heap{ u64 len; u32 fd,fl; u64 hf; }a={1<<20,0,O_RDWR|O_CLOEXEC,0}; bool ok=h>=0&&!ioctl(h,_IOWR('H',0,Heap),&a); if(check(ok,"/dev/dma_heap/system")&&f>=0)gpu_import(f,(int)a.fd,"memory of the heap");
  if(!ok){ AHardwareBuffer_Desc d; memset(&d,0,sizeof d); d.width=1<<20; d.height=d.layers=1; d.format=0x21; d.usage=3|0x30|1u<<24; AHardwareBuffer*b=nullptr; int e=AHardwareBuffer_allocate(&d,&b); const NH*n=e?nullptr:handle(b); if(check(n&&n->numFds,"plain bytes from Android instead")&&f>=0)gpu_import(f,n->data[0],"them"); } }
static void st_vulkan(){ say("\n== The phone's own Vulkan driver, to compare"); void*l=dlopen("libvulkan.so",RTLD_NOW); if(!l){ say("FAIL %s",dlerror()); return; } auto gi=(PFN_vkGetInstanceProcAddr)dlsym(l,"vkGetInstanceProcAddr"); VkApplicationInfo ai={VK_STRUCTURE_TYPE_APPLICATION_INFO}; ai.apiVersion=VK_API_VERSION_1_3; VkInstanceCreateInfo ic={VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO}; ic.pApplicationInfo=&ai; VkInstance in; int r=((PFN_vkCreateInstance)gi(nullptr,"vkCreateInstance"))(&ic,nullptr,&in); if(r){ say("FAIL instance %d",r); return; }
  #define G(n) ((PFN_##n)gi(in,#n))
  u32 n=1; VkPhysicalDevice pd; r=G(vkEnumeratePhysicalDevices)(in,&n,&pd); if(r<0||!n){ say("FAIL devices %d",r); return; } VkPhysicalDeviceDriverProperties dp={VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DRIVER_PROPERTIES}; VkPhysicalDeviceProperties2 p={VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2,&dp}; G(vkGetPhysicalDeviceProperties2)(pd,&p); auto&q=p.properties; say("     %s, Vulkan %u.%u.%u, device %x, %s %s",q.deviceName,q.apiVersion>>22,q.apiVersion>>12&1023,q.apiVersion&4095,q.deviceID,dp.driverName,dp.driverInfo);
  u32 k=0; G(vkEnumerateDeviceExtensionProperties)(pd,nullptr,&k,nullptr); auto*e=(VkExtensionProperties*)calloc(k,sizeof(VkExtensionProperties)); G(vkEnumerateDeviceExtensionProperties)(pd,nullptr,&k,e); for(const char*s:{"VK_EXT_external_memory_dma_buf","VK_EXT_image_drm_format_modifier","VK_KHR_external_semaphore_fd","VK_KHR_external_fence_fd","VK_KHR_push_descriptor","VK_EXT_rasterization_order_attachment_access","VK_ANDROID_external_memory_android_hardware_buffer"}){ bool have=false; for(u32 i=0;i<k;i++)have|=!strcmp(e[i].extensionName,s); say("     %s %s",have?"has  ":"lacks",s); } }
static void st_files(){ say("\n== What an app may open"); say("     pages of %llu bytes",(unsigned long long)PAGE); for(const char*p:{"/dev/mali0","/dev/dma_heap/system","/dev/dma_heap/system-uncached","/dev/dma_heap/mtk_mm","/dev/dma_heap/mtk_mm-uncached","/dev/sw_sync","/dev/kgsl-3d0","/dev/dri/renderD128"}){ int w=open(p,O_RDWR|O_CLOEXEC),e=errno,r=w<0?open(p,O_RDONLY|O_CLOEXEC):-1; say("     %-32s %s",p,w>=0?"read and write":r>=0?"read":strerror(e)); if(w>=0)close(w); if(r>=0)close(r); } }
// where a stage crashed: the places in the libraries, for llvm-symbolizer
static void crashed(int sig,siginfo_t*si,void*u){ static int once; if(once++)_exit(1); auto&m=((ucontext_t*)u)->uc_mcontext; say("FAIL signal %d, address %p",sig,si->si_addr); u64 pc=m.pc,fp=m.regs[29],lr=m.regs[30]; auto place=[](u64 a){ Dl_info d; if(dladdr((void*)a,&d)&&d.dli_fname){ const char*n=strrchr(d.dli_fname,'/'); say("     %s+%llx %s",n?n+1:d.dli_fname,(unsigned long long)(a-(u64)d.dli_fbase),d.dli_sname?d.dli_sname:""); } else say("     %llx",(unsigned long long)a); }; place(pc); place(lr); for(int i=0;i<24&&fp&&!(fp&15);i++){ u64 next=((u64*)fp)[0],a=((u64*)fp)[1]; place(a&0x7fffffffffull); if(next<=fp||next-fp>1u<<20)break; fp=next; } _exit(1); }
static void catch_crashes(){ static char stack[65536]; stack_t st={}; st.ss_sp=stack; st.ss_size=sizeof stack; sigaltstack(&st,nullptr); struct sigaction a={}; a.sa_sigaction=crashed; a.sa_flags=SA_SIGINFO|SA_ONSTACK; for(int s:{SIGSEGV,SIGBUS,SIGABRT,SIGILL,SIGFPE,SIGTRAP,SIGSYS})sigaction(s,&a,nullptr); }
extern "C" JNIEXPORT void JNICALL Java_moe_n4tsu_gputest_Stage_run(JNIEnv*v,jclass,jint stage,jstring file){ const char*p=v->GetStringUTFChars(file,nullptr); out=open(p,O_WRONLY|O_APPEND|O_CREAT|O_CLOEXEC,0600); v->ReleaseStringUTFChars(file,p); if(out<0)return; dup2(out,2); setenv("MESA_LOG","file",1); catch_crashes(); static void(*const all[])()={st_files,st_gpu,st_work,st_buffers,st_vulkan}; const int n=(int)(sizeof all/sizeof*all); if(stage>=0&&stage<n)all[stage](); else if(stage<n+vk_stages)vk_stage("libvulkan.mali.so","Droidmony's driver",stage-n); else if(stage<n+2*vk_stages)vk_stage("libvulkan.so","the phone's driver",stage-n-vk_stages); say("done"); close(out); }
