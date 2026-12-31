#include <vulkan/vulkan.h>
#include <cstdio>
#include <time.h>
#include <vector>
#include "cache.inc"
#include "cache.h"
#include <cassert>
#include <stdlib.h>
#define Q(x) do{VkResult r=(x);if(r){printf("line %d code %d\n",__LINE__,r);return 1;}}while(0)
static long us(){timespec ts;clock_gettime(1,&ts);return ts.tv_sec*1000000l+ts.tv_nsec/1000;}
int main(){
    VkInstanceCreateInfo inst{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
    VkInstance instance{};Q(vkCreateInstance(&inst,nullptr,&instance));
    VkPhysicalDevice gpu{};unsigned count=1;Q(vkEnumeratePhysicalDevices(instance,&count,&gpu));
    float prio=1;VkDeviceQueueCreateInfo qc{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};qc.queueCount=1;qc.pQueuePriorities=&prio;
    VkDeviceCreateInfo dc{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};dc.queueCreateInfoCount=1;dc.pQueueCreateInfos=&qc;
    VkDevice d;Q(vkCreateDevice(gpu,&dc,nullptr,&d));
    VkPipelineLayoutCreateInfo lc{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    VkDescriptorSetLayoutBinding bind{0,VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,1,VK_SHADER_STAGE_COMPUTE_BIT};
    VkDescriptorSetLayoutCreateInfo sc{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};sc.bindingCount=1;sc.pBindings=&bind;
    VkDescriptorSetLayout sl;Q(vkCreateDescriptorSetLayout(d,&sc,nullptr,&sl));
    lc.setLayoutCount=1;lc.pSetLayouts=&sl;
    VkPipelineLayout layout;Q(vkCreatePipelineLayout(d,&lc,nullptr,&layout));
    VkShaderModuleCreateInfo sm{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};sm.pCode=code;sm.codeSize=sizeof(code);
    VkShaderModule shader;Q(vkCreateShaderModule(d,&sm,nullptr,&shader));
    VkComputePipelineCreateInfo cp{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
    cp.layout=layout;cp.stage={VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO};cp.stage.stage=VK_SHADER_STAGE_COMPUTE_BIT;
    cp.stage.module=shader;cp.stage.pName="main";
    char path[]="./msh-cache-test-XXXXXX";
    assert(mkdtemp(path));
    CompositorCache disk;
    disk.dir=open(path,O_RDONLY|O_DIRECTORY|O_CLOEXEC);
    assert(disk.dir>=0);
    for(unsigned i=0;i<5;i++){
        if(i==2){
            int fd=openat(disk.dir,disk.file,O_WRONLY|O_NOFOLLOW);
            assert(fd>=0);unsigned char bad=1;
            assert(pwrite(fd,&bad,1,0)==1);close(fd);
        }
        if(i==4){
            int fd=openat(disk.dir,disk.file,O_WRONLY|O_NOFOLLOW);
            assert(fd>=0);assert(ftruncate(fd,3)==0);close(fd);
        }
        disk.start(gpu,d,false);
        assert(bool(disk.restored)==bool(i%2));
        VkPipelineCache cache{};
        VkPipelineCacheCreateInfo cc{VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO};
        if(i==3){
            Q(vkCreatePipelineCache(d,&cc,nullptr,&cache));disk.add(d,cache,cc);
        }
        disk.use(d,cache);assert(cache);
        long begin=us(); VkPipeline p{};Q(vkCreateComputePipelines(d,cache,1,&cp,nullptr,&p));
        disk.compiled(d,cache);
        printf("round %u, loaded %u bytes, pipeline %ld us\n",i,disk.restored,us()-begin);
        vkDestroyPipeline(d,p,nullptr);
        if(i==3){disk.remove(d,cache);vkDestroyPipelineCache(d,cache,nullptr);}
        disk.snapshot();disk.stop(d);
    }
    assert(!unlinkat(disk.dir,disk.file,0));
    // Also exercise shared multi-worker app bucket + flock + stop flush.
    disk.configure(true);
    for(unsigned i=0;i<2;i++){
        disk.start(gpu,d,false);
        assert(bool(disk.restored)==bool(i));
        VkPipelineCache cache{};
        disk.use(d,cache);assert(cache);
        VkPipeline p{};Q(vkCreateComputePipelines(d,cache,1,&cp,nullptr,&p));
        disk.compiled(d,cache);
        vkDestroyPipeline(d,p,nullptr);
        disk.snapshot();disk.stop(d);
    }
    assert(!unlinkat(disk.dir,disk.file,0));
    assert(!unlinkat(disk.dir,disk.lockName,0));
    close(disk.dir);
    assert(!rmdir(path));
    puts("Vulkan cache OK: cold, warm, corrupted, guest cache, truncated, shared app bucket");
    vkDestroyShaderModule(d,shader,nullptr);vkDestroyPipelineLayout(d,layout,nullptr);vkDestroyDescriptorSetLayout(d,sl,nullptr);
    vkDestroyDevice(d,nullptr);vkDestroyInstance(instance,nullptr);
}
