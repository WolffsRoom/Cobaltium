#include "musl_time_abi.h"
#include <time.h>
#include <errno.h>

/* Explicit subset, no false emulation of unsupported native clocks. */
int vb_abi_wrap_clock_gettime(int musl_clock_id,vb_musl_timespec *mts) {
  if (!mts) { errno=EFAULT; return -1; }
  clockid_t clock_id;
  if (musl_clock_id==VB_MUSL_CLOCK_REALTIME) {
#ifdef CLOCK_REALTIME
    clock_id=CLOCK_REALTIME;
#else
    errno=ENOSYS;return -1;
#endif
  } else if(musl_clock_id==VB_MUSL_CLOCK_MONOTONIC) {
#ifdef CLOCK_MONOTONIC
    clock_id=CLOCK_MONOTONIC;
#else
    errno=ENOSYS;return -1;
#endif
  } else { errno=EINVAL;return -1; }

  struct timespec native={0};
  int rc=clock_gettime(clock_id,&native);
  if(rc!=0) return -1;
  if(native.tv_nsec<0||native.tv_nsec>=1000000000L) {
    errno=ERANGE;return -1;
  }
  mts->tv_sec=(int64_t)native.tv_sec;
  mts->tv_nsec=(int32_t)native.tv_nsec;
  mts->pad=0;
  return 0;
}
