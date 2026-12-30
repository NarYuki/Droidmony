// Offline peer. Deliberately has no access to a location provider.
#include <atomic>
#include <cassert>
#include <cstdio>
#include <limits>
#include "devices/common.h"
#include "devices/gnss.h"

using namespace pixel_devices;
using namespace pixel_gnss;
static int peer=-1;
static int openTest(const char* path,Offer& offer){
    assert(!strcmp(path,"/dev/unix/socket/mshgnss"));
    assert(peer<0);
    int fds[2];
    assert(!socketpair(AF_UNIX,SOCK_STREAM,0,fds));
    peer=fds[1];
    offer={magic,1,{}};
    return fds[0];
}
#define connectDevice openTest
#include "devices/gnss.cc"
#undef connectDevice

static std::atomic<unsigned> received{};
static void onFix(Fix* t){
    assert(valid(*t));
    assert(t->fields==(Coordinates|Accuracy|Elapsed|Utc));
    assert(t->latitude==0.25 && t->longitude==-0.5 && t->accuracy==5);
    received.fetch_add(1);
}
static Request request(int period){
    Request r{};
    assert(readAll(peer,&r,sizeof r));
    assert(r.version==magic && r.id>0 && r.period==period && !r.option);
    return r;
}
static void sendEvent(Message msg){
    // Splitting fields ensures that partial reads are assembled correctly.
    assert(send(peer,&msg,13,MSG_NOSIGNAL)==13);
    assert(send(peer,(char*)&msg+13,sizeof(msg)-13,MSG_NOSIGNAL)==sizeof(msg)-13);
}
static void waitFor(unsigned n){
    for(int i=0;i<1000 && received.load()<n;++i)usleep(1000);
    assert(received.load()==n);
}
int main(){
    static_assert(sizeof(Device)==16);
    auto api=GnssVendorInterface.get();
    assert(api && api->size==96 && !api->module(2));
    assert(api->start(1)==FAIL && api->start(2)==UNSUPPORTED);
    Callbacks cb{};
    cb.position=onFix;
    assert(api->enable(nullptr)==BAD && api->enable(&cb)==BAD);
    cb.size=cb.basicSize=sizeof(cb);
    assert(!api->enable(&cb));
    auto bad=cb;bad.basicSize=0;assert(api->enable(&bad)==BAD);
    Configuration cfg{sizeof(cfg),1,0,16,50,1};
    assert(!api->configure(&cfg));
    assert(!api->start(1) && !api->start(1));
    auto first=request(1000);
    Fix good{};
    good.size=sizeof(good);
    good.fields=Coordinates|Accuracy|Elapsed|Utc;
    good.latitude=.25;good.longitude=-.5;good.accuracy=5;good.elapsedNs=1;
    good.utcMs=1700000000000ll;
    Message msg{fixMagic,uint32_t(first.id),good};
    auto invalid=msg;
    invalid.fix.latitude=91;
    sendEvent(invalid);
    invalid=msg;invalid.fix.longitude=std::numeric_limits<double>::quiet_NaN();
    sendEvent(invalid);
    invalid=msg;invalid.fix.accuracy=-1;
    sendEvent(invalid);
    invalid=msg;invalid.fix.fields&=~Elapsed;
    sendEvent(invalid);
    invalid=msg;invalid.fix.size=0;
    sendEvent(invalid);
    invalid=msg;invalid.version++;
    sendEvent(invalid);
    sendEvent(msg);waitFor(1);
    sendEvent(msg); // same monotonic time
    cfg.intervalMs=2000;
    assert(!api->configure(&cfg));
    auto current=request(2000);
    assert(current.id!=first.id);
    ++msg.fix.elapsedNs;
    sendEvent(msg); // obsolete subscription
    msg.subscription=current.id;
    sendEvent(msg);waitFor(2);
    assert(!api->stop(1));
    assert(request(0).id==current.id);
    ++msg.fix.elapsedNs;
    sendEvent(msg);
    for(int n=0;n<100;++n){
        assert(!api->start(1));
        auto r=request(2000);
        msg.subscription=r.id;
        sendEvent(msg);
        waitFor(n+3);
        assert(!api->stop(1));
        assert(request(0).id==r.id);
        sendEvent(msg);
    }
    assert(!api->disable());
    assert(api->start(1)==FAIL);
    assert(!api->enable(&cb) && !api->start(1));
    auto last=request(1000);
    assert(!api->disable());
    assert(request(0).id==last.id);
    close(peer);peer=-1;
    pixel_gnss::releaseBridge();
    assert(received.load()==102);
    cb.basicSize=64;
    assert(!api->enable(&cb) && !api->start(1));
    msg.subscription=request(1000).id;
    sendEvent(msg);waitFor(103);
    assert(!api->disable());request(0);
    pixel_gnss::releaseBridge();
    char c;
    assert(recv(peer,&c,1,MSG_DONTWAIT)==0);
    close(peer);
    puts("Pixel GNSS: synthetic fixes, 100 restarts, stale samples, validation and disconnect OK");
}
