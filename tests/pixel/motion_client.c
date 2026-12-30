// Optional test in a running phone guest. Requires foreground motion
// sharing. Uses the public OH sensor API. Checks only types, counters,
// and monotonicity. Do not print or persist motion values.
#include <stdint.h>
#include <stdio.h>
#include <dlfcn.h>
#include <unistd.h>

enum { GRAVITY=257 };
static uint32_t reports,bad;
static int64_t last;
static int (*typeOf)(void*,int*);
static int (*timeOf)(void*,int64_t*);

static void receive(void* event){
    int type=-1;
    int64_t stamp=0;
    if(!event||typeOf(event,&type)||timeOf(event,&stamp)||type!=GRAVITY||
       stamp<=__atomic_exchange_n(&last,stamp,__ATOMIC_RELAXED))
        __atomic_fetch_add(&bad,1,__ATOMIC_RELAXED);
    else __atomic_fetch_add(&reports,1,__ATOMIC_RELAXED);
}
#define SYMBOL(name) dlsym(so,"OH_Sensor" #name)
#define FN(result,name,...) result(*name)(__VA_ARGS__)=SYMBOL(name);if(!name)return 2
int main(void){
    void* so=dlopen("/system/lib64/ndk/libohsensor.so",RTLD_NOW|RTLD_LOCAL);
    if(!so){puts("MotionTest missing ndk");return 1;}
    FN(int,_GetInfos,void**,uint32_t*);
    FN(void**,_CreateInfos,uint32_t);
    FN(int,_DestroyInfos,void**,uint32_t);
    FN(int,Info_GetType,void*,int*);
    FN(void*,_CreateSubscriptionId,void);
    FN(void*,_CreateSubscriptionAttribute,void);
    FN(void*,_CreateSubscriber,void);
    FN(int,_DestroySubscriptionId,void*);
    FN(int,_DestroySubscriptionAttribute,void*);
    FN(int,_DestroySubscriber,void*);
    FN(int,SubscriptionId_SetType,void*,int);
    FN(int,SubscriptionAttribute_SetSamplingInterval,void*,int64_t);
    FN(int,Subscriber_SetCallback,void*,void(*)(void*));
    FN(int,_Subscribe,void*,void*,void*);
    FN(int,_Unsubscribe,void*,void*);
    typeOf=SYMBOL(Event_GetType);
    timeOf=SYMBOL(Event_GetTimestamp);
    if(!typeOf||!timeOf)return 2;
    uint32_t count=0;
    int r=_GetInfos(NULL,&count);
    printf("MotionTest list=%d count=%u\n",r,count);fflush(stdout);
    if(r||count>1024||!count)return 3;
    void** infos=_CreateInfos(count);
    if(!infos)return 4;
    uint32_t capacity=count;
    r=_GetInfos(infos,&count);
    unsigned found=0;
    if(!r&&count<=capacity)for(unsigned i=0;i<count;i++){
        int type=-1;
        if(!Info_GetType(infos[i],&type)){
            if(type==1)found|=1;
            if(type==2)found|=2;
            if(type==GRAVITY)found|=4;
            if(type==258)found|=8;
        }
    }
    _DestroyInfos(infos,capacity);
    printf("MotionTest enumerated=%d mask=%u\n",r,found);fflush(stdout);
    if(!(found&4))return 5;
    void* id=_CreateSubscriptionId();
    void* attr=_CreateSubscriptionAttribute();
    void* user=_CreateSubscriber();
    if(!id||!attr||!user)return 6;
    if(SubscriptionId_SetType(id,GRAVITY)||SubscriptionAttribute_SetSamplingInterval(attr,20000000)||
       Subscriber_SetCallback(user,receive))return 7;
    r=_Subscribe(id,attr,user);
    printf("MotionTest id=%d subscribe=%d\n",GRAVITY,r);fflush(stdout);
    if(r)return 8;
    sleep(4);
    int u=_Unsubscribe(id,user);
    uint32_t n=__atomic_load_n(&reports,__ATOMIC_RELAXED);
    uint32_t errors=__atomic_load_n(&bad,__ATOMIC_RELAXED);
    printf("MotionTest received=%u invalid=%u stop=%d\n",n,errors,u);fflush(stdout);
    _DestroySubscriber(user);
    _DestroySubscriptionId(id);
    _DestroySubscriptionAttribute(attr);
    return !u&&n>=10&&!errors?0:9;
}
