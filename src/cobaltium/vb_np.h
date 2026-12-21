/* Force-included in the runtime's own C files (20/12): their pthread mutexes
 * and condition variables become the ones of vb_locks35.inc. newlib's lose
 * wakeups on a real Vita: an eventfd write left epoll_wait asleep for up to
 * 52 s (ftp-20261220b), which Vita3K never showed. */
#ifndef VB_NP_H
#define VB_NP_H
#include <pthread.h>
#include <stdint.h>
#include <time.h>
typedef struct{uint32_t w[6];}vb_np_mutex;   /* zeroed = a free normal mutex */
typedef struct{uint32_t w[12];}vb_np_cond;   /* only its address is used */
int vb_np_mutex_lock(vb_np_mutex*);int vb_np_mutex_trylock(vb_np_mutex*);int vb_np_mutex_unlock(vb_np_mutex*);
int vb_np_cond_signal(vb_np_cond*);int vb_np_cond_broadcast(vb_np_cond*);
int vb_np_cond_wait(vb_np_cond*,vb_np_mutex*);
int vb_np_cond_timedwait(vb_np_cond*,vb_np_mutex*,const struct timespec*); /* CLOCK_REALTIME */
static inline int vb_np_mutex_init(vb_np_mutex*m,const void*a){(void)a;*m=(vb_np_mutex){{0}};return 0;}
static inline int vb_np_mutex_destroy(vb_np_mutex*m){(void)m;return 0;}
static inline int vb_np_cond_init(vb_np_cond*c,const void*a){(void)a;*c=(vb_np_cond){{0}};return 0;}
static inline int vb_np_cond_destroy(vb_np_cond*c){(void)c;return 0;}
#undef PTHREAD_MUTEX_INITIALIZER
#undef PTHREAD_COND_INITIALIZER
#define PTHREAD_MUTEX_INITIALIZER {{0}}
#define PTHREAD_COND_INITIALIZER {{0}}
#define pthread_mutex_t vb_np_mutex
#define pthread_cond_t vb_np_cond
#define pthread_mutex_init vb_np_mutex_init
#define pthread_mutex_destroy vb_np_mutex_destroy
#define pthread_mutex_lock vb_np_mutex_lock
#define pthread_mutex_trylock vb_np_mutex_trylock
#define pthread_mutex_unlock vb_np_mutex_unlock
#define pthread_cond_init vb_np_cond_init
#define pthread_cond_destroy vb_np_cond_destroy
#define pthread_cond_wait vb_np_cond_wait
#define pthread_cond_timedwait vb_np_cond_timedwait
#define pthread_cond_signal vb_np_cond_signal
#define pthread_cond_broadcast vb_np_cond_broadcast
#endif
