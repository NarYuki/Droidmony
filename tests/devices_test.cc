// Exercise the actual VDI methods against a local socket, without sensors
// or a vibrating Android device. The mock callback counts retained refs.
#include <atomic>
#include <cassert>
#include <cmath>
#include <cstring>
#include "devices/common.h"

using namespace pixel_devices;
static int other=-1;
static int openPipe(const char* path,Offer& offer){
    int pair[2];
    assert(other<0&&socketpair(AF_UNIX,SOCK_STREAM,0,pair)==0);
    other=pair[1];
    offer.version=magic;
    if(!strcmp(path,"/dev/unix/socket/mshmotion")){
        offer.n=10;
        offer.sensors[0]={1,20.f,0.1f,0.2f,10000};
        offer.sensors[1]={2,30.f,0.2f,0.1f,20000};
        offer.sensors[2]=offer.sensors[1];
        offer.sensors[3]={99,0,0,0,30000};
        int ids[]={5,6,8,12,259,262};
        for(unsigned i=0;i<6;i++)offer.sensors[i+4]={ids[i],1280.f,0.1f,0.1f,10000};
    }else{
        assert(!strcmp(path,"/dev/unix/socket/mshtouch"));
        offer.n=1;
    }
    return pair[0];
}
static void expect(int id,int value){
    Request req{};
    assert(readAll(other,&req,sizeof req));
    assert(req.version==magic&&req.id==id&&req.period==value&&req.option==0);
}
static void end(){
    char byte;
    assert(!recv(other,&byte,1,MSG_DONTWAIT));
    close(other);other=-1;
}

namespace pixel_devices { struct Ref; }
static std::atomic<int> references{0}, samples{0};
static void take(Ref*,const void*){references++;}
static void drop(Ref*,const void*){assert(--references>=0);}
static void* getMethod(void*,const char* name){
    if(strstr(name,"IncStrongRef"))return reinterpret_cast<void*>(take);
    assert(strstr(name,"DecStrongRef"));return reinterpret_cast<void*>(drop);
}
#define connectDevice openPipe
#define dlopen(path,mode) ((void*)1)
#define dlclose(x) ((void)0)
#define dlsym getMethod
#define hdfVdiDesc motionDescriptor
#define Vdi MotionModule
#include "devices/motion.cc"
#undef Vdi
#undef hdfVdiDesc
#undef dlsym
#undef dlclose
#undef dlopen
#define hdfVdiDesc touchDescriptor
#include "devices/touch.cc"
#undef hdfVdiDesc
#undef connectDevice

// Read fixed offsets as the service does. Accessing the C++ fields on
// both sides alone cannot detect the same packing error in both readers.
template<class T> static T at(const Report& event,size_t offset){
    T t;
    assert(offset+sizeof t<=sizeof event);
    memcpy(&t,(const uint8_t*)&event+offset,sizeof t);
    return t;
}
struct Receiver:Callback{
    int onData(const Report& event) override{
        if(event.id!=1){
            unsigned bytes=event.id==8||event.id==12?4:event.id==259||event.id==262?16:12;
            assert(event.payload.size()==bytes&&at<unsigned>(event,72)==bytes);
            assert(at<int>(event,12)==event.id&&at<int64_t>(event,32)==123456790);
            auto* p=at<uint8_t*>(event,48);
            assert(at<uint8_t*>(event,56)==p+bytes);
            float fields[4]{};memcpy(fields,p,bytes);
            assert(fields[0]==1&&fields[1]==(bytes>=12?2:0)&&fields[2]==(bytes>=12?3:0));
            assert(fields[3]==(bytes==16?4:0));
            assert(references>=2);++samples;return OK;
        }
        assert(event.id==1&&event.key.device==-1&&event.key.type==1&&event.key.location==1);
        assert(event.payload.size()==12&&event.length==12&&event.stamp==123456789);
        assert(at<int>(event,0)==1&&at<int>(event,4)==0&&at<int>(event,8)==-1);
        assert(at<int>(event,12)==1&&at<int>(event,16)==0&&at<int>(event,20)==1);
        assert(at<int>(event,24)==1&&at<int64_t>(event,32)==123456789);
        assert(at<unsigned>(event,40)==3&&at<int>(event,44)==1);
        auto* data=at<uint8_t*>(event,48);
        assert(at<uint8_t*>(event,56)==data+12&&at<unsigned>(event,72)==12);
        float v[3];memcpy(v,data,12);
        assert(v[0]==1.f&&v[1]==-2.f&&v[2]==3.f&&event.option==3);
        assert(references>=2);++samples;return OK;
    }
};
static void motionTest(){
    auto desc=motionDescriptor;
    assert(desc->version==1&&!strcmp(desc->name,"sensor_Service"));
    assert(desc->create(desc)==OK);
    auto* m=motion.instance;
    assert(m&&m->init()==OK&&m->init()==OK);
    Vec<Description> out{};
    assert(m->list(out)==OK&&out.size()==8);
    assert(out.b[0].minNs==10000000&&out.b[1].id==2);
    assert(out.b[0].name.bytes[0]==26&&!strcmp((char*)out.b[0].name.bytes+1,"Accelerometer"));
    ::operator delete(out.b);
    Receiver a,b;
    assert(m->subscribe(1,{&a})==UNSUPPORTED&&m->subscribe(0,{nullptr})==BAD);
    assert(m->subscribe(0,{&a})==OK&&m->subscribe(0,{&b})==OK&&references==1);
    assert(m->unsubscribe(0,{&a})==BAD);
    assert(m->enable(99)==UNSUPPORTED&&m->batch(1,1,0)==OK);
    assert(m->enable(1)==OK&&m->enable(1)==OK);expect(1,10000);
    assert(m->batch(1,INT64_MAX,0)==OK);expect(1,1000000);
    assert(m->batchKey({-1,1,0,1},33000000,0)==OK);expect(1,33000);
    Sample s{magic,2,123456789,{1,-2,3},3,3};
    auto sendSample=[&](){
        auto* bytes=(uint8_t*)&s;
        assert(write(other,bytes,1)==1);
        assert(write(other,bytes+1,sizeof s-1)==sizeof s-1);
    };
    samples=0;sendSample();s.id=1;s.xyz[0]=NAN;sendSample();s.xyz[0]=1;
    for(int i=0;i<50;i++)sendSample();
    for(int i=0;i<2000&&samples!=50;i++)usleep(1000);
    assert(samples==50&&m->disable(1)==OK);expect(1,0);
    sendSample();
    int ids[]={5,6,8,12,259,262};
    for(unsigned i=0;i<6;i++){
        int id=ids[i];
        assert(m->enable(id)==OK);expect(id,20000);
        s={magic,id,123456790,{1,2,3,4},3,0};
        sendSample();
        s.count=11;sendSample();
        s.count=width(id);
        if(id==12){s.xyz[0]=0.5f;sendSample();s.xyz[0]=1;}
        if(id==8){s.xyz[0]=-1;sendSample();s.xyz[0]=1;}
        if(id==262){s.xyz[3]=NAN;sendSample();s.xyz[3]=4;}
        sendSample();
        for(int k=0;k<2000&&samples!=51+int(i);k++)usleep(1000);
        assert(samples==51+int(i)&&m->disable(id)==OK);expect(id,0);
    }
    assert(m->unsubscribe(0,{&b})==OK);
    assert(m->enable(2)==OK);expect(2,20000);
    assert(m->disable(2)==OK);expect(2,0);
    assert(m->subscribe(0,{&a})==OK);
    assert(desc->destroy(desc)==OK&&!motion.instance&&references==0&&samples==56);
    end();
}
static void hapticTest(){
    auto desc=touchDescriptor;
    assert(desc->version==1&&!strcmp(desc->name,"vibrator_service"));
    assert(desc->create(desc)==OK);
    auto* t=touch.instance;
    assert(t&&t->once(10)==UNSUPPORTED&&t->init()==OK&&t->init()==OK);
    Vec<Motor> out{};
    assert(t->list(out)==OK&&out.size()==1&&out.b[0].local==1&&!out.b[0].frequency);
    ::operator delete(out.b);
    Name n{};Effect e{};
    n.assign("haptic.clock.timer");
    assert(t->effect(n,e)==OK&&!e.supported&&t->preset(n)==UNSUPPORTED);
    n.assign("haptic.slide");
    assert(t->effect(n,e)==OK&&e.supported&&e.duration==12&&t->preset(n)==OK);expect(1,12);
    const char* longName="haptic.long_press_medium";
    size_t len=strlen(longName);
    n.bytes[0]=1;memcpy(n.bytes+8,&len,8);memcpy(n.bytes+16,&longName,8);
    assert(t->preset2({-1,1},n)==OK);expect(2,45);
    assert(t->once(0)==UNSUPPORTED&&t->once(121)==UNSUPPORTED);
    assert(t->once(20)==OK);expect(1,20);
    assert(t->once(35)==OK);expect(2,35);
    assert(t->stop(0)==OK);expect(0,0);
    assert(desc->destroy(desc)==OK&&!touch.instance);end();
}
int main(){
    for(int i=0;i<100;i++){motionTest();hapticTest();}
    puts("Pixel devices OK: 100 subscription and shutdown cycles, 5600 synthetic reports, 500 mock haptic commands");
}
