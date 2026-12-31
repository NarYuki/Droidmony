// Host checks for the Pixel-only startup affinity window.
#include "../runtime/boot_media.h"
#include <array>
#include <atomic>
#include <cassert>
#include <cstdio>
#include <cstring>
#include <thread>
#include <vector>
using namespace msh_boot_media;
struct Fake {
  Word clock=11000;
  std::array<Word,6> masks{255,0,0,0,0,0};
  int walks=0, denied=0, sets=0;
  bool available=true,failList=false,spawn=false;
  Word now()const{return clock;}
  Word mask(unsigned id)const{return masks.at(id);}
  bool canList()const{return available;}
  bool set(unsigned id,Word val){
    ++sets;
    if(denied){--denied;return false;}
    masks.at(id)=val;return true;
  }
  bool own(unsigned id)const{return id!=4;}
  template<class F> bool each(F visit){
    ++walks;
    if(failList)return false;
    for(unsigned i=0;i<masks.size();i++)visit(i);
    if(spawn){masks[5]=bigMask;spawn=false;}
    return true;
  }
};
static void checkDirents(){
  std::array<unsigned char,256> buf{};
  unsigned n=0;
  auto append=[&](const char* s){
    unsigned size=(19+unsigned(strlen(s))+1+7)&~7u;
    assert(n+size<=buf.size());
    buf[n+16]=size;
    std::memcpy(buf.data()+n+19,s,strlen(s)+1);
    n+=size;
  };
  append(".");append("..");append("1");append("4294967296");append("999123");
  append("8x");append("0");append("2147483647");
  std::vector<unsigned> ids;
  assert(tasks(buf.data(),n,[&](unsigned tid){ids.push_back(tid);}));
  assert((ids==std::vector<unsigned>{1,999123,2147483647u}));
  auto drop=[](unsigned){};
  for(unsigned i=1;i<24;i++)assert(!tasks(buf.data(),i,drop));
  for(unsigned i=0;i<65536;i++){
    buf[16]=i&255;buf[17]=i>>8;
    assert(tasks(buf.data(),24,drop)==(i==24));
  }
  buf[16]=24;buf[17]=0;
  std::memset(buf.data()+19,'2',5);
  assert(!tasks(buf.data(),24,drop)); // unterminated
}
static void schedules(){
  constexpr Word start=10000;
  unsigned total=0;
  for(Word m=0;m<256;m++)for(Word age:{0ul,1ul,joinMs-1,joinMs,stopMs,stopMs+1}){
    Fake f;Window x;
    f.clock=start+age;
    f.masks[0]=m;
    x.begin(start,f);
    bool changed=(m&bigMask)&&(m&~bigMask)&&age<joinMs;
    assert(x.active()==changed&&f.masks[0]==(changed?m&bigMask:m));
    f.clock=start+stopMs-1;
    x.update(f);assert(!f.walks);
    f.clock++;
    x.update(f);x.update(f);x.update(f);
    assert(!x.active()&&f.masks[0]==m&&f.walks==(changed?2:0));
    ++total;
  }
  for(int k=0;k<5;k++){
    Fake f;Window x;
    if(k==0)f.available=false;
    if(k==1)f.denied=1;
    if(k==2)f.clock=start-1;
    x.begin(k==3?0:k==4?~Word(0):start,f);
    assert(!x.active()&&f.masks[0]==255&&!f.walks);
  }
  for(int k=0;k<4;k++){
    Fake f;Window x;x.begin(start,f);
    f.masks[1]=f.masks[4]=bigMask;f.masks[2]=0x80;f.masks[3]=0x0f;
    f.spawn=true;
    f.clock=0; // Failed clock check expires the hint.
    if(k==1)f.denied=4;
    if(k==2)f.failList=true;
    if(k==3)f.denied=100;
    for(int i=0;i<10;i++)x.update(f);
    assert(!x.active()&&f.walks<=4);
    if(k<2)assert(f.masks[0]==255&&f.masks[1]==255&&f.masks[5]==255);
    else assert(f.walks==4);
    assert(f.masks[2]==0x80&&f.masks[3]==15&&f.masks[4]==bigMask);
  }
  std::printf("media: %u timing/mask cases, bad clocks, permissions, retries, newer and foreign masks passed\n",total);
}
static void races(){
  for(int t=0;t<60;t++){
    Fake f;Window x;x.begin(10000,f);
    f.masks[1]=f.masks[2]=bigMask;f.clock+=stopMs;
    std::atomic<bool> go{false};
    std::vector<std::thread> work;
    for(int j=0;j<12;j++)work.emplace_back([&]{
      while(!go.load())std::this_thread::yield();
      for(int k=0;k<16;k++)if(x.active())x.update(f);
    });
    go.store(true);
    for(auto& worker:work)worker.join();
    x.update(f);x.update(f);
    assert(!x.active()&&f.walks==2&&f.sets==4);
    assert(f.masks[2]==255);
  }
}
int main(){
  checkDirents();schedules();races();
  puts("media: directory parsing and 60 x 12 concurrent Binder returns passed");
}
