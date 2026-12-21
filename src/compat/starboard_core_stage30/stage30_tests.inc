/* Stage 30 tests: Starboard 18 core through the patched Cobalt slots. */
#include <psp2/kernel/processmgr.h>
typedef void(*T_sblog)(int,const char*);
typedef void(*T_sblograw)(const char*);
typedef bool(*T_getpath)(int,char*,int);
typedef bool(*T_hascap)(int);
typedef const char*(*T_cstr)(void);
typedef uint64_t(*T_u64)(void);
typedef int(*T_int0)(void);
typedef int(*T_errstr)(int,char*,int);
typedef int(*T_stack)(void**,int);
typedef bool(*T_symb)(const void*,char*,int);
typedef int64_t(*T_i64)(void);
typedef bool(*T_bool0)(void);
typedef bool(*T_raise)(int,vb_SbPlatformErrorCallback,void*);
typedef void(*T_void0)(void);
typedef void(*T_voidi)(int);
typedef const void*(*T_ext)(const char*);
typedef bool(*T_sign)(const uint8_t*,size_t,uint8_t*,size_t);
typedef uint32_t(*T_sched30)(vb_SbEventCallback,void*,int64_t);
typedef void(*T_cancel)(uint32_t);

#define GLOBPTR(name) ((const void*)(uintptr_t)*(uint32_t*)(img+bind_slots[bind_index(name)].glob))

static int s30_file_size(const char*path){
  SceIoStat st;memset(&st,0,sizeof(st));
  return sceIoGetstat(path,&st)<0?-1:(int)st.st_size;
}
static int s30_is_dir(const char*path){
  SceIoStat st;memset(&st,0,sizeof(st));
  return sceIoGetstat(path,&st)>=0&&SCE_S_ISDIR(st.st_mode);
}

static int stage30_constants(void){
  int ok=1;
  const char*names[6]={"kSbFileMaxName","kSbFileMaxPath","kSbFileSepChar","kSbFileSepString",
                       "kSbMaxSystemPathCacheDirectorySize","kSbMaxThreads"};
  for(int i=0;i<6;i++){const BindSlot*b=&bind_slots[bind_index(names[i])];if(!b->glob||b->jump)ok=0;}
  int32_t mn=*(const int32_t*)GLOBPTR("kSbFileMaxName"),mp=*(const int32_t*)GLOBPTR("kSbFileMaxPath");
  char sc=*(const char*)GLOBPTR("kSbFileSepChar");
  const char*ss=*(const char*const*)GLOBPTR("kSbFileSepString"); /* const char*: one more load */
  uint32_t cache=*(const uint32_t*)GLOBPTR("kSbMaxSystemPathCacheDirectorySize");
  uint32_t mt=*(const uint32_t*)GLOBPTR("kSbMaxThreads");
  logmsg("STAGE30_CONSTANTS slots_ok=%d max_name=%d max_path=%d sep_char='%c' sep_string='%s' cache=%u max_threads=%u",
    ok,(int)mn,(int)mp,sc,ss?ss:"(null)",(unsigned)cache,(unsigned)mt);
  return ok&&mn==256&&mp==1024&&sc=='/'&&ss&&strcmp(ss,"/")==0&&cache==(24u<<20)&&mt==64;
}

static int stage30_log_paths(void){
  T_sblog lg=FN(T_sblog,"SbLog");T_sblograw raw=FN(T_sblograw,"SbLogRaw");
  T_getpath gp=FN(T_getpath,"SbSystemGetPath");T_getpath prop=FN(T_getpath,"SbSystemGetProperty");
  uint32_t b0=vb_sb_log_bytes();
  lg(1,"STAGE30 SbLog info line\n");raw("STAGE30 SbLogRaw line\n");
  uint32_t b1=vb_sb_log_bytes();
  int fsz=s30_file_size("ux0:data/vitabrowser/cobalt27/log/starboard.log");
  char p[9][128];bool r[9];
  for(int i=0;i<9;i++){memset(p[i],0,sizeof(p[i]));r[i]=gp(i,p[i],sizeof(p[i]));}
  int dirs=s30_is_dir(p[1])&&s30_is_dir(p[2])&&s30_is_dir(p[5])&&s30_is_dir(p[7])&&s30_is_dir(p[8]);
  char small[8];memset(small,'#',sizeof(small));
  bool rs=gp(1,small,sizeof(small));int untouched=1;for(int i=0;i<8;i++)if(small[i]!='#')untouched=0;
  bool rn=gp(1,NULL,64),ri=gp(99,p[0],sizeof(p[0]));
  logmsg("STAGE30_LOG bytes=%u->%u file=%d",(unsigned)b0,(unsigned)b1,fsz);
  logmsg("STAGE30_PATHS content=%d:%s cache=%d:%s debug=%d:%s font=%d:%s fontcfg=%d:%s",r[0],p[0],r[1],p[1],r[2],p[2],r[3],p[3],r[4],p[4]);
  logmsg("STAGE30_PATHS temp=%d:%s exe=%d:%s storage=%d:%s files=%d:%s dirs_exist=%d short=%d/%d null=%d invalid=%d",
    r[5],p[5],r[6],p[6],r[7],p[7],r[8],p[8],dirs,rs,untouched,rn,ri);
  char v[14][64];bool pr[14];
  for(int i=0;i<14;i++){memset(v[i],0,sizeof(v[i]));pr[i]=prop(i,v[i],sizeof(v[i]));}
  char ps[4];memset(ps,'#',sizeof(ps));bool prs=prop(8,ps,sizeof(ps));int pun=ps[0]=='#'&&ps[3]=='#';
  logmsg("STAGE30_PROPS firmware=%d:%s friendly=%d:%s manufacturer=%d:%s model=%d:%s platform=%d:%s limit_ad=%d:%s device=%d:%s cert=%d chipset=%d year=%d short=%d/%d invalid=%d",
    pr[2],v[2],pr[3],v[3],pr[4],v[4],pr[5],v[5],pr[8],v[8],pr[12],v[12],pr[13],v[13],pr[0],pr[1],pr[6],prs,pun,prop(99,v[0],64));
  (void)fsz;
  return b1==b0+46&&r[0]&&strcmp(p[0],"app0:content")==0&&r[1]&&r[2]&&r[3]&&r[4]&&r[5]&&
    r[6]&&strcmp(p[6],"app0:eboot.bin")==0&&r[7]&&r[8]&&dirs&&!rs&&untouched&&!rn&&!ri&&
    pr[3]&&pr[4]&&pr[5]&&pr[8]&&strcmp(v[8],"PSVita")==0&&pr[12]&&pr[13]&&strcmp(v[13],"GAME")==0&&
    !pr[0]&&!pr[1]&&!pr[6]&&!prs&&pun;
}

static void*s30_fr[16];static int s30_fn;
__attribute__((noinline)) static int s30_d1(void){s30_fn=FN(T_stack,"SbSystemGetStack")(s30_fr,16);__asm__ volatile("");return s30_fn;}
__attribute__((noinline)) static int s30_d2(void){int r=s30_d1();__asm__ volatile("");return r+0;}
__attribute__((noinline)) static int s30_d3(void){int r=s30_d2();__asm__ volatile("");return r+0;}
static int s30_in(void*pc,void*fn){uintptr_t a=(uintptr_t)pc,f=(uintptr_t)fn&~1u;return a>f&&a<f+512;}
static int stage30_system(void){
  T_errno loc=FN(T_errno,"__errno_location");
  T_hascap cap=FN(T_hascap,"SbSystemHasCapability");T_cstr loc_id=FN(T_cstr,"SbSystemGetLocaleId");
  T_u64 rnd=FN(T_u64,"SbSystemGetRandomUInt64");T_int0 last=FN(T_int0,"SbSystemGetLastError");
  T_errstr es=FN(T_errstr,"SbSystemGetErrorString");T_stack stk=FN(T_stack,"SbSystemGetStack");
  T_symb sym=FN(T_symb,"SbSystemSymbolize");
  T_i64 tot=FN(T_i64,"SbSystemGetTotalCPUMemory"),used=FN(T_i64,"SbSystemGetUsedCPUMemory"),gpu=FN(T_i64,"SbSystemGetUsedGPUMemory");
  T_bool0 net=FN(T_bool0,"SbSystemNetworkIsDisconnected"),dbg=FN(T_bool0,"SbSystemIsDebuggerAttached");
  T_raise rpe=FN(T_raise,"SbSystemRaisePlatformError");T_void0 hide=FN(T_void0,"SbSystemHideSplashScreen");
  T_ext ext=FN(T_ext,"SbSystemGetExtension");T_sign sign=FN(T_sign,"SbSystemSignWithCertificationSecretKey");
  T_cstr tz=FN(T_cstr,"SbTimeZoneGetName");
  bool rev=cap(0),gpucap=cap(1),badcap=cap(99);
  const char*lid=loc_id();
  int lid_ok=lid&&strlen(lid)==5&&lid[2]=='_';
  uint64_t r1=rnd(),r2=rnd();
  *loc()=111;int le=last();
  char eb[64];int el=es(111,eb,sizeof(eb));int el_null=es(111,NULL,0);
  char e5[5];int el5=es(111,e5,sizeof(e5));char eu[32];int elu=es(4000,eu,sizeof(eu));
  void*fr[16];memset(fr,0,sizeof(fr));int n=stk(fr,16);
  void*f1[1]={0};int n1=stk(f1,1);
  uintptr_t here=(uintptr_t)&stage30_system;
  int frame0_here=n>0&&(uintptr_t)fr[0]>here&&(uintptr_t)fr[0]<here+4096;
  memset(s30_fr,0,sizeof(s30_fr));int dn=s30_d3();
  int chain=dn>=4&&s30_in(s30_fr[0],(void*)s30_d1)&&s30_in(s30_fr[1],(void*)s30_d2)&&s30_in(s30_fr[2],(void*)s30_d3);
  /* libcobalt EHABI table lookup and dynsym symbolization */
  const void*m_exidx;int m_n;const uint8_t*m_dynsym;const char*m_strtab;
  vb_sb_module_get(&m_exidx,&m_n,&m_dynsym,&m_strtab);
  uint32_t fn_va=0;const char*fn_name=NULL;
  for(unsigned i=1;i<1385&&!fn_va;i++){
    const Elf32_Sym*s=(const Elf32_Sym*)(m_dynsym+i*16);
    if(s->st_shndx&&ELF32_ST_TYPE(s->st_info)==STT_FUNC&&s->st_size>8){fn_va=s->st_value&~1u;fn_name=m_strtab+s->st_name;}
  }
  int nrec=0;void*tab=__gnu_Unwind_Find_exidx((uint32_t)(uintptr_t)(img+fn_va+4),&nrec);
  int own_nrec=0;void*own=__gnu_Unwind_Find_exidx((uint32_t)here,&own_nrec);
  char sb[96];bool sy=fn_va&&sym(img+fn_va+4,sb,sizeof(sb));
  char so[32];bool sy_own=sym((const void*)here,so,sizeof(so));
  int64_t T=tot(),U=used(),G=gpu();
  bool disc=net(),dbgv=dbg();
  static volatile int cb_called=0;
  bool pe=rpe(0,(vb_SbPlatformErrorCallback)0,(void*)&cb_called);
  hide();
  const BindSlot*xs=&bind_slots[bind_index("SbSystemGetExtension")];
  const void*x1=ext("dev.cobalt.extension.Graphics");
  uint32_t other=xs->glob?*(uint32_t*)(img+xs->glob):0;
  const void*x2=other?((T_ext)(uintptr_t)other)("dev.cobalt.extension.Platform_Service"):(const void*)1;
  uint8_t dig[32];bool sg=sign((const uint8_t*)"abc",3,dig,32);
  const char*tzn=tz();
  vb_musl_rlimit as={0};vb_p_getrlimit(VB_RLIMIT_AS,&as);
  logmsg("STAGE30_SYSTEM reversed_enter=%d gpu_cap=%d bad_cap=%d locale=%s random=%d last_error=%d errstr=%d:'%s' null=%d short=%d:'%s' unknown=%d:'%s'",
    rev,gpucap,badcap,lid?lid:"(null)",r1!=r2&&r1&&r2,le,el,eb,el_null,el5,e5,elu,eu);
  logmsg("STAGE30_STACK chain=%d/%d frames=%d frame0_in_caller=%d one=%d f0=%p f1=%p f2=%p cobalt_exidx=%p/%d expected=%p/%d own_exidx=%d sym=%d:'%s' expect='%s' sym_own=%d",
    dn,chain,n,frame0_here,n1,fr[0],fr[1],fr[2],tab,nrec,m_exidx,m_n,own_nrec>0&&own!=m_exidx,sy,sy?sb:"",fn_name?fn_name:"",sy_own);
  logmsg("STAGE30_MEMORY total=%lld rlimit_as=%llu used=%lld gpu_used=%lld net_disconnected=%d debugger=%d platform_error=%d/%d splash_hidden=%d ext=%p/%p(slots=%u) sign=%d tz=%s",
    (long long)T,(unsigned long long)as.rlim_cur,(long long)U,(long long)G,disc,dbgv,pe,cb_called,vb_sb_splash_hidden(),x1,x2,xs->count,sg,tzn?tzn:"(null)");
  return gpucap&&!badcap&&lid_ok&&r1!=r2&&le==111&&el==18&&strcmp(eb,"Connection refused")==0&&el_null==18&&
    el5==18&&strcmp(e5,"Conn")==0&&elu==18&&strcmp(eu,"Unknown error 4000")==0&&
    chain&&n>=2&&frame0_here&&n1==1&&tab==m_exidx&&nrec==m_n&&own_nrec>0&&own!=m_exidx&&
    sy&&fn_name&&strcmp(sb,fn_name)==0&&!sy_own&&
    T>0&&(uint64_t)T==as.rlim_cur&&U>0&&U<T&&G>=0&&!dbgv&&!pe&&!cb_called&&vb_sb_splash_hidden()&&
    x1==NULL&&x2==NULL&&xs->count==2&&!sg&&tzn&&strchr(tzn,'/');
}

static volatile int s30_order[8],s30_n;
static volatile int s30_on_main;
static SceUID s30_main_uid;
static int64_t s30_t0;
static volatile int64_t s30_b_at;
static void s30_cb(void*ctx){
  int v=(int)(intptr_t)ctx;
  if(s30_n<8)s30_order[s30_n++]=v;
  if(sceKernelGetThreadId()==s30_main_uid)s30_on_main++;
  if(v==2)s30_b_at=(int64_t)sceKernelGetProcessTimeWide()-s30_t0;
}
static volatile uint32_t s30_worker_id;
static void*s30_scheduler(void*arg){
  (void)arg;
  s30_worker_id=FN(T_sched30,"SbEventSchedule")(s30_cb,(void*)5,0);
  return NULL;
}
static volatile int s30_life[4],s30_life_n;
static volatile int64_t s30_life_ts;
static void s30_handler(const vb_SbEvent*e){
  if(s30_life_n<4)s30_life[s30_life_n++]=e->type;
  s30_life_ts=e->timestamp;
}

static int stage30_events(void){
  T_sched30 sch=FN(T_sched30,"SbEventSchedule");T_cancel can=FN(T_cancel,"SbEventCancel");
  T_void0 conceal=FN(T_void0,"SbSystemRequestConceal");T_voidi stop=FN(T_voidi,"SbSystemRequestStop");
  T_pcreate create=FN(T_pcreate,"pthread_create");T_pjoin join=FN(T_pjoin,"pthread_join");
  s30_main_uid=sceKernelGetThreadId();s30_n=0;s30_on_main=0;s30_b_at=-1;
  s30_t0=(int64_t)sceKernelGetProcessTimeWide();
  uint32_t a=sch(s30_cb,(void*)1,0),b=sch(s30_cb,(void*)2,300000),c=sch(s30_cb,(void*)3,200000),d=sch(s30_cb,(void*)4,100000);
  uint32_t bad=sch(NULL,NULL,0);
  can(d);can(0);can(0xFFFFFFF0u);
  vb_musl_pthread_t w=0;int wc=create(&w,NULL,s30_scheduler,NULL);int wj=wc==0?join(w,NULL):-1;
  int stopped=-1,code=-1;
  int64_t w_ms=((int64_t)sceKernelGetProcessTimeWide()-s30_t0)/1000;
  int ran=vb_sb_loop_run(500000,&stopped,&code);
  int64_t loop_ms=((int64_t)sceKernelGetProcessTimeWide()-s30_t0)/1000;
  logmsg("STAGE30_EVENTS ids=%u,%u,%u,%u bad=%u worker=%d/%d/%u ran=%d order=%d,%d,%d,%d,%d n=%d on_main=%d b_at=%lldus stopped=%d loop_ms=%lld worker_done_ms=%lld",
    a,b,c,d,bad,wc,wj,s30_worker_id,ran,s30_order[0],s30_order[1],s30_order[2],s30_order[3],s30_order[4],s30_n,s30_on_main,
    (long long)s30_b_at,stopped,(long long)loop_ms,(long long)w_ms);
  int ok=a&&b&&c&&d&&a!=b&&bad==0&&wc==0&&wj==0&&s30_worker_id&&ran==4&&s30_n==4&&s30_on_main==4&&
    s30_order[0]==1&&s30_order[1]==5&&s30_order[2]==3&&s30_order[3]==2&&s30_b_at>=300000&&stopped==0&&w_ms<200;
  /* lifecycle requests go to the event handler on the loop thread */
  vb_sb_set_event_handler(s30_handler);s30_life_n=0;
  int64_t before=(int64_t)sceKernelGetProcessTimeWide();
  conceal();stop(3);
  uint32_t late=sch(s30_cb,(void*)9,0); /* queued behind Stop: must not run */
  int n2=s30_n;
  int ran2=vb_sb_loop_run(200000,&stopped,&code);
  vb_sb_set_event_handler(NULL);vb_sb_loop_reset_stop();can(late);
  logmsg("STAGE30_LIFECYCLE ran=%d events=%d types=%d,%d ts_ok=%d stopped=%d code=%d late_ran=%d",
    ran2,s30_life_n,s30_life[0],s30_life[1],s30_life_ts>=before,stopped,code,s30_n!=n2);
  return ok&&ran2==2&&s30_life_n==2&&s30_life[0]==VB_SB_EVENT_CONCEAL&&s30_life[1]==VB_SB_EVENT_STOP&&
    s30_life_ts>=before&&stopped==1&&code==3&&s30_n==n2;
}

static int stage30_tests(void){
  int k=stage30_constants();logmsg("STAGE30_RESULT constants=%d",k);
  int l=stage30_log_paths();logmsg("STAGE30_RESULT log_paths=%d",l);
  int s=stage30_system();logmsg("STAGE30_RESULT system=%d",s);
  int e=stage30_events();logmsg("STAGE30_RESULT events=%d",e);
  logmsg("STAGE30_SUMMARY constants=%d log_paths=%d system=%d events=%d",k,l,s,e);
  return k&&l&&s&&e;
}
