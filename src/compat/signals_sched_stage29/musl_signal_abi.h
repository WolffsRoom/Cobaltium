#ifndef VITABROWSER_MUSL_SIGNAL_ABI_H
#define VITABROWSER_MUSL_SIGNAL_ABI_H
/* Stage 29: POSIX signals and scheduling imports of Cobalt 27 (musl ARMv7).
 *
 * The Vita kernel has no POSIX signals: nothing outside this process can
 * raise one, and hardware faults never become SIGSEGV/SIGBUS. The only
 * signal source is pthread_kill from inside the process, so this layer
 * implements the full in-process model:
 *  - a process-wide action table (sigaction/signal, musl layout, 140 bytes);
 *  - a per-thread blocked mask and pending set (pthread_sigmask);
 *  - pthread_kill to the calling thread delivers before returning when the
 *    signal is not blocked (POSIX requirement for self-directed signals);
 *  - pthread_kill to another thread marks it pending and wakes it if it is
 *    in pause(); delivery happens at the target's next delivery point:
 *    pause, pthread_sigmask, sigaction, or vb_sig_poll (the Starboard event
 *    loop will call it). There is no asynchronous interruption of a
 *    running thread: that needs kernel support the Vita does not give.
 * Default actions: ignore (CHLD, CONT, URG, WINCH), stop (STOP, TSTP, TTIN,
 * TTOU: the receiving thread waits for SIGCONT), otherwise terminate the
 * process with sceKernelExitProcess(128+sig). */
#include <stdint.h>
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
#define VB_NSIG 65
#define VB_SIGKILL 9
#define VB_SIGUSR1 10
#define VB_SIGUSR2 12
#define VB_SIGPIPE 13
#define VB_SIGTERM 15
#define VB_SIGCHLD 17
#define VB_SIGCONT 18
#define VB_SIGSTOP 19
#define VB_SIGPROF 27
#define VB_SIG_BLOCK 0
#define VB_SIG_UNBLOCK 1
#define VB_SIG_SETMASK 2
#define VB_SA_SIGINFO 4u
#define VB_SA_ONSTACK 0x08000000u
#define VB_SA_RESTART 0x10000000u
#define VB_SA_NODEFER 0x40000000u
#define VB_SA_RESETHAND 0x80000000u
#define VB_SI_TKILL (-6)
#define VB_SIG_DFL ((void*)0)
#define VB_SIG_IGN ((void*)1)
#define VB_SIG_ERR ((void*)-1)
typedef struct{unsigned long bits[32];}vb_musl_sigset;              /* 128 B */
typedef struct{
  void*handler; /* sa_handler / sa_sigaction union */
  vb_musl_sigset mask;
  int flags;
  void(*restorer)(void);
}vb_musl_sigaction;                                                  /* 140 B */
typedef struct{
  int si_signo,si_errno,si_code;
  int si_pid;unsigned si_uid; /* SI_TKILL / SI_USER fields */
  int pad[27];
}vb_musl_siginfo;                                                    /* 128 B */
_Static_assert(sizeof(vb_musl_sigset)==128,"musl sigset_t");
_Static_assert(sizeof(vb_musl_sigaction)==140,"musl struct sigaction ARM");
_Static_assert(sizeof(vb_musl_siginfo)==128,"musl siginfo_t");

int vb_s_sigaction(int sig,const vb_musl_sigaction*act,vb_musl_sigaction*old); /* -1 + errno */
void*vb_s_signal(int sig,void*handler);                                       /* SIG_ERR + errno */
int vb_s_pthread_sigmask(int how,const vb_musl_sigset*set,vb_musl_sigset*old); /* error code */
int vb_s_pthread_kill(uint32_t thread,int sig);                                /* error code */
int vb_s_pause(void);                                                          /* -1, EINTR */
/* Delivers pending unblocked signals of the calling thread; returns count. */
int vb_sig_poll(void);
/* Diagnostics: per-thread signal records alive. */
unsigned vb_sig_live_states(void);
#ifdef __cplusplus
}
#endif
#endif
