// Test OHOS image release with two logical devices in one process.
// The mock rejects wrong-device semaphore creation, submission and export.
#include <cassert>
#include <cstdio>
#include <initializer_list>
#include <cerrno>
#include <sys/prctl.h>
#include "game_pacing.h"

// Catch private runtime requests without requiring the msh runtime on the
// build host. Forward only the thread-name query to the real kernel.
static unsigned pace_calls;
static int fake_phase;
static int intercept(int op,char *name,unsigned long a,unsigned long b,unsigned long c){
    assert(op==PR_GET_NAME);
    return prctl(op,name,a,b,c);
}
static int intercept(int op,unsigned long phase,unsigned long delay,unsigned long b,unsigned long c){
    assert(op==msh_game::option && !b && !c);
    assert(phase<=0x7fffffff && delay<=msh_game::interval);
    ++pace_calls;
    errno=EINVAL;
    return fake_phase;
}
#define prctl intercept
#include "vulkan/icd.cc"
#undef prctl

extern "C" int HiLogPrint(int,int,unsigned,const char*,const char*,...){ return 0; }
static VkDevice device(unsigned d){return (VkDevice)(uintptr_t)(0xa00+d);}
static VkQueue queue(unsigned d,unsigned i){return (VkQueue)(uintptr_t)(0xb00+2*d+i);}
static unsigned devno(VkDevice d){unsigned x=(uintptr_t)d-0xa00;assert(x<2);return x;}
static unsigned qno(VkQueue q){unsigned x=(uintptr_t)q-0xb00;assert(x<4);return x;}
struct Payload{VkDevice device;VkQueue queue;bool signalled;bool destroyed;};
static Payload pool[256];
static unsigned used,freed,idles,submits,waits,destroyed;
static bool fail_export,fail_create;
static void VKAPI_CALL getQueue(VkDevice d,u32 family,u32 i,VkQueue *q){
    assert(!family && i<2);
    *q=queue(devno(d),i);
}
static void VKAPI_CALL getQueue2(VkDevice d,const VkDeviceQueueInfo2 *info,VkQueue *q){
    getQueue(d,info->queueFamilyIndex,info->queueIndex,q);
}
static VkResult VKAPI_CALL create(VkDevice d,const VkSemaphoreCreateInfo *ci,
                                  const VkAllocationCallbacks *,VkSemaphore *out){
    auto e=(const VkExportSemaphoreCreateInfo*)ci->pNext;
    assert(e && e->handleTypes==VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_SYNC_FD_BIT);
    if(fail_create)return VK_ERROR_OUT_OF_DEVICE_MEMORY;
    assert(used<256);
    auto& p=pool[used++];
    p.device=d;
    *out=(VkSemaphore)&p;
    return VK_SUCCESS;
}
static void VKAPI_CALL destroy(VkDevice d,VkSemaphore s,const VkAllocationCallbacks *){
    auto p=(Payload*)s;
    assert(!p->destroyed && p->device==d);
    p->destroyed=true;
    ++freed;
}
static VkResult VKAPI_CALL submit(VkQueue q,u32 n,const VkSubmitInfo *b,VkFence){
    ++submits;
    assert(n==1 && !b->commandBufferCount && b->waitSemaphoreCount==waits);
    for(unsigned i=0;i<waits;i++)assert(b->pWaitDstStageMask[i]==VK_PIPELINE_STAGE_ALL_COMMANDS_BIT);
    if(b->signalSemaphoreCount){
        auto p=(Payload*)b->pSignalSemaphores[0];
        assert(p->device==device(qno(q)/2) && !p->destroyed && !p->signalled);
        assert(!p->queue || p->queue==q);
        p->queue=q;
        p->signalled=true;
    }
    return VK_SUCCESS;
}
static VkResult VKAPI_CALL getFd(VkDevice d,const VkSemaphoreGetFdInfoKHR *info,int *fd){
    auto p=(Payload*)info->semaphore;
    assert(p->device==d && p->signalled && !p->destroyed);
    if(fail_export)return VK_ERROR_TOO_MANY_OBJECTS;
    p->signalled=false;
    *fd=100+devno(d);
    return VK_SUCCESS;
}
static VkResult VKAPI_CALL idle(VkQueue){++idles;return VK_SUCCESS;}
static unsigned released;
static void VKAPI_CALL dropView(VkDevice d,VkImageView,const VkAllocationCallbacks*){
    assert(d==device(0) && released%3==0);
    ++released;
}
static void VKAPI_CALL dropImage(VkDevice d,VkImage,const VkAllocationCallbacks*){
    assert(d==device(0) && released%3==1);
    ++released;
}
static void VKAPI_CALL dropMemory(VkDevice d,VkDeviceMemory,const VkAllocationCallbacks*){
    assert(d==device(0) && released%3==2);
    ++released;
}
static void VKAPI_CALL destroyDevice(VkDevice d,const VkAllocationCallbacks *){
    for(unsigned i=0;i<used;i++)if(pool[i].device==d)assert(pool[i].destroyed);
    ++destroyed;
}
static PFN_vkVoidFunction VKAPI_CALL lookup(VkDevice d,const char *n){
    assert(d==device(0)||d==device(1));
#define RESOLVE(name,fn) if(!strcmp(n,"vk" #name))return (PFN_vkVoidFunction)fn
    RESOLVE(GetDeviceQueue,getQueue);
    RESOLVE(GetDeviceQueue2,getQueue2);
    RESOLVE(QueueSubmit,submit);
    RESOLVE(QueueWaitIdle,idle);
    RESOLVE(CreateSemaphore,create);
    RESOLVE(DestroySemaphore,destroy);
    RESOLVE(GetSemaphoreFdKHR,getFd);
    RESOLVE(DestroyImageView,dropView);
    RESOLVE(DestroyImage,dropImage);
    RESOLVE(FreeMemory,dropMemory);
    RESOLVE(DestroyDevice,destroyDevice);
#undef RESOLVE
    assert(false);
    return nullptr;
}
static unsigned instances_freed;
static VkResult VKAPI_CALL list_gpu(VkInstance i,u32 *n,VkPhysicalDevice *out){
    if(out && !*n)return VK_INCOMPLETE;
    *n=1;
    if(out)*out=(VkPhysicalDevice)(uintptr_t)(0x800+(uintptr_t)i);
    return VK_SUCCESS;
}
static void VKAPI_CALL drop_instance(VkInstance,const VkAllocationCallbacks*){++instances_freed;}
static PFN_vkVoidFunction VKAPI_CALL instance_lookup(VkInstance i,const char *name){
    assert(i);
    if(!strcmp(name,"vkGetDeviceProcAddr"))return (PFN_vkVoidFunction)lookup;
    if(!strcmp(name,"vkEnumeratePhysicalDevices"))return (PFN_vkVoidFunction)list_gpu;
    if(!strcmp(name,"vkDestroyInstance"))return (PFN_vkVoidFunction)drop_instance;
    return nullptr;
}
static void *client(void *v){
    for(int i=0;i<1000;++i){
        resolve_instance((VkInstance)v);
        assert(__atomic_load_n(&tu_gdpa,__ATOMIC_ACQUIRE)==lookup);
    }
    return nullptr;
}
int main(){
    tu_gipa=instance_lookup;
    pthread_t first,second;
    assert(!pthread_create(&first,nullptr,client,(void*)device(0)));
    assert(!pthread_create(&second,nullptr,client,(void*)device(1)));
    assert(!pthread_join(first,nullptr) && !pthread_join(second,nullptr));
    auto game=(VkInstance)(uintptr_t)1,player=(VkInstance)(uintptr_t)2;
    VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
    char initial[16]={};
    assert(!prctl(PR_GET_NAME,initial,0ul,0ul,0ul));
    assert(!prctl(PR_SET_NAME,"SDL_main",0ul,0ul,0ul));
    assert(!game_client(nullptr) && !game_client(&app));
    app.pEngineName="mesa zink";
    assert(game_client(&app));
    app.pEngineName="Flutter";
    assert(!game_client(&app));
    assert(!prctl(PR_SET_NAME,"SDL_main_input",0ul,0ul,0ul));
    app.pEngineName="mesa zink";
    assert(!game_client(&app));
    assert(!prctl(PR_SET_NAME,initial,0ul,0ul,0ul));
    app.pEngineName="Godot Engine";
    track_game(game,&app);
    app.pEngineName="Flutter";
    track_game(player,&app);
    VkPhysicalDevice p=nullptr,q0=nullptr;
    u32 count=0;
    assert(x_vkEnumeratePhysicalDevices(game,&count,&p)==VK_INCOMPLETE);
    assert(x_vkEnumeratePhysicalDevices(game,&count,nullptr)==VK_SUCCESS && count==1);
    assert(x_vkEnumeratePhysicalDevices(game,&count,&p)==VK_SUCCESS && p);
    assert(x_vkEnumeratePhysicalDevices(player,&count,&q0)==VK_SUCCESS && q0 && p!=q0);
    tu_gipa=nullptr; // No later device lookup may use an instance.
    assert(add_device(device(0),p) && add_device(device(1),q0));
    assert(device_parent(device(0))==p && device_parent(device(1))==q0);
    VkQueue a,b,c;
    VkDeviceQueueInfo2 info{VK_STRUCTURE_TYPE_DEVICE_QUEUE_INFO_2};
    x_vkGetDeviceQueue(device(0),0,0,&a);
    x_vkGetDeviceQueue(device(0),0,0,&a);
    x_vkGetDeviceQueue(device(0),0,1,&b);
    x_vkGetDeviceQueue2(device(1),&info,&c);
    assert(a!=b && b!=c);
    assert(release_queue(a)->game && release_queue(b)->game && !release_queue(c)->game);
    assert(&release_queue(a)->gate!=&release_queue(b)->gate);
    VkSemaphore deps[20]{};
    int fd=5;
    fail_create=true;
    assert(x_vkQueueSignalReleaseImageOHOS(a,0,nullptr,nullptr,&fd)==VK_ERROR_OUT_OF_DEVICE_MEMORY);
    assert(fd==-1 && !submits && !pace_calls);
    fail_create=false;
    waits=20;
    fake_phase=1;
    errno=0;
    assert(x_vkQueueSignalReleaseImageOHOS(b,20,deps,nullptr,nullptr)==VK_SUCCESS);
    assert(!used && submits==1 && pace_calls==1 && !errno);
    assert(release_queue(b)->gate.phase==1 && !release_queue(a)->gate.phase);
    fake_phase=-1; // older runtime without the private operation
    waits=0;
    for(unsigned i=0;i<96;i++){
        for(auto q:{a,c,b}){
            assert(x_vkQueueSignalReleaseImageOHOS(q,0,nullptr,nullptr,&fd)==VK_SUCCESS);
            assert(fd==(q==c?101:100));
        }
    }
    assert(used==96 && idles==0 && pace_calls==1+2*96);
    assert(!release_queue(a)->gate.phase && !release_queue(b)->gate.phase);
    fail_export=true;
    assert(x_vkQueueSignalReleaseImageOHOS(c,0,nullptr,nullptr,&fd)==VK_ERROR_TOO_MANY_OBJECTS);
    assert(fd==-1 && idles==1 && freed==1);
    fail_export=false;
    blurs[0].d=device(0);
    blurs[1].d=device(1);
    for(unsigned i=0;i<3;++i){
        auto *pair=(BlurPair*)calloc(1,sizeof(BlurPair));
        for(int j=0;j<2;j++){
            pair->img[j]=(VkImage)(uintptr_t)(1+i*2+j);
            pair->view[j]=(VkImageView)(uintptr_t)(1+i*2+j);
            pair->mem[j]=(VkDeviceMemory)(uintptr_t)(1+i*2+j);
        }
        pair->older=blurs[0].room[2].images;
        blurs[0].room[2].images=pair;
    }
    x_vkDestroyDevice(device(0),nullptr);
    assert(released==18 && !blurs[0].d && blurs[1].d==device(1));
    assert(freed==65 && destroyed==1);
    assert(x_vkQueueSignalReleaseImageOHOS(a,0,nullptr,nullptr,&fd)==VK_ERROR_INITIALIZATION_FAILED);
    for(unsigned i=0;i<33;i++)
        assert(x_vkQueueSignalReleaseImageOHOS(c,0,nullptr,nullptr,&fd)==VK_SUCCESS && fd==101);
    assert(used==97);
    // The backend can reuse an old handle after destruction.
    assert(!device_parent(device(0)));
    tu_gipa=instance_lookup;
    x_vkDestroyInstance(game,nullptr);
    assert(instances_freed==1);
    // Reuse both the instance and its physical-device handle for a UI client.
    track_game(game,&app);
    assert(x_vkEnumeratePhysicalDevices(game,&count,&p)==VK_SUCCESS);
    assert(add_device(device(0),p));
    assert(device_parent(device(0))==p);
    x_vkGetDeviceQueue2(device(0),&info,&a);
    assert(!release_queue(a)->game);
    assert(x_vkQueueSignalReleaseImageOHOS(a,0,nullptr,nullptr,&fd)==VK_SUCCESS && fd==100);
    x_vkDestroyDevice(device(1),nullptr);
    x_vkDestroyDevice(device(0),nullptr);
    x_vkDestroyDevice(nullptr,nullptr);
    x_vkDestroyInstance(game,nullptr);
    x_vkDestroyInstance(player,nullptr);
    x_vkDestroyInstance(nullptr,nullptr);
    assert(instances_freed==3);
    assert(pace_calls==1+2*96); // No pacing of player or reused handles.
    assert(!release_devices && freed==used && destroyed==3 && idles==1);
    assert(released==18 && !blurs[1].d);
    puts("OHOS release: multiple logical devices, queues, handle reuse and export failure OK");
}
