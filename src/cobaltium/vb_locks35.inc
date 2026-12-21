/* ---- locks without a kernel object per instance (20/12) ----
 * A real Vita refuses new semaphores at ~2000 per system; newlib uses one per
 * mutex and five per condition variable, and Chromium has thousands of both.
 * Here a mutex/rwlock is a word in the musl object and a condition variable
 * has no state but its clock. A thread that must block takes a semaphore from
 * a shared pool for that wait only and queues a node (on its own stack) under
 * the address it waits for, as futexes do. Semaphores needed = threads blocked
 * at the same time.
 * Musl words: mutex w[0] musl _m_type of a static initializer, w[1] MAGIC|type,
 * w[2] 0 free / 1 locked / 2 locked and maybe waited for, w[3] owner, w[4]
 * recursion. cond w[1] MAGIC|clock. rwlock w[2] readers, or ~0 for a writer. */
volatile unsigned vb_lk_parks=0,vb_lk_pool_fail=0,vb_lk_wait_err=0,vb_lk_cond_waits=0,vb_lk_cond_timeouts=0;
typedef struct VbPark{struct VbPark*next;volatile uint32_t*addr;SceUID sema;int queued;}VbPark;
typedef struct{volatile uint32_t lock;VbPark*head,*tail;}VbBucket;
#define VB_LK_BUCKETS 64u
static VbBucket vb_lk_b[VB_LK_BUCKETS];
static volatile uint32_t vb_lk_pool_lock;static SceUID vb_lk_pool[512];static int vb_lk_pool_n;
volatile int vb_lk_pool_made=0;
/* held for a few instructions; sleeping (not yielding) after a while lets a
   preempted lower-priority holder run */
static void lk_spin(volatile uint32_t*l){
  for(unsigned n=0;__atomic_exchange_n(l,1,__ATOMIC_ACQUIRE);)if(++n>100)sceKernelDelayThread(50);
}
static void lk_unspin(volatile uint32_t*l){__atomic_store_n(l,0,__ATOMIC_RELEASE);}
static VbBucket*lk_bucket(volatile uint32_t*a){uint32_t x=(uint32_t)(uintptr_t)a;return &vb_lk_b[((x>>2)^(x>>8)^(x>>14))%VB_LK_BUCKETS];}
static SceUID lk_sema_get(void){
  SceUID s=0;lk_spin(&vb_lk_pool_lock);if(vb_lk_pool_n)s=vb_lk_pool[--vb_lk_pool_n];lk_unspin(&vb_lk_pool_lock);
  if(s)return s;
  s=sceKernelCreateSema("VB_park",0,0,1,NULL);
  if(s<0){__sync_fetch_and_add(&vb_lk_pool_fail,1);return 0;}
  __sync_fetch_and_add(&vb_lk_pool_made,1);return s;
}
static void lk_sema_put(SceUID s){
  lk_spin(&vb_lk_pool_lock);int ok=vb_lk_pool_n<512;if(ok)vb_lk_pool[vb_lk_pool_n++]=s;lk_unspin(&vb_lk_pool_lock);
  if(!ok)sceKernelDeleteSema(s);
}
/* Queue the caller under addr. expect!=NULL: only while *addr==*expect. */
static int lk_prepare(VbPark*p,volatile uint32_t*addr,const uint32_t*expect){
  p->next=NULL;p->addr=addr;p->queued=0;p->sema=lk_sema_get();
  if(!p->sema)return 0;
  VbBucket*b=lk_bucket(addr);lk_spin(&b->lock);
  if(expect&&__atomic_load_n(addr,__ATOMIC_SEQ_CST)!=*expect){lk_unspin(&b->lock);lk_sema_put(p->sema);return 0;}
  p->queued=1;if(b->tail)b->tail->next=p;else b->head=p;b->tail=p;
  lk_unspin(&b->lock);return 1;
}
/* 0: woken, 1: timed out. us<0: no limit. */
static int lk_sleep(VbPark*p,int64_t us){
  __sync_fetch_and_add(&vb_lk_parks,1);
  SceUInt t=us>0x7fffffffLL?0x7fffffffu:(SceUInt)(us<1?1:us);
  int rc=sceKernelWaitSema(p->sema,1,us<0?NULL:&t),timedout=0;
  if(rc<0){
    if(rc!=(int)SCE_KERNEL_ERROR_WAIT_TIMEOUT){__sync_fetch_and_add(&vb_lk_wait_err,1);sceKernelDelayThread(1000);}
    VbBucket*b=lk_bucket(p->addr);lk_spin(&b->lock);
    if(p->queued){
      VbPark*prev=NULL,*q=b->head;while(q&&q!=p){prev=q;q=q->next;}
      if(q){if(prev)prev->next=p->next;else b->head=p->next;if(b->tail==p)b->tail=prev;}
      p->queued=0;timedout=1;
    }
    lk_unspin(&b->lock);
    /* already taken off the queue: its signal is on the way, consume it */
    if(!timedout)while(sceKernelWaitSema(p->sema,1,NULL)<0)sceKernelDelayThread(1000);
  }
  lk_sema_put(p->sema);return timedout;
}
/* addr is only a key here: the object may already be freed */
static void lk_wake(volatile uint32_t*addr,int all){
  VbBucket*b=lk_bucket(addr);VbPark*out=NULL,**oe=&out,*prev=NULL,*q;
  lk_spin(&b->lock);
  for(q=b->head;q;){
    VbPark*nx=q->next;
    if(q->addr==addr){
      if(prev)prev->next=nx;else b->head=nx;
      if(b->tail==q)b->tail=prev;
      q->queued=0;q->next=NULL;*oe=q;oe=&q->next;
      if(!all)break;
    }else prev=q;
    q=nx;
  }
  lk_unspin(&b->lock);
  while(out){VbPark*nx=out->next;SceUID s=out->sema;sceKernelSignalSema(s,1);out=nx;} /* node is gone after the signal */
}

/* ---- mutexes ---- */
volatile uint32_t vb_pt_typed_inits=0,vb_pt_bad_count=0,vb_pt_bad_addr=0,vb_pt_bad_lr=0,vb_pt_bad_w[6];
int vb_pt_mutexattr_init(vb_musl_pthread_mutexattr_t*a){a->attr=0;return 0;}
int vb_pt_mutexattr_destroy(vb_musl_pthread_mutexattr_t*a){(void)a;return 0;}
int vb_pt_mutexattr_settype(vb_musl_pthread_mutexattr_t*a,int type){
  if((unsigned)type>2)return LX(EINVAL);
  a->attr=(a->attr&~3u)|(unsigned)type;return 0;
}
/* type, or -1 when the words were written by someone else (use after free) */
static int mutex_type(vb_musl_pthread_mutex_t*m,uint32_t lr){
  uint32_t w0=m->w[0],w1=m->w[1];int type=-1;
  if((w1&0xFFFFFF00u)==MAGIC_MUTEX)type=(int)(w1&3u);
  else if(w0<16u&&!w1)type=(int)(w0&3u);
  if(type==3)type=VB_PTHREAD_MUTEX_NORMAL;
  if(type<0||__atomic_load_n(&m->w[2],__ATOMIC_RELAXED)>2u){
    if(!vb_pt_bad_count){vb_pt_bad_addr=(uint32_t)(uintptr_t)m;vb_pt_bad_lr=lr;for(int i=0;i<6;i++)vb_pt_bad_w[i]=m->w[i];}
    vb_pt_bad_count++;return -1;
  }
  return type;
}
static void mutex_acquire(vb_musl_pthread_mutex_t*m){
  volatile uint32_t*s=&m->w[2];uint32_t e=0;
  if(__atomic_compare_exchange_n(s,&e,1,0,__ATOMIC_ACQUIRE,__ATOMIC_RELAXED))return;
  for(int i=0;i<60;i++){
    e=0;if(__atomic_load_n(s,__ATOMIC_RELAXED)==0&&__atomic_compare_exchange_n(s,&e,1,0,__ATOMIC_ACQUIRE,__ATOMIC_RELAXED))return;
  }
  void*_if=vb_inflight_begin("mutex_lock",(uint32_t)(uintptr_t)m);
  const uint32_t two=2;
  while(__atomic_exchange_n(s,2,__ATOMIC_SEQ_CST)!=0){
    VbPark p;
    if(lk_prepare(&p,s,&two))lk_sleep(&p,-1);
    else if(!p.sema)sceKernelDelayThread(500); /* pool empty and kernel full: poll */
  }
  vb_inflight_end(_if);
}
static void mutex_release(vb_musl_pthread_mutex_t*m){
  volatile uint32_t*s=&m->w[2];
  if(__atomic_exchange_n(s,0,__ATOMIC_SEQ_CST)==2)lk_wake(s,0);
}
int vb_pt_mutex_init(vb_musl_pthread_mutex_t*m,const vb_musl_pthread_mutexattr_t*a){
  memset(m,0,sizeof(*m));m->w[1]=MAGIC_MUTEX|(a?(a->attr&3u):0u);return 0;
}
int vb_pt_mutex_destroy(vb_musl_pthread_mutex_t*m){
  int t=mutex_type(m,(uint32_t)(uintptr_t)__builtin_return_address(0));if(t<0)return LX(EINVAL);
  if(__atomic_load_n(&m->w[2],__ATOMIC_ACQUIRE))return LX(EBUSY);
  memset(m,0,sizeof(*m));return 0;
}
int vb_pt_mutex_lock(vb_musl_pthread_mutex_t*m){
  int t=mutex_type(m,(uint32_t)(uintptr_t)__builtin_return_address(0));if(t<0)return LX(EINVAL);
  if(t==VB_PTHREAD_MUTEX_NORMAL){mutex_acquire(m);return 0;}
  uint32_t me=(uint32_t)sceKernelGetThreadId();
  if(__atomic_load_n(&m->w[3],__ATOMIC_RELAXED)==me){
    if(t==VB_PTHREAD_MUTEX_ERRORCHECK)return LX(EDEADLK);
    m->w[4]++;return 0;
  }
  mutex_acquire(m);m->w[4]=1;__atomic_store_n(&m->w[3],me,__ATOMIC_RELAXED);return 0;
}
int vb_pt_mutex_trylock(vb_musl_pthread_mutex_t*m){
  int t=mutex_type(m,(uint32_t)(uintptr_t)__builtin_return_address(0));if(t<0)return LX(EINVAL);
  uint32_t me=t?(uint32_t)sceKernelGetThreadId():0,e=0;
  if(t==VB_PTHREAD_MUTEX_RECURSIVE&&__atomic_load_n(&m->w[3],__ATOMIC_RELAXED)==me){m->w[4]++;return 0;}
  if(!__atomic_compare_exchange_n(&m->w[2],&e,1,0,__ATOMIC_ACQUIRE,__ATOMIC_RELAXED))return LX(EBUSY);
  if(t){m->w[4]=1;__atomic_store_n(&m->w[3],me,__ATOMIC_RELAXED);}
  return 0;
}
int vb_pt_mutex_unlock(vb_musl_pthread_mutex_t*m){
  int t=mutex_type(m,(uint32_t)(uintptr_t)__builtin_return_address(0));if(t<0)return LX(EINVAL);
  if(t){
    if(__atomic_load_n(&m->w[3],__ATOMIC_RELAXED)!=(uint32_t)sceKernelGetThreadId())return LX(EPERM);
    if(--m->w[4])return 0;
    __atomic_store_n(&m->w[3],0,__ATOMIC_RELAXED);
  }else if(!__atomic_load_n(&m->w[2],__ATOMIC_RELAXED))return LX(EPERM);
  mutex_release(m);return 0;
}

/* ---- condition variables ---- */
int vb_pt_condattr_init(vb_musl_pthread_condattr_t*a){a->attr=VB_MUSL_CLOCK_REALTIME;return 0;}
int vb_pt_condattr_destroy(vb_musl_pthread_condattr_t*a){(void)a;return 0;}
int vb_pt_condattr_setclock(vb_musl_pthread_condattr_t*a,int clk){
  if(clk!=VB_MUSL_CLOCK_REALTIME&&clk!=VB_MUSL_CLOCK_MONOTONIC)return LX(EINVAL);
  a->attr=(a->attr&0x80000000u)|(uint32_t)clk;return 0;
}
int vb_pt_cond_init(vb_musl_pthread_cond_t*c,const vb_musl_pthread_condattr_t*a){
  memset(c,0,sizeof(*c));c->w[1]=MAGIC_COND|(a?(a->attr&0xFFu):VB_MUSL_CLOCK_REALTIME);return 0;
}
int vb_pt_cond_destroy(vb_musl_pthread_cond_t*c){memset(c,0,sizeof(*c));return 0;}
int vb_pt_cond_signal(vb_musl_pthread_cond_t*c){__sync_synchronize();lk_wake(&c->w[0],0);return 0;}
int vb_pt_cond_broadcast(vb_musl_pthread_cond_t*c){__sync_synchronize();lk_wake(&c->w[0],1);return 0;}
/* Queued before the mutex is released, so no signal is lost and the condition
   variable is not touched again (its owner may free it). 0 woken, 1 timeout,
   else an errno. */
static int cond_block(vb_musl_pthread_cond_t*c,vb_musl_pthread_mutex_t*m,int64_t us,const char*what){
  int t=mutex_type(m,(uint32_t)(uintptr_t)__builtin_return_address(0));if(t<0)return EINVAL;
  uint32_t depth=0,me=0;
  if(t){me=(uint32_t)sceKernelGetThreadId();if(m->w[3]!=me)return EPERM;depth=m->w[4];}
  __sync_fetch_and_add(&vb_lk_cond_waits,1);
  VbPark p;int queued=lk_prepare(&p,&c->w[0],NULL),to=0;
  if(t){m->w[4]=0;__atomic_store_n(&m->w[3],0,__ATOMIC_RELAXED);}
  mutex_release(m);
  void*_if=vb_inflight_begin(what,(uint32_t)(uintptr_t)c);
  if(queued)to=lk_sleep(&p,us);else sceKernelDelayThread(1000); /* no semaphore left: spurious wakeup, mutex was released */
  vb_inflight_end(_if);
  mutex_acquire(m);
  if(t){m->w[4]=depth;__atomic_store_n(&m->w[3],me,__ATOMIC_RELAXED);}
  if(to)__sync_fetch_and_add(&vb_lk_cond_timeouts,1);
  return to;
}
/* Stage 35 browser menu: the GPU thread (vb_gl_tid, recorded by
   eglSwapBuffers) also draws the native menu while Chromium has nothing to
   draw. While vb_gl_idle_hook(0) says the menu needs frames, its untimed
   waits become 33 ms waits; on a timeout it draws one frame
   (vb_gl_idle_hook(1)) and returns 0, which pthread_cond_wait callers treat
   as a spurious wakeup (they check their predicate again). */
int(*volatile vb_gl_idle_hook)(int)=0;
volatile int vb_gl_tid=0;
static int cond_ui(void){int(*h)(int)=vb_gl_idle_hook;return h&&vb_gl_tid&&sceKernelGetThreadId()==vb_gl_tid&&h(0);}
int vb_pt_cond_wait(vb_musl_pthread_cond_t*c,vb_musl_pthread_mutex_t*m){
  int ui=cond_ui(),rc=cond_block(c,m,ui?33000:-1,ui?"cond_wait_ui":"cond_wait");
  if(rc==1&&ui){vb_gl_idle_hook(1);return 0;}
  return rc>1?LX(rc):0;
}
static int cond_left(int clk,const vb_musl_timespec*abs,int64_t*us){
  vb_musl_timespec now;if(vb_abi_wrap_clock_gettime(clk,&now)!=0)return -1;
  int64_t s=abs->tv_sec-now.tv_sec;if(s>1000000000LL)s=1000000000LL;if(s<-1000000000LL)s=-1000000000LL;
  *us=(s*1000000000LL+(int64_t)(abs->tv_nsec-now.tv_nsec)+999)/1000;return 0;
}
int vb_pt_cond_timedwait(vb_musl_pthread_cond_t*c,vb_musl_pthread_mutex_t*m,const vb_musl_timespec*abs){
  if(!abs||abs->tv_nsec<0||abs->tv_nsec>=1000000000)return LX(EINVAL);
  int clk=((c->w[1]&0xFFFFFF00u)==MAGIC_COND)?(int)(c->w[1]&0xFFu):VB_MUSL_CLOCK_REALTIME;
  vb_musl_timespec dl=*abs;int64_t left;
  if(cond_left(clk,&dl,&left))return LX(EINVAL);
  if(left<=0){ /* POSIX: the mutex is released and taken again even then */
    mutex_type(m,0);int t=(int)(m->w[1]&3u);
    if(!t){mutex_release(m);mutex_acquire(m);}
    return LX(ETIMEDOUT);
  }
  int ui=left>33000&&cond_ui();
  int rc=cond_block(c,m,ui?33000:left,ui?"cond_timedwait_ui":"cond_timedwait");
  if(rc==1){
    if(ui){vb_gl_idle_hook(1);return 0;}
    /* the kernel clock may wake a little early: then a spurious wakeup */
    if(cond_left(clk,&dl,&left)==0&&left>1000)return 0;
    return LX(ETIMEDOUT);
  }
  return rc>1?LX(rc):0;
}

/* ---- the same primitives for the runtime's own files (vb_np.h) ---- */
_Static_assert(sizeof(vb_np_mutex)==sizeof(vb_musl_pthread_mutex_t),"vb_np_mutex");
_Static_assert(sizeof(vb_np_cond)==sizeof(vb_musl_pthread_cond_t),"vb_np_cond");
int vb_np_mutex_lock(vb_np_mutex*m){mutex_acquire((vb_musl_pthread_mutex_t*)m);return 0;}
int vb_np_mutex_unlock(vb_np_mutex*m){mutex_release((vb_musl_pthread_mutex_t*)m);return 0;}
int vb_np_mutex_trylock(vb_np_mutex*m){
  uint32_t e=0;return __atomic_compare_exchange_n(&m->w[2],&e,1,0,__ATOMIC_ACQUIRE,__ATOMIC_RELAXED)?0:EBUSY;
}
int vb_np_cond_signal(vb_np_cond*c){__sync_synchronize();lk_wake(&c->w[0],0);return 0;}
int vb_np_cond_broadcast(vb_np_cond*c){__sync_synchronize();lk_wake(&c->w[0],1);return 0;}
int vb_np_cond_wait(vb_np_cond*c,vb_np_mutex*m){
  cond_block((vb_musl_pthread_cond_t*)c,(vb_musl_pthread_mutex_t*)m,-1,"np_cond_wait");return 0;
}
int vb_np_cond_timedwait(vb_np_cond*c,vb_np_mutex*m,const struct timespec*abs){
  struct timespec now;if(!abs||clock_gettime(CLOCK_REALTIME,&now)!=0)return EINVAL;
  int64_t us=((int64_t)abs->tv_sec-(int64_t)now.tv_sec)*1000000+((int64_t)abs->tv_nsec-(int64_t)now.tv_nsec+999)/1000;
  if(us<=0){vb_np_mutex_unlock(m);vb_np_mutex_lock(m);return ETIMEDOUT;}
  return cond_block((vb_musl_pthread_cond_t*)c,(vb_musl_pthread_mutex_t*)m,us,"np_cond_timedwait")==1?ETIMEDOUT:0;
}

/* ---- rwlocks ---- */
int vb_pt_rwlock_init(vb_musl_pthread_rwlock_t*l,const void*attr){
  if(attr)return LX(EINVAL); /* only default attributes are used by Cobalt */
  memset(l,0,sizeof(*l));return 0;
}
int vb_pt_rwlock_destroy(vb_musl_pthread_rwlock_t*l){
  if(__atomic_load_n(&l->w[2],__ATOMIC_ACQUIRE))return LX(EBUSY);
  memset(l,0,sizeof(*l));return 0;
}
static void rw_block(volatile uint32_t*s,uint32_t seen){
  VbPark p;if(lk_prepare(&p,s,&seen))lk_sleep(&p,-1);else if(!p.sema)sceKernelDelayThread(500);
}
int vb_pt_rwlock_rdlock(vb_musl_pthread_rwlock_t*l){
  volatile uint32_t*s=&l->w[2];
  for(;;){uint32_t v=__atomic_load_n(s,__ATOMIC_RELAXED);
    if(v==0xFFFFFFFFu)rw_block(s,v);
    else if(__atomic_compare_exchange_n(s,&v,v+1,0,__ATOMIC_ACQUIRE,__ATOMIC_RELAXED))return 0;}
}
int vb_pt_rwlock_wrlock(vb_musl_pthread_rwlock_t*l){
  volatile uint32_t*s=&l->w[2];
  for(;;){uint32_t v=0;
    if(__atomic_compare_exchange_n(s,&v,0xFFFFFFFFu,0,__ATOMIC_ACQUIRE,__ATOMIC_RELAXED))return 0;
    rw_block(s,v);}
}
int vb_pt_rwlock_unlock(vb_musl_pthread_rwlock_t*l){
  volatile uint32_t*s=&l->w[2];uint32_t v=__atomic_load_n(s,__ATOMIC_RELAXED);
  if(!v)return LX(EPERM);
  if(v==0xFFFFFFFFu){__atomic_store_n(s,0,__ATOMIC_SEQ_CST);lk_wake(s,1);return 0;}
  if(__atomic_sub_fetch(s,1,__ATOMIC_SEQ_CST)==0)lk_wake(s,1);
  return 0;
}
int vb_locks_stats(char*b,int n){
  extern volatile unsigned vb_ev_wakes,vb_ev_slow,vb_ev_max_ms,vb_fs_shm_created,vb_fs_shm_live;
  int k=snprintf(b,n,"eventfd wakes=%u over_200ms=%u max_ms=%u shm created=%u live=%u\n",vb_ev_wakes,vb_ev_slow,vb_ev_max_ms,vb_fs_shm_created,vb_fs_shm_live);
  if(k<0||k>=n)return 0;
  return k+snprintf(b+k,n-k,"locks parks=%u cond_waits=%u cond_timeouts=%u pool_made=%d pool_free=%d pool_fail=%u wait_err=%u bad_mutex=%u\n",
    vb_lk_parks,vb_lk_cond_waits,vb_lk_cond_timeouts,vb_lk_pool_made,vb_lk_pool_n,vb_lk_pool_fail,vb_lk_wait_err,(unsigned)vb_pt_bad_count);
}
