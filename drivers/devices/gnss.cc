// vendorGnssAdapter.so for a deliberately enabled phone container.
// Never produces a position on its own. No NMEA, caches, assisted GNSS,
// reference data injection or background collection.
#include "common.h"
#include "gnss.h"

namespace pixel_gnss {
using namespace pixel_devices;
namespace {
struct Bridge {
    pthread_mutex_t mutex=PTHREAD_MUTEX_INITIALIZER;
    int fd=-1;
    pthread_t worker{};
    bool joined=true, online=false;
    void (*report)(Fix*)=nullptr;
    unsigned period=1000;
    uint32_t current=0, next=0;
    uint64_t newest=0;

    static void* receive(void* ctx) {
        auto& b=*static_cast<Bridge*>(ctx);
        Message msg{};
        while (readAll(b.fd,&msg,sizeof msg)) {
            if (msg.version!=fixMagic || !valid(msg.fix)) continue;
            void (*cb)(Fix*)=nullptr;
            {
                Guard g(b.mutex);
                if (!b.current || msg.subscription!=b.current || !b.report ||
                    msg.fix.elapsedNs<=b.newest) continue;
                b.newest=msg.fix.elapsedNs;
                cb=b.report;
            }
            // The HDI service synchronizes its own callbacks, including
            // disable. Never hold the socket lock across that callback.
            cb(&msg.fix);
            msg={};
        }
        Guard g(b.mutex);
        b.online=false;
        b.current=0;
        return nullptr;
    }
    void reap() {
        if (!online && !joined) {
            pthread_join(worker,nullptr);
            close(fd); fd=-1;
            joined=true;
        }
    }
    bool connect() {
        if (online) return true;
        reap();
        Offer offer{};
        fd=connectDevice("/dev/unix/socket/mshgnss",offer);
        if (fd<0) return false;
        if (offer.n!=1 || pthread_create(&worker,nullptr,receive,this)) {
            close(fd); fd=-1; return false;
        }
        joined=false;
        online=true;
        return true;
    }
    int update(unsigned ms) {
        if (!connect()) return FAIL;
        if (next>=0x7fffffff) next=0;
        auto id=++next;
        if (!sendRequest(fd,id,ms)) return FAIL;
        newest=0;
        current=id;
        return OK;
    }
    int pause() {
        if (!current) return OK;
        auto id=current;
        current=0;
        newest=0;
        // If the request cannot be delivered, force the host to drop
        // this subscription rather than continuing to sample.
        if (!sendRequest(fd,id,0)) {
            shutdown(fd,SHUT_RDWR);
            return FAIL;
        }
        return OK;
    }
    void closeSocket() {
        {
            Guard g(mutex);
            current=0;
            report=nullptr;
            if (fd>=0) shutdown(fd,SHUT_RDWR);
        }
        if (!joined) {
            pthread_join(worker,nullptr);
            joined=true;
            close(fd); fd=-1;
        }
    }
};
static Bridge link;
static int enable(Callbacks* callbacks) {
    if (!callbacks || callbacks->size!=sizeof(Callbacks) ||
        (callbacks->basicSize!=64 && callbacks->basicSize!=sizeof(Callbacks)) ||
        !callbacks->position) return BAD;
    Guard guard(link.mutex);
    if (!link.connect()) return FAIL;
    link.report=callbacks->position;
    return OK;
}
static int disable() {
    Guard guard(link.mutex);
    link.report=nullptr;
    link.period=1000;
    return link.pause();
}
static int begin(uint32_t category) {
    if (category!=1) return UNSUPPORTED;
    Guard guard(link.mutex);
    if (!link.report) return FAIL;
    return link.current?OK:link.update(link.period);
}
static int end(uint32_t category) {
    if (category!=1) return UNSUPPORTED;
    Guard guard(link.mutex);
    return link.pause();
}
static int config(Configuration* c) {
    if (!c || (c->size!=0 && c->size!=sizeof(Configuration))) return BAD;
    if (c->category!=1 || c->basicSize!=16) return UNSUPPORTED;
    unsigned ms=c->intervalMs;
    ms=ms<1000?1000:ms>3600000?3600000:ms;
    Guard guard(link.mutex);
    if (link.period!=ms && link.current && link.update(ms)!=OK) return FAIL;
    link.period=ms;
    return OK;
}
static const Interface* get() {
    static const Interface api={
        sizeof(Interface),enable,disable,begin,end,
        [](int,void*){return UNSUPPORTED;},config,[](uint16_t){},
        [](char*,int){return UNSUPPORTED;},[](){return 0;},[](){},
        [](int)->const void*{return nullptr;}
    };
    return &api;
}
__attribute__((destructor)) static void releaseBridge(){link.closeSocket();}
}
}
EXPORT pixel_gnss::Device GnssVendorInterface={sizeof(pixel_gnss::Device),pixel_gnss::get};
