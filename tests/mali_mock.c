// A pretend /dev/mali0 for a computer (LD_PRELOAD, see devices.cc): tries the driver for Mali without a phone. Memory, queues, kernel queues and fences behave as the kernel's do, and most wrong use ends the program;
// of the work only the ring's own waits and signals are carried out, so nothing is drawn. MOCK_COHERENT=0: caches are apart; MOCK_HANG=1: the GPU never finishes and an error is told.
#define _GNU_SOURCE
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <poll.h>
#include <sys/eventfd.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <unistd.h>
#include <time.h>
#define die(...) do{ fprintf(stderr,"MOCK: " __VA_ARGS__); fprintf(stderr,"\n"); abort(); }while(0)
#define PG 4096ull
typedef uint64_t u64; typedef uint32_t u32; typedef uint8_t u8;
struct region{ u64 cookie,va,size,flags; int mem; int kind; void*k; struct region*src; int freed; }; // kind 0 fixed 1 same_va 2 alias 3 import
struct cmd{ int type; int fd; u64 a[32],v[32]; int n; struct cmd*next; };
struct kq{ int used; struct cmd*head,*tail; int count; };
struct q{ u64 va; u32 size; struct region*r; u64*io; int group,idx; u64 done; int bound; };
struct ctx{ int jit; int fd; int flags; struct region*r[65536]; int nr; struct kq kq[256]; struct q q[64]; int nq; int groups[64]; int heaps; pthread_t th; int stop; int evfd; u64 cookies; int tracking; };
static struct ctx*ctxs[1024]; static pthread_mutex_t L=PTHREAD_MUTEX_INITIALIZER; static int peak,live; static long jobs;
static int(*r_ioctl)(int,unsigned long,...); static void*(*r_mmap)(void*,size_t,int,int,int,off_t); static int(*r_munmap)(void*,size_t); static int(*r_close)(int);
__attribute__((constructor)) static void init(void){ r_ioctl=dlsym(RTLD_NEXT,"ioctl"); r_mmap=dlsym(RTLD_NEXT,"mmap"); r_munmap=dlsym(RTLD_NEXT,"munmap"); r_close=dlsym(RTLD_NEXT,"close"); }
__attribute__((destructor)) static void fini(void){ fprintf(stderr,"MOCK: end: %ld pieces of work, %d regions left, %d at most\n",jobs,live,peak); }
static struct region*find(struct ctx*c,u64 va){ for(int i=0;i<c->nr;i++){ struct region*r=c->r[i]; if(!r->freed&&r->va&&va>=r->va&&va<r->va+r->size)return r; } return 0; }
static void*kptr(struct ctx*c,u64 va,const char*what){ struct region*r=find(c,va); if(!r)die("%s: %llx is no GPU memory",what,(unsigned long long)va); return (char*)r->k+(va-r->va); }
static u64*evt(struct ctx*c,u64 va,const char*what){ struct region*r=find(c,va); if(!r||!(r->flags>>19&1))die("%s: %llx is not event memory",what,(unsigned long long)va); return (u64*)((char*)r->k+(va-r->va)); }
static u64*any(struct ctx*c,u64 va){ struct region*r=find(c,va); if(!r)die("%llx is no memory",(unsigned long long)va); return (u64*)((char*)r->k+(va-r->va)); }
static void ring(struct ctx*c,struct q*q){ u64 ins=q->io[512]; static u64 regs[64][256]; u64*reg=regs[q-c->q];
  while(q->done<ins){ u64 w=*(u64*)((char*)q->r->k+q->done%q->size); int op=w>>56,d=w>>48&255,a=w>>40&255,b=w>>32&255;
    if(op==1)reg[d]=w&0xffffffffffffull; else if(op==2)reg[d]=(u32)w; else if(op==32){ any(c,reg[a]); __atomic_fetch_add(&jobs,1,5); }
    else if(op==53){ if(!(__atomic_load_n(any(c,reg[a]),5)>reg[b]))return; } else if(op==51)__atomic_fetch_add(any(c,reg[a]),reg[b],5); else if(op==52)__atomic_store_n(any(c,reg[a]),reg[b],5);
    else { static int seen[256]; if(!seen[op]++)fprintf(stderr,"MOCK: left out: instruction %d\n",op); }
    q->done+=8; } }
static void kcpu(struct ctx*c){ for(int i=0;i<256;i++){ struct kq*k=&c->kq[i]; while(k->used&&k->head){ struct cmd*m=k->head; int ok=1;
    if(m->type==4)for(int j=0;j<m->n;j++)ok&=__atomic_load_n(evt(c,m->a[j],"CQS_WAIT"),5)>m->v[j];
    if(m->type==1){ struct pollfd p={m->fd,POLLIN,0}; ok=poll(&p,1,0)==1; }
    if(!ok)break;
    if(m->type==5)__atomic_store_n(evt(c,m->a[0],"CQS_SET"),m->v[0],5);
    if(m->type==0){ u64 one=1; (void)!write(m->fd,&one,8); } if(m->type<2)r_close(m->fd);
    k->head=m->next; if(!k->head)k->tail=0; k->count--; free(m); } } }
static void*run(void*p){ struct ctx*c=p; int hung=0; while(!c->stop){ pthread_mutex_lock(&L); for(int i=0;i<c->nq;i++)if(c->q[i].bound&&c->q[i].io){ ring(c,&c->q[i]); if(getenv("MOCK_HANG")&&c->q[i].io[512]>c->q[i].done&&!hung++){ u64 one=1; (void)!write(c->evfd,&one,8); } } kcpu(c); pthread_mutex_unlock(&L); usleep(30); } return 0; }
int open(const char*p,int f,...){ mode_t m=0; if(f&(O_CREAT|O_TMPFILE)){ va_list a; va_start(a,f); m=va_arg(a,int); va_end(a); }
  if(!strcmp(p,"/dev/mali0")){ int e=eventfd(0,EFD_CLOEXEC|EFD_NONBLOCK); struct ctx*c=calloc(1,sizeof*c); c->fd=e; c->evfd=e; c->cookies=64; ctxs[e]=c; return e; }
  if(!strncmp(p,"/dev/dma_heap/",14)){ return syscall(SYS_openat,AT_FDCWD,"/dev/null",O_RDONLY|O_CLOEXEC); }
  return syscall(SYS_openat,AT_FDCWD,p,f,m); }
int open64(const char*p,int f,...){ mode_t m=0; if(f&(O_CREAT|O_TMPFILE)){ va_list a; va_start(a,f); m=va_arg(a,int); va_end(a); } return open(p,f,m); }
int access(const char*p,int m){ if(!strcmp(p,"/dev/mali0"))return 0; return syscall(SYS_faccessat,AT_FDCWD,p,m,0); }
int fstat(int fd,struct stat*s){ if(fd>=0&&fd<1024&&ctxs[fd]){ memset(s,0,sizeof*s); s->st_mode=S_IFCHR; s->st_rdev=77; return 0; } return syscall(SYS_newfstatat,fd,"",s,AT_EMPTY_PATH); }
int close(int fd){ if(fd>=0&&fd<1024&&ctxs[fd]){ struct ctx*c=ctxs[fd]; if(c->fd==fd&&c->flags){ c->stop=1; pthread_join(c->th,0); int g=0,k=0; for(int i=0;i<64;i++)g+=c->groups[i]; for(int i=0;i<256;i++)k+=c->kq[i].used; int l=0; for(int i=0;i<c->nr;i++)l+=!c->r[i]->freed; fprintf(stderr,"MOCK: context closed: %d groups, %d kernel queues, %d heaps, %d regions left\n",g,k,c->heaps,l); } ctxs[fd]=0; } return r_close?r_close(fd):syscall(SYS_close,fd); }
int fcntl64(int fd,int cmd,...){ static int(*r)(int,int,...); if(!r)r=dlsym(RTLD_NEXT,"fcntl64"); va_list a; va_start(a,cmd); void*x=va_arg(a,void*); va_end(a); int n=r(fd,cmd,x); if((cmd==F_DUPFD||cmd==F_DUPFD_CLOEXEC)&&n>=0&&fd<1024&&n<1024&&ctxs[fd])ctxs[n]=ctxs[fd]; return n; }
int fcntl(int fd,int cmd,...){ va_list a; va_start(a,cmd); void*x=va_arg(a,void*); va_end(a); return fcntl64(fd,cmd,x); }
static struct region*add(struct ctx*c,u64 va,u64 size,u64 flags,int kind,int mem){ struct region*r=calloc(1,sizeof*r); r->va=va; r->size=size; r->flags=flags; r->kind=kind; r->mem=mem; if(kind!=2)r->k=r_mmap(0,size,PROT_READ|PROT_WRITE,MAP_SHARED,mem,0); if(kind)r->cookie=c->cookies++; if(c->nr==65536)die("regions"); c->r[c->nr++]=r; if(++live>peak)peak=live; return r; }
static int mem(u64 size){ int m=memfd_create("m",MFD_CLOEXEC); if(ftruncate(m,size))die("memory"); return m; }
static void drop(struct region*r){ r->freed=1; live--; if(r->kind!=2)r_munmap(r->k,r->size); if(r->mem>=0)r_close(r->mem); }
static struct ctx*of(int fd){ return fd>=0&&fd<1024?ctxs[fd]:0; }
void*mmap(void*at,size_t n,int prot,int fl,int fd,off_t off){ struct ctx*c=fd>=0&&!(fl&MAP_ANONYMOUS)?of(fd):0; if(!r_mmap)return (void*)syscall(SYS_mmap,at,n,prot,fl,fd,off); if(!c)return r_mmap(at,n,prot,fl,fd,off); pthread_mutex_lock(&L); void*p=MAP_FAILED; u64 o=off;
  if(o==3*PG){ c->tracking=1; p=r_mmap(0,n,PROT_NONE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0); } else if(o==47*PG){ p=r_mmap(0,n,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0); *(u32*)p=1; }
  else if(o>=0x100000&&o<0x200000){ struct q*q=&c->q[(o-0x100000)/PG]; p=r_mmap(0,n,PROT_READ|PROT_WRITE,MAP_SHARED|MAP_ANONYMOUS,-1,0); q->io=r_mmap(0,n,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0); r_munmap(q->io,n); q->io=mremap(p,0,n,MREMAP_MAYMOVE); }
  else if(o<0x100000){ struct region*r=0; for(int i=0;i<c->nr;i++)if(c->r[i]->cookie*PG==o)r=c->r[i]; if(!r||r->va||n!=r->size)die("mmap of cookie %llx",(unsigned long long)o);
    if(r->kind==2){ p=r_mmap(0,n,PROT_NONE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0); r_mmap(p,n/2,prot,MAP_SHARED|MAP_FIXED,r->src->mem,0); r_mmap((char*)p+n/2,n/2,prot,MAP_SHARED|MAP_FIXED,r->src->mem,0); r->k=p; } else p=r_mmap(0,n,prot,MAP_SHARED,r->mem,0); r->va=(u64)p; }
  else { struct region*r=find(c,o); if(!r)die("mmap at %llx",(unsigned long long)o); if(n>r->size)die("mmap longer than the region"); if(r->kind==3)die("CPU mapping of an import"); p=r_mmap(0,n,prot,MAP_SHARED,r->mem,o-r->va); }
  pthread_mutex_unlock(&L); return p; }
void*mmap64(void*at,size_t n,int prot,int fl,int fd,off_t off){ return mmap(at,n,prot,fl,fd,off); }
int munmap(void*p,size_t n){ for(int f=0;f<1024;f++){ struct ctx*c=ctxs[f]; if(!c||c->fd!=f)continue; pthread_mutex_lock(&L); for(int i=0;i<c->nr;i++){ struct region*r=c->r[i]; if(!r->freed&&r->kind&&r->va==(u64)p&&p){ if(n!=r->size)die("munmap size"); drop(r); break; } } pthread_mutex_unlock(&L); } return r_munmap?r_munmap(p,n):syscall(SYS_munmap,p,n); }
int ioctl(int fd,unsigned long op,...){ va_list va; va_start(va,op); void*arg=va_arg(va,void*); va_end(va); struct ctx*c=of(fd);
  if((op>>8&255)=='H'&&!c){ struct{ u64 len; u32 fd,fl; u64 h; }*a=arg; a->fd=mem(a->len); return 0; }
  if(!c)return r_ioctl(fd,op,arg); int nr=op&255; u64*w=arg; if((op>>8&255)!=0x80){ errno=EPERM; return -1; } if(c->fd!=fd)die("ioctl %d on a duplicate",nr); pthread_mutex_lock(&L); int ret=0,e=0;
  if(nr!=52&&nr!=1&&!c->flags)die("ioctl %d before the context",nr); if(nr==59&&!c->tracking)die("allocation without tracking page");
  switch(nr){
  case 52: ((uint16_t*)arg)[1]=30; break;
  case 1: if(c->flags){ e=EINVAL; break; } c->flags=1; pthread_create(&c->th,0,run,c); break;
  case 3:{ struct{ u64 b; u32 n,f; }*p=arg; static const struct{ u32 k; u64 v; }P[]={{55,0xd8300015},{25,0xee0077},{51,0x809},{31,0x301},{32,0x2830},{29,0x8130306},{30,0x50000004},{52,0xc7fe001e},{56,0x800},{57,0x400},{58,0x400},{59,0x10010000},{85,0xf}}; int n=sizeof P/sizeof*P; ret=n*12; if(p->n){ u8*b=(u8*)p->b; for(int i=0;i<n;i++){ u32 k=P[i].k<<2|3; memcpy(b,&k,4); memcpy(b+4,&P[i].v,8); b+=12; } } break; }
  case 7:{ struct region*r=0; for(int i=0;i<c->nr;i++)if(!c->r[i]->freed&&((c->r[i]->va&&c->r[i]->va==w[0])||c->r[i]->cookie*PG==w[0]))r=c->r[i]; if(!r)die("free of %llx",(unsigned long long)w[0]); drop(r); break; }
  case 14: if(c->jit||c->nr||!w[0]||w[2]>w[0]){ e=c->nr?ENOMEM:EINVAL; break; } c->jit=1; break; // the only addresses the kernel has for a 64-bit process's heaps
  case 15: case 38: case 23: case 20: case 13: break;
  case 17: *(u32*)arg=1; break;
  case 5: case 59:{ u64 pages=w[0],fl=w[3],at=nr==5?0:w[4]; if(!pages||w[1]>pages)die("allocation of %llu",(unsigned long long)pages); if(!(getenv("MOCK_COHERENT")?atoi(getenv("MOCK_COHERENT")):1)&&!(fl>>19&1))fl&=~(1ull<<10);
    if(fl>>19&1){  fl|=1<<13|1<<12|1<<10; }
    if((fl&24)==24||!(fl&12))die("flags %llx",(unsigned long long)fl);
    if(fl>>8&1){ u64 ex=(1ull<<47)+(1ull<<32),lo=fl>>4&1?ex:ex+(1ull<<32),hi=fl>>4&1?ex+(1ull<<32):1ull<<48; if(at%PG||at<lo||at+pages*PG>hi)die("%llx is outside its zone",(unsigned long long)at); for(int i=0;i<c->nr;i++)if(!c->r[i]->freed&&c->r[i]->va<at+pages*PG&&at<c->r[i]->va+c->r[i]->size)die("overlap at %llx",(unsigned long long)at); add(c,at,pages*PG,fl,0,mem(pages*PG)); w[1]=at; } else { struct region*r=add(c,0,pages*PG,fl,1,mem(pages*PG)); w[1]=r->cookie*PG; } w[0]=fl; break; }
  case 21:{ u64 fl=w[0],st=w[1],n=w[2]; struct{ u64 h,o,l; }*i=(void*)w[3]; struct region*s=find(c,i[0].h); if(!s||n!=2||i[1].h!=i[0].h||st*PG!=s->size||i[0].l!=st)die("alias"); if((fl>>10&1)!=(s->flags>>10&1)||s->flags>>21&1)die("alias and its source are not cached alike"); struct region*r=add(c,0,2*s->size,fl,2,-1); r->src=s; w[1]=r->cookie*PG; w[2]=2*st; break; }
  case 22:{ int f=*(int*)w[1]; struct stat s; syscall(SYS_newfstatat,f,"",&s,AT_EMPTY_PATH); if((u32)w[2]!=2||!s.st_size)die("import"); struct region*r=add(c,0,(s.st_size+PG-1)&~(PG-1),w[0],3,syscall(SYS_fcntl,f,F_DUPFD_CLOEXEC,3)); w[0]=0x500c; w[1]=r->cookie*PG; w[2]=r->size/PG; break; }
  case 36:{ struct{ u64 a; u32 s; u8 p; }*a=arg; struct region*r=find(c,a->a); if(!r)die("queue"); if(c->nq==64)die("queues"); c->q[c->nq++]=(struct q){.va=a->a,.size=a->s,.r=r,.group=-1}; break; }
  case 37:{ int f=0; for(int i=0;i<c->nq;i++)f|=c->q[i].va==w[0]&&c->q[i].bound; if(!f)die("kick"); break; }
  case 39:{ struct{ u64 a; u8 g,i; }*a=arg; int f=-1; for(int i=0;i<c->nq;i++)if(c->q[i].va==a->a)f=i; if(f<0||!c->groups[a->g]||a->i>2)die("bind"); c->q[f].bound=1; c->q[f].group=a->g; c->q[f].idx=a->i; w[0]=0x100000+f*PG; break; }
  case 41:{ int f=0; for(int i=0;i<c->nq;i++)if(c->q[i].va==w[0]){ c->q[i].bound=0; c->q[i].va=0; f=1; } if(!f)die("terminate"); break; }
  case 43:{ int g=*(u8*)arg; if(!c->groups[g])die("group"); c->groups[g]=0; for(int i=0;i<c->nq;i++)if(c->q[i].group==g)c->q[i].bound=0; break; }
  case 44: break;
  case 45:{ int i=0; while(i<256&&c->kq[i].used)i++; if(i==256){ e=ENOMEM; break; } c->kq[i]=(struct kq){.used=1}; *(u8*)arg=i; break; }
  case 46:{ struct kq*k=&c->kq[*(u8*)arg]; if(!k->used)die("kernel queue"); for(struct cmd*m=k->head;m;){ struct cmd*n=m->next; if(m->type==0){ u64 one=1; (void)!write(m->fd,&one,8); } if(m->type<2)r_close(m->fd); free(m); m=n; } *k=(struct kq){0}; break; }
  case 47:{ struct{ u64 a; u32 n; u8 id; }*q=arg; struct{ u8 t,p[7]; u64 i; u32 n,f; }*m=(void*)q->a; struct kq*k=&c->kq[q->id]; if(!k->used||q->n!=1)die("enqueue"); if(k->count==256){ e=EBUSY; break; } struct cmd*x=calloc(1,sizeof*x); x->type=m->t; if(m->t==0){ x->fd=eventfd(0,EFD_CLOEXEC); int f=syscall(SYS_fcntl,x->fd,F_DUPFD_CLOEXEC,3); *(int*)m->i=f; } else if(m->t==1)x->fd=syscall(SYS_fcntl,*(int*)m->i,F_DUPFD_CLOEXEC,3); else if(m->t==4||m->t==5){ struct{ u64 a,v; u8 o,t; }*o=(void*)m->i; if(!m->n||m->n>32)die("operations"); x->n=m->n; for(u32 i=0;i<m->n;i++){ if(o->o!=1||o->t!=1||o->a%8)die("operation"); evt(c,o->a,"operation"); x->a[i]=o->a; x->v[i]=o->v; o=(void*)((u8*)o+24); } } else die("command %d",m->t); if(k->tail)k->tail->next=x; else k->head=x; k->tail=x; k->count++; break; }
  case 48:{ u32*h=arg; if(!h[0]||h[1]>h[2])die("heap"); if(!c->jit){ e=ENOMEM; break; } u64 s=h[0]; struct region*r=add(c,0x700000000000ull+(u64)c->nr*(1ull<<32),PG+s,0xf,0,mem(PG+s)); w[0]=r->va; w[1]=r->va+PG; c->heaps++; break; }
  case 49:{ struct region*r=find(c,w[0]); if(!r||r->va!=w[0])die("heap"); drop(r); c->heaps--; break; }
  case 53: break;
  case 42:{ int i=0; while(c->groups[i])i++; c->groups[i]=1; memset(arg,0,8); *(u8*)arg=i; break; }
  case 40: { struct{ u64 a; u32 s; u8 p; }*a=arg; struct region*r=find(c,a->a); if(!r)die("queue ex"); c->q[c->nq++]=(struct q){.va=a->a,.size=a->s,.r=r,.group=-1}; break; }
  case 50:{ struct timespec t; clock_gettime(CLOCK_MONOTONIC,&t); u64 n=t.tv_sec*1000000000ull+t.tv_nsec; w[0]=t.tv_sec; w[1]=(u32)t.tv_nsec; w[2]=n/40; w[3]=n; break; }
  case 51:{ struct{ u32 g,s; u64 gp,sp; }*i=arg; if(i->g){ u32*g=(void*)i->gp,*s=(void*)i->sp; for(int k=0;k<8;k++){ g[4*k]=0; g[4*k+1]=8; g[4*k+2]=4096; } for(int k=0;k<64;k++)s[2*k]=0x0f<<16|16<<8|127; } u32*o=arg; memset(o,0,24); o[2]=8; o[4]=64; break; }
  case 58:{ u8*g=arg; if(_IOC_SIZE(op)!=112){ e=EPERM; break; } if(w[0]!=1||g[24]!=3||g[25]>3||!w[1]||!w[2])die("group"); int i=0; while(c->groups[i])i++; c->groups[i]=1; memset(arg,0,8); g[0]=i; break; }
  default: die("ioctl %d",nr); }
  pthread_mutex_unlock(&L); if(e){ errno=e; return -1; } return ret; }
ssize_t read(int fd,void*b,size_t n){ static ssize_t(*r)(int,void*,size_t); if(!r)r=dlsym(RTLD_NEXT,"read"); struct ctx*c=of(fd); if(!c)return r(fd,b,n); u64 v; r(c->evfd,&v,8); u64 x[8]={1,0,0,0xdead000,0x58,0}; memcpy(b,x,64); return 64; }
int fstat64(int fd,struct stat64*s){ return fstat(fd,(struct stat*)s); }
