#include "musl_thread_abi.h"
#include <psp2/kernel/threadmgr.h>
#include <errno.h>
/* A real Vita's thread UIDs look like 0x400501ab: bit 30 is set. Linux code
 * keeps flags above a TID's 30 bits (futex FUTEX_OWNER_DIED = 0x40000000,
 * Chromium/abseil tid-owned locks use the same bit as "waiters"), so a raw UID
 * made Cobalt's start-up lock look contended forever on hardware (02/12,
 * logs/NoRun: vb_sb_main parked in pthread_cond_wait at img+0x0209e370).
 * Vita3K hands out small UIDs, which is why it never showed there. */
int vb_abi_wrap_gettid(void) {
  SceUID id=sceKernelGetThreadId();
  if (id<0) { errno=ENOSYS; return -1; }
#ifdef VB_TID_SIM_RAW_HW
  return (int)((unsigned)id|0x40000000u); /* test only: Vita3K behaving like the old raw hardware UID */
#endif
  return (int)((unsigned)id&0x3FFFFFFFu);
}
/* back from a gettid() value (or a raw UID) to the SceUID */
int vb_tid_to_uid(int tid) {
  if (tid<=0) return tid;
  SceKernelThreadInfo info;
  info.size=sizeof(info);
  if (sceKernelGetThreadInfo((SceUID)tid,&info)>=0) return tid;
  int up=(int)((unsigned)tid|0x40000000u);
  info.size=sizeof(info);
  if (sceKernelGetThreadInfo((SceUID)up,&info)>=0) return up;
  int lo=(int)((unsigned)tid&0x3FFFFFFFu);
  info.size=sizeof(info);
  if (lo&&sceKernelGetThreadInfo((SceUID)lo,&info)>=0) return lo;
  return tid;
}
