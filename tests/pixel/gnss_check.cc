// Isolated HDI integration using a local, unmodified service library
// and the test app's synthetic satellite source. No location permission.
#include "devices/common.h"
#include "devices/gnss.h"
#include <sys/prctl.h>
using namespace pixel_gnss;
#define CHECK(c) do { if (!(c)) {printf("gnss-check line %d errno=%d\n",__LINE__,errno);return 2;} } while (0)
static unsigned received,errors;
static uint64_t last;
static void position(Fix* v) {
    if (!v || !valid(*v) || v->fields!=4095 || v->latitude!=0.25 || v->longitude!=-0.5 ||
        v->altitude!=17 || v->accuracy!=5 || v->speed!=0.75f || v->bearing!=270 ||
        v->vertical!=6 || v->speedAccuracy!=0.125f || v->bearingAccuracy!=5 ||
        v->uncertainty!=11 || v->elapsedNs<=last) {
        __atomic_add_fetch(&errors,1,__ATOMIC_RELAXED);
        return;
    }
    last=v->elapsedNs;
    __atomic_add_fetch(&received,1,__ATOMIC_RELEASE);
}
static unsigned count(){return __atomic_load_n(&received,__ATOMIC_ACQUIRE);}
int main(){
    setvbuf(stdout,nullptr,_IONBF,0);
    pixel_devices::Offer offer{};
    CHECK(pixel_devices::connectDevice("/dev/unix/socket/mshgnss",offer)<0);
    CHECK(!prctl(PR_SET_NAME,"location_host",0,0,0));
    void* h=dlopen("libgnss_interface_service_2.0.z.so",RTLD_NOW);
    if(!h){printf("HDI library %.180s\n",dlerror());return 1;}
    using Instance=void*(*)();
    using Vendor=const Interface*(*)(const void*);
    auto instance=(Instance)dlsym(h,"_ZN4OHOS3HDI8Location23LocationVendorInterface11GetInstanceEv");
    auto vendor=(Vendor)dlsym(h,"_ZNK4OHOS3HDI8Location23LocationVendorInterface22GetGnssVendorInterfaceEv");
    CHECK(instance&&vendor);
    const void* service=instance();
    CHECK(service);
    const Interface* api=vendor(service);
    CHECK(api&&api->size==sizeof(*api));
    void* mine=dlopen("vendorGnssAdapter.so",RTLD_NOW);
    CHECK(mine);
    auto* dev=(Device*)dlsym(mine,"GnssVendorInterface");
    CHECK(dev&&dev->size==sizeof(Device)&&dev->get()==api);
    Callbacks callbacks{};
    callbacks.size=sizeof(callbacks);callbacks.basicSize=64;callbacks.position=position;
    Configuration cfg{sizeof(Configuration),1,0,16,1000,0};
    CHECK(!api->enable(&callbacks)&&!api->configure(&cfg)&&!api->start(1));
    // The source fires once per new registration. The test covers the
    // activity, resumes, blanks the guest, then restores it.
    for(int i=0;i<180&&count()<3;i++)usleep(50000);
    CHECK(count()==3);
    CHECK(!api->stop(1));
    cfg.intervalMs=2400;
    CHECK(!api->configure(&cfg)&&!api->start(1));
    for(int i=0;i<35&&count()<4;i++)usleep(50000);
    CHECK(count()==4);
    CHECK(!api->disable());
    usleep(450000);
    CHECK(count()==4&&!__atomic_load_n(&errors,__ATOMIC_ACQUIRE));
    puts("GNSS: service loader, 4 synthetic fixes, visibility, stop and resume OK");
    return 0;
}
