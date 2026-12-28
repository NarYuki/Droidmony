// The table behind a picture (drivers/display/meta.h) on a computer: values come back whole while other threads and another process write.
//   c++ -std=c++20 -O2 -w -Idrivers -Iprotocol tests/meta.cc -o build/meta -lpthread && build/meta
#include "link.h"
#include "display/meta.h"
#include <pthread.h>
#include <sys/wait.h>
#define T(x) do{ bool ok=(x); printf("%s %s\n",ok?"OK  ":"FAIL",#x); bad|=!ok; }while(0)
static Meta*m; static bool torn; static u32 got; static volatile bool stop;
static void*reads(void*){ u8 d[META_LEN]; while(!stop){ int n=meta_get(m,7,d); if(n<0)continue; got++; for(int i=1;i<n;i++)if(d[i]!=d[0])torn=true; if(n!=4+d[0]%500)torn=true; } return nullptr; }
static void writes(int k){ u8 d[META_LEN]; for(int i=0;i<200000;i++){ u8 c=(u8)(i*k); memset(d,c,sizeof d); meta_set(m,7,d,4+c%500); } }
static void*writer(void*k){ writes((int)(long)k); return nullptr; }
int main(){ bool bad=false; m=(Meta*)mmap(0,META,PROT_READ|PROT_WRITE,MAP_SHARED|MAP_ANONYMOUS,-1,0); meta_clear(m); u8 d[META_LEN],v[META_LEN]; for(int i=0;i<META_LEN;i++)v[i]=(u8)(i*7);
  T(meta_get(m,0,d)==-1); bool all=true; for(u32 n=0;n<=META_LEN;n++){ memset(d,0xee,sizeof d); all&=meta_set(m,0,v,n)&&meta_get(m,0,d)==(int)n&&!memcmp(d,v,n)&&(n==META_LEN||d[n]==0xee); } T(all);
  all=true; for(u32 k=1;k<META_N;k++)all&=meta_set(m,k,v,k); T(all); T(!meta_set(m,99,v,1)); T(meta_set(m,3,v,9)&&meta_get(m,3,d)==9); u32 k[META_N]; T(meta_keys(m,k)==META_N); meta_erase(m,3); T(meta_get(m,3,d)==-1&&meta_keys(m,k)==META_N-1); T(meta_set(m,99,v,1)&&meta_get(m,99,d)==1);
  meta_clear(m); T(!meta_keys(m,k)); pthread_t r[2],w[2]; for(auto&x:r)pthread_create(&x,0,reads,0); for(long i=0;i<2;i++)pthread_create(&w[i],0,writer,(void*)(i*2+1)); for(auto&x:w)pthread_join(x,0); stop=true; for(auto&x:r)pthread_join(x,0); T(!torn&&got>1000);
  meta_clear(m); pid_t p=fork(); if(!p){ for(u32 i=0;i<7;i++)meta_set(m,100+i,v,40+i); _exit(0); } for(u32 i=0;i<7;i++)meta_set(m,200+i,v,60+i); waitpid(p,0,0); int n=0; for(u32 i=0;i<7;i++)n+=(meta_get(m,100+i,d)==(int)(40+i))+(meta_get(m,200+i,d)==(int)(60+i)); printf("     two processes at once: %d of 14 kept\n",n);
  meta_clear(m); wr(m->turn[0],1); wr(m->e[0].key,6); wr(m->e[0].len,2); T(meta_get(m,5,d)==2); T(meta_set(m,5,v,3)&&meta_get(m,5,d)==3); return bad; } // left by a process that died
