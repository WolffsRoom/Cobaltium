/* VitaBrowser stage 29: thread priorities and prctl (see header). */
#include "musl_sched_abi.h"
#include "../posix_threads_stage27/musl_pthread_abi.h"
#include "../errno_dns_stage26/musl_errno_abi.h"
#include <psp2/kernel/threadmgr.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

#define SET_ERR(e) (*vb_musl_errno_location()=(e))
#define VB_ESRCH 3

typedef struct SchedRec{
  int uid,base,policy,rt_prio,nice;
  struct SchedRec*next;
}SchedRec;
static pthread_mutex_t lock=PTHREAD_MUTEX_INITIALIZER;
static SchedRec*recs=NULL;
static int rt_low=0;
static int dumpable=0; /* RLIMIT_CORE is 0: no core dumps exist */

static int clampv(int v,int lo,int hi){return v<lo?lo:v>hi?hi:v;}
static int thread_base(int uid,int*base){
  SceKernelThreadInfo info;memset(&info,0,sizeof(info));info.size=sizeof(info);
  if(sceKernelGetThreadInfo(uid,&info)<0)return -1;
  *base=clampv(info.initPriority,VB_VITA_PRIO_HIGHEST,VB_VITA_PRIO_LOWEST);
  return 0;
}
int vb_sched_init(void){
  int b;
  if(thread_base(sceKernelGetThreadId(),&b)<0)return -1;
  rt_low=clampv(b-21,VB_VITA_PRIO_HIGHEST,VB_VITA_PRIO_LOWEST);
  return 0;
}
int vb_sched_rt_low(void){return rt_low;}

/* lock held. Resolves a SceUID (0 = caller); NULL + ESRCH if no thread. */
static SchedRec*rec_for(unsigned who){
  extern int vb_tid_to_uid(int);
  int uid=who?vb_tid_to_uid((int)who):sceKernelGetThreadId();
  for(SchedRec*r=recs;r;r=r->next)if(r->uid==uid)return r;
  int base;
  if(thread_base(uid,&base)<0)return NULL;
  SchedRec*r=(SchedRec*)calloc(1,sizeof(*r));
  if(!r)return NULL;
  r->uid=uid;r->base=base;r->policy=VB_SCHED_OTHER;
  r->next=recs;recs=r;
  return r;
}
static int native_prio(const SchedRec*r){
  switch(r->policy){
    case VB_SCHED_FIFO:case VB_SCHED_RR:{
      if(!rt_low)vb_sched_init();
      int span=rt_low-VB_VITA_PRIO_HIGHEST;
      return clampv(rt_low-((r->rt_prio-1)*span)/98,VB_VITA_PRIO_HIGHEST,VB_VITA_PRIO_LOWEST);
    }
    case VB_SCHED_IDLE:return VB_VITA_PRIO_LOWEST;
    default:return clampv(r->base+r->nice,VB_VITA_PRIO_HIGHEST,VB_VITA_PRIO_LOWEST);
  }
}
static int apply(const SchedRec*r){
  int rc=sceKernelChangeThreadPriority(r->uid,native_prio(r));
  return rc<0?-1:0;
}

int vb_q_setpriority(int which,unsigned who,int prio){
  /* Only per-thread priorities exist; there are no process groups or
     other users to address. */
  if(which!=VB_PRIO_PROCESS){SET_ERR(VB_LINUX_EINVAL);return -1;}
  pthread_mutex_lock(&lock);
  SchedRec*r=rec_for(who);
  if(!r){pthread_mutex_unlock(&lock);SET_ERR(VB_ESRCH);return -1;}
  int saved=r->nice;
  r->nice=clampv(prio,-20,19); /* Linux clamps out-of-range nice values */
  int rc=0;
  if(r->policy==VB_SCHED_OTHER||r->policy==VB_SCHED_BATCH){
    if(apply(r)<0){r->nice=saved;rc=-1;}
  }
  pthread_mutex_unlock(&lock);
  if(rc<0)SET_ERR(VB_LINUX_EIO);
  return rc;
}

int vb_q_sched_setscheduler(int pid,int policy,const vb_musl_sched_param_t*p){
  if(!p||pid<0){SET_ERR(VB_LINUX_EINVAL);return -1;}
  policy&=~VB_SCHED_RESET_ON_FORK; /* no fork on this platform */
  int prio=p->sched_priority;
  switch(policy){
    case VB_SCHED_OTHER:case VB_SCHED_BATCH:case VB_SCHED_IDLE:
      if(prio!=0){SET_ERR(VB_LINUX_EINVAL);return -1;}break;
    case VB_SCHED_FIFO:case VB_SCHED_RR:
      if(prio<1||prio>99){SET_ERR(VB_LINUX_EINVAL);return -1;}break;
    default:SET_ERR(VB_LINUX_EINVAL);return -1;
  }
  pthread_mutex_lock(&lock);
  SchedRec*r=rec_for((unsigned)pid);
  if(!r){pthread_mutex_unlock(&lock);SET_ERR(VB_ESRCH);return -1;}
  SchedRec saved=*r;
  r->policy=policy;r->rt_prio=prio;
  int rc=apply(r);
  if(rc<0){r->policy=saved.policy;r->rt_prio=saved.rt_prio;}
  pthread_mutex_unlock(&lock);
  if(rc<0){SET_ERR(VB_LINUX_EIO);return -1;}
  return 0;
}

int vb_sched_query(int uid,int*policy,int*prio){
  pthread_mutex_lock(&lock);
  SchedRec*r=NULL;
  for(SchedRec*q=recs;q;q=q->next)if(q->uid==uid){r=q;break;}
  int pol=r?r->policy:VB_SCHED_OTHER;
  int pr=(r&&(pol==VB_SCHED_FIFO||pol==VB_SCHED_RR))?r->rt_prio:0;
  pthread_mutex_unlock(&lock);
  if(policy)*policy=pol;
  if(prio)*prio=pr;
  return 0;
}
void vb_sched_thread_exit(int uid){
  pthread_mutex_lock(&lock);
  for(SchedRec**pp=&recs;*pp;pp=&(*pp)->next)
    if((*pp)->uid==uid){SchedRec*d=*pp;*pp=d->next;free(d);break;}
  pthread_mutex_unlock(&lock);
}

int vb_q_prctl(int option,...){
  va_list ap;va_start(ap,option);
  unsigned long a2=va_arg(ap,unsigned long);
  va_end(ap);
  switch(option){
    case VB_PR_SET_NAME:{
      const char*src=(const char*)a2;
      if(!src){SET_ERR(VB_LINUX_EFAULT);return -1;}
      char name[16];size_t n=0;
      while(n<15&&src[n])n++; /* Linux truncates silently to 15 bytes */
      memcpy(name,src,n);name[n]=0;
      int rc=vb_pt_setname_np(vb_pt_self(),name);
      if(rc){SET_ERR(rc);return -1;}
      return 0;
    }
    case VB_PR_GET_NAME:{
      char*dst=(char*)a2;
      if(!dst){SET_ERR(VB_LINUX_EFAULT);return -1;}
      char name[16];memset(name,0,sizeof(name));
      int rc=vb_pt_getname_np(vb_pt_self(),name,sizeof(name));
      if(rc){SET_ERR(rc);return -1;}
      memcpy(dst,name,16);
      return 0;
    }
    case VB_PR_GET_DUMPABLE:return dumpable;
    case VB_PR_SET_DUMPABLE:
      if(a2>1){SET_ERR(VB_LINUX_EINVAL);return -1;}
      dumpable=(int)a2;return 0;
    case VB_PR_SET_VMA:
      /* Same answer as a Linux kernel built without CONFIG_ANON_VMA_NAME;
         Chromium treats it as "naming unsupported". */
      SET_ERR(VB_LINUX_EINVAL);return -1;
    default:SET_ERR(VB_LINUX_EINVAL);return -1;
  }
}
