#ifndef VITABROWSER_MUSL_TIME_ABI_H
#define VITABROWSER_MUSL_TIME_ABI_H
#include <stdint.h>
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
/* Cobalt 27, ARMv7 musl_timespec is 16 bytes: signed 64-bit time_t,
 * signed 32-bit nanoseconds, 32-bit padding (little endian ARM ABI).
 * Source: starboard/shared/modular/starboard_layer_posix_time_abi_wrappers.h
 */
typedef struct {
  int64_t tv_sec;
  int32_t tv_nsec;
  int32_t pad;
} vb_musl_timespec;
_Static_assert(sizeof(vb_musl_timespec)==16, "ARM musl timespec size");
_Static_assert(offsetof(vb_musl_timespec,tv_nsec)==8, "ARM musl timespec nsec offset");
#define VB_MUSL_CLOCK_REALTIME 0
#define VB_MUSL_CLOCK_MONOTONIC 1

/* Validated isolated wrapper. Only realtime and monotonic are supported.
 * Returns -1 with errno for invalid or unsupported clocks.
 */
int vb_abi_wrap_clock_gettime(int musl_clock_id,vb_musl_timespec *mts);
#ifdef __cplusplus
}
#endif
#endif
