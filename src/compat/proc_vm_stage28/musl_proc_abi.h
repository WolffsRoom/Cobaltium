#ifndef VITABROWSER_MUSL_PROC_ABI_H
#define VITABROWSER_MUSL_PROC_ABI_H
/* Stage 28: process/system information imports of Cobalt 27 (musl ARMv7
 * constants) plus madvise/mincore/msync over the stage 7 mmap table.
 * Every value either comes from a Vita API or is a documented hardware /
 * ABI constant; unknown requests fail with the Linux error musl would give. */
#include <stdint.h>
#include <stddef.h>
#include <sys/types.h>
#include "../posix_stage3/musl_time_abi.h"
#ifdef __cplusplus
extern "C" {
#endif
#define VB_AT_PAGESZ 6
#define VB_AT_PLATFORM 15
#define VB_AT_HWCAP 16
#define VB_AT_CLKTCK 17
#define VB_AT_SECURE 23
#define VB_AT_RANDOM 25
#define VB_AT_HWCAP2 26
/* Linux ARM HWCAP bits for a Cortex-A9 MPCore with NEON/VFPv3-D32
 * (no IDIV, no VFPv4, no LPAE). */
#define VB_HWCAP_HALF 2u
#define VB_HWCAP_THUMB 4u
#define VB_HWCAP_FAST_MULT 16u
#define VB_HWCAP_VFP 64u
#define VB_HWCAP_EDSP 128u
#define VB_HWCAP_NEON 4096u
#define VB_HWCAP_VFPv3 8192u
#define VB_HWCAP_VFPD32 (1u<<19)
#define VB_SC_CLK_TCK 2
#define VB_SC_OPEN_MAX 4
#define VB_SC_PAGESIZE 30
#define VB_SC_GETGR_R_SIZE_MAX 69
#define VB_SC_GETPW_R_SIZE_MAX 70
#define VB_SC_THREAD_STACK_MIN 75
#define VB_SC_NPROCESSORS_CONF 83
#define VB_SC_NPROCESSORS_ONLN 84
#define VB_SC_PHYS_PAGES 85
#define VB_SC_AVPHYS_PAGES 86
#define VB_RLIMIT_DATA 2
#define VB_RLIMIT_STACK 3
#define VB_RLIMIT_CORE 4
#define VB_RLIMIT_NOFILE 7
#define VB_RLIMIT_AS 9
#define VB_RLIM_INFINITY (~0ULL)
#define VB_GRND_NONBLOCK 1
#define VB_GRND_RANDOM 2
#define VB_GRND_INSECURE 4
#define VB_TIMER_ABSTIME 1
#define VB_MADV_DONTNEED 4
#define VB_MS_ASYNC 1
#define VB_MS_INVALIDATE 2
#define VB_MS_SYNC 4
typedef struct{uint64_t rlim_cur,rlim_max;}vb_musl_rlimit;
typedef struct{char sysname[65],nodename[65],release[65],version[65],machine[65],domainname[65];}vb_musl_utsname;
_Static_assert(sizeof(vb_musl_rlimit)==16,"musl rlimit: 64-bit rlim_t");
_Static_assert(sizeof(vb_musl_utsname)==390,"musl utsname");

/* Must run once on the main thread before Cobalt code (records the main
 * thread stack for RLIMIT_STACK and the memory budget). */
int vb_proc_init(void);
unsigned long vb_p_getauxval(unsigned long type);
long vb_p_sysconf(int name);
int vb_p_getpid(void);
unsigned vb_p_getuid(void);
unsigned vb_p_geteuid(void);
int vb_p_getrlimit(int resource,vb_musl_rlimit*out);
int vb_p_uname(vb_musl_utsname*u);
ssize_t vb_p_getrandom(void*buf,size_t len,unsigned flags);
int vb_p_clock_nanosleep(int clk,int flags,const vb_musl_timespec*req,vb_musl_timespec*rem);
int vb_p_sched_getaffinity(int pid,size_t size,void*mask);
int vb_p_madvise(void*addr,size_t len,int advice);
int vb_p_mincore(void*addr,size_t len,unsigned char*vec);
int vb_p_msync(void*addr,size_t len,int flags);
/* VM helpers implemented in musl_vm28.c */
int vb_vm_range_mapped(void*addr,size_t len);
#ifdef __cplusplus
}
#endif
#endif
