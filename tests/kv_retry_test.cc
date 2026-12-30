#include "../runtime/kv_retry.h"
#include <cassert>
#include <cstdio>

int main() {
    KvRetry c{};
    unsigned long t=0, op=0x400000016ul;
    for(int i=0;i<2000;++i) assert(c.pause(t+=25000000,op)==0);
    t+=550000000;
    for(int i=0;i<95;++i) assert(c.pause(t+=100000,op)==0);
    assert(c.pause(t+=100000,op)==4);
    for(int i=0;i<500;++i) {
        auto ms=c.pause(t+=100000,op);
        assert(ms>=4 && ms<=320);
        t+=ms*1000000ul;
    }
    assert(c.pause(t+=100000,op)==320);
    assert(c.pause(t+=321000000,op)==320);
    assert(c.pause(t+=321000000,op+1)==0);
    for (int i=0;i<240;++i) {
        auto ms=c.pause(t+=2000000,op+1);
        if(i==191)assert(ms==144);
        if(i==207)assert(ms==192);
        if(i==223)assert(ms==240);
        if(i==239)assert(ms==320);
        t+=ms*1000000ul;
    }
    assert(c.pause(t+=500000000,op)==0);
    for(int i=0;i<120;++i) c.pause(t+=100000,op);
    assert(c.pause(t+=100000,op+1)==0);
    for(int i=0;i<2000;++i) assert(c.pause(t+=100000,op+i)==0);
    t+=550000000;
    for(int i=0;i<120;++i) c.pause(t+=9000000,op+(i&3));
    assert(c.pause(t+=100000,op)>0);
    assert(c.pause(t+=100000,op+32)==0);
    puts("Pixel KV retry: normal traffic, sustained retry, bounded wait, reset OK");
}
