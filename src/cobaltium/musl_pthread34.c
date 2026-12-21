/* VitaBrowser stage 27: musl ARMv7 pthread/semaphore ABI (see header). */
#include "../compat/posix_threads_stage27/musl_pthread_abi.h"
#include "../compat/errno_dns_stage26/musl_errno_abi.h"
#include <psp2/kernel/threadmgr.h>
#include <psp2/io/fcntl.h>
#include <stdio.h>
#include <psp2/kernel/sysmem.h>
#ifndef VB_HW_BALLAST
#define VB_HW_BALLAST 0
#endif
#ifndef VB_PTHREAD_STACK_CAP
#define VB_PTHREAD_STACK_CAP (512u*1024u) /* 768 -> 512 KiB (16/12): measured peak 118-131 KiB (renderer), GitHub Vita stackhw.log; V8 --stack-size=400 */
#endif
#include <psp2/kernel/clib.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/error.h>
#include <pthread.h>
#include <sched.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define MAGIC_THREAD 0x56425448u /* VBTH */
#define MAGIC_ATTR   0x56424154u
#define MAGIC_MUTEX  0x564D5800u /* low byte: type */
#define MAGIC_COND   0x56434E00u /* low byte: clock */
#define LX(e) vb_errno_newlib_to_linux(e)

typedef struct VbThread{
  uint32_t magic;
  pthread_t native;
  SceUID uid;
  void*(*fn)(void*);void*arg;void*result;
  int detached,finished,joined,adopted,started,published;
  size_t stacksize;
  SceUID ballast; /* VB_HW_BALLAST: stand-in for the stack in Vita3K */
  char name[16];
  uint32_t*paint_lo,*paint_hi; /* VB_STACK_HW: painted part of the stack */
}VbThread;
#ifndef VB_STACK_HW
#define VB_STACK_HW 0
#endif
#if VB_STACK_HW
/* GitHub Vita diagnostic: every thread paints its unused stack at start;
   vb_pt_stack_hw_dump() reports how deep each one has really gone, so the
   768 KiB stack cap can be set per thread from data (real Vita stacks are
   committed user RAM). */
#define VBG_PAINT 0x5AC0FFEEu
static VbThread*volatile vbg_live[128];
static void vbg_live_add(VbThread*r){for(int i=0;i<128;i++)if(__sync_bool_compare_and_swap(&vbg_live[i],(VbThread*)0,r))return;}
static void vbg_live_del(VbThread*r){for(int i=0;i<128;i++)if(vbg_live[i]==r){vbg_live[i]=0;return;}}
static void vbg_paint(VbThread*r){
  SceKernelThreadInfo ti;memset(&ti,0,sizeof ti);ti.size=sizeof ti;
  if(sceKernelGetThreadInfo(sceKernelGetThreadId(),&ti)<0||!ti.stack)return;
  uint32_t*lo=(uint32_t*)((uintptr_t)ti.stack+4096);
  uint32_t*hi=(uint32_t*)(((uintptr_t)__builtin_frame_address(0)-2048)&~3u);
  if(hi<=lo)return;
  for(uint32_t*q=lo;q<hi;q++)*q=VBG_PAINT;
  r->paint_lo=lo;r->paint_hi=(uint32_t*)((uintptr_t)ti.stack+ti.stackSize);
  vbg_live_add(r);
}
static unsigned vbg_maxused[128];static char vbg_maxname[128][16];static unsigned vbg_maxsize[128];
void vb_pt_stack_hw_dump(void){
  /* per thread name: deepest use seen so far (stack top minus first touched word) */
  for(int i=0;i<128;i++){VbThread*r=vbg_live[i];if(!r||!r->paint_lo)continue;
    uint32_t*q=r->paint_lo;while(q<r->paint_hi&&*q==VBG_PAINT)q++;
    unsigned used=(unsigned)((uintptr_t)r->paint_hi-(uintptr_t)q);
    const char*nm=r->name[0]?r->name:"?";int k=-1;
    for(int j=0;j<128;j++){if(vbg_maxname[j][0]&&!strcmp(vbg_maxname[j],nm)){k=j;break;}if(k<0&&!vbg_maxname[j][0]){k=j;break;}}
    if(k<0)continue;if(!vbg_maxname[k][0])strncpy(vbg_maxname[k],nm,15);
    if(used>vbg_maxused[k])vbg_maxused[k]=used;vbg_maxsize[k]=(unsigned)r->stacksize;}
  static char b[128*48];int n=0;
  for(int j=0;j<128&&n<(int)sizeof b-64;j++)if(vbg_maxname[j][0])n+=snprintf(b+n,sizeof b-n,"%-15s used=%7u of=%7u\n",vbg_maxname[j],vbg_maxused[j],vbg_maxsize[j]);
  sceIoRemove("ux0:data/vitabrowser/stackhw.log");
  SceUID f=sceIoOpen("ux0:data/vitabrowser/stackhw.log",SCE_O_WRONLY|SCE_O_CREAT,0666);if(f>=0){sceIoWrite(f,b,n);sceIoClose(f);}
}
#else
void vb_pt_stack_hw_dump(void){}
#endif

static pthread_mutex_t g_lock=PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t g_cond=PTHREAD_COND_INITIALIZER;
static pthread_key_t self_key;
static pthread_once_t self_once=PTHREAD_ONCE_INIT;
static int self_ok=0;
static volatile unsigned live_records=0;
unsigned vb_pt_live_records(void){return live_records;}
/* stacks of threads created through vb_pt_create that have not returned:
 * on a real Vita they come out of the same user RAM budget (Vita3K does
 * not count them in sceKernelGetFreeMemorySize). Shown in the dog log. */
volatile unsigned vb_pt_stack_live=0,vb_pt_stack_peak=0,vb_pt_threads_now=0,vb_pt_threads_peak=0,vb_pt_create_fail=0;

static void self_dtor(void*p){
  VbThread*r=(VbThread*)p;
  if(r&&r->magic==MAGIC_THREAD&&r->adopted){
    if(vb_thread_exit_hook)vb_thread_exit_hook((vb_musl_pthread_t)(uintptr_t)r,(int)r->uid);
    r->magic=0;free(r);__sync_fetch_and_sub(&live_records,1);
  }
}
static void self_init(void){self_ok=(pthread_key_create(&self_key,self_dtor)==0);}
static VbThread*valid(vb_musl_pthread_t t){
  VbThread*r=(VbThread*)(uintptr_t)t;
  return (r&&r->magic==MAGIC_THREAD)?r:NULL;
}
static void native_name(SceUID uid,char out[16]){
  SceKernelThreadInfo info;memset(&info,0,sizeof(info));info.size=sizeof(info);
  out[0]=0;
  if(sceKernelGetThreadInfo(uid,&info)>=0){memcpy(out,info.name,15);out[15]=0;}
}
vb_musl_pthread_t vb_pt_self(void){
  pthread_once(&self_once,self_init);
  VbThread*r=self_ok?(VbThread*)pthread_getspecific(self_key):NULL;
  if(r)return (vb_musl_pthread_t)(uintptr_t)r;
  /* Thread not created through vb_pt_create (main thread): adopt it. */
  r=(VbThread*)calloc(1,sizeof(*r));
  if(!r)return 0; /* only reachable on heap exhaustion */
  r->magic=MAGIC_THREAD;r->native=pthread_self();r->uid=sceKernelGetThreadId();
  r->adopted=1;r->detached=1;r->started=1;r->published=1;
  native_name(r->uid,r->name);
  __sync_fetch_and_add(&live_records,1);
  if(self_ok)pthread_setspecific(self_key,r);
  return (vb_musl_pthread_t)(uintptr_t)r;
}

/* ---- attributes ---- */
int vb_pt_attr_init(vb_musl_pthread_attr_t*a){
  memset(a,0,sizeof(*a));
  a->w[0]=VB_PTHREAD_DEFAULT_STACK;a->w[1]=4096;a->w[8]=MAGIC_ATTR;
  return 0;
}
int vb_pt_attr_destroy(vb_musl_pthread_attr_t*a){(void)a;return 0;}
int vb_pt_attr_setstacksize(vb_musl_pthread_attr_t*a,size_t n){
  if(n<VB_PTHREAD_STACK_MIN||n>0x40000000u)return LX(EINVAL);
  a->w[0]=(uint32_t)n;a->w[2]=0;return 0;
}
int vb_pt_attr_getstacksize(const vb_musl_pthread_attr_t*a,size_t*n){*n=a->w[0];return 0;}
int vb_pt_attr_setdetachstate(vb_musl_pthread_attr_t*a,int s){
  if(s!=VB_PTHREAD_CREATE_JOINABLE&&s!=VB_PTHREAD_CREATE_DETACHED)return LX(EINVAL);
  a->w[3]=(uint32_t)s;return 0;
}
int vb_pt_attr_getstack(const vb_musl_pthread_attr_t*a,void**addr,size_t*n){
  if(!a->w[2])return LX(EINVAL); /* musl: no stack address recorded */
  *addr=(void*)(uintptr_t)a->w[2];*n=a->w[0];return 0;
}

/* ---- threads ---- */
static void*trampoline(void*p){
  VbThread*r=(VbThread*)p;
  pthread_once(&self_once,self_init);
  if(self_ok)pthread_setspecific(self_key,r);
  pthread_mutex_lock(&g_lock);
  r->uid=sceKernelGetThreadId();r->started=1;
  pthread_cond_broadcast(&g_cond);
  pthread_mutex_unlock(&g_lock);
#if VB_STACK_HW
  vbg_paint(r);
#endif
  void*res=r->fn(r->arg);
#if VB_STACK_HW
  vb_pt_stack_hw_dump();vbg_live_del(r);
#endif
  if(vb_thread_exit_hook)vb_thread_exit_hook((vb_musl_pthread_t)(uintptr_t)r,(int)r->uid);
  if(self_ok)pthread_setspecific(self_key,NULL);
#if VB_HW_BALLAST
  if(r->ballast>0)sceKernelFreeMemBlock(r->ballast);
#endif
  __sync_fetch_and_sub(&vb_pt_stack_live,(unsigned)r->stacksize);__sync_fetch_and_sub(&vb_pt_threads_now,1);
  pthread_mutex_lock(&g_lock);
  r->result=res;r->finished=1;
  /* The creator may still be using r until it has published the handle. */
  while(r->detached&&!r->published)pthread_cond_wait(&g_cond,&g_lock);
  int release=r->detached;
  if(release)r->magic=0;
  pthread_mutex_unlock(&g_lock);
  if(release){free(r);__sync_fetch_and_sub(&live_records,1);}
  return res;
}
/* ux0:data/vitabrowser/threads35.log: one line per thread created (stack
 * size requested, creator) - real Vita stacks come out of user RAM. */
static void vb_pt_stack_log(SceUID uid,size_t stack,int attr,void*ra){
  static int first=1;char line[128];
  unsigned off=(unsigned)(uintptr_t)ra;
  int n=snprintf(line,sizeof(line),"uid=0x%x stack=%u attr=%d ra=0x%08x live=%u total=%u\n",(unsigned)uid,(unsigned)stack,attr,off,vb_pt_threads_now,vb_pt_stack_live);
  SceUID f=sceIoOpen("ux0:data/vitabrowser/threads35.log",SCE_O_WRONLY|SCE_O_CREAT|(first?SCE_O_TRUNC:SCE_O_APPEND),0666);
  first=0;if(f>=0){sceIoWrite(f,line,n);sceIoClose(f);}
}
int vb_pt_create(vb_musl_pthread_t*t,const vb_musl_pthread_attr_t*a,void*(*fn)(void*),void*arg){
  if(!t||!fn)return LX(EINVAL);
  size_t stack=VB_PTHREAD_DEFAULT_STACK;int detached=0;
  if(a){
    if(a->w[8]!=MAGIC_ATTR)return LX(EINVAL);
    stack=a->w[0];detached=(a->w[3]==VB_PTHREAD_CREATE_DETACHED);
    if(a->w[2])return LX(ENOTSUP); /* caller-provided stacks not supported */
  }
  if(stack<VB_PTHREAD_NATIVE_STACK_MIN)stack=VB_PTHREAD_NATIVE_STACK_MIN;
  /* Chromium asks 2 MiB for every base::Thread. Vita thread stacks are
   * committed user RAM (a real Vita had ~10 MiB left for ~22 of them), so
   * they are capped; Blink and the stack checks read the real size back
   * through pthread_getattr_np, and V8 gets --stack-size below this cap. */
  if(VB_PTHREAD_STACK_CAP&&stack>VB_PTHREAD_STACK_CAP)stack=VB_PTHREAD_STACK_CAP;
  VbThread*r=(VbThread*)calloc(1,sizeof(*r));
  if(!r)return LX(EAGAIN);
  r->magic=MAGIC_THREAD;r->fn=fn;r->arg=arg;r->detached=detached;r->stacksize=stack;
  VbThread*parent=valid(vb_pt_self());
  if(parent)memcpy(r->name,parent->name,sizeof(r->name)); /* Linux inherits comm */
#if VB_HW_BALLAST
  /* Vita3K does not take thread stacks out of free user RAM: hold the same
   * amount so a test run fails where a real Vita would. */
  /* Vita3K also lets memblocks exceed the free size it reports: refuse
   * here when the real budget would be exhausted. */
  {SceKernelFreeMemorySizeInfo fi;fi.size=sizeof(fi);
   if(sceKernelGetFreeMemorySize(&fi)>=0&&(size_t)fi.size_user<stack){r->magic=0;free(r);vb_pt_create_fail++;return LX(EAGAIN);}}
  r->ballast=sceKernelAllocMemBlock("VB_StackBallast",SCE_KERNEL_MEMBLOCK_TYPE_USER_RW,(stack+0xFFFu)&~0xFFFu,NULL);
  if(r->ballast<0){r->magic=0;free(r);vb_pt_create_fail++;return LX(EAGAIN);}
#endif
  pthread_attr_t na;pthread_attr_init(&na);
  pthread_attr_setstacksize(&na,stack);
  pthread_t native;
  int rc=pthread_create(&native,&na,trampoline,r);
  pthread_attr_destroy(&na);
  if(rc!=0){
#if VB_HW_BALLAST
    sceKernelFreeMemBlock(r->ballast);
#endif
    r->magic=0;free(r);vb_pt_create_fail++;return LX(rc==ENOMEM?EAGAIN:rc);}
  {unsigned v=__sync_add_and_fetch(&vb_pt_stack_live,(unsigned)stack);if(v>vb_pt_stack_peak)vb_pt_stack_peak=v;
   unsigned n=__sync_add_and_fetch(&vb_pt_threads_now,1);if(n>vb_pt_threads_peak)vb_pt_threads_peak=n;}
  __sync_fetch_and_add(&live_records,1);
  if(detached)pthread_detach(native);
  pthread_mutex_lock(&g_lock);
  r->native=native;
  while(!r->started)pthread_cond_wait(&g_cond,&g_lock); /* uid becomes valid */
  *t=(vb_musl_pthread_t)(uintptr_t)r;
  vb_pt_stack_log(r->uid,stack,a!=NULL,__builtin_return_address(0));
  r->published=1;
  pthread_cond_broadcast(&g_cond);
  pthread_mutex_unlock(&g_lock);
  return 0;
}
int vb_pt_join(vb_musl_pthread_t t,void**res){
  VbThread*r=valid(t);
  if(!r)return LX(ESRCH);
  if(r==valid(vb_pt_self()))return LX(EDEADLK);
  pthread_mutex_lock(&g_lock);
  if(r->detached||r->joined||r->adopted){pthread_mutex_unlock(&g_lock);return LX(EINVAL);}
  r->joined=1;
  pthread_mutex_unlock(&g_lock);
  void*ignored=NULL;
  int rc=pthread_join(r->native,&ignored);
  if(rc!=0)return LX(rc);
  if(res)*res=r->result;
  r->magic=0;free(r);__sync_fetch_and_sub(&live_records,1);
  return 0;
}
int vb_pt_detach(vb_musl_pthread_t t){
  VbThread*r=valid(t);
  if(!r)return LX(ESRCH);
  pthread_mutex_lock(&g_lock);
  if(r->detached||r->joined){pthread_mutex_unlock(&g_lock);return LX(EINVAL);}
  r->detached=1;
  int finished=r->finished;
  pthread_t native=r->native;
  if(finished)r->magic=0;
  pthread_mutex_unlock(&g_lock);
  pthread_detach(native);
  if(finished){free(r);__sync_fetch_and_sub(&live_records,1);}
  return 0;
}
int vb_pt_getattr_np(vb_musl_pthread_t t,vb_musl_pthread_attr_t*a){
  VbThread*r=valid(t);
  if(!r)return LX(ESRCH);
  SceKernelThreadInfo info;memset(&info,0,sizeof(info));info.size=sizeof(info);
  int rc=sceKernelGetThreadInfo(r->uid,&info);
  if(rc<0||!info.stack||info.stackSize<=0)return LX(ESRCH);
  vb_pt_attr_init(a);
  a->w[0]=(uint32_t)info.stackSize;     /* real SceKernel stack size */
  a->w[2]=(uint32_t)(uintptr_t)info.stack; /* lowest stack address */
  a->w[3]=r->detached?VB_PTHREAD_CREATE_DETACHED:VB_PTHREAD_CREATE_JOINABLE;
  return 0;
}
/* uid -> musl-visible name, for the watchdog's THREAD_LAST lines (diagnostic) */
static struct{SceUID uid;char name[16];}g_names[96];
static void name_note(SceUID uid,const char*name){
  int free_i=-1;for(int i=0;i<96;i++){if(g_names[i].uid==uid){free_i=i;break;}if(free_i<0&&!g_names[i].uid)free_i=i;}
  if(free_i<0||uid<=0)return;g_names[free_i].uid=uid;strncpy(g_names[free_i].name,name,15);g_names[free_i].name[15]=0;
}
const char*vb_pt_name_for_uid(SceUID uid){for(int i=0;i<96;i++)if(g_names[i].uid==uid)return g_names[i].name;return NULL;}
/* The SceKernel thread name is fixed at creation; the musl-visible name is
 * kept in the thread record (what Linux exposes through comm). */
int vb_pt_setname_np(vb_musl_pthread_t t,const char*name){
  VbThread*r=valid(t);
  if(!r)return LX(ESRCH);
  if(!name)return LX(EFAULT);
  size_t n=strlen(name);
  if(n>15)return LX(ERANGE);
  pthread_mutex_lock(&g_lock);memcpy(r->name,name,n+1);name_note(r->uid,name);pthread_mutex_unlock(&g_lock);
  sceClibPrintf("VB_THREAD_NAME uid=0x%x %s\n",(unsigned)r->uid,name);
  {char line[64];int ln=snprintf(line,sizeof(line),"name uid=0x%x %s\n",(unsigned)r->uid,name);
   SceUID f=sceIoOpen("ux0:data/vitabrowser/threads35.log",SCE_O_WRONLY|SCE_O_CREAT|SCE_O_APPEND,0666);
   if(f>=0){sceIoWrite(f,line,ln);sceIoClose(f);}}
  return 0;
}
int vb_pt_getname_np(vb_musl_pthread_t t,char*buf,size_t len){
  VbThread*r=valid(t);
  if(!r)return LX(ESRCH);
  pthread_mutex_lock(&g_lock);
  size_t n=strlen(r->name);
  int ok=buf&&len>n;
  if(ok)memcpy(buf,r->name,n+1);
  pthread_mutex_unlock(&g_lock);
  return ok?0:LX(ERANGE);
}
int vb_pt_getschedparam(vb_musl_pthread_t t,int*policy,vb_musl_sched_param*p){
  VbThread*r=valid(t);
  if(!r)return LX(ESRCH);
  /* Linux SCHED_OTHER (0) reports static priority 0; a policy set through
     sched_setscheduler (stage 29) is reported when that layer is linked. */
  int pol=0,prio=0;
  if(vb_sched_query&&vb_sched_query((int)r->uid,&pol,&prio)!=0){pol=0;prio=0;}
  if(policy)*policy=pol;
  /* musl writes only sched_priority; the caller's struct may be the 28-byte
     _REDIR_TIME64 layout, so never touch more than the first field. */
  if(p)p->sched_priority=prio;
  return 0;
}
int vb_pt_lookup(vb_musl_pthread_t t,int*uid,int*finished){
  VbThread*r=valid(t);
  if(!r)return 3; /* ESRCH */
  pthread_mutex_lock(&g_lock);
  if(uid)*uid=(int)r->uid;
  if(finished)*finished=r->finished;
  pthread_mutex_unlock(&g_lock);
  return 0;
}

/* ---- TLS keys ---- */
int vb_pt_key_create(vb_musl_pthread_key_t*k,void(*dtor)(void*)){
  pthread_key_t nk;
  int rc=pthread_key_create(&nk,dtor);
  if(rc!=0)return LX(rc);
  *k=(vb_musl_pthread_key_t)(uintptr_t)nk;return 0;
}
int vb_pt_key_delete(vb_musl_pthread_key_t k){
  int rc=pthread_key_delete((pthread_key_t)(uintptr_t)k);return rc?LX(rc):0;
}
void*vb_pt_getspecific(vb_musl_pthread_key_t k){return pthread_getspecific((pthread_key_t)(uintptr_t)k);}
int vb_pt_setspecific(vb_musl_pthread_key_t k,const void*v){
  int rc=pthread_setspecific((pthread_key_t)(uintptr_t)k,v);return rc?LX(rc):0;
}

/* ---- once (musl pthread_once_t is a 4-byte int, native is 16 bytes) ---- */
int vb_pt_once(vb_musl_pthread_once_t*o,void(*fn)(void)){
  if(__atomic_load_n(o,__ATOMIC_ACQUIRE)==2)return 0;
  pthread_mutex_lock(&g_lock);
  while(*o==1)pthread_cond_wait(&g_cond,&g_lock);
  if(*o==0){
    *o=1;
    pthread_mutex_unlock(&g_lock);
    fn();
    pthread_mutex_lock(&g_lock);
    __atomic_store_n(o,2,__ATOMIC_RELEASE);
    pthread_cond_broadcast(&g_cond);
  }
  pthread_mutex_unlock(&g_lock);
  return 0;
}

/* Stage 35: in-flight native waits per thread (lock-free), dumped by the dog
 * when imports stop, to find the call that never returns. */
#define VB_IFN 96
struct vb_if{volatile uint32_t tid;const char*volatile what;volatile uint32_t a0,t_us;};
struct vb_if vb_inflight[VB_IFN];
void*vb_inflight_begin(const char*what,uint32_t a0){
  uint32_t tid=(uint32_t)sceKernelGetThreadId();
  for(int i=0;i<VB_IFN;i++){
    uint32_t cur=vb_inflight[i].tid;
    if(cur==tid||(cur==0&&__atomic_compare_exchange_n(&vb_inflight[i].tid,&cur,tid,0,__ATOMIC_RELAXED,__ATOMIC_RELAXED))){
      vb_inflight[i].a0=a0;vb_inflight[i].t_us=(uint32_t)sceKernelGetProcessTimeLow();vb_inflight[i].what=what;return &vb_inflight[i];
    }
  }
  return 0;
}
void vb_inflight_end(void*p){if(p)((struct vb_if*)p)->what=0;}
#include "vb_locks35.inc"

/* ---- semaphores (errno convention) ----
 * Implemented directly on SceKernel semaphores: counting, max 0x7fffffff,
 * timeouts in microseconds relative to now (converted from CLOCK_REALTIME
 * absolute deadlines as sem_timedwait requires). The musl sem_t word 0
 * holds the SceUID; word 1 a magic marking an initialized semaphore. */
#define MAGIC_SEM 0x5653454Du
static SceUID sem_uid(vb_musl_sem_t*s){
  if(!s||s->w[1]!=MAGIC_SEM){errno=EINVAL;return -1;}
  return (SceUID)s->w[0];
}
int vb_sem_init(vb_musl_sem_t*s,int pshared,unsigned value){
  (void)pshared; /* single process: process-shared == thread-shared */
  if(!s||value>0x7fffffffu){errno=EINVAL;return -1;}
  SceUID id=sceKernelCreateSema("VB_musl_sem",0,(int)value,0x7fffffff,NULL);
  if(id<0){errno=ENOSPC;return -1;}
  memset(s,0,sizeof(*s));s->w[0]=(uint32_t)id;s->w[1]=MAGIC_SEM;return 0;
}
int vb_sem_destroy(vb_musl_sem_t*s){
  SceUID id=sem_uid(s);if(id<0)return -1;
  if(sceKernelDeleteSema(id)<0){errno=EINVAL;return -1;}
  memset(s,0,sizeof(*s));return 0;
}
int vb_sem_post(vb_musl_sem_t*s){
  SceUID id=sem_uid(s);if(id<0)return -1;
  int rc=sceKernelSignalSema(id,1);
  if(rc<0){errno=(rc==(int)SCE_KERNEL_ERROR_SEMA_OVF)?EOVERFLOW:EINVAL;return -1;}
  return 0;
}
int vb_sem_wait(vb_musl_sem_t*s){
  SceUID id=sem_uid(s);if(id<0)return -1;
  void*_if=vb_inflight_begin("sem_wait",(uint32_t)id);int rc=sceKernelWaitSema(id,1,NULL);vb_inflight_end(_if);
  if(rc<0){errno=EINVAL;return -1;}
  return 0;
}
int vb_sem_timedwait(vb_musl_sem_t*s,const vb_musl_timespec*abs){
  SceUID id=sem_uid(s);if(id<0)return -1;
  /* POSIX: no validation of abs if the semaphore can be taken now. */
  if(sceKernelPollSema(id,1)>=0)return 0;
  if(!abs||abs->tv_nsec<0||abs->tv_nsec>=1000000000){errno=EINVAL;return -1;}
  vb_musl_timespec now;
  if(vb_abi_wrap_clock_gettime(VB_MUSL_CLOCK_REALTIME,&now)!=0){errno=EINVAL;return -1;}
  int64_t us=(abs->tv_sec-now.tv_sec)*1000000LL+(int64_t)(abs->tv_nsec-now.tv_nsec)/1000;
  if(us<=0){errno=ETIMEDOUT;return -1;}
  if(us>0x7fffffffLL)us=0x7fffffffLL; /* ~35 min per native wait slice */
  SceUInt timeout=(SceUInt)us;
  void*_if=vb_inflight_begin("sem_timedwait",(uint32_t)id);int rc=sceKernelWaitSema(id,1,&timeout);vb_inflight_end(_if);
  if(rc==(int)SCE_KERNEL_ERROR_WAIT_TIMEOUT){errno=ETIMEDOUT;return -1;}
  if(rc<0){errno=EINVAL;return -1;}
  return 0;
}
int vb_sched_yield(void){return sched_yield();}

/* Stage 35, real Vita: newlib's pthread_cond_wait (used by every Chromium
   cond wait through vb_pt_cond_wait) reads this thread's pthreads-embedded
   data (vitasdk_get_pthread_data). A thread made with sceKernelCreateThread
   has none: on hardware vb_sb_main crashed with a data abort in
   pte_osSemaphoreCancellablePend (R4=0) before the splash; Vita3K happened to
   reuse a dead pthread's reent slot. So the Starboard main thread is a newlib
   pthread; the caller waits for it with a deadline as before. */
typedef struct{int(*fn)(SceSize,void*);volatile int done;}vb_native_run_t;
static void*vb_native_tramp(void*p){vb_native_run_t*r=p;r->fn(0,NULL);__atomic_store_n(&r->done,1,__ATOMIC_RELEASE);return NULL;}
int vb_native_pthread_run(int(*fn)(SceSize,void*),unsigned stack,unsigned timeout_us,int*rc_out){
  static vb_native_run_t r;r.fn=fn;r.done=0;
  pthread_attr_t at;pthread_attr_init(&at);pthread_attr_setstacksize(&at,stack);
  pthread_t t;int rc=pthread_create(&t,&at,vb_native_tramp,&r);pthread_attr_destroy(&at);
  if(rc){if(rc_out)*rc_out=rc;return -1;}
  unsigned waited=0;
  while(!__atomic_load_n(&r.done,__ATOMIC_ACQUIRE)&&waited<timeout_us){sceKernelDelayThread(100000);waited+=100000;}
  if(!__atomic_load_n(&r.done,__ATOMIC_ACQUIRE)){if(rc_out)*rc_out=0;return 0;} /* timed out: thread left running */
  pthread_join(t,NULL);if(rc_out)*rc_out=0;return 1;
}
