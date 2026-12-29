// A soft limit on the memory HarmonyOS keeps in RAM. An app may neither set a real one (cgroups) nor add swap, and Android ends the app when RAM runs short. But a process may send its own pages to the swap
// Android has (MADV_PAGEOUT). So a second helper looks around once a second, and while RAM is short it tells the largest processes that have nothing to do to send theirs away. What is needed again comes back by itself.
// Told with signal 31, which is the runtime's own in every process (filter.cc), and only through a thread that waits for a futex without an end: the kernel goes on with that wait afterwards, no program notices.
// Short: less than 2 GB or 35 % of the RAM is available, whichever is less. The file /data/local/ram_limit of HarmonyOS may hold a limit of its own in MB, which then counts always; 0 switches all this off.
#include "arena.h"
enum{ PAGEOUT=21, MOST=6 };
struct Seen{ u32 pid; u32 idle; u64 cpu; u64 after; bool told; u32 filed; int adj; }; static Seen seen[32768];
static char buf[65536];
static u64 num(const char*&s,int base=10){ while(*s==' '||*s=='\t')s++; if(base==16&&s[0]=='0'&&s[1]=='x')s+=2; u64 v=0; for(;;s++){ int d=*s>='0'&&*s<='9'?*s-'0':base==16&&*s>='a'&&*s<='f'?*s-'a'+10:-1; if(d<0)return v; v=v*base+d; } }
static const char*find(const char*s,const char*w){ for(;*s;s++)if(pre(s,w))return s; return 0; }
static u64 field(const char*s,const char*w,int base=10){ s=find(s,w); if(!s)return 0; s+=strlen(w); return num(s,base); }
static i64 slurp(const char*p,char*b,int cap){ i64 f=sc(N_openat,-100,(u64)p,02000000); if(f<0)return f; i64 n=0,r; while(n<cap-1&&(r=sc(N_read,f,(u64)(b+n),cap-1-n))>0)n+=r; sc(N_close,f); b[n]=0; return n; }
static void path(char*b,u32 pid,const char*x,u32 tid=0){ auto s=[&](const char*q){ while(*q)*b++=*q++; }; auto d=[&](u32 v){ char n[12]; int k=0; do n[k++]='0'+v%10; while(v/=10); while(k)*b++=n[--k]; }; s("/proc/"); d(pid); if(tid){ s("/task/"); d(tid); } s(x); *b=0; }
template<class F> static void numbers(const char*dir,F f){ i64 d=sc(N_openat,-100,(u64)dir,02000000|040000); if(d<0)return; alignas(8) char b[4096]; i64 n; while((n=sc(61,d,(u64)b,sizeof b))>0)for(i64 i=0;i<n;){ char*e=b+i; i+=*(u16*)(e+16); const char*q=e+19; if(*q>='1'&&*q<='9'&&!f((u32)num(q))){ sc(N_close,d); return; } } sc(N_close,d); }

// A profile for phones with little memory (less than 8 GB; /data/local/low_memory of HarmonyOS: 1 always, 0 never, counts from the next start): the apps in overlay/vendor_etc/low_memory.list are not started. They work in the background and nobody misses
// them: advertisements, statistics, suggestions, the assistant's data, Find Device, the filter for unwanted calls, messages of the network. Asked in a child of appspawn as soon as it has its name, before it loads anything
void spawn_note(){ static u32 seen_; u32 me=mypid(); if(seen_==me||!arena_have()||!A->few)return; char c[400],p[64]; path(p,me,"/cmdline"); i64 n=slurp(p,c,400); if(n<8)return; for(i64 i=0;i<n;i++)if(!c[i])c[i]=' '; const char*a=find(c,"/appspawn com."); if(!a)return; a+=10; seen_=me;
  char l[1024]; memcpy(l,root,rootlen); memcpy(l+rootlen,"/vendor/etc/low_memory.list",28); char q[300]; memcpy(q,l,rootlen+28); if(slurp(q,l,sizeof l)<=0)return; for(const char*s=l;*s;){ int k=0; while(s[k]&&s[k]!='\n')k++; if(k&&!memcmp(a,s,k)&&(a[k]==' '||!a[k]||a[k]==':'||(a[k]=='.'&&a[k+1]>='0'&&a[k+1]<='9'))){ __atomic_fetch_add(&A->kept,1,0); sc(N_exit_group,0); } s+=k; while(*s=='\n')s++; } }

// in the process that was told: everything of its own that can be written goes. Called by the signal handler; its stack may be small
void ram_out(){ i64 m=sc(N_mmap,0,32768,3,0x22,-1,0); if(m<0&&m>-4096)return; char*b=(char*)m; i64 f=sc(N_openat,-100,(u64)"/proc/self/maps",02000000),n=0,r; if(f>=0){
    while((r=sc(N_read,f,(u64)(b+n),32767-n))>0){ n+=r; b[n]=0; char*l=b; for(;;){ char*e=l; while(e<b+n&&*e!='\n')e++; if(e==b+n)break; const char*q=l; u64 lo=num(q,16); q++; u64 hi=num(q,16); q++; if(q[1]=='w'&&q[3]=='p'&&hi-lo>=16384&&(lo<RT_BASE||lo>=RT_END)&&lo!=(u64)m)sc(233,lo,hi-lo,PAGEOUT); l=e+1; }
      n=b+n-l; for(i64 i=0;i<n;i++)b[i]=l[i]; if(n>=32767)n=0; } sc(N_close,f); } sc(N_munmap,m,32768); }

// a thread that waits for a futex and has no time limit; 0: none
static u32 sleeper(u32 pid){ char d[64]; path(d,pid,"/task"); u32 got=0; numbers(d,[&](u32 t){ char p[64],b[200]; path(p,pid,"/syscall",t); if(slurp(p,b,200)<=0||!pre(b,"98 "))return true; const char*q=b+3; num(q,16); u64 op=num(q,16)&0x7f; num(q,16); if((op==0||op==9)&&!num(q,16)){ got=t; return false; } return true; }); return got; }
// Android ends the largest process first, and to it all of HarmonyOS is alike: that was the home screen. A process may call itself less important than it is, so what nobody looks at does: apps of HarmonyOS that do nothing go first, then the others
static void rank_(u32 pid,int v){ char p[64],b[8]; path(p,pid,"/oom_score_adj"); i64 f=sc(N_openat,-100,(u64)p,1|02000000); if(f<0)return; int n=0; if(v>=100)b[n++]='0'+v/100; b[n++]='0'+v/10%10; b[n++]='0'+v%10; sc(N_write,f,(u64)b,n); sc(N_close,f); }
static bool app; // started by appspawn
// one of ours, with the runtime's handler in place. Never: what draws, sounds and takes the touch
static bool fit(u32 pid,const char*status){ if(!(field(status,"\nSigCgt:",16)>>30&1))return false; char p[64],c[600]; path(p,pid,"/cmdline"); i64 n=slurp(p,c,600); if(n<8)return false; char*a=c+strlen(c)+1; if(a>=c+n||(*a!='+'&&*a!='1'&&*a!='T'&&*a!='!'))return false; for(i64 i=0;i<n;i++)if(!c[i])c[i]=' '; c[n]=0; { const char*at=find(a,root); if(!at||at-a>24||at[rootlen]!=' ')return false; } // of this HarmonyOS, not of another
  static const char*const never[]={"/render_service","composer_host","allocator_host","audio_","/bootanimation","sceneboard","multimodalinput"}; for(const char*w:never)if(find(c,w))return false; app=find(c,"/appspawn com.")!=0; return true; }
// 2 GB stay free for the user
static bool room(const char*dir){ u64 s[16]={}; return !sc(43,(u64)dir,(u64)s)&&s[4]*s[1]>2ul<<30; }
[[noreturn]] static void ram_loop(){ i64 t=sc(N_mmap,0,16384,3,0x22,-1,0); char low_[300]; memcpy(low_,root,rootlen); memcpy(low_+rootlen,"/data/local/low_memory",23); { u64 all=slurp("/proc/meminfo",buf,sizeof buf)>0?field(buf,"MemTotal:"):0; char o[8]; int k=slurp(low_,o,8)>0?*o:0; A->few=k=='1'||(k!='0'&&all&&all<7500000); if(A->few)say("msh: memory: profile for little memory: on\n"); } const bool sends=!sc(233,t,16384,PAGEOUT); char dir[300]; memcpy(dir,root,rootlen); memcpy(dir+rootlen,"/../run/swap",13); sc(N_mkdirat,-100,(u64)dir,0700); u64 filed=0; __atomic_store_n(&A->ram_pid,(u32)sc(N_getpid),__ATOMIC_RELEASE);
  char lim[300]; memcpy(lim,root,rootlen); memcpy(lim+rootlen,"/data/local/ram_limit",22); char fil[300]; memcpy(fil,root,rootlen); memcpy(fil+rootlen,"/data/local/swap_file",22); u32 told=0,since=0,round=0; bool full=false; say("msh: memory: watched\n");
  for(;;round++){ u64 ts[2]={1,0}; sc(101,(u64)ts); char l[32]; const char*q=l; i64 own=slurp(lim,l,32)>0&&*l>='0'&&*l<='9'?(i64)num(q):-1;
    if(slurp("/proc/meminfo",buf,sizeof buf)<=0)continue; u64 total=field(buf,"MemTotal:"),avail=field(buf,"MemAvailable:"),st=field(buf,"SwapTotal:"),sf=field(buf,"SwapFree:"),low=total*35/100; if(low>2ul<<20)low=2ul<<20;
    char fl[8]; int mode=slurp(fil,fl,8)>0?*fl:0; const bool byfile=mode!='0'&&(mode=='1'||!sends||!st||sf<st*3/5)&&room(dir);
    struct One{ u32 pid; u64 kb; } best[MOST]; int nb=0; u64 sum=0,out=0; bool dire=avail<low/2;
    numbers("/proc",[&](u32 pid){ char p[64]; path(p,pid,"/status"); if(slurp(p,buf,sizeof buf)<=0)return true; u64 kb=field(buf,"\nRssAnon:"),sw=field(buf,"\nVmSwap:"); if(!(kb+sw)||!fit(pid,buf))return true; sum+=kb; out+=sw; if(byfile)kb+=sw; path(p,pid,"/stat"); if(slurp(p,buf,sizeof buf)<=0)return true;
      const char*e=buf+strlen(buf); while(e>buf&&*e!=')')e--; for(int i=0;i<12&&*e;e++)if(*e==' ')i++; u64 cpu=num(e); cpu+=num(e); Seen&s=seen[pid&32767]; if(s.pid!=pid){ s={pid,0,cpu,0,false,0,-1}; if(app){ rank_(pid,200); s.adj=200; } return true; }
      if(s.told){ s.told=false; s.after=kb; s.idle=0; s.cpu=cpu; return true; } s.idle=cpu-s.cpu<=(dire?5u:1u)?s.idle+1:0; s.cpu=cpu; if(app){ int v=s.idle>=3?600:200; if(v!=s.adj){ rank_(pid,v); s.adj=v; } } if(s.idle<(dire?1u:3u)||kb<s.after+4096)return true;
      int k=nb<MOST?nb++:MOST; if(k==MOST){ if(best[MOST-1].kb>=kb)return true; k=MOST-1; } while(k&&best[k-1].kb<kb){ best[k]=best[k-1]; k--; } best[k]={pid,kb}; return true; });
    bool want=own&&(avail<low||(own>0&&sum>(u64)own<<10)); if(!byfile&&st&&sf<st*15/100){ if(!full)say("msh: memory: the swap is nearly full (%d of %d MB free), nothing more is sent there\n",sf>>10,st>>10); full=true; want=false; } else if(sf>st/5)full=false; if(!sends&&!byfile)want=false;
    u64 sent=0; if(want&&byfile)for(int i=0,k=0;i<nb&&k<2;i++){ Seen&s=seen[best[i].pid&32767]; if(best[i].kb<16384||s.idle<5||(s.filed&&round-s.filed<60))continue; k++; s.filed=round+1; i64 g=swap_out(best[i].pid); if(g>0)filed+=g; s.told=true; told++; } else if(want)for(int i=0;i<nb&&sent<200ul<<10;i++){ u32 th=sleeper(best[i].pid); if(!th||sc(N_tgkill,best[i].pid,th,31))continue; Seen&s=seen[best[i].pid&32767]; s.told=true; sent+=best[i].kb; told++; }
    if(round-since>=10&&(told||round<60)){ say("msh: memory: %d MB available, swap %d MB free; HarmonyOS %d MB in RAM, %d MB in swap, %d MB written to its own file; told %d, %d apps not started\n",avail>>10,sf>>10,sum>>10,out>>10,filed>>20,(u64)told,(u64)A->kept); told=0; since=round; } } }
void ram_start(){ i64 up=sc(N_getpid),c=sc(220,17); if(c)return; sc(N_prctl,1,9); if(sc(173)!=up)sc(N_exit_group,0); for(int i=3;i<64;i++)sc(N_close,i); ram_loop(); }
