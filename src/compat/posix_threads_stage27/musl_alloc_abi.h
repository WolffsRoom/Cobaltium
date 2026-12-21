#ifndef VITABROWSER_MUSL_ALLOC_ABI_H
#define VITABROWSER_MUSL_ALLOC_ABI_H
#include <stddef.h>
#include "musl_pthread_abi.h"
void*vb_m_malloc(size_t n);
void*vb_m_calloc(size_t a,size_t b);
void*vb_m_realloc(void*p,size_t n);
void vb_m_free(void*p);
void*vb_m_aligned_alloc(size_t align,size_t n);
int vb_m_posix_memalign(void**out,size_t align,size_t n);
size_t vb_m_malloc_usable_size(void*p);
int vb_t_sem_init(vb_musl_sem_t*s,int ps,unsigned v);
int vb_t_sem_destroy(vb_musl_sem_t*s);
int vb_t_sem_post(vb_musl_sem_t*s);
int vb_t_sem_wait(vb_musl_sem_t*s);
int vb_t_sem_timedwait(vb_musl_sem_t*s,const vb_musl_timespec*t);
int vb_t_sched_yield(void);
#endif
