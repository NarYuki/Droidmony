// Fences on Adreno where the kernel's KGSL has no timelines (ioctl 0x58; seen with Linux 4.14 and 4.19): its older "syncsource", whose fences are finished one by one.
// The driver finds the fence to finish by an open file of it, and finishes it early when its last file is closed. So one file of every fence stays here until its picture was shown,
// and who asks gets a copy. Interface: Linux' uapi of msm_kgsl. The caller holds a lock; the numbers must not fall.
#pragma once
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>
struct SyncSource { uint32_t id=0,head=0,tail=0; struct { uint64_t seq; int fd; } at[256]; };
struct SsCreate { uint32_t id,pad[3]; }; struct SsFence { uint32_t id; int fd; uint32_t pad[4]; };
static bool ss_start(SyncSource&k,int kgsl){ SsCreate c; memset(&c,0,sizeof c); if(ioctl(kgsl,_IOWR(9,0x40,SsCreate),&c))return false; k.id=c.id; return k.id!=0; }
static void ss_first(SyncSource&k,int kgsl){ auto&o=k.at[k.tail++&255]; SsFence f; memset(&f,0,sizeof f); f.id=k.id; f.fd=o.fd; ioctl(kgsl,_IOWR(9,0x43,SsFence),&f); close(o.fd); }
// everything up to SEQ is on the screen
static void ss_done(SyncSource&k,int kgsl,uint64_t seq){ while(k.tail!=k.head&&k.at[k.tail&255].seq<=seq)ss_first(k,kgsl); }
// a fence that is finished once ss_done was told SEQ or more
static int ss_fence(SyncSource&k,int kgsl,uint64_t seq){ if(k.tail==k.head||k.at[(k.head-1)&255].seq!=seq){ SsFence f; memset(&f,0,sizeof f); f.id=k.id; f.fd=-1; if(ioctl(kgsl,_IOWR(9,0x42,SsFence),&f))return -1;
    fcntl(f.fd,F_SETFD,FD_CLOEXEC); if(k.head-k.tail==256)ss_first(k,kgsl); auto&n=k.at[k.head++&255]; n.seq=seq; n.fd=f.fd; } // 256 pictures behind: the oldest is let go, files are not endless
  return fcntl(k.at[(k.head-1)&255].fd,F_DUPFD_CLOEXEC,0); }
