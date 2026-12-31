// Single-panel Android Vulkan presentation. The standard build uses the upstream multi-display composer.
static SC*root,*sc[D_MAXL]; static Win*cur_win; static u64 onsc[D_MAXL]; static bool shown[D_MAXL]; static Lk sl; static int W,H,HZ=120,DPI=400; static int comp=-1; static u64 display_epoch,frames,pulse; /* pulse: when the last picture came and which it was, in one number (Rate.kt) */ static bool visible; static Lk cl;
static void tell(u32 type,u64 seq,u64 epoch=0){ cl.lock(); if(comp>=0&&(type==D_VSYNC||epoch==0||epoch==display_epoch)){ DMsg m; memset(&m,0,D_HEAD); m.type=type; m.seq=seq; put(comp,m,D_HEAD,-1,type==D_VSYNC?0x4040:0x4000); } cl.unlock(); } // a beat that finds no room is dropped, nothing may wait behind it
// What the panel shows (its layers with their buffers) can be held, to make a small picture of it: when HarmonyOS' screen is left, sent to sleep or switched off. Nothing of it runs for each picture but the copy of the list.
// Android 14 on: a picture whose white is brighter than an ordinary white
static void(*bright)(Tx*,SC*,float,float); static void(*space)(Tx*,SC*,int); static float over[D_MAXL];
static void light(Tx*t,SC*s,u32 i,float o){ if(o<1)o=1; if(o==over[i])return; static bool looked; if(!looked){ looked=true; if(void*l=dlopen("libandroid.so",2)){ bright=(decltype(bright))dlsym(l,"ASurfaceTransaction_setExtendedRangeBrightness"); space=(decltype(space))dlsym(l,"ASurfaceTransaction_setBufferDataSpace"); } LOG("brighter than white: %s",bright&&space?"possible":"not with this Android"); }
  if(!bright||!space)return; if((o>1)!=(over[i]>1)){ static int said; if(said++<20)LOG("layer %u: HDR %s",i,o>1?"on":"off"); } over[i]=o; space(t,s,o>1?0x18810000:0); bright(t,s,o,o); } // 0x18810000: sRGB that may go beyond its white
struct Held{ u32 n; int w,h; DLayer l[D_MAXL]; }; static DLayer now_l[D_MAXL]; static u32 now_n; static Held*slept; static int pace;
static Held*hold(){ sl.lock(); Held*q=nullptr; if(now_n){ q=new Held; q->w=W; q->h=H; for(u32 i=0;i<now_n;i++){ DLayer&d=now_l[i]; if(!(d.flags&1)&&!buf_get(d.ino,1))continue; q->l[q->n++]=d; } } sl.unlock(); return q; }
static void let_go(Held*q){ if(!q)return; for(u32 i=0;i<q->n;i++)if(!(q->l[i].flags&1))buf_drop(q->l[i].ino,1,false); delete q; }
static void paint(Held*q,u32*out,int w,int h){ for(u32 i=0;i<q->n;i++){ DLayer&d=q->l[i]; if(d.dst[2]<=0||d.dst[3]<=0)continue; Buf*b=d.flags&1?nullptr:buf_get(d.ino,0); AHBDesc a; void*mem=nullptr; if(!(d.flags&1)){ if(!b)continue; AHardwareBuffer_describe(b->b,&a); if((a.format!=1&&a.format!=2&&a.format!=0x2b)||AHardwareBuffer_lock(b->b,2,-1,nullptr,&mem)){ static int said; if(said++<5)LOG("picture: a layer of format %u is left out",a.format); continue; } }
  float kx=(float)q->w/(float)w,ky=(float)q->h/(float)h,dw=(float)d.dst[2],dh=(float)d.dst[3]; int turn=(int)(d.flags>>2&3); for(int y=0;y<h;y++){ float py=((float)y+.5f)*ky-(float)d.dst[1]; if(py<0||py>=(float)d.dst[3])continue; for(int x=0;x<w;x++){ float px=((float)x+.5f)*kx-(float)d.dst[0]; if(px<0||px>=(float)d.dst[2])continue; u32 c[4]={d.color&255,d.color>>8&255,d.color>>16&255,255};
      if(mem){ u32 s[4]={}; for(int j=0;j<9;j++){ float u=(px+(float)(j%3-1)*kx/3)/dw,v0=(py+(float)(j/3-1)*ky/3)/dh; unturn(turn,u,v0); int ux=d.crop[0]+(int)(u*(float)d.crop[2]),uy=d.crop[1]+(int)(v0*(float)d.crop[3]); if(ux<0)ux=0; if(uy<0)uy=0; if(ux>=(int)a.stride)ux=(int)a.stride-1; if(uy>=(int)a.h)uy=(int)a.h-1; u32 v=((u32*)mem)[(size_t)uy*a.stride+(size_t)ux]; if(a.format==0x2b){ s[0]+=v>>2&255; s[1]+=v>>12&255; s[2]+=v>>22&255; s[3]+=(v>>30)*85; } else { s[0]+=v&255; s[1]+=v>>8&255; s[2]+=v>>16&255; s[3]+=v>>24; } } for(int k=0;k<4;k++)c[k]=s[k]/9; if(d.flags&2||a.format==2)c[3]=255; }
      u32 al=(u32)(d.alpha*256),o=out[y*w+x],left=256-(c[3]*al>>8)*256/255,r=0; for(int k=0;k<3;k++){ u32 was=o>>(16-8*k)&255,v=(c[k]*(d.flags&1?c[3]*al/255:al)+was*left)>>8; r|=(v>255?255:v)<<(16-8*k); } out[y*w+x]=r|0xff000000; } } if(mem)AHardwareBuffer_unlock(b->b,nullptr); } }
struct Flight{ DTimeline*timeline; u64 seq,epoch; bool strict; int n; struct{ SC*s; u64 old; int fd; }l[D_MAXL]; };
// Count distinct Android latches. A repeated latch time means multiple
// transactions were picked up together. Keep gaps, including idle intervals.
static u64 latched;
static Lk latchLock;
static LatchWindow latchWindow;
static void measure_latch(Stats*st,u64 epoch){
  i64_ time=ASurfaceTransactionStats_getLatchTime(st);
  if(time<=0)return;
  latchLock.lock();
  if(latchWindow.add(epoch,(u64)time))
    __atomic_add_fetch(&latched,1,__ATOMIC_RELAXED);
  latchLock.unlock();
}
static void reset_latches(){
  cl.lock();
  latchLock.lock();
  latchWindow.reset(display_epoch+1);
  __atomic_store_n(&latched,0,__ATOMIC_RELAXED);
  latchLock.unlock();
  cl.unlock();
}
#if PIXEL_PRESENT_TRACE
extern "C" void pixel_present_trace(void*,u64,u64);
#endif
static void quick();
// Dedicated release worker: poll previous-buffer release fences off Android's
// SurfaceFlinger TransactionCompletedListener binder thread so slow display
// release fences (10-20 ms) never stall subsequent latch/release callbacks.
static Lk rl; static Flight* rel_q[64]; static u32 rel_h,rel_t,rel_ev; static bool rel_started;
static void finish_flight(Flight*f,bool already_signaled){
  bool released=true;
  if(!already_signaled){
    pollfd pf[D_MAXL]; int map[D_MAXL]; int cnt=0;
    for(int i=0;i<f->n;i++)if(f->l[i].fd>=0){ pf[cnt]={f->l[i].fd,1,0}; map[cnt++]=i; }
    while(cnt>0){
      int r; do r=poll(pf,(unsigned long)cnt,f->strict?1000:100); while(r<0&&*__errno()==4);
      if(r<=0){ if(f->strict)released=false; break; }
      int left=0;
      for(int j=0;j<cnt;j++){
        if(pf[j].rev){
          if(f->strict&&(!(pf[j].rev&1)||(pf[j].rev&0x38)))released=false;
          close(pf[j].fd); f->l[map[j]].fd=-1;
        }else{
          pf[left]=pf[j]; map[left++]=map[j];
        }
      }
      cnt=left;
    }
    for(int i=0;i<f->n;i++)if(f->l[i].fd>=0){ close(f->l[i].fd); f->l[i].fd=-1; }
  }
  for(int i=0;i<f->n;i++)if(f->l[i].old)buf_drop(f->l[i].old,1,false);
  if(f->timeline)released=f->timeline->release(f->timeline,f->seq,released);
  if(!released)LOG("release fence failed on frame %llu",(unsigned long long)f->seq);
  tell(released?D_DONE:D_FAILED,f->seq,f->epoch); delete f;
}
static void*release_worker(void*){
  quick();
  for(;;){
    rl.lock();
    while(rel_h==rel_t){
      u32 v=__atomic_load_n(&rel_ev,__ATOMIC_ACQUIRE);
      rl.unlock();
      syscall(98,&rel_ev,128,v,nullptr,nullptr,0);
      rl.lock();
    }
    Flight*f=rel_q[rel_t++&63];
    rl.unlock();
    finish_flight(f,false);
  }
  return nullptr;
}
static void complete(void*p,Stats*st){
  Flight*f=(Flight*)p;
  if(f->strict)measure_latch(st,f->epoch);
#if PIXEL_PRESENT_TRACE
  if(f->strict)pixel_present_trace(st,f->epoch,f->seq);
#endif
  bool need_wait=false;
  for(int i=0;i<f->n;i++){
    int fd=ASurfaceTransactionStats_getPreviousReleaseFenceFd(st,f->l[i].s);
    ASurfaceControl_release(f->l[i].s);
    if(fd>=0){
      pollfd q={fd,1,0}; int r;
      do r=poll(&q,1,0); while(r<0&&*__errno()==4);
      if(r==1&&(q.rev&1)&&!(q.rev&0x38)){ close(fd); fd=-1; }
      else need_wait=true;
    }
    f->l[i].fd=fd;
  }
  if(!need_wait){ finish_flight(f,true); return; }
  rl.lock();
  if(!rel_started){
    long tid;
    if(!pthread_create(&tid,nullptr,release_worker,nullptr)){ pthread_detach(tid); rel_started=true; }
  }
  if(rel_started && rel_h-rel_t<64){
    rel_q[rel_h++&63]=f;
    __atomic_add_fetch(&rel_ev,1,__ATOMIC_RELEASE);
    rl.unlock();
    syscall(98,&rel_ev,129,1,nullptr,nullptr,0);
    return;
  }
  rl.unlock();
  finish_flight(f,false);
}
// Every picture gets a refresh of the panel of its own. Given to Android as soon as they were finished, a fifth of the pictures of a fluent movement came in pairs for the
// same refresh: Android dropped the first of the two and the next refresh had none.
static u64 beat_at,beat_len=8333333,slot,refresh_period;
static msh_display::DisplayQueue displayQueue;
static Viewport viewport;
static void refresh_changed(i64_ ns,void*){
#if PIXEL_PRESENT_TRACE
  LOG("Pixel refresh period %lld ns",(long long)ns);
#endif
  if(ns>0)__atomic_store_n(&refresh_period,u64(ns),__ATOMIC_RELEASE);
}
static u64 next_slot(bool queued){
  timespec x; clock_gettime(1,&x);
  u64 now=(u64)x.s*1000000000+(u64)x.n;
  u64 b=__atomic_load_n(&beat_at,__ATOMIC_ACQUIRE),l=__atomic_load_n(&beat_len,__ATOMIC_RELAXED);
  u64 active=__atomic_load_n(&refresh_period,__ATOMIC_ACQUIRE);
  auto s=msh_display::schedule(now,b,l,slot,HZ,queued,active);
  if(s.wait>=1000)usleep((u32)(s.wait/1000));
  slot=s.target;
  return displayQueue.requested(s.desired);
}
static bool layer(Tx*t,u32 i,const DLayer&d,int*fence,bool policyChanged,AHB**outBuf=nullptr){
  SC*s=sc[i]; ARect dst=viewport.place({d.dst[0],d.dst[1],d.dst[0]+d.dst[2],d.dst[1]+d.dst[3]});
  if(!s||dst.l>=dst.r||dst.t>=dst.b)return false;
  Buf*b=d.flags&1?nullptr:buf_get(d.ino,1); if(!b&&!(d.flags&1)){ static int said; if(said++<10)LOG("unknown buffer %llu",(unsigned long long)d.ino); return false; }
  if(outBuf)*outBuf=b?b->b:nullptr;
  if(policyChanged||!shown[i]){
    ASurfaceTransaction_setEnableBackPressure(t,s,displayQueue.active);
    if(!shown[i])displayQueue.configure(displayQueue.active,true);
  }
  ASurfaceTransaction_setZOrder(t,s,(int)i+1); if(!shown[i]){ ASurfaceTransaction_setVisibility(t,s,1); shown[i]=true; ASurfaceTransaction_setFrameRate(t,s,(float)(pace?pace:HZ),0); }
  if(b){
    ARect src={d.crop[0],d.crop[1],d.crop[0]+d.crop[2],d.crop[1]+d.crop[3]};
    if(!onsc[i]){ ASurfaceTransaction_setCrop(t,s,{}); ASurfaceTransaction_setColor(t,s,0,0,0,0,0); }
    ASurfaceTransaction_setBuffer(t,s,b->b,fence?*fence:-1); if(fence)*fence=-1;
    ASurfaceTransaction_setGeometry(t,s,src,dst,viewport.turned(d.flags>>2&3)); ASurfaceTransaction_setBufferTransparency(t,s,d.flags&2?2:1); ASurfaceTransaction_setBufferAlpha(t,s,d.alpha); light(t,s,i,d.over); onsc[i]=d.ino;
  } else {
    // A colour has no buffer to bound it, so give it its own crop.
    ARect bounds={0,0,dst.r-dst.l,dst.b-dst.t};
    ASurfaceTransaction_setBuffer(t,s,nullptr,-1); ASurfaceTransaction_setGeometry(t,s,bounds,dst,0); ASurfaceTransaction_setCrop(t,s,bounds); ASurfaceTransaction_setBufferAlpha(t,s,1);
    ASurfaceTransaction_setColor(t,s,(d.color&255)/255.f,(d.color>>8&255)/255.f,(d.color>>16&255)/255.f,d.alpha,0); onsc[i]=0;
  }
  return true;
}
// The picture goes to Android only when the GPU has finished it: with the fence alone the panel showed pictures that were still being drawn (flicker that no recording shows).
#if PIXEL_FRAME_CHECK
extern "C" void pixel_check_buffer(void*,unsigned long long,int,int);
#endif
static void present_frame(DMsg&m,int*fds,int nf,u64 epoch,bool strict,DTimeline*timeline){
#if PIXEL_FRAME_CHECK
  AHB*inspect=nullptr;
  int inspectW=0,inspectH=0;
#endif
  for(int i=0;i<nf;i++){
    pollfd q={fds[i],1,0}; int result;
    do result=poll(&q,1,1000); while(result<0&&*__errno()==4);
    if(strict&&(result!=1||!(q.rev&1)||(q.rev&0x38))){
      for(int j=0;j<nf;j++)close(fds[j]);
      if(timeline)timeline->release(timeline,m.seq,false);
      LOG("acquire fence failed on frame %llu",(unsigned long long)m.seq);
      tell(D_FAILED,m.seq,epoch);
      return;
    }
  }
  int rate=__atomic_load_n(&pace,__ATOMIC_ACQUIRE);
  if(rate&&rate*2<=HZ){ static u64 before; timespec x; clock_gettime(1,&x); u64 at=(u64)x.s*1000000000+(u64)x.n,next=before+1000000000/(u32)rate; if(next>at&&next-at<100000000){ usleep((u32)((next-at)/1000)); at=next; } before=at; } // small, in the app's pages: HarmonyOS waits with the next picture until this one was taken
  sl.lock(); if(!visible||!root){ sl.unlock(); for(int i=0;i<nf;i++)close(fds[i]);
    bool ok=!timeline||timeline->release(timeline,m.seq,true);
    tell(ok?D_DONE:D_FAILED,m.seq,epoch); return; }
  bool policyChanged=displayQueue.configure(timeline!=nullptr,slot==0);
  Tx*t=ASurfaceTransaction_create(); Flight*f=new Flight; f->timeline=timeline; f->seq=m.seq; f->epoch=epoch; f->strict=strict; bool used[D_MAXL+1]={}; if(m.n>D_MAXL)m.n=D_MAXL; u64 fnum=__atomic_add_fetch(&frames,1,__ATOMIC_RELAXED); if(fnum==1)LOG("first picture: %u layers",m.n); { timespec x; clock_gettime(1,&x); __atomic_store_n(&pulse,((u64)x.s*1000000+(u64)x.n/1000)<<20|(fnum&0xfffff),__ATOMIC_RELAXED); } now_n=m.n; memcpy(now_l,m.l,m.n*sizeof(DLayer));
  for(u32 i=0;i<m.n;i++){ DLayer&d=m.l[i]; u64 old=onsc[i]; AHB*buf=nullptr;
    if(!layer(t,i,d,d.fence>=0&&d.fence<nf?&fds[d.fence]:nullptr,policyChanged,&buf))continue;
#if PIXEL_FRAME_CHECK
    if(m.n==1&&buf&&d.crop[0]==0&&d.crop[1]==0){
      inspect=buf; inspectW=d.crop[2]; inspectH=d.crop[3];
    }
#endif
    f->l[f->n++]={sc[i],old,-1}; used[i]=true; }
  for(int i=0;i<D_MAXL;i++)if(!used[i]&&shown[i]){ ASurfaceTransaction_setVisibility(t,sc[i],0); ASurfaceTransaction_setBuffer(t,sc[i],nullptr,-1); f->l[f->n].s=sc[i]; f->l[f->n].old=onsc[i]; f->l[f->n++].fd=-1; onsc[i]=0; shown[i]=false; }
  // A replacement Surface may be installed before Android calls complete().
  for(int i=0;i<f->n;i++)ASurfaceControl_acquire(f->l[i].s);
  if(u64 at=next_slot(timeline!=nullptr))ASurfaceTransaction_setDesiredPresentTime(t,(long)at); ASurfaceTransaction_setOnComplete(t,f,complete); ASurfaceTransaction_apply(t); ASurfaceTransaction_delete(t);
#if PIXEL_FRAME_CHECK
  // Inspect the new layer after submit. The display lock keeps this
  // buffer pinned until we are done. The GPU has finished its writes.
  pixel_check_buffer(inspect,m.seq,inspectW,inspectH);
#endif
  sl.unlock(); for(int i=0;i<nf;i++)if(fds[i]>=0)close(fds[i]);
}
// Ordered presentation worker: decouples D_SHOW reception + D_PENDING reply
// from acquire-fence waiting so heavy GPU frames (e.g. frosted glass blur)
// never stall composer_host Commit() waiting for the next D_PENDING ticket.
struct ShowJob { DMsg m; int fds[D_MAXL+1]; int nf; u64 epoch; bool strict; DTimeline* timeline; };
static Lk pql; static ShowJob* pq[8]; static u32 pq_h,pq_t,pq_ev,pq_sp; static bool pq_started,pq_busy; static DTimeline* pq_cur_tl;
static void*present_worker(void*){
  quick();
  for(;;){
    pql.lock();
    while(pq_h==pq_t){
      pq_busy=false; pq_cur_tl=nullptr;
      __atomic_add_fetch(&pq_sp,1,__ATOMIC_RELEASE);
      syscall(98,&pq_sp,129,1,nullptr,nullptr,0);
      u32 v=__atomic_load_n(&pq_ev,__ATOMIC_ACQUIRE);
      pql.unlock();
      syscall(98,&pq_ev,128,v,nullptr,nullptr,0);
      pql.lock();
    }
    ShowJob*j=pq[pq_t++&7]; pq_busy=true; pq_cur_tl=j->timeline;
    __atomic_add_fetch(&pq_sp,1,__ATOMIC_RELEASE);
    pql.unlock();
    syscall(98,&pq_sp,129,1,nullptr,nullptr,0);
    present_frame(j->m,j->fds,j->nf,j->epoch,j->strict,j->timeline);
    delete j;
  }
  return nullptr;
}
static void present_drain(DTimeline*tl){
  if(!tl)return;
  pql.lock();
  for(;;){
    bool has=pq_busy&&pq_cur_tl==tl;
    for(u32 i=pq_t;!has&&i!=pq_h;i++)if(pq[i&7]->timeline==tl)has=true;
    if(!has)break;
    u32 v=__atomic_load_n(&pq_sp,__ATOMIC_ACQUIRE);
    pql.unlock();
    syscall(98,&pq_sp,128,v,nullptr,nullptr,0);
    pql.lock();
  }
  pql.unlock();
}
static void show(DMsg&m,int*fds,int nf,u64 epoch,bool strict,DTimeline*timeline){
  if(timeline){
    // Publish an unsignalled sync_file first. The producer can prepare
    // its next frame but may only reuse the previous buffer on completion.
    int fd=timeline->enqueue(timeline,m.seq);
    if(fd<0){
      for(int j=0;j<nf;j++)close(fds[j]);
      LOG("timeline export failed at frame %llu",(unsigned long long)m.seq);
      tell(D_FAILED,m.seq,epoch);
      return;
    }
    DMsg reply; memset(&reply,0,D_HEAD); reply.type=D_PENDING; reply.seq=m.seq;
    cl.lock();
    bool sent=comp>=0&&epoch==display_epoch&&put(comp,reply,D_HEAD,fd);
    cl.unlock(); close(fd);
    if(!sent){
      timeline->release(timeline,m.seq,false);
      for(int j=0;j<nf;j++)close(fds[j]);
      tell(D_FAILED,m.seq,epoch);
      return;
    }
    ShowJob*j=new ShowJob; j->m=m; j->nf=nf; for(int i=0;i<nf;i++)j->fds[i]=fds[i]; j->epoch=epoch; j->strict=strict; j->timeline=timeline;
    pql.lock();
    if(!pq_started){
      long tid;
      if(!pthread_create(&tid,nullptr,present_worker,nullptr)){ pthread_detach(tid); pq_started=true; }
    }
    if(pq_started){
      // Bound queued frames to 3 so input latency never grows unbounded.
      while(pq_h-pq_t>=3){
        u32 v=__atomic_load_n(&pq_sp,__ATOMIC_ACQUIRE);
        pql.unlock();
        syscall(98,&pq_sp,128,v,nullptr,nullptr,0);
        pql.lock();
      }
      pq[pq_h++&7]=j;
      __atomic_add_fetch(&pq_ev,1,__ATOMIC_RELEASE);
      pql.unlock();
      syscall(98,&pq_ev,129,1,nullptr,nullptr,0);
      return;
    }
    pql.unlock();
    delete j;
  }
  present_frame(m,fds,nf,epoch,strict,timeline);
}
// A new surface shows at once what the last one showed: HarmonyOS itself draws again only when something changes.
static void again(){ Tx*t=ASurfaceTransaction_create(); ASurfaceTransaction_setCrop(t,root,viewport.place({0,0,W,H}));
  for(u32 i=0;i<now_n;i++)layer(t,i,now_l[i],nullptr,true);
  ASurfaceTransaction_apply(t); ASurfaceTransaction_delete(t); }
// Same surface, new size/rotation: move existing layers without re-binding buffers or leaking pins.
static void refit(){ Tx*t=ASurfaceTransaction_create(); ASurfaceTransaction_setCrop(t,root,viewport.place({0,0,W,H}));
  for(u32 i=0;i<now_n;i++){
    if(!shown[i]||!sc[i])continue;
    const DLayer&d=now_l[i]; ARect dst=viewport.place({d.dst[0],d.dst[1],d.dst[0]+d.dst[2],d.dst[1]+d.dst[3]});
    if(dst.l>=dst.r||dst.t>=dst.b){ ASurfaceTransaction_setVisibility(t,sc[i],0); shown[i]=false; continue; }
    if(d.flags&1){ ARect bounds={0,0,dst.r-dst.l,dst.b-dst.t}; ASurfaceTransaction_setGeometry(t,sc[i],bounds,dst,0); ASurfaceTransaction_setCrop(t,sc[i],bounds); }
    else { ARect src={d.crop[0],d.crop[1],d.crop[0]+d.crop[2],d.crop[1]+d.crop[3]}; ASurfaceTransaction_setGeometry(t,sc[i],src,dst,viewport.turned(d.flags>>2&3)); }
  }
  ASurfaceTransaction_apply(t); ASurfaceTransaction_delete(t); }
static bool unseen; // while HarmonyOS starts it is told to draw, slowly, though no surface is there: without the beat its start stands still at the first picture
static void beat(u64 t,void*c){
  AChoreographer_postFrameCallback64(c,beat,c);
  u64 delta=t-__atomic_load_n(&beat_at,__ATOMIC_RELAXED);
  if(delta>4000000&&delta<45000000)__atomic_store_n(&beat_len,delta,__ATOMIC_RELAXED);
  __atomic_store_n(&beat_at,t,__ATOMIC_RELEASE);
  static u32 turn;
  const bool vis=__atomic_load_n(&visible,__ATOMIC_ACQUIRE);
  if(!vis&&!__atomic_load_n(&unseen,__ATOMIC_ACQUIRE))return;
  u64 period=__atomic_load_n(&beat_len,__ATOMIC_RELAXED);
  u32 per=(u32)((1000000000+period/2)/period);
  u32 rate=vis?(u32)__atomic_load_n(&pace,__ATOMIC_RELAXED):30u;
  u32 every=rate&&per>rate?per/rate:1;
  if(++turn%every==0)tell(D_VSYNC,t);
}
// Hardly any work, but the picture waits for it: like Android's own display threads (nice -8)
static void quick(){ syscall(140,0,0,-8); }
static void*beats(void*){ quick(); ALooper_prepare(0); void*c=AChoreographer_getInstance();
  AChoreographer_registerRefreshRateCallback(c,refresh_changed,nullptr);
  AChoreographer_postFrameCallback64(c,beat,c); for(;;)ALooper_pollOnce(-1,nullptr,nullptr,nullptr); return nullptr; }
