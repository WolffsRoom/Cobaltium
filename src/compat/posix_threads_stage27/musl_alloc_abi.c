/* VitaBrowser stage 27: heap imports of Cobalt 27 mapped to the VitaSDK
 * newlib allocator (thread-safe through newlib's __malloc_lock). Starboard
 * registers these symbols directly (REGISTER_SYMBOL, no ABI wrapper); the
 * only translation needed is errno (ENOMEM/EINVAL are 12/22 in both ABIs,
 * still published through the musl cell) and posix_memalign/aligned_alloc
 * argument validation with musl semantics. Also semaphore errno thunks. */
#include "musl_alloc_abi.h"
#include "musl_pthread_abi.h"
#include "../errno_dns_stage26/musl_errno_abi.h"
#include <errno.h>
#include <malloc.h>
#include <stdlib.h>
#include <stdint.h>

static int pow2(size_t a){return a&&!(a&(a-1));}
void*vb_m_malloc(size_t n){void*p=malloc(n);if(!p&&n)vb_musl_errno_publish();return p;}
void*vb_m_calloc(size_t a,size_t b){void*p=calloc(a,b);if(!p&&a&&b)vb_musl_errno_publish();return p;}
void*vb_m_realloc(void*p,size_t n){void*q=realloc(p,n);if(!q&&n)vb_musl_errno_publish();return q;}
void vb_m_free(void*p){free(p);}
void*vb_m_aligned_alloc(size_t align,size_t n){
  if(!pow2(align)){*vb_musl_errno_location()=VB_LINUX_EINVAL;return NULL;}
  if(align<sizeof(void*))align=sizeof(void*);
  void*p=memalign(align,n);
  if(!p)*vb_musl_errno_location()=VB_LINUX_ENOMEM;
  return p;
}
int vb_m_posix_memalign(void**out,size_t align,size_t n){
  if(!out)return VB_LINUX_EINVAL;
  if(!pow2(align)||align%sizeof(void*))return VB_LINUX_EINVAL;
  void*p=memalign(align,n);
  if(!p)return VB_LINUX_ENOMEM;
  *out=p;return 0;
}
size_t vb_m_malloc_usable_size(void*p){return p?malloc_usable_size(p):0;}

int vb_t_sem_init(vb_musl_sem_t*s,int ps,unsigned v){int r=vb_sem_init(s,ps,v);if(r<0)vb_musl_errno_publish();return r;}
int vb_t_sem_destroy(vb_musl_sem_t*s){int r=vb_sem_destroy(s);if(r<0)vb_musl_errno_publish();return r;}
int vb_t_sem_post(vb_musl_sem_t*s){int r=vb_sem_post(s);if(r<0)vb_musl_errno_publish();return r;}
int vb_t_sem_wait(vb_musl_sem_t*s){int r=vb_sem_wait(s);if(r<0)vb_musl_errno_publish();return r;}
int vb_t_sem_timedwait(vb_musl_sem_t*s,const vb_musl_timespec*t){int r=vb_sem_timedwait(s,t);if(r<0)vb_musl_errno_publish();return r;}
int vb_t_sched_yield(void){int r=vb_sched_yield();if(r<0)vb_musl_errno_publish();return r;}
