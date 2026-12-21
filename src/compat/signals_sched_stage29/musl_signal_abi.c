/* VitaBrowser stage 29: in-process POSIX signal model (see header). */
#include "musl_signal_abi.h"
#include "../posix_threads_stage27/musl_pthread_abi.h"
#include "../errno_dns_stage26/musl_errno_abi.h"
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>

#define SET_ERR(e) (*vb_musl_errno_location()=(e))
#define VB_ESRCH 3
#define VB_EINTR 4
#define BIT(s) (1ull<<((s)-1))
#define UNBLOCKABLE (BIT(VB_SIGKILL)|BIT(VB_SIGSTOP))

typedef struct SigThread{
  uint32_t thread;          /* vb_musl_pthread_t of the owner */
  uint64_t mask,pending;
  int waiting;              /* in pause() */
  int stopped,cont;         /* default stop action, resumed by SIGCONT */
  pthread_cond_t cv;
  struct SigThread*next;
}SigThread;

static pthread_mutex_t lock=PTHREAD_MUTEX_INITIALIZER;
static vb_musl_sigaction actions[VB_NSIG];
static SigThread*threads=NULL;
static volatile unsigned live_states=0;
unsigned vb_sig_live_states(void){return live_states;}

static int valid_sig(int s){return s>=1&&s<VB_NSIG;}
/* Only the first 64 bits (signals 1..64) exist in the kernel set. */
static uint64_t set_get(const vb_musl_sigset*s){return (uint64_t)s->bits[0]|((uint64_t)s->bits[1]<<32);}
static void set_put(vb_musl_sigset*s,uint64_t v){memset(s,0,sizeof(*s));s->bits[0]=(unsigned long)v;s->bits[1]=(unsigned long)(v>>32);}

static int default_ignored(int s){return s==VB_SIGCHLD||s==VB_SIGCONT||s==23||s==28;}
static int default_stop(int s){return s==VB_SIGSTOP||s==20||s==21||s==22;}
static int ignored_now(int s){
  void*h=actions[s].handler;
  return h==VB_SIG_IGN||(h==VB_SIG_DFL&&default_ignored(s));
}

/* lock held */
static SigThread*find(uint32_t t,int create){
  for(SigThread*p=threads;p;p=p->next)if(p->thread==t)return p;
  if(!create)return NULL;
  SigThread*n=(SigThread*)calloc(1,sizeof(*n));
  if(!n)return NULL;
  n->thread=t;
  if(pthread_cond_init(&n->cv,NULL)!=0){free(n);return NULL;}
  n->next=threads;threads=n;__sync_fetch_and_add(&live_states,1);
  return n;
}
/* Called by the stage 27 thread layer on the exiting thread itself. */
void vb_thread_exit_hook(vb_musl_pthread_t t,int uid){
  (void)uid;
  pthread_mutex_lock(&lock);
  for(SigThread**pp=&threads;*pp;pp=&(*pp)->next){
    if((*pp)->thread==t){
      SigThread*d=*pp;*pp=d->next;
      pthread_cond_destroy(&d->cv);free(d);__sync_fetch_and_sub(&live_states,1);
      break;
    }
  }
  pthread_mutex_unlock(&lock);
  extern void vb_sched_thread_exit(int uid) __attribute__((weak));
  if(vb_sched_thread_exit)vb_sched_thread_exit(uid);
}

/* lock held on entry and exit; drops it around handler calls. */
static int deliver(SigThread*st){
  int n=0;
  for(;;){
    uint64_t ready=st->pending&~st->mask;
    if(!ready)return n;
    int s=__builtin_ctzll(ready)+1;
    st->pending&=~BIT(s);
    vb_musl_sigaction a=actions[s];
    if(a.handler==VB_SIG_IGN||(a.handler==VB_SIG_DFL&&default_ignored(s)))continue;
    if(a.handler==VB_SIG_DFL&&default_stop(s)){
      /* The receiving thread stops until SIGCONT is sent to it. */
      st->stopped=1;st->cont=0;
      while(!st->cont)pthread_cond_wait(&st->cv,&lock);
      st->stopped=0;
      continue; /* not a handler run: pause() keeps waiting */
    }
    if(a.handler==VB_SIG_DFL){
      pthread_mutex_unlock(&lock);
      sceKernelExitProcess(128+s); /* default action: terminate */
      pthread_mutex_lock(&lock);
      continue;
    }
    uint64_t saved=st->mask;
    st->mask|=set_get(&a.mask);
    if(!(a.flags&VB_SA_NODEFER))st->mask|=BIT(s);
    st->mask&=~UNBLOCKABLE;
    if(a.flags&VB_SA_RESETHAND){actions[s].handler=VB_SIG_DFL;actions[s].flags&=~VB_SA_SIGINFO;}
    pthread_mutex_unlock(&lock);
    if(a.flags&VB_SA_SIGINFO){
      vb_musl_siginfo si;memset(&si,0,sizeof(si));
      si.si_signo=s;si.si_code=VB_SI_TKILL;si.si_pid=(int)sceKernelGetProcessId();si.si_uid=0;
      /* No interrupted register state exists for a delivery point: the
         ucontext is zero except uc_sigmask (offset 104 in musl ARM). */
      uint32_t uc[256];memset(uc,0,sizeof(uc));
      uc[26]=(uint32_t)saved;uc[27]=(uint32_t)(saved>>32);
      ((void(*)(int,vb_musl_siginfo*,void*))a.handler)(s,&si,uc);
    }else ((void(*)(int))a.handler)(s);
    pthread_mutex_lock(&lock);
    st->mask=saved;
    n++;
  }
}

int vb_sig_poll(void){
  uint32_t self=vb_pt_self();
  pthread_mutex_lock(&lock);
  SigThread*st=find(self,0);
  int n=st?deliver(st):0;
  pthread_mutex_unlock(&lock);
  return n;
}

int vb_s_sigaction(int sig,const vb_musl_sigaction*act,vb_musl_sigaction*old){
  /* musl rejects its reserved signals 32..34 as well. */
  if(!valid_sig(sig)||(unsigned)(sig-32)<3u){SET_ERR(VB_LINUX_EINVAL);return -1;}
  if(act&&(sig==VB_SIGKILL||sig==VB_SIGSTOP)){SET_ERR(VB_LINUX_EINVAL);return -1;}
  uint32_t self=vb_pt_self();
  pthread_mutex_lock(&lock);
  if(old)*old=actions[sig];
  if(act){
    actions[sig]=*act;
    uint64_t m=set_get(&act->mask)&~UNBLOCKABLE;set_put(&actions[sig].mask,m);
    /* POSIX: setting SIG_IGN (or an ignoring default) discards pending. */
    if(ignored_now(sig))for(SigThread*p=threads;p;p=p->next)p->pending&=~BIT(sig);
  }
  SigThread*st=find(self,0);
  if(st)deliver(st);
  pthread_mutex_unlock(&lock);
  return 0;
}

void*vb_s_signal(int sig,void*handler){
  vb_musl_sigaction a,old;memset(&a,0,sizeof(a));
  a.handler=handler;a.flags=(int)VB_SA_RESTART; /* musl signal() semantics */
  if(vb_s_sigaction(sig,&a,&old)<0)return VB_SIG_ERR;
  return old.handler;
}

int vb_s_pthread_sigmask(int how,const vb_musl_sigset*set,vb_musl_sigset*old){
  if(set&&how!=VB_SIG_BLOCK&&how!=VB_SIG_UNBLOCK&&how!=VB_SIG_SETMASK)return VB_LINUX_EINVAL;
  uint32_t self=vb_pt_self();
  pthread_mutex_lock(&lock);
  SigThread*st=find(self,1);
  if(!st){pthread_mutex_unlock(&lock);return VB_LINUX_ENOMEM;}
  if(old)set_put(old,st->mask);
  if(set){
    uint64_t v=set_get(set);
    if(how==VB_SIG_BLOCK)st->mask|=v;
    else if(how==VB_SIG_UNBLOCK)st->mask&=~v;
    else st->mask=v;
    st->mask&=~UNBLOCKABLE;
  }
  deliver(st);
  pthread_mutex_unlock(&lock);
  return 0;
}

int vb_s_pthread_kill(uint32_t thread,int sig){
  if(sig<0||sig>=VB_NSIG)return VB_LINUX_EINVAL;
  int uid=0,finished=0;
  if(vb_pt_lookup(thread,&uid,&finished)!=0||finished)return VB_ESRCH;
  if(sig==0)return 0;
  uint32_t self=vb_pt_self();
  pthread_mutex_lock(&lock);
  if(sig==VB_SIGCONT){ /* SIGCONT resumes a stopped thread even when ignored */
    SigThread*t=find(thread,0);
    if(t&&t->stopped){t->cont=1;pthread_cond_broadcast(&t->cv);}
  }
  if(ignored_now(sig)){pthread_mutex_unlock(&lock);return 0;} /* discarded at generation */
  SigThread*st=find(thread,1);
  if(!st){pthread_mutex_unlock(&lock);return VB_LINUX_EAGAIN;}
  st->pending|=BIT(sig);
  if(st->waiting)pthread_cond_broadcast(&st->cv);
  if(thread==self)deliver(st);
  pthread_mutex_unlock(&lock);
  return 0;
}

int vb_s_pause(void){
  uint32_t self=vb_pt_self();
  pthread_mutex_lock(&lock);
  SigThread*st=find(self,1);
  if(!st){pthread_mutex_unlock(&lock);SET_ERR(VB_LINUX_ENOMEM);return -1;}
  while(deliver(st)==0){
    st->waiting=1;
    pthread_cond_wait(&st->cv,&lock);
    st->waiting=0;
  }
  pthread_mutex_unlock(&lock);
  SET_ERR(VB_EINTR);
  return -1;
}
