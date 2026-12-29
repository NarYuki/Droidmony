// Swap that belongs to the container: a file of its own instead of what Android's kernel has (none, or too little; only root may add any). Nothing beyond Linux' ordinary calls is needed.
// The helper (ram.cc) stops a process that has nothing to do, as a debugger does, and lets one of its threads run ram_swap_work() below, on a stack of its own. That writes the process' private memory into a file without a name and maps
// the file over the memory, at the same place and private: what is read comes back from the file, what is written stays the process' own, a forked child has its own view as ever. The kernel may drop what the file has.
// When nobody maps the file any more its space is free again, also after a crash.
#include "arena.h"
extern "C" { void rt_swap_enter(); u64 ram_swap_work(); }
u64 pgsz=4096; alignas(16) u8 sw_stack[32768];
struct Range{ u64 lo,hi; }; static Range own[256]; static int owns; static bool lost;                                     // where a file lies now or has lain
static bool mine(u64 lo,u64 hi){ if(lost)return true; int n=__atomic_load_n(&owns,__ATOMIC_ACQUIRE); for(int i=0;i<n;i++)if(lo<own[i].hi&&hi>own[i].lo)return true; return false; }
static void note(u64 lo,u64 hi){ for(int i=0;i<owns;i++)if(own[i].lo<=lo&&own[i].hi>=hi)return; for(int i=0;i<owns;i++)if(lo<=own[i].lo&&hi>=own[i].hi){ own[i]={lo,hi}; return; } int i=__atomic_fetch_add(&owns,1,__ATOMIC_ACQ_REL); if(i>=256){ __atomic_store_n(&owns,256,__ATOMIC_RELEASE); lost=true; } else own[i]={lo,hi}; }
static u64 hex(const char*&s){ u64 v=0; for(;;s++){ int d=*s>='0'&&*s<='9'?*s-'0':*s>='a'&&*s<='f'?*s-'a'+10:-1; if(d<0)return v; v=v*16+d; } }
static u64 dec(const char*s){ while(*s&&(*s<'0'||*s>'9'))s++; u64 v=0; while(*s>='0'&&*s<='9')v=v*10+*s++-'0'; return v; }
static bool has(const char*s,const char*w){ for(;*s;s++)if(pre(s,w))return true; return false; }
template<class F> static void lines(const char*path,char*b,int cap,F f){ i64 d=sc(N_openat,-100,(u64)path,02000000),n=0,r; if(d<0)return; while((r=sc(N_read,d,(u64)(b+n),cap-1-n))>0){ n+=r; b[n]=0; char*l=b; for(;;){ char*e=l; while(e<b+n&&*e!='\n')e++; if(e==b+n)break; *e=0; f((const char*)l); l=e+1; } n=b+n-l; for(i64 i=0;i<n;i++){ b[i]=l[i]; asm volatile(""); } if(n>=cap-1)n=0; } sc(N_close,d); }
static i64 file(){ char p[300]; memcpy(p,root,rootlen); memcpy(p+rootlen,"/../run/swap",13); i64 f=sc(N_openat,-100,(u64)p,020040002|02000000,0600); if(f>=0)return f; // O_TMPFILE; where the file system has none: made and removed
  char*w=p+rootlen+12; *w++='/'; u32 v=(u32)sc(N_getpid); do *w++='0'+v%10; while(v/=10); *w=0; f=sc(N_openat,-100,(u64)p,0102|0200|02000000,0600); sc(N_unlinkat,-100,(u64)p,0); return f; }
struct Area{ u64 lo,hi; bool ours; }; static Area area[256]; static char text[16384]; static u64 bits[512];
static bool blank(u64 a){ for(u64*p=(u64*)a,*e=(u64*)(a+pgsz);p<e;p+=8)if(p[0]|p[1]|p[2]|p[3]|p[4]|p[5]|p[6]|p[7])return false; return true; }
static u64 move(const Area&r){ if(owns>=250)return 0; i64 f=file(); if(f<0)return 0; u64 len=r.hi-r.lo,done=0; bool ok=!sc(N_ftruncate,f,len+(4ul<<30)); // longer than needed: a program may let its memory grow in place (mremap)
  i64 pm=ok&&!r.ours?sc(N_openat,-100,(u64)"/proc/self/pagemap",02000000):-1; if(!r.ours&&pm<0)ok=false;
  for(u64 a=r.lo;ok&&a<r.hi;){ u64 n=(r.hi-a)/pgsz; if(n>512)n=512; if(!r.ours&&sc(N_pread,pm,(u64)bits,n*8,a/pgsz*8)!=(i64)(n*8)){ ok=false; break; }
    auto full=[&](u64 i){ return (r.ours||bits[i]>>62)&&!blank(a+i*pgsz); }; for(u64 i=0;ok&&i<n;){ if(!full(i)){ i++; continue; } u64 k=i+1; while(k<n&&full(k))k++; for(u64 o=i*pgsz;o<k*pgsz;){ i64 w=sc(68,f,a+o,k*pgsz-o,a+o-r.lo); if(w<=0){ ok=false; break; } o+=w; } done+=(k-i)*pgsz; i=k; } a+=n*pgsz; }
  if(pm>=0)sc(N_close,pm); if(ok){ note(r.lo,r.hi); i64 m=sc(N_mmap,r.lo,len,3,0x12,f,0); ok=m==(i64)r.lo; if(ok)sc(84,f,0,0,2); } sc(N_close,f); return ok?done:0; }
// all other threads of the process stand still
u64 ram_swap_work(){ int n=0; u64 lo=0,hi=0,anon=0,priv=0,out=0; bool may=false,ours=false; lines("/proc/self/smaps",text,sizeof text,[&](const char*l){
    if((*l>='0'&&*l<='9')||(*l>='a'&&*l<='f')){ lo=hex(l); l++; hi=hex(l); l++; anon=priv=out=0; bool rw=l[0]=='r'&&l[1]=='w'&&l[2]=='-'&&l[3]=='p'; const char*q=l; for(int k=0;k<4&&*q;q++)if(*q==' ')k++; while(*q==' ')q++; ours=has(q,"/run/swap/"); may=rw&&hi-lo>=131072&&(!*q||pre(q,"[anon")||ours)&&(lo<RT_BASE||lo>=RT_END); return; }
    if(!may)return; if(pre(l,"Anonymous:"))anon=dec(l); else if(pre(l,"Private_Dirty:"))priv=dec(l); else if(pre(l,"Swap:"))out=dec(l); else if(pre(l,"VmFlags:")){ u64 kb=priv+out; bool ok=kb>=128&&priv*2>=anon&&n<256&&(!ours||(kb*2048>=hi-lo&&hi-lo<=1ul<<30)); static const char*const no[]={" wf"," dc"," lo"," io"," pf"," ht"," mt"," gd"," sh"," um"," uw"}; for(const char*w:no)if(has(l,w))ok=false; if(ok)area[n++]={lo,hi,ours}; may=false; } });
  u64 all=0; for(int i=0;i<n;i++)all+=move(area[i]); return all; }

// "this memory is not needed any more" makes it zero; with a file under it the old content would come back. So the file goes
i64 swap_advice(u64 a,u64 n,u64 what){ if((what!=4&&what!=8)||!__atomic_load_n(&owns,__ATOMIC_ACQUIRE)||(a&(pgsz-1))||!n)return sc(233,a,n,what); u64 e=(a+n+pgsz-1)&~(pgsz-1); if(e<a||!mine(a,e))return sc(233,a,n,what);
  i64 b=sc(N_mmap,0,16384,3,0x22,-1,0); if(b<0&&b>-4096)return -EAGAIN; i64 r=0; Range todo[32]; int prot[32],k; do { k=0; lines("/proc/self/maps",(char*)b,16384,[&](const char*l){ u64 lo=hex(l); l++; u64 hi=hex(l); l++; if(lo<a)lo=a; if(hi>e)hi=e; if(lo>=hi||k==32||!has(l,"/run/swap/"))return; todo[k]={lo,hi}; prot[k++]=(l[0]=='r'?1:0)|(l[1]=='w'?2:0)|(l[2]=='x'?4:0); });
    for(int i=0;i<k&&!r;i++){ i64 m=sc(N_mmap,todo[i].lo,todo[i].hi-todo[i].lo,prot[i],0x4032,-1,0); if(m<0&&m>-4096)r=m; } } while(k==32&&!r); sc(N_munmap,b,16384); return r?r:sc(233,a,n,what); }
// Behind a place in the file lies that of its neighbour, and what was one place may have become several: before it grows or moves it becomes ordinary memory again
i64 swap_remap(u64*x){ u64 a=x[0],n=(x[1]+pgsz-1)&~(pgsz-1); if(n&&!(a&(pgsz-1))&&__atomic_load_n(&owns,__ATOMIC_ACQUIRE)&&mine(a,a+n)){ i64 t=sc(N_mmap,0,n,3,0x4022,-1,0); if(t<0&&t>-4096)return -ENOMEM; for(u64 o=0;o<n;o+=pgsz)if(!blank(a+o))memcpy((void*)(t+o),(const void*)(a+o),pgsz); i64 r=sc(216,t,n,n,3,a); if(r<0&&r>-4096){ sc(N_munmap,t,n); return -ENOMEM; } }
  return sc(216,x[0],x[1],x[2],x[3],x[4]); }

// ---- the helper's side ----
struct Regs{ u64 x[31],sp,pc,ps; }; struct Th{ u32 tid; bool in; int sig; i64 nr; u64 a[6],pc; }; static Th th[512];
static i64 trace_(int op,u32 t,u64 a=0,u64 d=0){ return sc(117,op,t,a,d); }
static bool regs(u32 t,Regs&r,bool set){ u64 v[2]={(u64)&r,sizeof r}; return !trace_(set?0x4205:0x4204,t,1,(u64)v); }
static int stopped(u32 t,int ms){ for(int i=0;i<=ms;i++){ int st=0; i64 r=sc(260,t,(u64)&st,0x40000001,0); if(r==(i64)t)return (st&0xff)==0x7f?st:-1; if(r<0)return -1; u64 ts[2]={0,1000000}; sc(101,(u64)ts); } return 0; }
static char*put(char*b,const char*s){ while(*s)*b++=*s++; *b=0; return b; } static char*put(char*b,u32 v){ char n[12]; int k=0; do n[k++]='0'+v%10; while(v/=10); while(k)*b++=n[--k]; *b=0; return b; }
// a process is written out. Bytes; -1: it could not be stopped
i64 swap_out(u32 pid){ int n=0; bool bad=false; char dir[40]; put(put(put(dir,"/proc/"),pid),"/task");
  for(int round=0;round<6&&!bad;round++){ int was=n; i64 d=sc(N_openat,-100,(u64)dir,02000000|040000); if(d<0)break; alignas(8) char b[2048]; i64 k; while((k=sc(61,d,(u64)b,sizeof b))>0)for(i64 i=0;i<k;){ char*e=b+i; i+=*(u16*)(e+16); if(e[19]<'0'||e[19]>'9')continue; u32 t=(u32)dec(e+19); bool old=false; for(int j=0;j<n;j++)old|=th[j].tid==t; if(old)continue; if(n==512){ bad=true; break; }
      Th&h=th[n]; h={t,false,0,-1,{},0}; char p[80],s[256]; put(put(put(put(p,dir),"/"),t),"/syscall"); i64 f=sc(N_openat,-100,(u64)p,02000000); if(f>=0){ i64 r=sc(N_read,f,(u64)s,255); sc(N_close,f); if(r>0&&s[0]>='0'&&s[0]<='9'){ s[r]=0; h.nr=(i64)dec(s); const char*q=s; auto next=[&]{ while(*q&&*q!=' ')q++; while(*q==' ')q++; if(q[0]=='0'&&q[1]=='x')q+=2; return hex(q); }; for(u64&v:h.a)v=next(); next(); h.pc=next(); } }
      i64 r=trace_(0x4206,t); if(r==-3)continue; if(r){ bad=true; break; } n++; trace_(0x4207,t); }
    sc(N_close,d); for(int j=was;j<n;j++){ int st=stopped(th[j].tid,300); if(st>0){ th[j].in=true; if(!(st>>16))th[j].sig=st>>8&0xff; } else if(!st)bad=true; else th[j].tid=0; } if(n==was)break; if(round==5)bad=true; }
  // a call that says "interrupted" though nobody in the program has done that is made again; most the kernel itself takes up again
  int w=-1; for(int j=0;j<n;j++){ Th&h=th[j]; if(!h.tid||!h.in)continue; Regs r; if(!regs(h.tid,r,false)){ bad=true; continue; } if((i64)r.x[0]==-EINTR&&h.nr==(i64)r.x[8]&&h.pc==r.pc&&h.nr!=57&&h.nr!=203){ bool same=true; for(int k=1;k<4;k++)same&=r.x[k]==h.a[k]; if(same){ r.x[0]=h.a[0]; r.pc-=4; regs(h.tid,r,true); } } if(w<0&&!h.sig)w=j; }
  i64 got=-1; if(!bad&&w>=0){ u32 t=th[w].tid; Regs was,r; if(regs(t,was,false)){ r=was; r.sp=(u64)sw_stack+sizeof sw_stack; r.pc=(u64)rt_swap_enter; r.x[29]=r.x[30]=0; r.ps&=~0xc00ul; if(regs(t,r,true)){ trace_(7,t); for(;;){ int st=stopped(t,30000); if(st<0){ th[w].tid=0; break; } if(!st){ say("msh: swap: %d does not come back\n",(u64)pid); sc(N_kill,pid,9); break; } int s=st>>8&0xff; if(s==5&&!(st>>16)){ regs(t,r,false); got=(i64)r.x[0]; regs(t,was,true); break; } if(s==11||s==7||s==4){ say("msh: swap: signal %d in %d at %x\n",(u64)s,(u64)pid,(regs(t,r,false),r.pc)); regs(t,was,true); break; } if(!(st>>16))th[w].sig=s; trace_(7,t); } } } }
  for(int j=0;j<n;j++)if(th[j].tid&&th[j].in)trace_(17,th[j].tid,0,th[j].sig); for(int j=0;j<n;j++)if(th[j].tid&&!th[j].in){ int st=stopped(th[j].tid,2000); if(st>0)trace_(17,th[j].tid,0,st>>16?0:st>>8&0xff); } return got; }
