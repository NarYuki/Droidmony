// Standalone process in tests/pixel's empty guest. No HDF, init or recording.
// Calls the built AArch64 VDIs and validates bounded, foreground-only sampling.
#include "devices/common.h"
#include <sys/prctl.h>
using namespace pixel_devices;
#define CHECK(c) do{if(!(c)){printf("check failed at %d errno=%d\n",__LINE__,errno);return 2;}}while(0)

struct SensorInfo {
    Name names[4];
    int type,id,key[4];
    float range,resolution,power;
    int64_t minNs,maxNs;
    uint32_t fifo,reserved;
};
static_assert(sizeof(SensorInfo)==160);
struct MotionDriver {
    virtual ~MotionDriver()=default;
    virtual int init()=0;
    virtual int list(Vec<SensorInfo>&)=0;
    virtual int enable(int)=0;
    virtual int disable(int)=0;
    virtual int batch(int,int64_t,int64_t)=0;
};
struct TouchDriver {
    virtual ~TouchDriver()=default;
    virtual int init()=0;
    virtual int once(unsigned)=0;
    virtual int preset(const Name&)=0;
    virtual int stop(int)=0;
};

static int drive(bool motion,bool environment){
    void* handle=dlopen(motion?"libhdi_sensor_impl.z.so":"libhdi_vibrator_impl.z.so",RTLD_NOW);
    if(!handle){printf("cannot load VDI %.128s\n",dlerror());return 1;}
    auto** desc=(Base**)dlsym(handle,"hdfVdiDesc");
    CHECK(desc&&*desc&&(*desc)->version==1);
    Base* base=*desc;
    CHECK(!base->create(base));
    if(motion){
        auto* m=((Module<MotionDriver>*)base)->instance;
        CHECK(m&&!m->init());
        Vec<SensorInfo> info{};
        CHECK(!m->list(info)&&info.size()==(environment?10:5));
        int known[]={1,2,257,258,262,5,6,8,12,259};
        for(unsigned i=0;i<info.size();++i)CHECK(info.b[i].id==known[i]);
        for(auto* i=info.b;i!=info.e;i++){
            CHECK(i->id==i->type&&i->key[0]==-1&&i->minNs>=10000000&&i->maxNs>=i->minNs);
            if(environment||i->id==262)continue; // Advertise without measuring.
            CHECK(!m->batch(i->id,i->minNs,0)&&!m->enable(i->id));
        }
        usleep(200000);
        for(auto* i=info.b;i!=info.e;i++)CHECK(!m->disable(i->id));
        ::operator delete(info.b);
        puts(environment?"10 descriptors, no subscriptions OK":"5 descriptors, 4 motion subscriptions OK");
    }else{
        auto* t=((Module<TouchDriver>*)base)->instance;
        Name key{};key.assign("haptic.slide");
        CHECK(t&&!t->init()&&!t->preset(key));
        usleep(240000);
        CHECK(!t->once(40)&&t->once(1000)==UNSUPPORTED);
        usleep(200000);
        CHECK(!t->stop(0));
        puts("touch VDI: two short effects routed to mock, long effect refused");
    }
    CHECK(!base->destroy(base));
    dlclose(handle);
    return 0;
}

// Test app covers its own view and sleeps the virtual display in two windows.
// Allow half a second at transitions for the Android UI scheduler.
static int samples(){
    Offer offer{};
    int fd=connectDevice("/dev/unix/socket/mshmotion",offer);
    CHECK(fd>=0&&offer.n==5);
    int ids[]={1,2,257,258};
    for(unsigned i=0;i<4;i++)CHECK(offer.sensors[i].id==ids[i]&&sendRequest(fd,ids[i],1));
    uint64_t start=now();
    int n[4]={},stage[5]={};
    int64_t prev[4]={};
    while(now()-start<8500000000ull){
        pollfd p{fd,POLLIN,0};
        int rc=poll(&p,1,40);
        if(!rc||(rc<0&&errno==EINTR))continue;
        CHECK(rc==1);
        Sample s;
        CHECK(readAll(fd,&s,sizeof s)&&s.version==magic&&s.count==3);
        int k=0;while(k<4&&ids[k]!=s.id)k++;
        CHECK(k<4&&s.stamp>0&&__builtin_isfinite(s.xyz[0])&&
              __builtin_isfinite(s.xyz[1])&&__builtin_isfinite(s.xyz[2]));
        if(prev[k])CHECK(s.stamp-prev[k]>=10000000);
        prev[k]=s.stamp;n[k]++;
        unsigned ms=(now()-start)/1000000;
        if(ms<1200)stage[0]++;
        if(ms>2150&&ms<2800)stage[1]++;
        if(ms>3650&&ms<4700)stage[2]++;
        if(ms>5500&&ms<6200)stage[3]++;
        if(ms>7150&&ms<8300)stage[4]++;
    }
    for(auto id:ids)CHECK(sendRequest(fd,id,0));
    close(fd);
    printf("motion counts %d %d %d %d phases %d %d %d %d %d\n",n[0],n[1],n[2],n[3],
           stage[0],stage[1],stage[2],stage[3],stage[4]);
    for(int count:n)CHECK(count>30&&count<=851);
    CHECK(stage[0]>0&&stage[1]==0&&stage[2]>0&&stage[3]==0&&stage[4]>0);
    return 0;
}

int main(int argc,char** argv){
    CHECK(argc==2);
    if(!strcmp(argv[1],"--wrong-peer")){
        Offer offer{};
        CHECK(connectDevice("/dev/unix/socket/mshmotion",offer)<0);
        puts("unrelated peer rejected");return 0;
    }
    bool touch=!strcmp(argv[1],"--touch");
    CHECK(!prctl(PR_SET_NAME,touch?"vibrator_host":"sensor_host",0,0,0));
    return !strcmp(argv[1],"--samples")?samples():drive(!touch,!strcmp(argv[1],"--environment"));
}
