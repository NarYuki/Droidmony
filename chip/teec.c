// libteec.so: the door to the security chip's programs.
// Supports HarmonyOS' developer mode (dsmm_service) and HarmonyOS 7.0.0.130+ UserAuth TA (useriam -> libuser_auth_ta.so).
// Every other program gets "nobody there" (NOBODY).
#include <dlfcn.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <termios.h>
#include <unistd.h>
#define OUT __attribute__((visibility("default")))
typedef union { struct { unsigned a,b; } v; struct { void*p; unsigned n; } m; } Param;
typedef struct { unsigned started,types; Param p[4]; void*session; int cancel; } Op;
typedef struct { uint32_t timeLow; uint16_t timeMid,timeHiAndVersion; uint8_t clockSeqAndNode[8]; } Uuid;
enum { NOBODY=0xffff5002u, MEMORY=0xffff000cu, UNSUPPORTED=0xffff000au };
enum { TAG_DSMM=0x44534d4du, TAG_UATA=0x55415441u };

static const Uuid UATA_UUID = {0xa3a7796fu, 0xd071u, 0x475bu, {0x91, 0x8b, 0x6e, 0x0c, 0x71, 0x31, 0x60, 0x69}};
typedef int32_t (*uata_fn_t)(uint32_t cmd, const void *in, uint32_t in_len, void *out, uint32_t out_len, void *trace, uint32_t trace_len);
static uata_fn_t uata_fn;

static int has_cmd(const char*needle, size_t nlen){
  char b[2048]; int f=open("/proc/self/cmdline",O_RDONLY|O_CLOEXEC);
  ssize_t k=f<0?0:read(f,b,2047); if(f>=0)close(f);
  for(ssize_t i=0;i+(ssize_t)nlen<=k;i++)if(!memcmp(b+i,needle,nlen))return 1;
  return 0;
}
static int dsmm(void){ static int is=-1; if(is<0)is=has_cmd("dsmm",4); return is; }
static int useriam(void){ static int is=-1; if(is<0)is=has_cmd("useriam",7)||has_cmd("user_auth",9); return is; }

static int file(int on){ mkdir("/proc/dsmm",0777); int f=open("/proc/dsmm/developer",O_WRONLY|O_CREAT|O_TRUNC|O_CLOEXEC,0666); if(f<0)return -1; char s[64]; int n=snprintf(s,64,"const.security.developermode.state=%s\n",on?"true":"false"); n=write(f,s,n)==n?0:-1; fsync(f); close(f); return n; }
static int machine(int on){ char b[8192]; int f=open("/proc/cmdline",O_RDONLY|O_CLOEXEC); ssize_t k=f<0?0:read(f,b,8191); if(f>=0)close(f); b[k>0?k:0]=0; char*d=strstr(b,"msh.clock="); if(!d)return -1; d+=10; d[strcspn(d," \n")]=0; f=open(d,O_WRONLY|O_NOCTTY|O_CLOEXEC); if(f<0)return -1; const char*s=on?"\nDEVELOPER 1\n":"\nDEVELOPER 0\n"; int e=write(f,s,strlen(s))<0?-1:0; tcdrain(f); close(f); return e; }

static uata_fn_t load_uata(void){
  if(uata_fn)return uata_fn;
  void*h=dlopen("/system/lib64/ndk/libuser_auth_ta.so",RTLD_NOW|RTLD_LOCAL);
  if(h)uata_fn=(uata_fn_t)dlsym(h,"msh_uata_invoke");
  return uata_fn;
}

OUT unsigned TEEC_InitializeContext(const char*n,void*c){ (void)n; (void)c; return (dsmm()||useriam())?0:NOBODY; }
OUT void TEEC_FinalizeContext(void*c){ (void)c; }
OUT unsigned TEEC_OpenSession(void*c,void*s,const void*u,unsigned m,const void*d,Op*o,unsigned*r){
  (void)c;(void)m;(void)d;(void)o; if(r)*r=0;
  if(u&&!memcmp(u,&UATA_UUID,sizeof(UATA_UUID))&&useriam()){
    if(!load_uata())return NOBODY;
    if(s)*(unsigned*)s=TAG_UATA;
    return 0;
  }
  if(dsmm()){ if(s)*(unsigned*)s=TAG_DSMM; return 0; }
  return NOBODY;
}
OUT void TEEC_CloseSession(void*s){ if(s)*(unsigned*)s=0; }
// dsmm command 0: the switch, its new state as the first value
OUT unsigned TEEC_InvokeCommand(void*s,unsigned cmd,Op*o,unsigned*r){
  if(r)*r=0;
  if(s&&*(unsigned*)s==TAG_UATA){
    if(!o||!load_uata())return NOBODY;
    uata_fn(cmd,o->p[0].m.p,o->p[0].m.n,o->p[1].m.p,o->p[1].m.n,o->p[2].m.p,o->p[2].m.n);
    return 0;
  }
  if(!dsmm()||!o)return NOBODY;
  if(cmd||(o->types&15)!=1)return UNSUPPORTED;
  int on=o->p[0].v.a!=0;
  return machine(on)&&file(on)?0xffff0000u:0;
}
OUT unsigned TEEC_RegisterSharedMemory(void*c,void*m){ (void)c;(void)m; return NOBODY; }
OUT unsigned TEEC_AllocateSharedMemory(void*c,void*m){ (void)c;(void)m; return MEMORY; }
OUT void TEEC_ReleaseSharedMemory(void*m){ (void)m; }
OUT void TEEC_RequestCancellation(void*o){ (void)o; }
OUT unsigned TEEC_SendSecfile(const char*p,void*s){ (void)p;(void)s; return NOBODY; }
OUT unsigned TEEC_GetTEEVersion(void){ return 0; }
OUT int tee_open(const char*n,int f,int m){ (void)n;(void)f;(void)m; return -1; }
OUT void tee_close(int*f){ (void)f; }
OUT int TeeSocket;
