// Translate short, local UI feedback only. Never ask for the Android
// vibrator permission or report support for timed audio, alarms or HD waves.
#include "common.h"

namespace pixel_devices {
struct Motor {
    bool intensity,frequency;
    uint16_t high,low;
    int16_t highHz,lowHz;
    int device,id,position,local;
};
struct Capacity { bool hd,mapping,delay; int id; bool reserved; int value; };
struct Effect { int duration; bool supported; };
struct Target { int device,id; };
static_assert(sizeof(Motor)==28&&sizeof(Capacity)==16&&sizeof(Effect)==8);

static bool named(const Name& name,const char* key){
    size_t n=strlen(key);
    const uint8_t* data=name.bytes+1;
    if(name.bytes[0]&1){
        size_t length;
        memcpy(&length,name.bytes+8,sizeof length);
        if(length!=n)return false;
        memcpy(&data,name.bytes+16,sizeof data);
    }else if(n>22||name.bytes[0]!=n*2)return false;
    return data&&!memcmp(data,key,n);
}
static int duration(const Name& name){
    if(named(name,"haptic.slide")||named(name,"haptic.drag")||
       named(name,"haptic.click")||named(name,"haptic.light"))return 12;
    if(named(name,"haptic.long_press_light")||named(name,"haptic.long_press_medium")||
       named(name,"haptic.long_press"))return 45;
    return 0;
}

class Touch {
    int fd=-1;
    int sendTap(unsigned ms){
        if(fd<0||!ms||ms>120)return UNSUPPORTED;
        return sendRequest(fd,ms<35?1:2,int(ms))?OK:FAIL;
    }
public:
    virtual ~Touch(){if(fd>=0)close(fd);}
    virtual int init(){
        if(fd>=0)return OK;
        Offer offer{};
        int server=connectDevice("/dev/unix/socket/mshtouch",offer);
        if(server>=0){
            if(offer.n==1)fd=server;
            else close(server);
        }
        return OK;
    }
    virtual int once(unsigned ms){return sendTap(ms);}
    virtual int preset(const Name& n){return sendTap(duration(n));}
    virtual int stop(int){return fd>=0&&sendRequest(fd,0,0)?OK:UNSUPPORTED;}
    virtual int list(Vec<Motor>& out){
        out.resize(fd>=0?1:0);
        if(fd>=0)out.b[0]={false,false,0,0,0,0,-1,1,0,1};
        return OK;
    }
    virtual int deviceList(Vec<Motor>& out){return list(out);}
    virtual int modulate(unsigned,uint16_t,int16_t){return UNSUPPORTED;}
    virtual int composite(const void*){return UNSUPPORTED;}
    virtual int effect(const Name& n,Effect& out){
        int ms=fd>=0?duration(n):0;
        out={ms,ms!=0};return OK;
    }
    virtual int running(bool& state){state=false;return OK;}
    virtual int pattern(const void*){return UNSUPPORTED;}
    virtual int capability(Capacity& out){out={false,false,false,1,false,0};return OK;}
    virtual int startup(int,int& ms){ms=0;return UNSUPPORTED;}
    virtual int intensity(const Name&,uint16_t){return UNSUPPORTED;}
    virtual int waves(int,void*){return UNSUPPORTED;}
    virtual int once2(const Target&,unsigned ms){return once(ms);}
    virtual int preset2(const Target&,const Name& n){return preset(n);}
    virtual int stop2(const Target&,int mode){return stop(mode);}
    virtual int modulate2(const Target&,unsigned,uint16_t,int16_t){return UNSUPPORTED;}
    virtual int composite2(const Target&,const void*){return UNSUPPORTED;}
    virtual int effect2(const Target&,const Name& n,Effect& out){return effect(n,out);}
    virtual int running2(const Target&,bool& state){return running(state);}
    virtual int pattern2(const Target&,const void*){return UNSUPPORTED;}
    virtual int capability2(const Target&,Capacity& out){return capability(out);}
    virtual int startup2(const Target&,int,int& ms){ms=0;return UNSUPPORTED;}
    virtual int intensity2(const Target&,const Name&,uint16_t){return UNSUPPORTED;}
    virtual int waves2(const Target&,void*){return UNSUPPORTED;}
    virtual int deviceList2(const Target&,Vec<Motor>& out){return list(out);}
    virtual int watch(const void*){return UNSUPPORTED;}
    virtual int unwatch(const void*){return UNSUPPORTED;}
    virtual int sessionPattern(const Target&,unsigned,const void*){return UNSUPPORTED;}
    virtual int sessionPackage(const Target&,unsigned,const void*){return UNSUPPORTED;}
    virtual int sessionStop(const Target&,unsigned){return UNSUPPORTED;}
};
using Vdi=Module<Touch>;
static Vdi touch{{1,"vibrator_service",Vdi::create,Vdi::destroy},nullptr};
}
EXPORT pixel_devices::Base* hdfVdiDesc=&pixel_devices::touch.base;
