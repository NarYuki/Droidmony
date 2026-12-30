// Small arm64 VDI adapters for the Pura 70 Pro+ guest. The VDI base,
// method order and wire-compatible data follow OpenHarmony's driver
// interfaces. See docs/pixel.md for references and the tested revision.
#pragma once
#include "link.h"
#include "ohos.h"
#include <pthread.h>
#include <sys/time.h>

namespace pixel_devices {
constexpr int OK=0,FAIL=-1,BAD=-3,UNSUPPORTED=-5;
constexpr uint32_t magic=0x32584450;
constexpr unsigned maxSensors=10;
struct Request { uint32_t version; int32_t id,period,option; };
struct Sample { uint32_t version; int32_t id; int64_t stamp; float xyz[4]; int32_t accuracy; uint32_t count; };
struct Sensor { int32_t id; float range,precision,power; int32_t minUs; };
struct Offer { uint32_t version, n; Sensor sensors[maxSensors]; };
static_assert(sizeof(Request)==16&&sizeof(Sample)==40&&sizeof(Offer)==208);
struct Base {
    uint32_t version;
    const char* name;
    int (*create)(Base*);
    int (*destroy)(Base*);
};
template<class T> struct Module {
    Base base;
    T* instance;
    static int create(Base* b){
        if(!b)return BAD;
        auto* m=reinterpret_cast<Module*>(b);
        if(!m->instance)m->instance=new T();
        return m->instance?OK:FAIL;
    }
    static int destroy(Base* b){
        if(!b)return BAD;
        auto* m=reinterpret_cast<Module*>(b);
        delete m->instance;
        m->instance=nullptr;
        return OK;
    }
};
static_assert(sizeof(Base)==32);
// Short form of the arm64 guest's libc++ string. Only used for names
// smaller than the inline storage, never for allocating or freeing memory.
struct alignas(8) Name {
    uint8_t bytes[24];
    void assign(const char* text){
        size_t n=strnlen(text,22);
        memset(bytes,0,sizeof bytes);bytes[0]=uint8_t(n*2);
        memcpy(bytes+1,text,n);
    }
};
struct Guard {
    pthread_mutex_t& lock;
    explicit Guard(pthread_mutex_t& m):lock(m){pthread_mutex_lock(&lock);}
    ~Guard(){pthread_mutex_unlock(&lock);}
};

static bool readAll(int fd,void* dst,size_t n){
    auto* p=static_cast<uint8_t*>(dst);
    while(n){
        ssize_t s=recv(fd,p,n,0);
        if(s<0&&errno==EINTR)continue;
        if(s<=0)return false;
        n-=s;p+=s;
    }
    return true;
}
static bool sendRequest(int fd,int id,int value){
    Request req{magic,id,value,0};
    ssize_t n;
    do n=send(fd,&req,sizeof req,MSG_NOSIGNAL);while(n<0&&errno==EINTR);
    if(n==sizeof req)return true;
    if(n>=0)shutdown(fd,SHUT_RDWR);
    return false;
}
// The runtime places both endpoints in this particular container's abstract
// namespace. The app also checks the Android UID and the peer's host name.
static int connectDevice(const char* name,Offer& offer){
    int fd=socket(AF_UNIX,SOCK_STREAM|SOCK_CLOEXEC,0);
    if(fd<0)return -1;
    sockaddr_un addr{};
    addr.sun_family=AF_UNIX;
    size_t n=strlen(name);
    if(n>=sizeof addr.sun_path){close(fd);return -1;}
    memcpy(addr.sun_path,name,n+1);
    timeval timeout{1,500000},unlimited{};
    bool ok=!setsockopt(fd,SOL_SOCKET,SO_SNDTIMEO,&timeout,sizeof timeout)&&
        !setsockopt(fd,SOL_SOCKET,SO_RCVTIMEO,&timeout,sizeof timeout)&&
        !connect(fd,(sockaddr*)&addr,offsetof(sockaddr_un,sun_path)+n+1)&&
        readAll(fd,&offer,sizeof offer)&&offer.version==magic&&offer.n<=maxSensors&&
        !setsockopt(fd,SOL_SOCKET,SO_RCVTIMEO,&unlimited,sizeof unlimited);
    if(!ok){close(fd);return -1;}
    return fd;
}
}
