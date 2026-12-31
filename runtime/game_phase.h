// Only the app manager's parameterless foreground/background callbacks are
// scheduling hints. Unknown firmware or no positive foreground = unrestricted.
#pragma once
#include "../protocol/game_pacing.h"

namespace msh_game {
struct AppPhase {
  unsigned sender,word;
  unsigned long endpoint;

  // OpenHarmony AppScheduler, TF_ASYNC. MessageParcel has two 32-bit header
  // words, a UTF-16 length, the token and its NUL, then 4-byte alignment.
  static constexpr char name[]="ohos.appexecfwk.AppScheduler";
  static constexpr unsigned parcelSize=(12+sizeof(name)*2+3)&~3u;
  static_assert(sizeof(name)<=256);
  static bool lifecycle(unsigned code,unsigned flags,unsigned uid,
                        unsigned long size,unsigned long objects,const unsigned char *p){
    constexpr unsigned appManager=5523; // observed system UID on this image
    if(code>1 || !(flags&1) || uid!=appManager || size!=parcelSize || objects || !p)return false;
    if(p[8]!=sizeof(name)-1 || p[9] || p[10] || p[11])return false;
    for(unsigned i=0;i<sizeof(name);++i)
      if(p[12+2*i]!=name[i] || p[13+2*i])return false;
    return true;
  }

  unsigned current() const {return __atomic_load_n(&word,__ATOMIC_ACQUIRE);}

  // Writers are serialized by the Binder arena lock. Return true when the
  // caller must wake existing waiters after dropping that lock.
  bool transition(unsigned pid,unsigned long target,bool background) {
    unsigned previous=current();
    bool valid=pid && target;
    if(!background){
      sender=valid?pid:0;
      endpoint=valid?target:0;
    }else if(!valid || sender!=pid || endpoint!=target){
      sender=0;endpoint=0;
      background=false;
    }
    if((previous&1)==unsigned(background))return false;
    __atomic_store_n(&word,(previous+1)&0x7fffffffu,__ATOMIC_RELEASE);
    return !background;
  }

  template<class Wait> unsigned wait(unsigned long expected,unsigned long ns,Wait block){
    unsigned phase=current();
    if((phase&1) && phase==expected && ns && ns<=interval){
      // Futex compares the word again in the kernel. A late foreground can
      // neither miss the wake nor delay a subsequent background generation.
      block(&word,phase,ns);
      phase=current();
    }
    return phase;
  }
};
}
