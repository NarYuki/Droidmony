// The table behind a picture. Only plain, aligned loads and stores may touch it, never an atomic operation (exchange, add, compare: a lock) and no memset or memcpy, which may use instructions of their own:
// on many phones the memory of pictures is not cached, atomic operations do not exist there, and MediaTek's Dimensity 9400 answers one with a bus error that stops the whole phone (kernel panic, "Asynchronous SError").
// So there is no lock. An entry's "turn" is odd while it is written; a reader that sees it change reads again. Threads of one process take turns; processes that take the same free entry at once find out and take another one.
#pragma once
enum { META_N=15, META_LEN=504 }; static const u64 META=8192;
struct Meta { u32 unused; struct { u32 key,len; u32 data[META_LEN/4]; } e[META_N]; u32 turn[META_N]; }; static_assert(sizeof(Meta)<=META);
static inline u32 rd(const u32&p){ return *(const volatile u32*)&p; } static inline void wr(u32&p,u32 v){ *(volatile u32*)&p=v; }
#ifdef __aarch64__
static inline void meta_order(){ __asm__ volatile("dmb sy":::"memory"); }
#else
static inline void meta_order(){ __sync_synchronize(); }
#endif
static Lock meta_lock; // of this process, in its own memory
static void meta_clear(Meta*m){ for(u64 i=0;i<META/4;i++)wr(((u32*)m)[i],0); meta_order(); }
static bool meta_read(Meta*m,int i,u32 key,u32&len,u8*out){ for(int t=0;;t++){ u32 a=rd(m->turn[i]); meta_order(); bool is=rd(m->e[i].key)==key+1; len=rd(m->e[i].len); if(len>META_LEN)len=0; if(is&&out)for(u32 k=0;k*4<len;k++){ u32 w=rd(m->e[i].data[k]); __builtin_memcpy(out+k*4,&w,len-k*4<4?len-k*4:4); } meta_order(); if((!(a&1)&&rd(m->turn[i])==a)||t>=1000)return is; if(t>20)sched_yield(); } } // a process that died while writing is not waited for for ever
static int meta_get(Meta*m,u32 key,u8*out){ u32 n; for(int i=0;i<META_N;i++)if(rd(m->e[i].key)==key+1&&meta_read(m,i,key,n,out))return (int)n; return -1; }
static void meta_write(Meta*m,int i,u32 key1,const u8*v,u32 n){ u32 t=rd(m->turn[i])|1; wr(m->turn[i],t); meta_order(); wr(m->e[i].key,key1); wr(m->e[i].len,n); for(u32 k=0;k*4<n;k++){ u32 w=0; __builtin_memcpy(&w,v+k*4,n-k*4<4?n-k*4:4); wr(m->e[i].data[k],w); } meta_order(); wr(m->turn[i],t+1); meta_order(); }
static bool meta_set(Meta*m,u32 key,const u8*v,u32 n){ meta_lock.lock(); bool ok=false; for(int t=0;t<META_N&&!ok;t++){ int to=-1; for(int i=0;i<META_N;i++){ u32 k=rd(m->e[i].key); if(k==key+1){ to=i; break; } if(!k&&to<0)to=i; } if(to<0)break; meta_write(m,to,key+1,v,n); ok=rd(m->e[to].key)==key+1; } meta_lock.unlock(); return ok; }
static u32 meta_keys(Meta*m,u32*k){ u32 n=0; for(int i=0;i<META_N;i++)if(u32 x=rd(m->e[i].key)){ bool had=false; for(u32 j=0;j<n;j++)had|=k[j]==x-1; if(!had)k[n++]=x-1; } return n; }
static void meta_erase(Meta*m,u32 key){ meta_lock.lock(); for(int i=0;i<META_N;i++)if(rd(m->e[i].key)==key+1)meta_write(m,i,0,nullptr,0); meta_lock.unlock(); }
