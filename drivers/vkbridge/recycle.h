// The system renderer repeatedly rebuilds the same immutable objects.
// Only lend out an object after the client has explicitly destroyed it.
// Resources are scoped to one VkDevice and to the process that created it.
// Vulkan requires the application to finish all submitted uses before
// destroying either a framebuffer or an image view.
#pragma once
#include <vulkan/vulkan.h>
#include <string.h>

template<unsigned Size=128> struct RenderPool {
    static constexpr unsigned attachments=4;
    struct View {
        VkImageView handle;
        VkImageViewCreateInfo key;
        uint64_t retired;
        bool matches(const VkImageViewCreateInfo& k)const{
            return key.image==k.image && key.flags==k.flags && key.viewType==k.viewType &&
                key.format==k.format && !memcmp(&key.components,&k.components,sizeof k.components) &&
                !memcmp(&key.subresourceRange,&k.subresourceRange,sizeof k.subresourceRange);
        }
    };
    struct Frame {
        VkFramebuffer handle;
        VkRenderPass pass;
        uint32_t n,w,h,layers;
        VkImageView views[attachments];
        uint64_t retired;
        bool matches(const VkFramebufferCreateInfo& k)const{
            return pass==k.renderPass && n==k.attachmentCount && w==k.width && h==k.height &&
                layers==k.layers && !memcmp(views,k.pAttachments,n*sizeof(VkImageView));
        }
        bool uses(VkImageView v)const{
            for(unsigned i=0;i<n;i++)if(views[i]==v)return true;
            return false;
        }
    };
    VkDevice device{};
    View views[Size]{};
    Frame frames[Size]{};
    uint64_t clock=0;

    // No imaginary attachments, private data, allocation callbacks or
    // extension structures whose identity cannot be compared in full.
    static bool plain(const VkImageViewCreateInfo& k){
        return k.sType==VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO && k.image && !k.pNext;
    }
    static bool plain(const VkFramebufferCreateInfo& k){
        return k.sType==VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO && k.renderPass && !k.flags &&
            k.pAttachments && k.attachmentCount && k.attachmentCount<=attachments && !k.pNext;
    }
    template<class E> static E* available(E (&entries)[Size]){
        E* oldest=nullptr;
        for(auto&e:entries){
            if(!e.handle)return &e;
            if(e.retired && (!oldest||e.retired<oldest->retired))oldest=&e;
        }
        return oldest;
    }
    template<class E,class K,class H> static bool lend(E (&entries)[Size],const K& k,H* result){
        for(auto&e:entries)if(e.handle&&e.retired&&e.matches(k)){
            e.retired=0;*result=e.handle;return true;
        }
        return false;
    }
    template<class E,class H> bool retire(E (&entries)[Size],H handle){
        if(handle)for(auto&e:entries)if(e.handle==handle&&!e.retired){
            e.retired=++clock;
            return true;
        }
        return false;
    }
    // Forget live dependants without destroying their Vulkan handles.
    // Those calls will go through to the device when the caller makes them.
    template<class Sink,class Predicate> void invalidateFrames(Sink& out,Predicate matches){
        for(auto& f:frames)if(f.handle&&matches(f)){
            if(f.retired)out.frame(device,f.handle);
            f.handle={};
        }
    }
    template<class Sink> void removeView(Sink& out,VkImageView v){
        if(v)invalidateFrames(out,[v](const Frame& f){return f.uses(v);});
    }
    template<class Sink> void removeImage(Sink& out,VkImage image){
        for(auto& v:views)if(v.handle&&v.key.image==image){
            removeView(out,v.handle);
            if(v.retired)out.view(device,v.handle);
            v.handle={};
        }
    }
    template<class Sink> void removePass(Sink& out,VkRenderPass pass){
        invalidateFrames(out,[pass](const Frame& f){return f.pass==pass;});
    }
    template<class Sink> void clear(Sink& out){
        invalidateFrames(out,[](const Frame&){return true;});
        for(auto& v:views)if(v.handle){
            if(v.retired)out.view(device,v.handle);
            v.handle={};
        }
        device={};clock=0;
    }
    template<class Sink> void add(Sink& out,const VkImageViewCreateInfo& k,VkImageView handle){
        auto* v=available(views);
        if(!v||!handle)return;
        if(v->handle){
            removeView(out,v->handle);
            out.view(device,v->handle);
        }
        *v={handle,k,0};
    }
    template<class Sink> void add(Sink& out,const VkFramebufferCreateInfo& k,VkFramebuffer handle){
        auto* f=available(frames);
        if(!f||!handle)return;
        if(f->handle)out.frame(device,f->handle);
        *f={handle,k.renderPass,k.attachmentCount,k.width,k.height,k.layers,{},0};
        memcpy(f->views,k.pAttachments,f->n*sizeof(VkImageView));
    }
};
