/* Stage 27 tests: heap and threads, always called through the pointer read
 * back from the patched Cobalt JUMP_SLOT (FN macro from stage26_tests.inc). */
typedef void*(*T_malloc)(size_t);
typedef void*(*T_calloc)(size_t,size_t);
typedef void*(*T_realloc)(void*,size_t);
typedef void(*T_free)(void*);
typedef void*(*T_aligned)(size_t,size_t);
typedef int(*T_pmemalign)(void**,size_t,size_t);
typedef size_t(*T_usable)(void*);
typedef int(*T_pcreate)(vb_musl_pthread_t*,const vb_musl_pthread_attr_t*,void*(*)(void*),void*);
typedef int(*T_pjoin)(vb_musl_pthread_t,void**);
typedef int(*T_pdetach)(vb_musl_pthread_t);
typedef vb_musl_pthread_t(*T_pself)(void);
typedef int(*T_attr)(vb_musl_pthread_attr_t*);
typedef int(*T_attr_ss)(vb_musl_pthread_attr_t*,size_t);
typedef int(*T_attr_ds)(vb_musl_pthread_attr_t*,int);
typedef int(*T_attr_gs)(const vb_musl_pthread_attr_t*,void**,size_t*);
typedef int(*T_attr_gss)(const vb_musl_pthread_attr_t*,size_t*);
typedef int(*T_getattr)(vb_musl_pthread_t,vb_musl_pthread_attr_t*);
typedef int(*T_mx)(vb_musl_pthread_mutex_t*);
typedef int(*T_mxinit)(vb_musl_pthread_mutex_t*,const vb_musl_pthread_mutexattr_t*);
typedef int(*T_mxa)(vb_musl_pthread_mutexattr_t*);
typedef int(*T_mxa_type)(vb_musl_pthread_mutexattr_t*,int);
typedef int(*T_cv)(vb_musl_pthread_cond_t*);
typedef int(*T_cvinit)(vb_musl_pthread_cond_t*,const vb_musl_pthread_condattr_t*);
typedef int(*T_cvwait)(vb_musl_pthread_cond_t*,vb_musl_pthread_mutex_t*);
typedef int(*T_cvtwait)(vb_musl_pthread_cond_t*,vb_musl_pthread_mutex_t*,const vb_musl_timespec*);
typedef int(*T_cva)(vb_musl_pthread_condattr_t*);
typedef int(*T_cva_clk)(vb_musl_pthread_condattr_t*,int);
typedef int(*T_rwl)(vb_musl_pthread_rwlock_t*);
typedef int(*T_rwinit)(vb_musl_pthread_rwlock_t*,const void*);
typedef int(*T_once)(vb_musl_pthread_once_t*,void(*)(void));
typedef int(*T_keyc)(vb_musl_pthread_key_t*,void(*)(void*));
typedef int(*T_keyd)(vb_musl_pthread_key_t);
typedef void*(*T_getsp)(vb_musl_pthread_key_t);
typedef int(*T_setsp)(vb_musl_pthread_key_t,const void*);
typedef int(*T_setname)(vb_musl_pthread_t,const char*);
typedef int(*T_getname)(vb_musl_pthread_t,char*,size_t);
typedef int(*T_sched)(vb_musl_pthread_t,int*,vb_musl_sched_param*);
typedef int(*T_seminit)(vb_musl_sem_t*,int,unsigned);
typedef int(*T_sem)(vb_musl_sem_t*);
typedef int(*T_semt)(vb_musl_sem_t*,const vb_musl_timespec*);
typedef int(*T_yield)(void);

static int64_t mono_ms(void){
  vb_musl_timespec t;FN(T_clock,"clock_gettime")(VB_MUSL_CLOCK_MONOTONIC,&t);
  return t.tv_sec*1000+t.tv_nsec/1000000;
}
static vb_musl_timespec deadline(int clk,int ms){
  vb_musl_timespec t;FN(T_clock,"clock_gettime")(clk,&t);
  int64_t ns=(int64_t)t.tv_nsec+(int64_t)ms*1000000LL;
  t.tv_sec+=ns/1000000000LL;t.tv_nsec=(int32_t)(ns%1000000000LL);
  return t;
}

static int stage27_heap(void){
  T_malloc m=FN(T_malloc,"malloc");T_calloc c=FN(T_calloc,"calloc");
  T_realloc r=FN(T_realloc,"realloc");T_free f=FN(T_free,"free");
  T_aligned al=FN(T_aligned,"aligned_alloc");T_pmemalign pm=FN(T_pmemalign,"posix_memalign");
  T_usable us=FN(T_usable,"malloc_usable_size");T_errno loc=FN(T_errno,"__errno_location");
  const BindSlot*fs=&bind_slots[bind_index("free")];
  int same_free=fs->glob&&*(uint32_t*)(img+fs->glob)==(uint32_t)(uintptr_t)&vb_m_free;
  void*blk[96];int misaligned=0,usable_bad=0,pattern_bad=0;
  for(int i=0;i<96;i++){
    size_t n=1+(size_t)i*43;
    blk[i]=m(n);
    if(!blk[i]){for(int j=0;j<i;j++)f(blk[j]);logmsg("STAGE27_HEAP_FAIL malloc %d",i);return 0;}
    if((uintptr_t)blk[i]&7)misaligned++;
    if(us(blk[i])<n)usable_bad++;
    memset(blk[i],(int)(i&0xff),n);
  }
  for(int i=0;i<96;i++){
    size_t n=1+(size_t)i*43;
    unsigned char*p=(unsigned char*)blk[i];
    if(p[0]!=(i&0xff)||p[n-1]!=(i&0xff))pattern_bad++;
  }
  unsigned char*g=(unsigned char*)r(blk[10],64*1024);int grow_ok=g&&g[0]==10&&g[430]==10;
  if(g)blk[10]=g;
  for(int i=0;i<96;i++)f(blk[i]);
  unsigned*z=(unsigned*)c(1024,sizeof(unsigned));int zero_ok=z!=NULL;
  for(int i=0;z&&i<1024;i++)if(z[i])zero_ok=0;
  f(z);
  void*a64=al(64,1000);int a64_ok=a64&&!((uintptr_t)a64&63);f(a64);
  *loc()=0;void*abad=al(3,16);int abad_err=*loc();
  void*p4k=NULL;int pm_ok=pm(&p4k,4096,10000);int p4k_ok=pm_ok==0&&p4k&&!((uintptr_t)p4k&4095);f(p4k);
  void*pbad=NULL;int pm_bad=pm(&pbad,6,16);
  void*big=m(512u*1024u*1024u);int big_err=*loc();
  logmsg("STAGE27_HEAP misaligned=%d usable_bad=%d pattern_bad=%d grow=%d calloc_zero=%d aligned64=%d aligned_bad=%p/%d memalign4k=%d/%d memalign_bad=%d huge=%p/%d free_glob_same=%d",
    misaligned,usable_bad,pattern_bad,grow_ok,zero_ok,a64_ok,abad,abad_err,pm_ok,p4k_ok,pm_bad,big,big_err,same_free);
  if(big)f(big);
  return !misaligned&&!usable_bad&&!pattern_bad&&grow_ok&&zero_ok&&a64_ok&&abad==NULL&&
    abad_err==VB_LINUX_EINVAL&&p4k_ok&&pm_bad==VB_LINUX_EINVAL&&big==NULL&&big_err==VB_LINUX_ENOMEM&&same_free;
}

/* ---- shared state for worker threads ---- */
static vb_musl_pthread_mutex_t s27_mutex; /* zero = musl PTHREAD_MUTEX_INITIALIZER */
static volatile int s27_counter;
static volatile int s27_once_calls;
static vb_musl_pthread_once_t s27_once;
static volatile int s27_dtor_calls;
static vb_musl_pthread_key_t s27_key;
static vb_musl_sem_t s27_sem;
static vb_musl_pthread_cond_t s27_cond;   /* zero-initialized, REALTIME */
static volatile int s27_flag;
static vb_musl_pthread_rwlock_t s27_rw;
static volatile int s27_rw_got;
static volatile int s27_heap_errors;
static volatile uint32_t s27_self_seen[4];
static volatile int s27_stack_ok[4];

static void s27_once_fn(void){__sync_fetch_and_add(&s27_once_calls,1);}
static void s27_dtor(void*p){if(p==(void*)0x5A5A)__sync_fetch_and_add(&s27_dtor_calls,1);}

static void*s27_worker(void*arg){
  int idx=(int)(intptr_t)arg;
  T_mx lock=FN(T_mx,"pthread_mutex_lock"),unlock=FN(T_mx,"pthread_mutex_unlock");
  T_malloc m=FN(T_malloc,"malloc");T_free f=FN(T_free,"free");
  T_once once=FN(T_once,"pthread_once");T_setsp setsp=FN(T_setsp,"pthread_setspecific");
  T_pself self=FN(T_pself,"pthread_self");T_getattr ga=FN(T_getattr,"pthread_getattr_np");
  T_attr_gs gs=FN(T_attr_gs,"pthread_attr_getstack");T_yield y=FN(T_yield,"sched_yield");
  once(&s27_once,s27_once_fn);
  setsp(s27_key,(void*)0x5A5A);
  s27_self_seen[idx]=self();
  vb_musl_pthread_attr_t at;void*lo=NULL;size_t sz=0;int marker=0;
  if(ga(self(),&at)==0&&gs(&at,&lo,&sz)==0)
    s27_stack_ok[idx]=(uintptr_t)&marker>=(uintptr_t)lo&&(uintptr_t)&marker<(uintptr_t)lo+sz&&sz>=64*1024;
  for(int i=0;i<4000;i++){
    void*p=m(16+(i&255));
    if(!p){__sync_fetch_and_add(&s27_heap_errors,1);continue;}
    lock(&s27_mutex);s27_counter++;unlock(&s27_mutex);
    f(p);
    if((i&511)==0)y();
  }
  return (void*)(intptr_t)(100+idx);
}
static void*s27_signaller(void*arg){
  (void)arg;
  T_mx lock=FN(T_mx,"pthread_mutex_lock"),unlock=FN(T_mx,"pthread_mutex_unlock");
  T_cv sig=FN(T_cv,"pthread_cond_signal");
  sceKernelDelayThread(30000);
  lock(&s27_mutex);s27_flag=1;sig(&s27_cond);unlock(&s27_mutex);
  return NULL;
}
static void*s27_reader(void*arg){
  (void)arg;
  T_rwl rd=FN(T_rwl,"pthread_rwlock_rdlock"),un=FN(T_rwl,"pthread_rwlock_unlock");
  if(rd(&s27_rw)==0){s27_rw_got=1;un(&s27_rw);}
  return NULL;
}
static void*s27_detached(void*arg){
  (void)arg;
  FN(T_sem,"sem_post")(&s27_sem);
  return NULL;
}

static int stage27_threads(void){
  T_pcreate create=FN(T_pcreate,"pthread_create");T_pjoin join=FN(T_pjoin,"pthread_join");
  T_pself self=FN(T_pself,"pthread_self");
  T_attr ainit=FN(T_attr,"pthread_attr_init"),adestroy=FN(T_attr,"pthread_attr_destroy");
  T_attr_ss ass=FN(T_attr_ss,"pthread_attr_setstacksize");T_attr_gss agss=FN(T_attr_gss,"pthread_attr_getstacksize");
  T_attr_ds ads=FN(T_attr_ds,"pthread_attr_setdetachstate");
  T_keyc keyc=FN(T_keyc,"pthread_key_create");T_keyd keyd=FN(T_keyd,"pthread_key_delete");
  T_getsp getsp=FN(T_getsp,"pthread_getspecific");
  T_seminit sinit=FN(T_seminit,"sem_init");T_sem sdestroy=FN(T_sem,"sem_destroy");
  T_semt stw=FN(T_semt,"sem_timedwait");T_sem swait=FN(T_sem,"sem_wait");T_sem spost=FN(T_sem,"sem_post");
  T_errno loc=FN(T_errno,"__errno_location");
  memset(&s27_mutex,0,sizeof(s27_mutex));s27_counter=0;s27_once=0;s27_once_calls=0;s27_dtor_calls=0;
  int kc=keyc(&s27_key,s27_dtor);
  vb_musl_pthread_attr_t at;ainit(&at);
  int ss=ass(&at,96*1024);size_t got=0;agss(&at,&got);
  int ss_bad=ass(&at,100);
  vb_musl_pthread_t th[4]={0};int cr[4],jr[4];void*res[4]={0};
  for(int i=0;i<4;i++)cr[i]=create(&th[i],&at,s27_worker,(void*)(intptr_t)i);
  for(int i=0;i<4;i++)jr[i]=cr[i]==0?join(th[i],&res[i]):-1;
  adestroy(&at);
  int results_ok=1,self_ok=1,stack_ok=1;
  for(int i=0;i<4;i++){
    if(cr[i]||jr[i]||res[i]!=(void*)(intptr_t)(100+i))results_ok=0;
    if(s27_self_seen[i]!=th[i])self_ok=0;
    if(!s27_stack_ok[i])stack_ok=0;
  }
  void*main_tls=getsp(s27_key);
  int kd=keyd(s27_key);
  int jself=join(self(),NULL);
  logmsg("STAGE27_WORKERS key=%d stack_set=%d/%u stack_small=%d create=%d/%d/%d/%d join=%d/%d/%d/%d results=%d counter=%d heap_err=%d once=%d tls_dtor=%d main_tls=%p self_match=%d stack_bounds=%d keydel=%d join_self=%d",
    kc,ss,(unsigned)got,ss_bad,cr[0],cr[1],cr[2],cr[3],jr[0],jr[1],jr[2],jr[3],results_ok,
    s27_counter,s27_heap_errors,s27_once_calls,s27_dtor_calls,main_tls,self_ok,stack_ok,kd,jself);
  int ok=kc==0&&ss==0&&got==96*1024&&ss_bad==VB_LINUX_EINVAL&&results_ok&&s27_counter==16000&&
    !s27_heap_errors&&s27_once_calls==1&&s27_dtor_calls==4&&main_tls==NULL&&self_ok&&stack_ok&&
    kd==0&&jself==35;
  /* detached thread + semaphore */
  int si=sinit(&s27_sem,0,0);
  vb_musl_pthread_attr_t da;ainit(&da);int dset=ads(&da,VB_PTHREAD_CREATE_DETACHED);
  vb_musl_pthread_t dt=0;int dc=create(&dt,&da,s27_detached,NULL);adestroy(&da);
  vb_musl_timespec dl=deadline(VB_MUSL_CLOCK_REALTIME,2000);
  int dw=stw(&s27_sem,&dl);
  *loc()=0;
  vb_musl_timespec quick=deadline(VB_MUSL_CLOCK_REALTIME,60);
  int64_t t0=mono_ms();int to=stw(&s27_sem,&quick);int to_err=*loc();int64_t sem_ms=mono_ms()-t0;
  int sp=spost(&s27_sem),sw=swait(&s27_sem),sd=sdestroy(&s27_sem);
  sceKernelDelayThread(50000);
  unsigned live=vb_pt_live_records();
  logmsg("STAGE27_DETACH_SEM init=%d setdetach=%d create=%d wait=%d timeout=%d/%d ms=%lld post=%d wait=%d destroy=%d live_records=%u",
    si,dset,dc,dw,to,to_err,(long long)sem_ms,sp,sw,sd,live);
  ok=ok&&si==0&&dset==0&&dc==0&&dw==0&&to==-1&&to_err==VB_LINUX_ETIMEDOUT&&sem_ms>=40&&sem_ms<1500&&
     sp==0&&sw==0&&sd==0&&live==1; /* only the adopted main thread record remains */
  return ok;
}

static int stage27_sync(void){
  T_mxinit mxinit=FN(T_mxinit,"pthread_mutex_init");T_mx mxd=FN(T_mx,"pthread_mutex_destroy");
  T_mx lock=FN(T_mx,"pthread_mutex_lock"),unlock=FN(T_mx,"pthread_mutex_unlock"),trylock=FN(T_mx,"pthread_mutex_trylock");
  T_mxa mai=FN(T_mxa,"pthread_mutexattr_init"),mad=FN(T_mxa,"pthread_mutexattr_destroy");
  T_mxa_type mat=FN(T_mxa_type,"pthread_mutexattr_settype");
  T_cvinit cvinit=FN(T_cvinit,"pthread_cond_init");T_cv cvd=FN(T_cv,"pthread_cond_destroy");
  T_cv cvb=FN(T_cv,"pthread_cond_broadcast");
  T_cvwait cvw=FN(T_cvwait,"pthread_cond_wait");T_cvtwait cvt=FN(T_cvtwait,"pthread_cond_timedwait");
  T_cva cai=FN(T_cva,"pthread_condattr_init"),cad=FN(T_cva,"pthread_condattr_destroy");
  T_cva_clk cac=FN(T_cva_clk,"pthread_condattr_setclock");
  T_rwinit rwi=FN(T_rwinit,"pthread_rwlock_init");T_rwl rwd=FN(T_rwl,"pthread_rwlock_destroy");
  T_rwl rdl=FN(T_rwl,"pthread_rwlock_rdlock"),wrl=FN(T_rwl,"pthread_rwlock_wrlock"),rwu=FN(T_rwl,"pthread_rwlock_unlock");
  T_pcreate create=FN(T_pcreate,"pthread_create");T_pjoin join=FN(T_pjoin,"pthread_join");
  T_pself self=FN(T_pself,"pthread_self");
  T_setname sn=FN(T_setname,"pthread_setname_np");T_getname gn=FN(T_getname,"pthread_getname_np");
  T_sched gsp=FN(T_sched,"pthread_getschedparam");T_getattr ga=FN(T_getattr,"pthread_getattr_np");
  T_attr_gs gs=FN(T_attr_gs,"pthread_attr_getstack");
  /* mutex types */
  vb_musl_pthread_mutexattr_t ma;vb_musl_pthread_mutex_t ec,rc,nm;
  mai(&ma);int t1=mat(&ma,VB_PTHREAD_MUTEX_ERRORCHECK);int i1=mxinit(&ec,&ma);
  int l1=lock(&ec),relock=lock(&ec),u1=unlock(&ec),u_bad=unlock(&ec);
  mat(&ma,VB_PTHREAD_MUTEX_RECURSIVE);int i2=mxinit(&rc,&ma);
  int r1=lock(&rc),r2=lock(&rc),r3=unlock(&rc),r4=unlock(&rc);
  int tbad=mat(&ma,7);mad(&ma);
  int i3=mxinit(&nm,NULL);int n1=lock(&nm),busy=trylock(&nm),n2=unlock(&nm),n3=trylock(&nm),n4=unlock(&nm);
  int d1=mxd(&ec),d2=mxd(&rc),d3=mxd(&nm);
  logmsg("STAGE27_MUTEX errorcheck=%d/%d lock=%d relock=%d unlock=%d unlock_unowned=%d recursive=%d %d/%d/%d/%d settype_bad=%d normal=%d lock=%d trylock_busy=%d unlock=%d trylock=%d unlock=%d destroy=%d/%d/%d",
    t1,i1,l1,relock,u1,u_bad,i2,r1,r2,r3,r4,tbad,i3,n1,busy,n2,n3,n4,d1,d2,d3);
  int mx_ok=t1==0&&i1==0&&l1==0&&relock==35&&u1==0&&u_bad==VB_LINUX_EPERM&&i2==0&&r1==0&&r2==0&&r3==0&&r4==0&&
    tbad==VB_LINUX_EINVAL&&i3==0&&n1==0&&busy==VB_LINUX_EBUSY&&n2==0&&n3==0&&n4==0&&d1==0&&d2==0&&d3==0;
  /* condition: monotonic timed wait, then signal from a thread */
  vb_musl_pthread_condattr_t ca;vb_musl_pthread_cond_t mono;
  cai(&ca);int ck=cac(&ca,VB_MUSL_CLOCK_MONOTONIC);int ck_bad=cac(&ca,2);int ci=cvinit(&mono,&ca);cad(&ca);
  memset(&s27_mutex,0,sizeof(s27_mutex));
  lock(&s27_mutex);
  vb_musl_timespec dl=deadline(VB_MUSL_CLOCK_MONOTONIC,120);
  int64_t t0=mono_ms();int tw=cvt(&mono,&s27_mutex,&dl);int64_t waited=mono_ms()-t0;
  vb_musl_timespec bad=dl;bad.tv_nsec=1000000000;int tw_bad=cvt(&mono,&s27_mutex,&bad);
  unlock(&s27_mutex);
  int cd=cvd(&mono);
  memset(&s27_cond,0,sizeof(s27_cond));s27_flag=0;
  vb_musl_pthread_t sg=0;
  lock(&s27_mutex);
  int sc=create(&sg,NULL,s27_signaller,NULL);
  int loops=0,wr=0;
  while(!s27_flag&&sc==0&&loops<100){wr=cvw(&s27_cond,&s27_mutex);loops++;}
  int flag=s27_flag;
  unlock(&s27_mutex);
  int sj=sc==0?join(sg,NULL):-1;
  int cb=cvb(&s27_cond);int cd2=cvd(&s27_cond);
  logmsg("STAGE27_COND setclock=%d bad_clock=%d init=%d timedwait=%d waited_ms=%lld bad_ts=%d destroy=%d signal: create=%d wait=%d loops=%d flag=%d join=%d broadcast=%d destroy=%d",
    ck,ck_bad,ci,tw,(long long)waited,tw_bad,cd,sc,wr,loops,flag,sj,cb,cd2);
  int cv_ok=ck==0&&ck_bad==VB_LINUX_EINVAL&&ci==0&&tw==VB_LINUX_ETIMEDOUT&&waited>=90&&waited<1500&&
    tw_bad==VB_LINUX_EINVAL&&cd==0&&sc==0&&wr==0&&flag==1&&sj==0&&cb==0&&cd2==0;
  /* rwlock: concurrent readers, writer excludes readers */
  int rwinit=rwi(&s27_rw,NULL);
  int rd1=rdl(&s27_rw);s27_rw_got=0;
  vb_musl_pthread_t rt=0;int rc1=create(&rt,NULL,s27_reader,NULL);int rj1=rc1==0?join(rt,NULL):-1;
  int concurrent=s27_rw_got;
  int ru1=rwu(&s27_rw);
  int wl=wrl(&s27_rw);s27_rw_got=0;
  vb_musl_pthread_t rt2=0;int rc2=create(&rt2,NULL,s27_reader,NULL);
  sceKernelDelayThread(60000);
  int blocked=(s27_rw_got==0);
  int ru2=rwu(&s27_rw);
  int rj2=rc2==0?join(rt2,NULL):-1;
  int after=s27_rw_got;
  int rwdd=rwd(&s27_rw);
  logmsg("STAGE27_RWLOCK init=%d rd=%d reader_concurrent=%d/%d/%d unlock=%d wr=%d reader_blocked=%d create=%d unlock=%d join=%d reader_after=%d destroy=%d",
    rwinit,rd1,rc1,rj1,concurrent,ru1,wl,blocked,rc2,ru2,rj2,after,rwdd);
  int rw_ok=rwinit==0&&rd1==0&&rc1==0&&rj1==0&&concurrent==1&&ru1==0&&wl==0&&blocked&&rc2==0&&
    ru2==0&&rj2==0&&after==1&&rwdd==0;
  /* naming, scheduling, main-thread stack */
  char name[32]={0};
  int sn1=sn(self(),"vb-main"),gn1=gn(self(),name,sizeof(name));
  int sn_long=sn(self(),"0123456789abcdef");char tiny[4];int gn_small=gn(self(),tiny,sizeof(tiny));
  int policy=-1;vb_musl_sched_param sp={0};int gs1=gsp(self(),&policy,&sp);
  vb_musl_pthread_attr_t ma2;void*lo=NULL;size_t sz=0;int marker=0;
  int g1=ga(self(),&ma2),g2=g1==0?gs(&ma2,&lo,&sz):-1;
  int inside=(uintptr_t)&marker>=(uintptr_t)lo&&(uintptr_t)&marker<(uintptr_t)lo+sz;
  logmsg("STAGE27_THREADINFO setname=%d getname=%d '%s' long=%d small=%d sched=%d policy=%d prio=%d getattr=%d getstack=%d lo=%p size=%u marker_inside=%d",
    sn1,gn1,name,sn_long,gn_small,gs1,policy,sp.sched_priority,g1,g2,lo,(unsigned)sz,inside);
  int info_ok=sn1==0&&gn1==0&&strcmp(name,"vb-main")==0&&sn_long==34&&gn_small==34&&gs1==0&&policy==0&&
    sp.sched_priority==0&&g1==0&&g2==0&&inside&&sz>=16*1024;
  return mx_ok&&cv_ok&&rw_ok&&info_ok;
}

#ifndef S27_MASK
#define S27_MASK 7 /* bisect switch; default runs everything */
#endif
static int stage27_tests(void){
  SceKernelFreeMemorySizeInfo fi={0};fi.size=sizeof(fi);
  unsigned before=sceKernelGetFreeMemorySize(&fi)>=0?(unsigned)fi.size_user:0;
  int h=(S27_MASK&1)?stage27_heap():1;logmsg("STAGE27_RESULT heap=%d",h);
  int t=(S27_MASK&2)?stage27_threads():1;logmsg("STAGE27_RESULT threads=%d",t);
  int s=(S27_MASK&4)?stage27_sync():1;logmsg("STAGE27_RESULT sync=%d",s);
  unsigned after=sceKernelGetFreeMemorySize(&fi)>=0?(unsigned)fi.size_user:0;
  struct mallinfo mi=mallinfo();
  logmsg("STAGE27_SUMMARY heap=%d threads=%d sync=%d free_user_before=%u after=%u newlib_arena=%d inuse=%d",
    h,t,s,before,after,mi.arena,mi.uordblks);
  return h&&t&&s;
}
