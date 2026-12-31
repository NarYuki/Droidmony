// Host-only lifetime checks. Tokens here are unique and never dereferenced.
#include "../drivers/vkbridge/recycle.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <vector>

struct Sink {
    std::vector<uintptr_t> retired;
    void frame(VkDevice d,VkFramebuffer f){assert(d);retired.push_back(uintptr_t(f));}
    void view(VkDevice d,VkImageView v){assert(d);retired.push_back(uintptr_t(v));}
};

int main(){
    Sink out;
    RenderPool<2> p;
    p.device=(VkDevice)1;
    VkImageViewCreateInfo v{};
    v.sType=VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    v.image=(VkImage)2;
    v.format=VK_FORMAT_R8G8B8A8_UNORM;
    v.viewType=VK_IMAGE_VIEW_TYPE_2D;
    v.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
    auto other=v; other.image=(VkImage)3;
    assert(p.plain(v));
    auto ext=v; ext.pNext=&other;assert(!p.plain(ext));
    VkImageView a=(VkImageView)11,b=(VkImageView)12,c=(VkImageView)13;
    VkImageView views[]={a,b};
    auto f=(VkFramebuffer)20;
    VkFramebufferCreateInfo k{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO,nullptr,0,
        (VkRenderPass)5,2,views,1344,2992,1};
    assert(p.plain(k));
    ++k.flags;assert(!p.plain(k));--k.flags;
    k.attachmentCount=5;assert(!p.plain(k));k.attachmentCount=2;
    p.add(out,v,a);p.add(out,other,b);p.add(out,k,f);
    VkImageView x{};
    VkFramebuffer y{};
    assert(!p.lend(p.views,v,&x));
    assert(!p.lend(p.frames,k,&y));
    // A full pool must never reclaim a live handle.
    p.add(out,v,c);assert(!p.retire(p.views,c));
    for(int n=0;n<24000;n++){
        assert(p.retire(p.frames,f));
        assert(p.retire(p.views,a));
        auto altered=v;altered.components.g=VK_COMPONENT_SWIZZLE_B;
        assert(!p.lend(p.views,altered,&x));
        altered=v;++altered.subresourceRange.baseMipLevel;
        assert(!p.lend(p.views,altered,&x));
        assert(p.lend(p.views,v,&x)&&x==a);
        --k.height;assert(!p.lend(p.frames,k,&y));++k.height;
        views[0]=b;assert(!p.lend(p.frames,k,&y));views[0]=a;
        assert(p.lend(p.frames,k,&y)&&y==f);
    }
    assert(out.retired.empty());
    assert(p.retire(p.frames,f));assert(p.retire(p.views,a));
    p.add(out,v,c);
    assert((out.retired==std::vector<uintptr_t>{20,11}));
    assert(!p.lend(p.frames,k,&y));
    views[0]=c;
    p.add(out,k,(VkFramebuffer)23);
    assert(p.retire(p.views,b));
    p.removeImage(out,other.image);
    assert(!p.retire(p.frames,(VkFramebuffer)23)); // still live, destroy normally
    assert(!p.lend(p.views,other,&x));
    assert(out.retired.back()==12);
    k.attachmentCount=1;p.add(out,k,(VkFramebuffer)24);
    assert(p.retire(p.frames,(VkFramebuffer)24));
    p.removePass(out,k.renderPass);
    assert(!p.lend(p.frames,k,&y));
    assert(p.retire(p.views,c));
    p.clear(out);
    assert(!p.device);
    assert((out.retired==std::vector<uintptr_t>{20,11,12,24,13}));
    puts("Renderer pool: 24000 cycles, key mismatch, active and retired dependencies, eviction OK");
}
