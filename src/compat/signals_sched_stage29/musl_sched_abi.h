#ifndef VITABROWSER_MUSL_SCHED_ABI_H
#define VITABROWSER_MUSL_SCHED_ABI_H
/* Stage 29: setpriority, sched_setscheduler and prctl over SceKernel.
 *
 * Linux identifies threads by tid; here gettid() is the SceUID, so every
 * `who`/`pid` is a SceUID (0 = calling thread). Vita user priorities run
 * from 64 (highest) to 191 (lowest). Each thread keeps its native creation
 * priority (initPriority) as its nice-0 level:
 *   SCHED_OTHER/BATCH nice n (clamped to -20..19) -> base + n
 *   SCHED_IDLE                                   -> 191
 *   SCHED_FIFO/RR p (1..99)                      -> rt_low .. 64, where
 *     rt_low = main thread base - 21, so every real-time priority is above
 *     every nice level of a default thread.
 * The result is clamped to 64..191 and applied with
 * sceKernelChangeThreadPriority. */
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
#define VB_PRIO_PROCESS 0
#define VB_SCHED_OTHER 0
#define VB_SCHED_FIFO 1
#define VB_SCHED_RR 2
#define VB_SCHED_BATCH 3
#define VB_SCHED_IDLE 5
#define VB_SCHED_RESET_ON_FORK 0x40000000
#define VB_PR_GET_DUMPABLE 3
#define VB_PR_SET_DUMPABLE 4
#define VB_PR_SET_NAME 15
#define VB_PR_GET_NAME 16
#define VB_PR_SET_VMA 0x53564d41
#define VB_VITA_PRIO_HIGHEST 64
#define VB_VITA_PRIO_LOWEST 191
/* Only sched_priority is read: musl sched_param is 28 bytes with
   _REDIR_TIME64 and 48 without, the first field is the same in both. */
typedef struct{int32_t sched_priority;}vb_musl_sched_param_t;

int vb_sched_init(void); /* main thread, before Cobalt code */
int vb_q_setpriority(int which,unsigned who,int prio);                      /* -1 + errno */
int vb_q_sched_setscheduler(int pid,int policy,const vb_musl_sched_param_t*p); /* -1 + errno */
int vb_q_prctl(int option,...);                                             /* -1 + errno */
/* Hooks used by the stage 27 thread layer. */
int vb_sched_query(int uid,int*policy,int*prio);
void vb_sched_thread_exit(int uid);
/* Diagnostics */
int vb_sched_rt_low(void);
#ifdef __cplusplus
}
#endif
#endif
