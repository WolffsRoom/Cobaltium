/* VitaBrowser stage 28: process/system information for Cobalt 27 (musl ARM).
 * Errors are written directly to the musl errno cell in Linux numbering. */
#include "musl_proc_abi.h"
#include "../errno_dns_stage26/musl_errno_abi.h"
#include <psp2/kernel/threadmgr.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/kernel/modulemgr.h>
#include <psp2/kernel/rng.h>
#include <pthread.h>
#include <string.h>
#include <stdio.h>

#define SET_ERR(e) (*vb_musl_errno_location()=(e))
#define VB_ENOENT 2
#define VB_ESRCH 3

static SceUID main_uid=-1;
static uint32_t main_stack=0;
static uint32_t memory_budget=0;
static unsigned char at_random[16];
static const char at_platform[]="v7l";
static pthread_once_t init_once=PTHREAD_ONCE_INIT;
static int init_rc=-1;

static void do_init(void){
  main_uid=sceKernelGetThreadId();
  SceKernelThreadInfo info;memset(&info,0,sizeof(info));info.size=sizeof(info);
  if(sceKernelGetThreadInfo(main_uid,&info)>=0&&info.stackSize>0)main_stack=(uint32_t)info.stackSize;
  SceKernelFreeMemorySizeInfo fi;memset(&fi,0,sizeof(fi));fi.size=sizeof(fi);
  if(sceKernelGetFreeMemorySize(&fi)>=0)memory_budget=(uint32_t)fi.size_user;
  init_rc=(sceKernelGetRandomNumber(at_random,sizeof(at_random))>=0&&main_stack&&memory_budget)?0:-1;
}
int vb_proc_init(void){pthread_once(&init_once,do_init);return init_rc;}

unsigned long vb_p_getauxval(unsigned long type){
  vb_proc_init();
  switch(type){
    case VB_AT_PAGESZ:return 4096;
    case VB_AT_CLKTCK:return 100;
    case VB_AT_SECURE:return 0;
    case VB_AT_HWCAP:
      return VB_HWCAP_HALF|VB_HWCAP_THUMB|VB_HWCAP_FAST_MULT|VB_HWCAP_VFP|VB_HWCAP_EDSP|
             VB_HWCAP_NEON|VB_HWCAP_VFPv3|VB_HWCAP_VFPD32;
    case VB_AT_HWCAP2:return 0; /* no AES/PMULL/SHA/CRC32 on Cortex-A9 */
    case VB_AT_RANDOM:return (unsigned long)(uintptr_t)at_random;
    case VB_AT_PLATFORM:return (unsigned long)(uintptr_t)at_platform;
    default:SET_ERR(VB_ENOENT);return 0; /* musl: unknown entry -> ENOENT */
  }
}
long vb_p_sysconf(int name){
  vb_proc_init();
  switch(name){
    case VB_SC_PAGESIZE:return 4096;
    case VB_SC_CLK_TCK:return 100;
    case VB_SC_OPEN_MAX:return 256; /* size of the VitaSDK newlib fd map (__vita_fdmap) */
    case VB_SC_THREAD_STACK_MIN:return 2048; /* musl PTHREAD_STACK_MIN, same check as stage 27 */
    case VB_SC_NPROCESSORS_CONF:return 4; /* Cortex-A9 MPCore x4 */
    case VB_SC_NPROCESSORS_ONLN:return 3; /* cores 0-2 schedulable by applications */
    case VB_SC_PHYS_PAGES:return (long)(512u*1024u*1024u/4096u); /* 512 MiB main LPDDR2 */
    case VB_SC_AVPHYS_PAGES:{
      SceKernelFreeMemorySizeInfo fi;memset(&fi,0,sizeof(fi));fi.size=sizeof(fi);
      if(sceKernelGetFreeMemorySize(&fi)<0){SET_ERR(VB_LINUX_EIO);return -1;}
      return (long)(fi.size_user/4096u);
    }
    case VB_SC_GETPW_R_SIZE_MAX:case VB_SC_GETGR_R_SIZE_MAX:
      return -1; /* POSIX: indeterminate, errno unchanged */
    default:SET_ERR(VB_LINUX_EINVAL);return -1;
  }
}
int vb_p_getpid(void){return (int)sceKernelGetProcessId();}
/* Single-user platform without credentials: one fixed identity (0). */
unsigned vb_p_getuid(void){return 0;}
unsigned vb_p_geteuid(void){return 0;}

int vb_p_getrlimit(int resource,vb_musl_rlimit*out){
  if(!out){SET_ERR(VB_LINUX_EFAULT);return -1;}
  vb_proc_init();
  switch(resource){
    case VB_RLIMIT_STACK: /* main thread stack reported by SceKernel */
      if(!main_stack){SET_ERR(VB_LINUX_EIO);return -1;}
      out->rlim_cur=out->rlim_max=main_stack;return 0;
    case VB_RLIMIT_NOFILE:out->rlim_cur=out->rlim_max=256;return 0;
    case VB_RLIMIT_CORE:out->rlim_cur=out->rlim_max=0;return 0; /* no core dumps */
    case VB_RLIMIT_AS:case VB_RLIMIT_DATA:
      /* No rlimit exists; the hard ceiling is the user memory the system
         reported free at process start. */
      if(!memory_budget){SET_ERR(VB_LINUX_EIO);return -1;}
      out->rlim_cur=out->rlim_max=memory_budget;return 0;
    default:SET_ERR(VB_LINUX_EINVAL);return -1;
  }
}
int vb_p_uname(vb_musl_utsname*u){
  if(!u){SET_ERR(VB_LINUX_EFAULT);return -1;}
  memset(u,0,sizeof(*u));
  strcpy(u->sysname,"PSVita");
  strcpy(u->nodename,"psvita");
  SceKernelSystemSwVersion v;memset(&v,0,sizeof(v));v.size=sizeof(v);
  if(sceKernelGetSystemSwVersion(&v)>=0&&v.versionString[0]){
    memcpy(u->release,v.versionString,sizeof(v.versionString));
    u->release[sizeof(v.versionString)]=0;
  }else strcpy(u->release,"unknown");
  strcpy(u->version,"VitaBrowser Cobalt27 loader");
  strcpy(u->machine,"armv7l");
  strcpy(u->domainname,"(none)");
  return 0;
}
ssize_t vb_p_getrandom(void*buf,size_t len,unsigned flags){
  if(flags&~(VB_GRND_NONBLOCK|VB_GRND_RANDOM|VB_GRND_INSECURE)){SET_ERR(VB_LINUX_EINVAL);return -1;}
  if(!buf&&len){SET_ERR(VB_LINUX_EFAULT);return -1;}
  if(len>33554431u)len=33554431u; /* Linux per-call cap */
  unsigned char*p=(unsigned char*)buf;size_t done=0;
  while(done<len){
    size_t n=len-done;if(n>64)n=64; /* sceKernelGetRandomNumber max 64 bytes */
    if(sceKernelGetRandomNumber(p+done,(SceSize)n)<0){
      if(done)break;
      SET_ERR(VB_LINUX_EIO);return -1;
    }
    done+=n;
  }
  return (ssize_t)done;
}
int vb_p_clock_nanosleep(int clk,int flags,const vb_musl_timespec*req,vb_musl_timespec*rem){
  (void)rem; /* only written on EINTR; no signals on the Vita */
  if(clk!=VB_MUSL_CLOCK_REALTIME&&clk!=VB_MUSL_CLOCK_MONOTONIC)
    return (clk==2||clk==3)?VB_LINUX_ENOTSUP:VB_LINUX_EINVAL; /* CPUTIME clocks */
  if(!req)return VB_LINUX_EFAULT;
  if(req->tv_nsec<0||req->tv_nsec>=1000000000||req->tv_sec<0)return VB_LINUX_EINVAL;
  if(flags&~VB_TIMER_ABSTIME)return VB_LINUX_EINVAL;
  int64_t left_us;
  if(flags&VB_TIMER_ABSTIME){
    for(;;){
      vb_musl_timespec now;
      if(vb_abi_wrap_clock_gettime(clk,&now)!=0)return VB_LINUX_EINVAL;
      int64_t ns=(req->tv_sec-now.tv_sec)*1000000000LL+(int64_t)(req->tv_nsec-now.tv_nsec);
      if(ns<=0)return 0;
      int64_t us=(ns+999)/1000;
      sceKernelDelayThread((SceUInt)(us>3600000000LL?3600000000LL:us));
    }
  }
  left_us=req->tv_sec*1000000LL+(req->tv_nsec+999)/1000;
  while(left_us>0){
    SceUInt step=(SceUInt)(left_us>3600000000LL?3600000000LL:left_us);
    sceKernelDelayThread(step);
    left_us-=step;
  }
  return 0;
}
int vb_p_sched_getaffinity(int pid,size_t size,void*mask){
  if(!mask){SET_ERR(VB_LINUX_EFAULT);return -1;}
  if(size<4){SET_ERR(VB_LINUX_EINVAL);return -1;}
  SceUID uid=sceKernelGetThreadId();
  if(pid!=0&&pid!=(int)uid&&pid!=(int)((unsigned)uid&0x3FFFFFFFu)&&pid!=vb_p_getpid()){SET_ERR(VB_ESRCH);return -1;}
  int native=sceKernelGetThreadCpuAffinityMask(uid);
  if(native<0){SET_ERR(VB_LINUX_EIO);return -1;}
  uint32_t cpus=((uint32_t)native>>16)&0xFu; /* SCE_KERNEL_CPU_MASK_USER_n = 1<<(16+n) */
  if(!cpus)cpus=0x7u; /* 0 = no restriction: any application core (0-2) */
  memset(mask,0,size);
  memcpy(mask,&cpus,4);
  return 0;
}
int vb_p_madvise(void*addr,size_t len,int advice){
  if((uintptr_t)addr&4095u){SET_ERR(VB_LINUX_EINVAL);return -1;}
  switch(advice){
    case 0:case 1:case 2:case 3:case VB_MADV_DONTNEED:case 8:case 10:case 11:case 16:case 17:break;
    default:SET_ERR(VB_LINUX_EINVAL);return -1;
  }
  if(!len)return 0;
  if(!vb_vm_range_mapped(addr,len)){SET_ERR(VB_LINUX_ENOMEM);return -1;}
  /* Private anonymous memory: after DONTNEED the next access must read zero.
     The pages stay committed (no partial decommit of a SceKernel memblock). */
  if(advice==VB_MADV_DONTNEED)memset(addr,0,(len+4095u)&~4095u);
  return 0; /* other values are advisory and have no required effect */
}
int vb_p_mincore(void*addr,size_t len,unsigned char*vec){
  if((uintptr_t)addr&4095u){SET_ERR(VB_LINUX_EINVAL);return -1;}
  if(!vec){SET_ERR(VB_LINUX_EFAULT);return -1;}
  if(!len)return 0;
  if(!vb_vm_range_mapped(addr,len)){SET_ERR(VB_LINUX_ENOMEM);return -1;}
  size_t pages=(len+4095u)/4096u;
  memset(vec,1,pages); /* memblock pages are committed: always resident */
  return 0;
}
int vb_p_msync(void*addr,size_t len,int flags){
  if((uintptr_t)addr&4095u){SET_ERR(VB_LINUX_EINVAL);return -1;}
  if(flags&~(VB_MS_ASYNC|VB_MS_INVALIDATE|VB_MS_SYNC)||
     (flags&(VB_MS_ASYNC|VB_MS_SYNC))==(VB_MS_ASYNC|VB_MS_SYNC)){SET_ERR(VB_LINUX_EINVAL);return -1;}
  if(!len)return 0;
  if(!vb_vm_range_mapped(addr,len)){SET_ERR(VB_LINUX_ENOMEM);return -1;}
  return 0; /* anonymous mappings only: nothing to write back */
}
