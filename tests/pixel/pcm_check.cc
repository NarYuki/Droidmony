// Exercise the production playback VDI on a silent, in-memory test source.
// No volume adjustments, no audio files and no capture path.
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <dlfcn.h>
#include <unistd.h>
#include "audio/audio_vdi/audio_types_vdi.h"
#include "audio/audio_vdi/iaudio_manager_vdi.h"
#include "audio/audio_vdi/iaudio_adapter_vdi.h"
#include "audio/audio_vdi/iaudio_render_vdi.h"

static int playback(IAudioAdapterVdi* adapter, AudioFormatVdi format,
        uint32_t hz, uint32_t channels, uint32_t bytes){
    AudioSampleAttributesVdi cfg{};
    cfg.type=AUDIO_VDI_IN_MEDIA;
    cfg.sampleRate=hz;
    cfg.channelCount=channels;
    cfg.format=format;
    AudioDeviceDescriptorVdi out{};
    out.pins=PIN_VDI_OUT_SPEAKER;
    IAudioRenderVdi* player=nullptr;
    if(adapter->CreateRender(adapter,&out,&cfg,&player)||!player)return 1;
    static const int8_t silence[8192]{};
    uint64_t chunk=0,block=0;
    if(player->GetFrameSize(player,&chunk)||player->GetFrameCount(player,&block)||
        chunk!=block*channels*bytes||chunk>sizeof(silence)||block!=hz/50)return 2;
    if(player->Start(player))return 3;
    uint64_t submitted=0,position=0;
    for(unsigned i=0;i<24;i++){
        if(i==10){
            if(player->DrainBuffer(player,nullptr)||player->Pause(player)||
               player->Resume(player))return 4;
        }
        uint64_t got=0;
        if(player->RenderFrame(player,silence,(uint32_t)chunk,&got)||got!=chunk)return 5;
        submitted+=got/(channels*bytes);
    }
    if(player->DrainBuffer(player,nullptr))return 6;
    AudioTimeStampVdi ts{};
    if(player->GetRenderPosition(player,&position,&ts)||position>submitted||
        position<submitted/2||ts.tvSec<=0)return 7;
    if(player->Flush(player)||player->Stop(player)||adapter->DestroyRender(adapter,player))return 8;
    printf("PCM %u Hz x %u, %u bytes: %llu silent frames, position %llu, resume and drain OK\n",
        hz,channels,bytes,(unsigned long long)submitted,(unsigned long long)position);
    return 0;
}

int main(){
    setvbuf(stdout,nullptr,_IONBF,0);
    void* lib=dlopen("/vendor/lib64/libaudio_primary_impl.z.so",RTLD_NOW|RTLD_LOCAL);
    if(!lib){puts(dlerror());return 10;}
    auto create=(IAudioManagerVdi*(*)())dlsym(lib,"AudioManagerCreateIfInstance");
    if(!create)return 11;
    auto* manager=create();
    AudioAdapterDescriptorVdi cfg{};
    uint32_t count=1;
    if(!manager||manager->GetAllAdapters(manager,&cfg,&count)||count!=1)return 12;
    IAudioAdapterVdi* adapter=nullptr;
    if(manager->LoadAdapter(manager,&cfg,&adapter)||!adapter)return 13;
    int e=playback(adapter,AUDIO_VDI_FORMAT_TYPE_PCM_16_BIT,48000,2,2);
    if(!e)e=playback(adapter,AUDIO_VDI_FORMAT_TYPE_PCM_16_BIT,44100,1,2);
    if(!e)e=playback(adapter,AUDIO_VDI_FORMAT_TYPE_PCM_FLOAT,48000,2,4);
    return e;
}
