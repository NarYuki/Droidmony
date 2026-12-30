// Foreground motion and environmental samples. Sensor IDs follow SensorTypes.idl, v3_0.
// The interface below is the non-product V1_1 plug-in used by that service.
#include "common.h"
#include <dlfcn.h>
#include <stddef.h>
namespace pixel_devices {
struct Key { int device,type,id,location; };
struct Description {
    Name name,vendor,firmware,hardware;
    int type,id;
    Key key;
    float range,precision,power;
    int64_t minNs,maxNs;
    uint32_t fifo,reserved;
};
// This Pura service aligns DeviceSensorInfo to eight bytes in the
// event. Keep the four-byte gap deterministic, including for old clients.
struct Report {
    int id,reserved;
    Key key;
    int version;
    int64_t stamp;
    uint32_t option;
    int mode;
    Vec<uint8_t> payload;
    uint32_t length;
};
static_assert(sizeof(Description)==160&&offsetof(Description,type)==96&&
              offsetof(Description,id)==100&&offsetof(Description,key)==104&&
              offsetof(Description,range)==120&&offsetof(Description,minNs)==136&&
              offsetof(Description,maxNs)==144&&offsetof(Description,fifo)==152);
static_assert(sizeof(Report)==80&&offsetof(Report,key)==8&&offsetof(Report,version)==24&&
              offsetof(Report,stamp)==32&&offsetof(Report,option)==40&&offsetof(Report,mode)==44&&
              offsetof(Report,payload)==48&&offsetof(Report,length)==72);
// HdiBase inherits a virtual RefBase. Use the system's real reference
// counting for both the subscription and an event crossing Unregister.
struct Ref { virtual ~Ref()=default; void* counter; };
struct Callback:virtual Ref {
    virtual ~Callback()=default;
    virtual int onData(const Report&)=0;
};
struct Strong { Callback* object; };
struct Device {
    Sensor sensor{};
    int periodUs=20000;
    bool enabled=false;
};
static const char* label(int type){
    switch(type){
    case 1:return "Accelerometer";
    case 2:return "Gyroscope";
    case 5:return "Ambient light";
    case 6:return "Magnetic field";
    case 8:return "Pressure";
    case 12:return "Proximity";
    case 259:return "Rotation vector";
    case 262:return "Game rotation vector";
    case 257:return "Gravity";
    case 258:return "Linear acceleration";
    default:return nullptr;
    }
}
// See the sensor agent's Data structs. The light reading has two
// optional channels, and quaternions are returned in x, y, z, w order.
static unsigned width(int id){
    switch(id){
    case 8:case 12:return 1;
    case 259:case 262:return 4;
    default:return label(id)?3:0;
    }
}
class Motion {
    using RefOp=void(*)(Ref*,const void*);
    RefOp inc=nullptr,dec=nullptr;
    void* utils=nullptr;
    Device dev[maxSensors];
    unsigned count=0;
    pthread_mutex_t lock=PTHREAD_MUTEX_INITIALIZER;
    int fd=-1;
    pthread_t thread{};
    bool started=false;
    Callback* client=nullptr;
    Device* find(int id){
        for(unsigned i=0;i<count;i++)if(dev[i].sensor.id==id)return dev+i;
        return nullptr;
    }
    static void* reader(void* p){
        auto* self=(Motion*)p;
        Sample s;
        while(readAll(self->fd,&s,sizeof s)){
            if(s.version!=magic||s.stamp<=0)break;
            if(!s.count||s.count>4||s.count!=width(s.id))continue;
            bool valid=true;
            for(unsigned j=0;j<s.count;j++)if(!__builtin_isfinite(s.xyz[j]))valid=false;
            if(!valid)continue;
            if((s.id==5||s.id==8)&&s.xyz[0]<0)continue;
            if(s.id==12&&s.xyz[0]!=0&&s.xyz[0]!=1)continue;
            Callback* cb;
            {
                Guard g(self->lock);
                Device* d=self->find(s.id);
                if(!d||!d->enabled||!self->client)continue;
                cb=self->client;
                self->inc(cb,&cb);
            }
            auto* begin=(uint8_t*)s.xyz;
            uint32_t size=s.count*sizeof(float);
            Report report{s.id,0,{-1,s.id,0,1},1,s.stamp,
                (uint32_t)(s.accuracy>=0&&s.accuracy<=3?s.accuracy:0),1,
                {begin,begin+size,begin+size},size};
            cb->onData(report);
            self->dec(cb,&cb);
        }
        return nullptr;
    }
    int set(int id,bool active){
        Guard g(lock);
        auto* d=find(id);
        if(!d)return UNSUPPORTED;
        if(d->enabled==active)return OK;
        if(!sendRequest(fd,id,active?d->periodUs:0))return FAIL;
        d->enabled=active;
        return OK;
    }
public:
    virtual ~Motion(){
        if(fd>=0)shutdown(fd,SHUT_RDWR);
        if(started)pthread_join(thread,nullptr);
        if(fd>=0)close(fd);
        if(client)dec(client,&client);
        if(utils)dlclose(utils);
        pthread_mutex_destroy(&lock);
    }
    virtual int init(){
        Guard g(lock);
        if(started)return OK;
        if(!utils)utils=dlopen("libutils.z.so",RTLD_NOW|RTLD_LOCAL);
        if(!utils)return FAIL;
        inc=(RefOp)dlsym(utils,"_ZN4OHOS7RefBase12IncStrongRefEPKv");
        dec=(RefOp)dlsym(utils,"_ZN4OHOS7RefBase12DecStrongRefEPKv");
        if(!inc||!dec)return FAIL;
        Offer offer{};
        fd=connectDevice("/dev/unix/socket/mshmotion",offer);
        if(fd<0)return OK; // disabled by the owner
        for(unsigned i=0;i<offer.n;i++){
            auto s=offer.sensors[i];
            if(!label(s.id)||find(s.id)||s.minUs<10000||s.minUs>1000000)continue;
            auto& d=dev[count++];d.sensor=s;
            if(d.periodUs<s.minUs)d.periodUs=s.minUs;
        }
        if(pthread_create(&thread,nullptr,reader,this)){
            close(fd);fd=-1;count=0;return FAIL;
        }
        started=true;
        return OK;
    }
    virtual int list(Vec<Description>& out){
        Guard g(lock);
        out.resize(count);
        for(unsigned i=0;i<count;i++){
            auto& info=out.b[i];auto s=dev[i].sensor;
            info.name.assign(label(s.id));info.vendor.assign("Android");
            info.firmware.assign("1");info.hardware.assign("1");
            info.type=info.id=s.id;info.key={-1,s.id,0,1};
            info.range=s.range;info.precision=s.precision;info.power=s.power;
            info.minNs=(int64_t)s.minUs*1000;info.maxNs=1000000000;
            info.fifo=info.reserved=0;
        }
        return OK;
    }
    virtual int enable(int id){return set(id,true);}
    virtual int disable(int id){return set(id,false);}
    virtual int batch(int id,int64_t period,int64_t){
        Guard g(lock);
        auto* d=find(id);
        if(!d)return UNSUPPORTED;
        int us=period>=1000000000ll?1000000:period<=0?20000:int(period/1000);
        if(us<d->sensor.minUs)us=d->sensor.minUs;
        if(us!=d->periodUs&&d->enabled&&!sendRequest(fd,id,us))return FAIL;
        d->periodUs=us;
        return OK;
    }
    virtual int mode(int id,int how){Guard g(lock);return find(id)&&(how==0||how==1)?OK:UNSUPPORTED;}
    virtual int option(int,unsigned){return UNSUPPORTED;}
    virtual int subscribe(int group,const Strong& ref){
        if(group!=0)return UNSUPPORTED;
        if(!ref.object||!inc||!dec)return BAD;
        inc(ref.object,&client);
        Callback* old;
        {Guard g(lock);old=client;client=ref.object;}
        if(old)dec(old,&client);
        return OK;
    }
    virtual int unsubscribe(int group,const Strong& ref){
        if(group!=0)return UNSUPPORTED;
        Callback* old;
        {
            Guard g(lock);
            if(ref.object!=client)return BAD;
            old=client;client=nullptr;
        }
        if(old)dec(old,&client);
        return OK;
    }
    virtual int serviceRate(int id,int64_t p,int64_t r){return batch(id,p,r);}
    virtual int deviceList(int,Vec<Description>& out){return list(out);}
    virtual int directMemory(Vec<uint8_t>&){return UNSUPPORTED;}
    virtual int enableKey(Key k){return enable(k.type);}
    virtual int disableKey(Key k){return disable(k.type);}
    virtual int batchKey(Key k,int64_t p,int64_t r){return batch(k.type,p,r);}
    virtual int modeKey(Key k,int how){return mode(k.type,how);}
    virtual int optionKey(Key,int){return UNSUPPORTED;}
    virtual int watch(const void*){return UNSUPPORTED;}
    virtual int unwatch(const void*){return UNSUPPORTED;}
    virtual int serviceRateKey(Key k,int64_t p,int64_t r){return batch(k.type,p,r);}
};
using Vdi=Module<Motion>;
static Vdi motion{{1,"sensor_Service",Vdi::create,Vdi::destroy},nullptr};
}
EXPORT pixel_devices::Base* hdfVdiDesc=&pixel_devices::motion.base;
