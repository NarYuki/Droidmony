// Pixel boot movie. The two media services keep running after the movie.
// Never narrow the mask of a later service launch or a different backend.
#pragma once
namespace msh_boot_media {
using Word=unsigned long;
constexpr Word joinMs=16000, stopMs=21000, bigMask=0xf0;

// Linux getdents64: d_reclen is at byte 16 and d_name at byte 19.
// Reject incomplete records. Non-numeric entries (including "." and "..")
// do not name threads. No unaligned loads, pointers or strings escape.
template<class Fn> bool tasks(const unsigned char* buf,unsigned len,Fn visit){
  while(len){
    if(len<20)return false;
    unsigned size=buf[16]|(unsigned(buf[17])<<8);
    if(size<20||size>len)return false;
    unsigned id=0,i=19;
    for(;i<size&&buf[i];++i){
      unsigned digit=unsigned(buf[i])-'0';
      if(digit>9||id>(2147483647u-digit)/10){id=0;break;}
      id=id*10+digit;
    }
    if(i==size)return false;
    if(id)visit(id);
    buf+=size;
    len-=size;
  }
  return true;
}

// Private to the sa_main process. Set up before rt_jump, never shared
// between services. Workers copy the initial thread's affinity on clone.
struct Window {
  Word due=0, original=0, bound=0;
  unsigned passes=0;
  bool active()const{return __atomic_load_n(&due,__ATOMIC_RELAXED)!=0;}

  template<class IO> void begin(Word boot,IO& io){
    if(!boot||boot>~Word(0)-stopMs||active())return;
    Word now=io.now();
    if(now<boot||now-boot>=joinMs)return;
    Word allowed=io.mask(0), use=allowed&bigMask;
    if(!use||use==allowed||!io.canList()||!io.set(0,use))return;
    original=allowed;
    bound=use;
    __atomic_store_n(&due,boot+stopMs,__ATOMIC_RELEASE);
  }

  // Called on return from Binder, outside the shared arena lock. If an
  // idle service has no traffic, the first wakeup also runs this check.
  template<class IO> void update(IO& io){
    Word target=__atomic_load_n(&due,__ATOMIC_ACQUIRE);
    if(!target)return;
    Word now=io.now();
    if(now&&now<target)return;
    if(!__atomic_compare_exchange_n(&due,&target,0,false,__ATOMIC_ACQ_REL,__ATOMIC_ACQUIRE))return;
    bool retry=false;
    bool ok=io.each([&](unsigned tid){
      // Respect newer masks. Check membership immediately before the set.
      if(io.mask(tid)==bound&&io.own(tid)&&!io.set(tid,original))retry=true;
    });
    // One extra pass covers clones racing the first walk. Limit retries on
    // a permanent OS error; never block Binder waiting for another thread.
    ++passes;
    if(passes<2||((retry||!ok)&&passes<4))
      __atomic_store_n(&due,target,__ATOMIC_RELEASE);
  }
};
extern Window media;
void update();
}
