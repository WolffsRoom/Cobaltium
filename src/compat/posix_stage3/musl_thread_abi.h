#ifndef VITABROWSER_MUSL_THREAD_ABI_H
#define VITABROWSER_MUSL_THREAD_ABI_H
#ifdef __cplusplus
extern "C" {
#endif
/* Linux gettid ABI: pid_t is 32 bits on ARMv7. This returns the
 * SceKernel thread ID as a unique thread identifier inside this process.
 * It is NOT a Linux kernel TID and has not been validated for signal APIs.
 */
int vb_abi_wrap_gettid(void); /* SceUID with bit 30 cleared (see .c) */
int vb_tid_to_uid(int tid);
#ifdef __cplusplus
}
#endif
#endif
