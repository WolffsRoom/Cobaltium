/* 20/12: kernel semaphore budget. Both real-Vita core dumps of 17/12 stopped
   at 1996/1997 semaphores: past that sceKernelCreateSema fails, newlib's
   pthread_cond_init fails, and Chromium's waits returned an error at once with
   the mutex still held (frozen dots). Vita3K has no such limit:
   -DVB_SEMA_LIMIT=1950 makes it fail the same way. Linked with --wrap, so
   libpthread.a is counted too; semaphores of system modules are not. */
#include <psp2/kernel/threadmgr.h>
#include <psp2/io/fcntl.h>
#include <stdio.h>
#ifndef VB_SEMA_LIMIT
#define VB_SEMA_LIMIT 0
#endif
volatile int vb_sema_live=0,vb_sema_peak=0;volatile unsigned vb_sema_fail=0,vb_sema_fail_rc=0;
volatile int vb_sema_fail_live=0;
extern SceUID __real_sceKernelCreateSema(const char*,SceUInt,int,int,SceKernelSemaOptParam*);
extern int __real_sceKernelDeleteSema(SceUID);
SceUID __wrap_sceKernelCreateSema(const char*n,SceUInt a,int i,int m,SceKernelSemaOptParam*o){
  SceUID r;
  if(VB_SEMA_LIMIT&&vb_sema_live>=VB_SEMA_LIMIT)r=(SceUID)0x80020005;
  else r=__real_sceKernelCreateSema(n,a,i,m,o);
  if(r<0){if(__sync_fetch_and_add(&vb_sema_fail,1)==0){vb_sema_fail_rc=(unsigned)r;vb_sema_fail_live=vb_sema_live;}return r;}
  int v=__sync_add_and_fetch(&vb_sema_live,1);if(v>vb_sema_peak)vb_sema_peak=v;
  return r;
}
int __wrap_sceKernelDeleteSema(SceUID u){int r=__real_sceKernelDeleteSema(u);if(r>=0)__sync_fetch_and_sub(&vb_sema_live,1);return r;}
int __attribute__((weak)) vb_locks_stats(char*b,int n){(void)b;(void)n;return 0;}
void vb_kobj_dump(void){
  static char b[768];
  int n=snprintf(b,sizeof b,"sema_live=%d sema_peak=%d sema_fail=%u first_fail_rc=0x%x first_fail_live=%d limit_sim=%d\n",vb_sema_live,vb_sema_peak,vb_sema_fail,vb_sema_fail_rc,vb_sema_fail_live,VB_SEMA_LIMIT);
  n+=vb_locks_stats(b+n,(int)sizeof b-n);
  SceUID f=sceIoOpen("ux0:data/vitabrowser/kobj.log",SCE_O_WRONLY|SCE_O_CREAT|SCE_O_TRUNC,0666);if(f>=0){sceIoWrite(f,b,n);sceIoClose(f);}
}
