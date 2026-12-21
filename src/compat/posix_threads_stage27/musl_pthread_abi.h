#ifndef VITABROWSER_MUSL_PTHREAD_ABI_H
#define VITABROWSER_MUSL_PTHREAD_ABI_H
/* Stage 27: musl ARMv7 pthread/semaphore ABI on top of the VitaSDK
 * pthread library (pthread-embedded, all native handles are 4-byte
 * pointers) and SceKernel thread information.
 *
 * musl 32-bit storage sizes (alltypes.h): pthread_t 4, pthread_attr_t 36,
 * pthread_mutex_t 24, pthread_mutexattr_t 4, pthread_cond_t 48,
 * pthread_condattr_t 4, pthread_rwlock_t 32, pthread_key_t 4,
 * pthread_once_t 4, sem_t 16. musl static initializers are all-zero, so a
 * zero first word means "not yet created" and is created lazily with CAS.
 * Functions return Linux error numbers (EBUSY=16, EDEADLK=35,
 * ETIMEDOUT=110); sem_* return -1 and set errno (newlib, thunked). */
#include <stdint.h>
#include <stddef.h>
#include "../posix_stage3/musl_time_abi.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct{uint32_t w[9];}vb_musl_pthread_attr_t;
typedef struct{uint32_t w[6];}vb_musl_pthread_mutex_t;
typedef struct{uint32_t attr;}vb_musl_pthread_mutexattr_t;
typedef struct{uint32_t w[12];}vb_musl_pthread_cond_t;
typedef struct{uint32_t attr;}vb_musl_pthread_condattr_t;
typedef struct{uint32_t w[8];}vb_musl_pthread_rwlock_t;
typedef struct{uint32_t w[4];}vb_musl_sem_t;
typedef uint32_t vb_musl_pthread_t;
typedef uint32_t vb_musl_pthread_key_t;
typedef int32_t vb_musl_pthread_once_t;
typedef struct{int32_t sched_priority;int32_t reserved[11];}vb_musl_sched_param;
_Static_assert(sizeof(vb_musl_pthread_attr_t)==36,"attr");
_Static_assert(sizeof(vb_musl_pthread_mutex_t)==24,"mutex");
_Static_assert(sizeof(vb_musl_pthread_cond_t)==48,"cond");
_Static_assert(sizeof(vb_musl_pthread_rwlock_t)==32,"rwlock");
_Static_assert(sizeof(vb_musl_sem_t)==16,"sem");
#define VB_PTHREAD_CREATE_JOINABLE 0
#define VB_PTHREAD_CREATE_DETACHED 1
#define VB_PTHREAD_MUTEX_NORMAL 0
#define VB_PTHREAD_MUTEX_RECURSIVE 1
#define VB_PTHREAD_MUTEX_ERRORCHECK 2
#define VB_PTHREAD_STACK_MIN 2048
#define VB_PTHREAD_DEFAULT_STACK (256u*1024u)
#define VB_PTHREAD_NATIVE_STACK_MIN (16u*1024u)

int vb_pt_attr_init(vb_musl_pthread_attr_t*a);
int vb_pt_attr_destroy(vb_musl_pthread_attr_t*a);
int vb_pt_attr_setstacksize(vb_musl_pthread_attr_t*a,size_t n);
int vb_pt_attr_getstacksize(const vb_musl_pthread_attr_t*a,size_t*n);
int vb_pt_attr_setdetachstate(vb_musl_pthread_attr_t*a,int s);
int vb_pt_attr_getstack(const vb_musl_pthread_attr_t*a,void**addr,size_t*n);
int vb_pt_create(vb_musl_pthread_t*t,const vb_musl_pthread_attr_t*a,void*(*fn)(void*),void*arg);
int vb_pt_join(vb_musl_pthread_t t,void**res);
int vb_pt_detach(vb_musl_pthread_t t);
vb_musl_pthread_t vb_pt_self(void);
int vb_pt_getattr_np(vb_musl_pthread_t t,vb_musl_pthread_attr_t*a);
int vb_pt_setname_np(vb_musl_pthread_t t,const char*name);
int vb_pt_getname_np(vb_musl_pthread_t t,char*buf,size_t len);
int vb_pt_getschedparam(vb_musl_pthread_t t,int*policy,vb_musl_sched_param*p);
int vb_pt_key_create(vb_musl_pthread_key_t*k,void(*dtor)(void*));
int vb_pt_key_delete(vb_musl_pthread_key_t k);
void*vb_pt_getspecific(vb_musl_pthread_key_t k);
int vb_pt_setspecific(vb_musl_pthread_key_t k,const void*v);
int vb_pt_once(vb_musl_pthread_once_t*o,void(*fn)(void));
int vb_pt_mutexattr_init(vb_musl_pthread_mutexattr_t*a);
int vb_pt_mutexattr_destroy(vb_musl_pthread_mutexattr_t*a);
int vb_pt_mutexattr_settype(vb_musl_pthread_mutexattr_t*a,int type);
int vb_pt_mutex_init(vb_musl_pthread_mutex_t*m,const vb_musl_pthread_mutexattr_t*a);
int vb_pt_mutex_destroy(vb_musl_pthread_mutex_t*m);
int vb_pt_mutex_lock(vb_musl_pthread_mutex_t*m);
int vb_pt_mutex_trylock(vb_musl_pthread_mutex_t*m);
int vb_pt_mutex_unlock(vb_musl_pthread_mutex_t*m);
int vb_pt_condattr_init(vb_musl_pthread_condattr_t*a);
int vb_pt_condattr_destroy(vb_musl_pthread_condattr_t*a);
int vb_pt_condattr_setclock(vb_musl_pthread_condattr_t*a,int clk);
int vb_pt_cond_init(vb_musl_pthread_cond_t*c,const vb_musl_pthread_condattr_t*a);
int vb_pt_cond_destroy(vb_musl_pthread_cond_t*c);
int vb_pt_cond_signal(vb_musl_pthread_cond_t*c);
int vb_pt_cond_broadcast(vb_musl_pthread_cond_t*c);
int vb_pt_cond_wait(vb_musl_pthread_cond_t*c,vb_musl_pthread_mutex_t*m);
int vb_pt_cond_timedwait(vb_musl_pthread_cond_t*c,vb_musl_pthread_mutex_t*m,const vb_musl_timespec*abs);
int vb_pt_rwlock_init(vb_musl_pthread_rwlock_t*l,const void*attr);
int vb_pt_rwlock_destroy(vb_musl_pthread_rwlock_t*l);
int vb_pt_rwlock_rdlock(vb_musl_pthread_rwlock_t*l);
int vb_pt_rwlock_wrlock(vb_musl_pthread_rwlock_t*l);
int vb_pt_rwlock_unlock(vb_musl_pthread_rwlock_t*l);
int vb_sem_init(vb_musl_sem_t*s,int pshared,unsigned value);
int vb_sem_destroy(vb_musl_sem_t*s);
int vb_sem_post(vb_musl_sem_t*s);
int vb_sem_wait(vb_musl_sem_t*s);
int vb_sem_timedwait(vb_musl_sem_t*s,const vb_musl_timespec*abs);
int vb_sched_yield(void);
/* Stage 29 integration. vb_pt_lookup: 0 and the native SceUID/finished
 * flag for a live record, ESRCH(3) otherwise. The two hooks are weak: when
 * no signal/scheduler layer is linked they resolve to 0 and are skipped. */
int vb_pt_lookup(vb_musl_pthread_t t,int*uid,int*finished);
extern void vb_thread_exit_hook(vb_musl_pthread_t t,int uid) __attribute__((weak));
extern int vb_sched_query(int uid,int*policy,int*prio) __attribute__((weak));
/* Diagnostics */
unsigned vb_pt_live_records(void);
#ifdef __cplusplus
}
#endif
#endif
