/* Stage 29 tests: signals and scheduling, called through the patched
 * Cobalt JUMP_SLOT pointers (FN macro). */
typedef int(*T_sigaction)(int,const vb_musl_sigaction*,vb_musl_sigaction*);
typedef void*(*T_signal)(int,void*);
typedef int(*T_sigmask)(int,const vb_musl_sigset*,vb_musl_sigset*);
typedef int(*T_pkill)(vb_musl_pthread_t,int);
typedef int(*T_pause)(void);
typedef int(*T_prctl)(int,...);
typedef int(*T_setprio)(int,unsigned,int);
typedef int(*T_setsched)(int,int,const vb_musl_sched_param*);
typedef int(*T_gettid29)(void);

static volatile int s29_info_count,s29_info_signo,s29_info_code,s29_info_ucmask_ok,s29_info_mask_ok;
static volatile vb_musl_pthread_t s29_info_thread;
static volatile int s29_plain_count;
static volatile vb_musl_pthread_t s29_plain_thread;

static uint64_t s29_bits(const vb_musl_sigset*s){return (uint64_t)s->bits[0]|((uint64_t)s->bits[1]<<32);}
static void s29_set(vb_musl_sigset*s,uint64_t v){memset(s,0,sizeof(*s));s->bits[0]=(unsigned long)v;s->bits[1]=(unsigned long)(v>>32);}
#define S29_BIT(n) (1ull<<((n)-1))

static void s29_h_info(int sig,vb_musl_siginfo*si,void*uc){
  vb_musl_sigset m;FN(T_sigmask,"pthread_sigmask")(VB_SIG_BLOCK,NULL,&m);
  uint64_t b=s29_bits(&m);
  s29_info_mask_ok=(b&S29_BIT(VB_SIGUSR1))&&(b&S29_BIT(VB_SIGUSR2));
  s29_info_ucmask_ok=uc&&((uint32_t*)uc)[26]==0u&&((uint32_t*)uc)[27]==0u;
  s29_info_signo=si?si->si_signo:-1;s29_info_code=si?si->si_code:0;
  s29_info_thread=FN(T_pself,"pthread_self")();
  (void)sig;s29_info_count++;
}
static void s29_h_plain(int sig){
  (void)sig;s29_plain_thread=FN(T_pself,"pthread_self")();s29_plain_count++;
}

static int stage29_signals_self(void){
  T_errno loc=FN(T_errno,"__errno_location");
  T_sigaction sa=FN(T_sigaction,"sigaction");T_signal sg=FN(T_signal,"signal");
  T_sigmask sm=FN(T_sigmask,"pthread_sigmask");T_pkill pk=FN(T_pkill,"pthread_kill");
  T_pself self=FN(T_pself,"pthread_self");
  vb_musl_pthread_t me=self();
  /* install / query */
  vb_musl_sigaction a,old,cur;memset(&a,0,sizeof(a));memset(&old,0x5A,sizeof(old));
  a.handler=(void*)s29_h_info;a.flags=(int)VB_SA_SIGINFO;s29_set(&a.mask,S29_BIT(VB_SIGUSR2)|S29_BIT(VB_SIGKILL));
  int i1=sa(VB_SIGUSR1,&a,&old);
  int i2=sa(VB_SIGUSR1,NULL,&cur);
  int q_ok=cur.handler==(void*)s29_h_info&&(cur.flags&(int)VB_SA_SIGINFO)&&
           s29_bits(&cur.mask)==S29_BIT(VB_SIGUSR2); /* SIGKILL stripped */
  *loc()=0;int k1=sa(VB_SIGKILL,&a,NULL);int k1e=*loc();
  vb_musl_sigaction kq;int k2=sa(VB_SIGKILL,NULL,&kq);
  *loc()=0;int z0=sa(0,&a,NULL);int z0e=*loc();
  *loc()=0;int z65=sa(65,&a,NULL);int z65e=*loc();
  *loc()=0;int z32=sa(32,&a,NULL);int z32e=*loc();
  void*p1=sg(VB_SIGPIPE,VB_SIG_IGN),*p2=sg(VB_SIGPIPE,VB_SIG_DFL);
  *loc()=0;void*p3=sg(VB_SIGSTOP,(void*)s29_h_plain);int p3e=*loc();
  /* self delivery happens before pthread_kill returns */
  s29_info_count=0;
  int d1=pk(me,VB_SIGUSR1);int after1=s29_info_count;
  vb_musl_sigset m;sm(VB_SIG_BLOCK,NULL,&m);uint64_t restored=s29_bits(&m);
  logmsg("STAGE29_SIGACTION set=%d old_dfl=%d query=%d/%d kill_set=%d/%d kill_query=%d sig0=%d/%d sig65=%d/%d sig32=%d/%d signal=%p,%p stop=%p/%d",
    i1,old.handler==VB_SIG_DFL,i2,q_ok,k1,k1e,k2,z0,z0e,z65,z65e,z32,z32e,p1,p2,p3,p3e);
  logmsg("STAGE29_SELF kill=%d delivered_before_return=%d signo=%d code=%d thread_ok=%d mask_in_handler=%d uc_mask=%d mask_after=0x%llx",
    d1,after1,s29_info_signo,s29_info_code,s29_info_thread==me,s29_info_mask_ok,s29_info_ucmask_ok,(unsigned long long)restored);
  int ok=i1==0&&old.handler==VB_SIG_DFL&&i2==0&&q_ok&&k1==-1&&k1e==VB_LINUX_EINVAL&&k2==0&&kq.handler==VB_SIG_DFL&&
    z0==-1&&z0e==VB_LINUX_EINVAL&&z65==-1&&z65e==VB_LINUX_EINVAL&&z32==-1&&z32e==VB_LINUX_EINVAL&&
    p1==VB_SIG_DFL&&p2==VB_SIG_IGN&&p3==VB_SIG_ERR&&p3e==VB_LINUX_EINVAL&&
    d1==0&&after1==1&&s29_info_signo==VB_SIGUSR1&&s29_info_code==VB_SI_TKILL&&s29_info_thread==me&&
    s29_info_mask_ok&&s29_info_ucmask_ok&&restored==0;
  /* blocked -> pending -> delivered on unblock */
  vb_musl_sigset b;s29_set(&b,S29_BIT(VB_SIGUSR1)|S29_BIT(VB_SIGKILL));
  vb_musl_sigset prev;int b1=sm(VB_SIG_BLOCK,&b,&prev);
  sm(VB_SIG_BLOCK,NULL,&m);uint64_t blocked=s29_bits(&m);
  int d2=pk(me,VB_SIGUSR1);int while_blocked=s29_info_count;
  vb_musl_sigset u;s29_set(&u,S29_BIT(VB_SIGUSR1));
  int u1=sm(VB_SIG_UNBLOCK,&u,NULL);int after_unblock=s29_info_count;
  int how_bad=sm(7,&u,NULL),how_null=sm(7,NULL,&m);
  int sig_bad=pk(me,65);
  /* ignored signals are discarded at generation and when set to SIG_IGN */
  s29_plain_count=0;
  sg(VB_SIGUSR2,VB_SIG_IGN);int g1=pk(me,VB_SIGUSR2);
  sg(VB_SIGUSR2,(void*)s29_h_plain);int ign_dropped=s29_plain_count==0;
  vb_musl_sigset u2;s29_set(&u2,S29_BIT(VB_SIGUSR2));
  sm(VB_SIG_BLOCK,&u2,NULL);pk(me,VB_SIGUSR2);sg(VB_SIGUSR2,VB_SIG_IGN);sm(VB_SIG_UNBLOCK,&u2,NULL);
  int pend_dropped=s29_plain_count==0;
  /* SA_RESETHAND */
  vb_musl_sigaction r;memset(&r,0,sizeof(r));r.handler=(void*)s29_h_plain;r.flags=(int)VB_SA_RESETHAND;
  sa(VB_SIGUSR2,&r,NULL);int g2=pk(me,VB_SIGUSR2);
  vb_musl_sigaction rq;sa(VB_SIGUSR2,NULL,&rq);
  logmsg("STAGE29_MASK block=%d prev=0x%llx blocked=0x%llx kill=%d while_blocked=%d unblock=%d after_unblock=%d how_bad=%d how_null=%d sig65=%d ign=%d/%d pending_ign=%d resethand=%d count=%d now_dfl=%d",
    b1,(unsigned long long)s29_bits(&prev),(unsigned long long)blocked,d2,while_blocked,u1,after_unblock,how_bad,how_null,sig_bad,
    g1,ign_dropped,pend_dropped,g2,s29_plain_count,rq.handler==VB_SIG_DFL);
  ok=ok&&b1==0&&s29_bits(&prev)==0&&blocked==S29_BIT(VB_SIGUSR1)&&d2==0&&while_blocked==1&&u1==0&&after_unblock==2&&
    how_bad==VB_LINUX_EINVAL&&how_null==0&&sig_bad==VB_LINUX_EINVAL&&g1==0&&ign_dropped&&pend_dropped&&
    g2==0&&s29_plain_count==1&&rq.handler==VB_SIG_DFL;
  sg(VB_SIGUSR2,(void*)s29_h_plain); /* handler again for the cross-thread test */
  return ok;
}

static volatile int s29_w_ready,s29_w_done,s29_w_ret,s29_w_err;
static void*s29_pauser(void*arg){
  (void)arg;
  T_errno loc=FN(T_errno,"__errno_location");
  s29_w_ready=1;
  *loc()=0;
  s29_w_ret=FN(T_pause,"pause")();
  s29_w_err=*loc();
  s29_w_done=1;
  return NULL;
}
static void*s29_quick(void*arg){(void)arg;return (void*)7;}

static int stage29_signals_cross(void){
  T_pcreate create=FN(T_pcreate,"pthread_create");T_pjoin join=FN(T_pjoin,"pthread_join");
  T_pkill pk=FN(T_pkill,"pthread_kill");
  s29_w_ready=s29_w_done=0;s29_w_ret=0;s29_w_err=0;s29_plain_count=0;s29_plain_thread=0;
  vb_musl_pthread_t w=0;int c=create(&w,NULL,s29_pauser,NULL);
  int64_t t0=mono_ms();while(c==0&&!s29_w_ready&&mono_ms()-t0<1000)sceKernelDelayThread(1000);
  sceKernelDelayThread(50000);
  int alive=pk(w,0);
  int st=pk(w,VB_SIGSTOP);sceKernelDelayThread(50000);int done_after_stop=s29_w_done;
  int ct=pk(w,VB_SIGCONT);sceKernelDelayThread(50000);int done_after_cont=s29_w_done;
  int u2=pk(w,VB_SIGUSR2);
  t0=mono_ms();while(!s29_w_done&&mono_ms()-t0<1000)sceKernelDelayThread(1000);
  int64_t wake_ms=mono_ms()-t0;
  vb_musl_pthread_t handler_thread=s29_plain_thread;
  int j=c==0?join(w,NULL):-1;
  vb_musl_pthread_t q=0;int qc=create(&q,NULL,s29_quick,NULL);
  sceKernelDelayThread(50000);
  int gone=qc==0?pk(q,0):-1;void*qr=NULL;int qj=qc==0?join(q,&qr):-1;
  unsigned states=vb_sig_live_states();
  logmsg("STAGE29_CROSS create=%d alive=%d stop=%d done_after_stop=%d cont=%d done_after_cont=%d usr2=%d wake_ms=%lld handler_on_worker=%d pause=%d/%d join=%d finished_kill=%d join2=%d/%p live_states=%u",
    c,alive,st,done_after_stop,ct,done_after_cont,u2,(long long)wake_ms,handler_thread==w,s29_w_ret,s29_w_err,j,gone,qj,qr,states);
  return c==0&&alive==0&&st==0&&done_after_stop==0&&ct==0&&done_after_cont==0&&u2==0&&s29_w_done&&
    handler_thread==w&&s29_plain_count==1&&s29_w_ret==-1&&s29_w_err==4&&j==0&&
    qc==0&&gone==3&&qj==0&&qr==(void*)7&&states==1; /* only the main thread state remains */
}

static int stage29_prctl(void){
  T_errno loc=FN(T_errno,"__errno_location");T_prctl pr=FN(T_prctl,"prctl");
  T_getname gn=FN(T_getname,"pthread_getname_np");T_pself self=FN(T_pself,"pthread_self");
  char saved[16]={0};gn(self(),saved,sizeof(saved));
  int s1=pr(VB_PR_SET_NAME,(unsigned long)"vb-stage29-name-long",0UL,0UL,0UL);
  char got[17];memset(got,0x41,sizeof(got));got[16]=0;
  int g1=pr(VB_PR_GET_NAME,(unsigned long)got,0UL,0UL,0UL);
  char viap[16]={0};int g2=gn(self(),viap,sizeof(viap));
  *loc()=0;int v=pr(VB_PR_SET_VMA,0UL,0UL,0UL,0UL);int ve=*loc();
  *loc()=0;int u=pr(9999,0UL,0UL,0UL,0UL);int ue=*loc();
  int d0=pr(VB_PR_GET_DUMPABLE,0UL,0UL,0UL,0UL);
  *loc()=0;int d2=pr(VB_PR_SET_DUMPABLE,2UL,0UL,0UL,0UL);int d2e=*loc();
  int r=pr(VB_PR_SET_NAME,(unsigned long)saved,0UL,0UL,0UL);
  logmsg("STAGE29_PRCTL set=%d get=%d '%s' getname=%d '%s' set_vma=%d/%d unknown=%d/%d dumpable=%d set_bad=%d/%d restore=%d '%s'",
    s1,g1,got,g2,viap,v,ve,u,ue,d0,d2,d2e,r,saved);
  return s1==0&&g1==0&&strcmp(got,"vb-stage29-name")==0&&g2==0&&strcmp(viap,"vb-stage29-name")==0&&
    v==-1&&ve==VB_LINUX_EINVAL&&u==-1&&ue==VB_LINUX_EINVAL&&d0==0&&d2==-1&&d2e==VB_LINUX_EINVAL&&r==0;
}

static volatile int s29_p_uid,s29_p_go,s29_p_prio_seen,s29_p_base;
static void*s29_prio_worker(void*arg){
  (void)arg;
  SceKernelThreadInfo ti;memset(&ti,0,sizeof(ti));ti.size=sizeof(ti);
  sceKernelGetThreadInfo(sceKernelGetThreadId(),&ti);s29_p_base=ti.initPriority;
  s29_p_uid=FN(T_gettid29,"gettid")();
  while(!s29_p_go)sceKernelDelayThread(1000);
  s29_p_prio_seen=sceKernelGetThreadCurrentPriority();
  return NULL;
}

static int stage29_sched(void){
  T_errno loc=FN(T_errno,"__errno_location");
  T_setprio sp=FN(T_setprio,"setpriority");T_setsched ss=FN(T_setsched,"sched_setscheduler");
  T_sched gsp=FN(T_sched,"pthread_getschedparam");T_pself self=FN(T_pself,"pthread_self");
  T_gettid29 gt=FN(T_gettid29,"gettid");
  T_pcreate create=FN(T_pcreate,"pthread_create");T_pjoin join=FN(T_pjoin,"pthread_join");
  SceKernelThreadInfo ti;memset(&ti,0,sizeof(ti));ti.size=sizeof(ti);
  sceKernelGetThreadInfo(sceKernelGetThreadId(),&ti);
  int base=ti.initPriority,start=sceKernelGetThreadCurrentPriority(),rtl=vb_sched_rt_low();
  int n1=sp(0,0,5);int c1=sceKernelGetThreadCurrentPriority();
  int n2=sp(0,(unsigned)gt(),-5);int c2=sceKernelGetThreadCurrentPriority();
  int n3=sp(0,0,40);int c3=sceKernelGetThreadCurrentPriority();
  *loc()=0;int n4=sp(0,0x7fff0001u,0);int n4e=*loc();
  *loc()=0;int n5=sp(1,0,0);int n5e=*loc();
  vb_musl_sched_param prm;memset(&prm,0,sizeof(prm));prm.sched_priority=10;
  int r1=ss(0,VB_SCHED_RR,&prm);int c4=sceKernelGetThreadCurrentPriority();
  int pol=-1;vb_musl_sched_param gp;memset(&gp,0,sizeof(gp));int g1=gsp(self(),&pol,&gp);int rr_prio=gp.sched_priority;
  prm.sched_priority=99;int r2=ss(0,VB_SCHED_FIFO,&prm);int c5=sceKernelGetThreadCurrentPriority();
  prm.sched_priority=5;*loc()=0;int e1=ss(0,VB_SCHED_OTHER,&prm);int e1e=*loc();
  prm.sched_priority=0;*loc()=0;int e2=ss(0,VB_SCHED_RR,&prm);int e2e=*loc();
  *loc()=0;int e3=ss(0,7,&prm);int e3e=*loc();
  prm.sched_priority=10;*loc()=0;int e4=ss(0x7fff0001,VB_SCHED_RR,&prm);int e4e=*loc();
  prm.sched_priority=0;int r3=ss(0,VB_SCHED_OTHER,&prm);int c6=sceKernelGetThreadCurrentPriority();
  int n6=sp(0,0,0);int c7=sceKernelGetThreadCurrentPriority();
  int pol2=-1;memset(&gp,0x5A,sizeof(gp));int g2=gsp(self(),&pol2,&gp);
  /* another thread addressed by its tid */
  s29_p_uid=0;s29_p_go=0;s29_p_prio_seen=0;s29_p_base=0;
  vb_musl_pthread_t w=0;int wc=create(&w,NULL,s29_prio_worker,NULL);
  int64_t t0=mono_ms();while(wc==0&&!s29_p_uid&&mono_ms()-t0<1000)sceKernelDelayThread(1000);
  int wn=sp(0,(unsigned)s29_p_uid,3);s29_p_go=1;int wj=wc==0?join(w,NULL):-1;
  int rt10=rtl-((10-1)*(rtl-64))/98;
  logmsg("STAGE29_SCHED base=%d start=%d rt_low=%d nice5=%d/%d nice-5_tid=%d/%d nice40=%d/%d bad_tid=%d/%d pgrp=%d/%d rr10=%d/%d expect=%d getsched=%d pol=%d prio=%d fifo99=%d/%d other5=%d/%d rr0=%d/%d pol7=%d/%d bad_pid=%d/%d other=%d/%d nice0=%d/%d getsched2=%d pol=%d prio=%d",
    base,start,rtl,n1,c1,n2,c2,n3,c3,n4,n4e,n5,n5e,r1,c4,rt10,g1,pol,rr_prio,r2,c5,e1,e1e,e2,e2e,e3,e3e,e4,e4e,r3,c6,n6,c7,g2,pol2,gp.sched_priority);
  logmsg("STAGE29_SCHED_WORKER create=%d uid=0x%x base=%d nice3=%d seen=%d join=%d",wc,s29_p_uid,s29_p_base,wn,s29_p_prio_seen,wj);
  return start==base&&rtl==base-21&&n1==0&&c1==base+5&&n2==0&&c2==base-5&&n3==0&&c3==base+19&&
    n4==-1&&n4e==3&&n5==-1&&n5e==VB_LINUX_EINVAL&&r1==0&&c4==rt10&&c4<base-20&&g1==0&&pol==VB_SCHED_RR&&rr_prio==10&&
    r2==0&&c5==64&&e1==-1&&e1e==VB_LINUX_EINVAL&&e2==-1&&e2e==VB_LINUX_EINVAL&&e3==-1&&e3e==VB_LINUX_EINVAL&&
    e4==-1&&e4e==3&&r3==0&&c6==base+19&&n6==0&&c7==base&&g2==0&&pol2==0&&gp.sched_priority==0&&
    wc==0&&wn==0&&s29_p_prio_seen==s29_p_base+3&&wj==0;
}

static int stage29_tests(void){
  int a=stage29_signals_self();logmsg("STAGE29_RESULT signals_self=%d",a);
  int b=stage29_signals_cross();logmsg("STAGE29_RESULT signals_cross=%d",b);
  int c=stage29_prctl();logmsg("STAGE29_RESULT prctl=%d",c);
  int d=stage29_sched();logmsg("STAGE29_RESULT sched=%d",d);
  logmsg("STAGE29_SUMMARY signals_self=%d signals_cross=%d prctl=%d sched=%d",a,b,c,d);
  return a&&b&&c&&d;
}
