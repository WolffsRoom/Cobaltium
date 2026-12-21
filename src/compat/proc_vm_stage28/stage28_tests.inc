/* Stage 28 tests, called through the patched Cobalt JUMP_SLOT pointers. */
typedef unsigned long(*T_auxv)(unsigned long);
typedef long(*T_sysconf)(int);
typedef int(*T_pid)(void);
typedef unsigned(*T_uid)(void);
typedef int(*T_rlim)(int,vb_musl_rlimit*);
typedef int(*T_uname)(vb_musl_utsname*);
typedef ssize_t(*T_rand)(void*,size_t,unsigned);
typedef int(*T_nsleep)(int,int,const vb_musl_timespec*,vb_musl_timespec*);
typedef int(*T_aff)(int,size_t,void*);
typedef int(*T_madv)(void*,size_t,int);
typedef int(*T_minc)(void*,size_t,unsigned char*);
typedef void*(*T_mmap28)(void*,size_t,int,int,int,int64_t);
typedef int(*T_munmap28)(void*,size_t);

static int stage28_info(void){
  T_errno loc=FN(T_errno,"__errno_location");
  T_auxv aux=FN(T_auxv,"getauxval");T_sysconf sc=FN(T_sysconf,"sysconf");
  T_pid gp=FN(T_pid,"getpid");T_uid gu=FN(T_uid,"getuid");T_uid geu=FN(T_uid,"geteuid");
  T_rlim rl=FN(T_rlim,"getrlimit");T_uname un=FN(T_uname,"uname");
  unsigned long page=aux(VB_AT_PAGESZ),hw=aux(VB_AT_HWCAP),hw2=aux(VB_AT_HWCAP2);
  const unsigned char*rnd=(const unsigned char*)(uintptr_t)aux(VB_AT_RANDOM);
  int rnd_nonzero=0;for(int i=0;rnd&&i<16;i++)rnd_nonzero|=rnd[i];
  *loc()=0;unsigned long unk=aux(999);int unk_err=*loc();
  long sp=sc(VB_SC_PAGESIZE),on=sc(VB_SC_NPROCESSORS_ONLN),cf=sc(VB_SC_NPROCESSORS_CONF);
  long ph=sc(VB_SC_PHYS_PAGES),av=sc(VB_SC_AVPHYS_PAGES),om=sc(VB_SC_OPEN_MAX),tk=sc(VB_SC_CLK_TCK);
  *loc()=777;long pw=sc(VB_SC_GETPW_R_SIZE_MAX);int pw_err=*loc();
  *loc()=0;long bad=sc(9999);int bad_err=*loc();
  int pid=gp();unsigned uid=gu(),euid=geu();
  const BindSlot*eb=&bind_slots[bind_index("geteuid")];
  vb_musl_rlimit st={0},nf={0},as={0},bogus={0};
  int r1=rl(VB_RLIMIT_STACK,&st),r2=rl(VB_RLIMIT_NOFILE,&nf),r3=rl(VB_RLIMIT_AS,&as);
  *loc()=0;int r4=rl(99,&bogus);int r4e=*loc();
  vb_musl_utsname u;int ur=un(&u);
  logmsg("STAGE28_AUXV page=%lu hwcap=0x%lx neon=%d vfpv3=%d hwcap2=0x%lx random=%p nonzero=%d unknown=%lu/%d",
    page,hw,!!(hw&VB_HWCAP_NEON),!!(hw&VB_HWCAP_VFPv3),hw2,(const void*)rnd,!!rnd_nonzero,unk,unk_err);
  logmsg("STAGE28_SYSCONF page=%ld online=%ld conf=%ld phys=%ld avphys=%ld open=%ld tck=%ld getpw=%ld/%d bad=%ld/%d",
    sp,on,cf,ph,av,om,tk,pw,pw_err,bad,bad_err);
  logmsg("STAGE28_IDS pid=%d uid=%u euid=%u euid_abs_slot=%d rl_stack=%d/%llu rl_nofile=%d/%llu rl_as=%d/%llu rl_bad=%d/%d",
    pid,uid,euid,eb->count==2,r1,(unsigned long long)st.rlim_cur,r2,(unsigned long long)nf.rlim_cur,
    r3,(unsigned long long)as.rlim_cur,r4,r4e);
  logmsg("STAGE28_UNAME rc=%d sysname=%s release=%s machine=%s",ur,u.sysname,u.release,u.machine);
  return page==4096&&(hw&VB_HWCAP_NEON)&&(hw&VB_HWCAP_VFPv3)&&hw2==0&&rnd&&rnd_nonzero&&unk==0&&unk_err==2&&
    sp==4096&&on==3&&cf==4&&ph==131072&&av>0&&av<=ph&&om==256&&tk==100&&pw==-1&&pw_err==777&&
    bad==-1&&bad_err==VB_LINUX_EINVAL&&pid>0&&uid==0&&euid==0&&eb->count==2&&
    r1==0&&st.rlim_cur>=16*1024&&st.rlim_cur==st.rlim_max&&r2==0&&nf.rlim_cur==256&&r3==0&&as.rlim_cur>0&&
    r4==-1&&r4e==VB_LINUX_EINVAL&&ur==0&&strcmp(u.sysname,"PSVita")==0&&strcmp(u.machine,"armv7l")==0&&u.release[0];
}

static int stage28_time_random(void){
  T_errno loc=FN(T_errno,"__errno_location");
  T_rand gr=FN(T_rand,"getrandom");T_nsleep ns=FN(T_nsleep,"clock_nanosleep");
  T_aff aff=FN(T_aff,"sched_getaffinity");
  unsigned char a[256],b[256];memset(a,0,sizeof(a));memset(b,0,sizeof(b));
  ssize_t ra=gr(a,sizeof(a),0),rb=gr(b,sizeof(b),VB_GRND_NONBLOCK);
  int differ=memcmp(a,b,sizeof(a))!=0;int nonzero=0;for(int i=0;i<256;i++)nonzero|=a[i];
  *loc()=0;ssize_t rbad=gr(a,8,8);int rbad_e=*loc();
  vb_musl_timespec rel={0,30000000,0};
  int64_t t0=mono_ms();int n1=ns(VB_MUSL_CLOCK_MONOTONIC,0,&rel,NULL);int64_t e1=mono_ms()-t0;
  vb_musl_timespec abs=deadline(VB_MUSL_CLOCK_MONOTONIC,40);
  t0=mono_ms();int n2=ns(VB_MUSL_CLOCK_MONOTONIC,VB_TIMER_ABSTIME,&abs,NULL);int64_t e2=mono_ms()-t0;
  vb_musl_timespec past=deadline(VB_MUSL_CLOCK_REALTIME,0);past.tv_sec-=1;
  vb_musl_timespec negns=past;negns.tv_nsec=-1;int n6=ns(VB_MUSL_CLOCK_REALTIME,VB_TIMER_ABSTIME,&negns,NULL);
  t0=mono_ms();int n3=ns(VB_MUSL_CLOCK_REALTIME,VB_TIMER_ABSTIME,&past,NULL);int64_t e3=mono_ms()-t0;
  vb_musl_timespec badts={0,1000000000,0};int n4=ns(VB_MUSL_CLOCK_MONOTONIC,0,&badts,NULL);
  int n5=ns(2,0,&rel,NULL);
  uint32_t mask[32];memset(mask,0xEE,sizeof(mask));
  int a1=aff(0,sizeof(mask),mask);int tail_zero=1;for(int i=1;i<32;i++)if(mask[i])tail_zero=0;
  *loc()=0;int a2=aff(0,2,mask);int a2e=*loc();
  *loc()=0;int a3=aff(0x7ffffff0,sizeof(mask),mask);int a3e=*loc();
  logmsg("STAGE28_RANDOM r=%d/%d differ=%d nonzero=%d badflags=%d/%d",(int)ra,(int)rb,differ,!!nonzero,(int)rbad,rbad_e);
  logmsg("STAGE28_NANOSLEEP rel=%d/%lldms abs=%d/%lldms past=%d/%lldms bad_ts=%d neg_nsec=%d cputime=%d",
    n1,(long long)e1,n2,(long long)e2,n3,(long long)e3,n4,n6,n5);
  logmsg("STAGE28_AFFINITY rc=%d mask=0x%x tail_zero=%d small=%d/%d other_pid=%d/%d",a1,mask[0],tail_zero,a2,a2e,a3,a3e);
  return ra==256&&rb==256&&differ&&nonzero&&rbad==-1&&rbad_e==VB_LINUX_EINVAL&&
    n1==0&&e1>=25&&e1<1000&&n2==0&&e2>=35&&e2<1000&&n3==0&&e3<20&&n4==VB_LINUX_EINVAL&&n6==VB_LINUX_EINVAL&&n5==VB_LINUX_ENOTSUP&&
    a1==0&&mask[0]&&!(mask[0]&~0xFu)&&tail_zero&&a2==-1&&a2e==VB_LINUX_EINVAL&&a3==-1&&a3e==3;
}

static int stage28_vm_advice(void){
  T_errno loc=FN(T_errno,"__errno_location");
  T_mmap28 mm=FN(T_mmap28,"mmap");T_munmap28 mu=FN(T_munmap28,"munmap");
  T_madv mad=FN(T_madv,"madvise");T_minc mic=FN(T_minc,"mincore");T_madv msy=FN(T_madv,"msync");
  const size_t len=64*1024;
  unsigned char*p=(unsigned char*)mm(NULL,len,VB_PROT_READ|VB_PROT_WRITE,VB_MAP_PRIVATE|VB_MAP_ANONYMOUS,-1,0);
  if(p==VB_MAP_FAILED){logmsg("STAGE28_VM_FAIL mmap");return 0;}
  memset(p,0xAB,len);
  int d=mad(p,8192,VB_MADV_DONTNEED);
  int zeroed=1,kept=1;
  for(size_t i=0;i<8192;i++)if(p[i])zeroed=0;
  for(size_t i=8192;i<len;i++)if(p[i]!=0xAB)kept=0;
  int w=mad(p,len,3);
  *loc()=0;int un=mad(p+1,4096,0);int une=*loc();
  int local=0;*loc()=0;int um=mad((void*)(((uintptr_t)&local)&~4095u),4096,0);int ume=*loc();
  *loc()=0;int bad=mad(p,4096,9);int bade=*loc();
  unsigned char vec[16];memset(vec,0,sizeof(vec));int mc=mic(p,len,vec);int all=1;for(int i=0;i<16;i++)if(vec[i]!=1)all=0;
  int ms=msy(p,len,VB_MS_SYNC);*loc()=0;int msb=msy(p,len,VB_MS_SYNC|VB_MS_ASYNC);int msbe=*loc();
  int unmap=mu(p,len);
  const BindSlot*z=&bind_slots[bind_index("_ZTHN2v88internal12trap_handler21g_thread_in_wasm_codeE")];
  uint32_t zg=z->glob?*(uint32_t*)(img+z->glob):1u,zj=z->jump?*(uint32_t*)(img+z->jump):1u;
  logmsg("STAGE28_VM dontneed=%d zeroed=%d kept=%d willneed=%d unaligned=%d/%d unmapped=%d/%d badadvice=%d/%d mincore=%d/%d msync=%d bad=%d/%d munmap=%d tls_weak glob=0x%08x jump=0x%08x",
    d,zeroed,kept,w,un,une,um,ume,bad,bade,mc,all,ms,msb,msbe,unmap,zg,zj);
  return d==0&&zeroed&&kept&&w==0&&un==-1&&une==VB_LINUX_EINVAL&&um==-1&&ume==VB_LINUX_ENOMEM&&
    bad==-1&&bade==VB_LINUX_EINVAL&&mc==0&&all&&ms==0&&msb==-1&&msbe==VB_LINUX_EINVAL&&unmap==0&&
    z->count==2&&zg==0&&zj==0;
}

#ifndef S28_MASK
#define S28_MASK 7
#endif
static int stage28_tests(void){
  int i=(S28_MASK&1)?stage28_info():1;logmsg("STAGE28_RESULT info=%d",i);
  int t=(S28_MASK&2)?stage28_time_random():1;logmsg("STAGE28_RESULT time_random=%d",t);
  int v=(S28_MASK&4)?stage28_vm_advice():1;logmsg("STAGE28_RESULT vm=%d",v);
  logmsg("STAGE28_SUMMARY info=%d time_random=%d vm=%d",i,t,v);
  return i&&t&&v;
}
