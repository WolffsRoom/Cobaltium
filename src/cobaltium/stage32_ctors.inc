/* Stage 32 (from stage 31): observe libcobalt's static constructors (DT_INIT_ARRAY).
 * Pending imports carry named traps (stage31_traps.h); a CPU exception is
 * reported through kubridge with registers relative to the image. The first
 * failure ends the phase: later constructors would run on broken state. */
#include <setjmp.h>
#include "../compat/ctor_observe_stage31/stage31_traps.h"
#include "stage32_trace.h"

static const char*vb_trap_names[VB_TRAP_MAX];
static int vb_trap_count=0;
static volatile int vb_trap_hits=0;
static volatile int vb_trap_last=-1;
static volatile uint32_t vb_trap_caller_off=0;
static volatile int vb_in_ctor=0;
static volatile int vb_ctor_ran=0; /* image must stay mapped once Cobalt code ran */
static SceUID vb_main_uid;
static jmp_buf vb_ctor_jb;


/* ---- stage 32: import call tracer and watchdog ---- */
static uint32_t vb_img_off(uint32_t a);
uint32_t vb_trace_targets[VB_TRACE_MAX];
static const char*vb_trace_names[VB_TRACE_MAX];
static int vb_trace_n=0;
static volatile uint32_t vb_trace_counts[VB_TRACE_MAX];
#define VB_RING 32
static volatile uint32_t vb_ring_pos=0;
static struct{uint16_t idx;uint16_t thread_lo;uint32_t lr;uint32_t a[4];}vb_ring[VB_RING];
volatile int vb_trace_on=0; /* also read by stage32_trace.S */
#ifndef VB_DIAG
#define VB_DIAG 0 /* 1: record every import call of the engine, stream them to calls.log (271 MB in 6 min on a real Vita, with heavy card I/O), GL monitor, spin thread, trace dumps */
#endif
/* stage 35: optional stream of every import call, flushed to a file */
#define VB_SRING 8192
static volatile int vb_stream_on=0;
static unsigned char vb_trace_sync[VB_TRACE_MAX];
static uint32_t vb_img_off(uint32_t a);
int sceClibPrintf(const char*,...);
static void vb_stream_enable(void){
  static const char*const sync_names[]={"open","openat","close","write","writev","rename","renameat","unlink","unlinkat",
    "ftruncate","fsync","fdatasync","mkdir","rmdir","fcntl","flock","mkstemp","mkdtemp","fchmod","fchown","link","symlink","utimensat",
    "mmap","munmap","dup","dup2","dup3", /* not read/pread/pwrite/fstat: too many lines flood the emulator log */
    "opendir","readdir","closedir","statfs","fstatfs","readlink"};
  for(int i=0;i<vb_trace_n;i++)for(unsigned k=0;k<sizeof(sync_names)/sizeof(sync_names[0]);k++)
    if(strcmp(vb_trace_names[i],sync_names[k])==0){
      static const char*const fd_ops[]={"close","write","pwrite","writev","fcntl","ftruncate","dup","dup2","dup3"};
      vb_trace_sync[i]=1;
      for(unsigned f=0;f<sizeof(fd_ops)/sizeof(fd_ops[0]);f++)if(strcmp(sync_names[k],fd_ops[f])==0)vb_trace_sync[i]=2;
    }
  vb_stream_on=1;
}
static volatile uint32_t vb_sring_pos=0;
static struct{uint16_t idx;uint16_t thread_lo;uint32_t lr;uint32_t a[3];uint32_t t_us;}vb_sring[VB_SRING];
#define VB_THR 64
static struct{uint32_t tid;uint16_t idx;uint32_t lr,a0,n,t_us;}vb_thr[VB_THR];
unsigned vb_img_off_dbg(unsigned a){return (unsigned)vb_img_off(a);}
void vb_trace_rec(int idx,uint32_t lr,const uint32_t*regs){
  if(!vb_trace_on||idx<0||idx>=VB_TRACE_MAX)return;
  __atomic_fetch_add(&vb_trace_counts[idx],1,__ATOMIC_RELAXED);
  uint32_t p=__atomic_fetch_add(&vb_ring_pos,1,__ATOMIC_RELAXED)%VB_RING;
  vb_ring[p].idx=(uint16_t)idx;vb_ring[p].lr=lr;vb_ring[p].thread_lo=(uint16_t)sceKernelGetThreadId();
  for(int k=0;k<4;k++)vb_ring[p].a[k]=regs[k];
  /* 2 = fd operation: only file fds (0x200000..0x3fffff), not eventfds/sockets */
  if(vb_stream_on&&vb_trace_sync[idx]&&(vb_trace_sync[idx]==1||(regs[0]>=0x200000&&regs[0]<0x400000))){
    /* file operations: written before the call runs, so a host crash inside it is visible */
    char line[160];
    int n=snprintf(line,sizeof(line),"SYNC t=0x%x %s img+0x%08x %x %x %x\n",(unsigned)sceKernelGetThreadId(),vb_trace_names[idx],
      (unsigned)vb_img_off(lr&~1u),(unsigned)regs[0],(unsigned)regs[1],(unsigned)regs[2]);
    /* stage 35: to the emulator log (sceClibPrintf), not a file: SceIo itself hangs in the freeze */
    (void)n;sceClibPrintf("%s",line);
  }
  if(vb_stream_on){
    uint32_t q=__atomic_fetch_add(&vb_sring_pos,1,__ATOMIC_RELAXED)%VB_SRING;
    vb_sring[q].idx=(uint16_t)idx;vb_sring[q].lr=lr;vb_sring[q].thread_lo=(uint16_t)sceKernelGetThreadId();
    vb_sring[q].a[0]=regs[0];vb_sring[q].a[1]=regs[1];vb_sring[q].a[2]=regs[2];vb_sring[q].t_us=(uint32_t)sceKernelGetProcessTimeLow();
  }
  /* stage 35: last import of every thread, to see where each one waits */
  uint32_t tid=(uint32_t)sceKernelGetThreadId();
  for(int t=0;t<VB_THR;t++){
    uint32_t cur=vb_thr[t].tid;
    if(cur==tid||(cur==0&&__atomic_compare_exchange_n(&vb_thr[t].tid,&cur,tid,0,__ATOMIC_RELAXED,__ATOMIC_RELAXED))){
      vb_thr[t].idx=(uint16_t)idx;vb_thr[t].lr=lr;vb_thr[t].a0=regs[0];vb_thr[t].n++;
      vb_thr[t].t_us=(uint32_t)sceKernelGetProcessTimeLow();return;
    }
  }
}
static int vb_trace_slot(const char*name,uint32_t native){
  for(int i=0;i<vb_trace_n;i++)if(vb_trace_names[i]==name||strcmp(vb_trace_names[i],name)==0)return i;
  if(vb_trace_n>=VB_TRACE_MAX)return -1;
  vb_trace_names[vb_trace_n]=name;vb_trace_targets[vb_trace_n]=native;
  return vb_trace_n++;
}
static volatile int vb_ctor_current=-1;
static volatile int64_t vb_ctor_t0=0;
static uint32_t vb_counts_snap[VB_TRACE_MAX];
extern volatile uint32_t vb_pt_typed_inits,vb_pt_bad_count,vb_pt_bad_addr,vb_pt_bad_lr,vb_pt_bad_w[6];
static uint32_t vb_img_off(uint32_t a);
static void(*vb_trace_dump_extra)(void)=NULL;
static void vb_trace_dump(const char*why){
  uint32_t pos=vb_ring_pos;
  if(vb_pt_typed_inits)logmsg("MUTEX_TYPED_INITS %u",(unsigned)vb_pt_typed_inits);
  if(vb_pt_bad_count)logmsg("MUTEX_BAD count=%u first_addr=0x%08x caller=img+0x%08x (0x%08x) words=%08x %08x %08x %08x %08x %08x",
    (unsigned)vb_pt_bad_count,(unsigned)vb_pt_bad_addr,(unsigned)vb_img_off(vb_pt_bad_lr&~1u),(unsigned)vb_pt_bad_lr,
    (unsigned)vb_pt_bad_w[0],(unsigned)vb_pt_bad_w[1],(unsigned)vb_pt_bad_w[2],(unsigned)vb_pt_bad_w[3],(unsigned)vb_pt_bad_w[4],(unsigned)vb_pt_bad_w[5]);
  logmsg("TRACE_DUMP %s ctor=%d elapsed_ms=%lld calls_total=%u",why,vb_ctor_current,
    (long long)(((int64_t)sceKernelGetProcessTimeWide()-vb_ctor_t0)/1000),(unsigned)pos);
  unsigned n=pos<VB_RING?pos:VB_RING;
  for(unsigned k=0;k<n;k++){
    unsigned i=(pos-n+k)%VB_RING;
    logmsg("TRACE_LAST #%u import=%s caller=img+0x%08x thread=0x%x args=0x%x,0x%x,0x%x,0x%x",k,vb_trace_names[vb_ring[i].idx],
      (unsigned)vb_img_off(vb_ring[i].lr&~1u),(unsigned)vb_ring[i].thread_lo,
      (unsigned)vb_ring[i].a[0],(unsigned)vb_ring[i].a[1],(unsigned)vb_ring[i].a[2],(unsigned)vb_ring[i].a[3]);
  }
  uint32_t now=(uint32_t)sceKernelGetProcessTimeLow();
  for(int t=0;t<VB_THR&&vb_thr[t].tid;t++){
    char nm[32]={0};SceKernelThreadInfo ti;memset(&ti,0,sizeof(ti));ti.size=sizeof(ti);
    if(sceKernelGetThreadInfo(vb_thr[t].tid,&ti)>=0)strncpy(nm,ti.name,31);else strcpy(nm,"(gone)");{extern const char*vb_pt_name_for_uid(SceUID);const char*mn=vb_pt_name_for_uid(vb_thr[t].tid);if(mn&&*mn)snprintf(nm,sizeof(nm),"%s",mn);}
    logmsg("THREAD_LAST tid=0x%x name=%s import=%s caller=img+0x%08x a0=0x%x calls=%u idle_ms=%u status=0x%x wait=0x%x/0x%x run_us=%u",(unsigned)vb_thr[t].tid,nm,
      vb_trace_names[vb_thr[t].idx],(unsigned)vb_img_off(vb_thr[t].lr&~1u),(unsigned)vb_thr[t].a0,(unsigned)vb_thr[t].n,(unsigned)((now-vb_thr[t].t_us)/1000),
      (unsigned)ti.status,(unsigned)ti.waitType,(unsigned)ti.waitId,(unsigned)ti.runClocks);
  }
  for(int i=0;i<vb_trace_n;i++){
    uint32_t c=vb_trace_counts[i],d=c-vb_counts_snap[i];
    if(d)logmsg("TRACE_COUNT import=%s since_last=%u total=%u",vb_trace_names[i],(unsigned)d,(unsigned)c);
    vb_counts_snap[i]=c;
  }
  if(vb_trace_dump_extra)vb_trace_dump_extra();
}
static uint32_t vb_stall_last=0xFFFFFFFFu;
static int vb_trace_counts_total_stalled(void){
  uint32_t p=vb_ring_pos;int st=(p==vb_stall_last);vb_stall_last=p;return st;
}
static int vb_watchdog(SceSize a,void*p){
  (void)a;(void)p;
  int dumps=0;
  while(dumps<6){
    sceKernelDelayThread(500000);
    if(vb_ctor_current<0)continue;
    if(!VB_DIAG&&vb_ctor_current==100)break; /* engine start */
    int64_t el=(int64_t)sceKernelGetProcessTimeWide()-vb_ctor_t0;
    if(el>(int64_t)(3+dumps*4)*1000000){vb_trace_dump("ctor_slow");dumps++;}
    if(vb_ctor_current==100)continue; /* engine start (stage 34): an idle loop is not a hang */
    if(dumps>=2&&vb_trace_counts_total_stalled()){
      /* no import call between two dumps 4 s apart: the constructor is stuck
       * (spin or a trapped CPU exception the emulator does not report) */
      logmsg("CTOR_STUCK %d no_import_calls_for_ms=4000",vb_ctor_current);
      logmsg("DONE rc=4 ctor_stuck");
      sceKernelExitProcess(4);
    }
  }
  return sceKernelExitDeleteThread(0);
}

static int vb_trap_index(const char*name){
  for(int i=0;i<vb_trap_count;i++)if(strcmp(vb_trap_names[i],name)==0)return i;
  if(vb_trap_count>=VB_TRAP_MAX)return -1;
  vb_trap_names[vb_trap_count]=name;
  return vb_trap_count++;
}
static uint32_t vb_img_off(uint32_t a){
  uint32_t b=(uint32_t)(uintptr_t)img;
  return (img&&a>=b&&a<b+CAP)?a-b:0xFFFFFFFFu;
}
static int vb_readable(uint32_t a,uint32_t n){
  if(a<0x81000000u||a+n<a)return 0; /* user memblocks start above 0x81000000 */
  return sceKernelFindMemBlockByAddr((const void*)(uintptr_t)a,0)>=0&&
         sceKernelFindMemBlockByAddr((const void*)(uintptr_t)(a+n-1),0)>=0;
}
/* Prints an argument as text only if it points to readable, printable bytes. */
static void vb_arg_text(uint32_t a,char*out,int cap){
  out[0]=0;
  if(!vb_readable(a,1))return;
  int i=0;
  for(;i<cap-1;i++){
    if(((a+i)&0xFFF)==0&&!vb_readable(a+i,1))break;
    unsigned char c=((const unsigned char*)(uintptr_t)a)[i];
    if(c==0)break;
    if(c<0x20||c>0x7e){i=-1;break;}
    out[i]=(char)c;
  }
  if(i<=0){out[0]=0;return;}
  out[i]=0;
}
void vb_trap_hit_regs(int idx,const uint32_t*regs){
  uint32_t lr=regs[5],fp=regs[4];
  uint32_t off=vb_img_off(lr&~1u);
  char sym[96]={0};bool s=vb_SbSystemSymbolize((const void*)(uintptr_t)(lr&~1u),sym,sizeof(sym));
  vb_trap_hits++;vb_trap_last=idx;vb_trap_caller_off=off;
  logmsg("TRAP import=%s caller=0x%08x img_off=0x%08x caller_sym=%s thread=0x%x main=%d in_ctor=%d",
    (idx>=0&&idx<vb_trap_count)?vb_trap_names[idx]:"?",(unsigned)lr,(unsigned)off,s?sym:"?",
    (unsigned)sceKernelGetThreadId(),sceKernelGetThreadId()==vb_main_uid,vb_in_ctor);
  for(int r=0;r<4;r++){
    char t[96];vb_arg_text(regs[r],t,sizeof(t));
    if(t[0])logmsg("TRAP_ARG r%d=0x%08x (%d) text=\"%s\"",r,(unsigned)regs[r],(int)regs[r],t);
    else logmsg("TRAP_ARG r%d=0x%08x (%d)",r,(unsigned)regs[r],(int)regs[r]);
  }
  /* Thumb code in libcobalt keeps a frame chain in r7: [r7]=prev r7, [r7+4]=lr. */
  for(int i=0;i<16&&vb_readable(fp,8)&&!(fp&3);i++){
    uint32_t nfp=((const uint32_t*)(uintptr_t)fp)[0],flr=((const uint32_t*)(uintptr_t)fp)[1];
    char fs[96]={0};bool ok=vb_SbSystemSymbolize((const void*)(uintptr_t)(flr&~1u),fs,sizeof(fs));
    logmsg("TRAP_FRAME #%d lr=0x%08x img_off=0x%08x sym=%s",i,(unsigned)flr,(unsigned)vb_img_off(flr&~1u),ok?fs:"?");
    if(nfp<=fp)break;
    fp=nfp;
  }
  if(sceKernelGetThreadId()==vb_main_uid&&vb_in_ctor)longjmp(vb_ctor_jb,1);
  logmsg("TRAP_THREAD_EXIT thread=0x%x",(unsigned)sceKernelGetThreadId());
  sceKernelExitDeleteThread(0);
  for(;;)sceKernelDelayThread(1000000);
}

static void vb_stack_bounds(uint32_t a,uint32_t*lo,uint32_t*hi){
  SceKernelMemBlockInfo mi;memset(&mi,0,sizeof(mi));mi.size=sizeof(mi);
  *lo=*hi=0;
  if(sceKernelGetMemBlockInfoByAddr((void*)(uintptr_t)a,&mi)>=0){*lo=(uint32_t)(uintptr_t)mi.mappedBase;*hi=*lo+(uint32_t)mi.mappedSize;}
}
static void vb_exception(KuKernelExceptionContext*c){
  {const uint32_t*w=(const uint32_t*)c;
   logmsg("CPU_EXCEPTION ctx=0x%08x handler_sp~0x%08x",(unsigned)(uintptr_t)c,(unsigned)(uintptr_t)__builtin_frame_address(0));
   for(int k=0;k<16;k+=8)logmsg("CTX_RAW[%02d] %08x %08x %08x %08x %08x %08x %08x %08x",k,w[k],w[k+1],w[k+2],w[k+3],w[k+4],w[k+5],w[k+6],w[k+7]);
   logmsg("CTX_RAW[80] %08x %08x %08x %08x %08x %08x",w[80],w[81],w[82],w[83],w[84],w[85]);}
  {uint32_t lo,hi;vb_stack_bounds(c->FAR,&lo,&hi);
   logmsg("CPU_EXCEPTION far_block=[0x%08x,0x%08x)",(unsigned)lo,(unsigned)hi);}
  char sym[96]={0};bool s=vb_SbSystemSymbolize((const void*)(uintptr_t)c->pc,sym,sizeof(sym));
  logmsg("CPU_EXCEPTION type=%u pc=0x%08x(img+0x%08x %s) lr=0x%08x(img+0x%08x) sp=0x%08x far=0x%08x fsr=0x%08x thread=0x%x",
    (unsigned)c->exceptionType,(unsigned)c->pc,(unsigned)vb_img_off(c->pc),s?sym:"?",(unsigned)c->lr,
    (unsigned)vb_img_off(c->lr),(unsigned)c->sp,(unsigned)c->FAR,(unsigned)c->FSR,(unsigned)sceKernelGetThreadId());
  logmsg("CPU_EXCEPTION r0=0x%08x r1=0x%08x r2=0x%08x r3=0x%08x r4=0x%08x r5=0x%08x r6=0x%08x r7=0x%08x",
    (unsigned)c->r0,(unsigned)c->r1,(unsigned)c->r2,(unsigned)c->r3,(unsigned)c->r4,(unsigned)c->r5,(unsigned)c->r6,(unsigned)c->r7);
  vb_trace_dump("exception");
  logmsg("DONE rc=3 cpu_exception");
  sceKernelExitProcess(3);
}

/* Returns the number of constructors that completed; *outcome:
 * 0 all done, 1 trapped, 2 bad table. */
static int stage31_constructors(uint32_t ia,uint32_t iasz,int*outcome){
  *outcome=2;
  if(!ia||!iasz||(iasz&3)||!has(ia,iasz,0)){logmsg("CTORS_FAIL table ia=0x%x sz=%u",ia,iasz);return 0;}
  vb_main_uid=sceKernelGetThreadId();
  int eh[3];
#ifndef VB_NO_EXC_HANDLER
  for(int t=0;t<3;t++)eh[t]=kuKernelRegisterExceptionHandler((SceUInt32)t,vb_exception,NULL,NULL);
#else
  for(int t=0;t<3;t++)eh[t]=-1;
#endif
  logmsg("CTORS count=%u exception_handlers=%d,%d,%d traced_imports=%d",iasz/4,eh[0],eh[1],eh[2],vb_trace_n);
  SceUID wd=sceKernelCreateThread("vb_ctor_watchdog",vb_watchdog,64,0x4000,0,0,NULL);
  if(wd>=0)sceKernelStartThread(wd,0,NULL);
  vb_trace_on=1;
  const uint32_t*tab=(const uint32_t*)(img+ia);
  int done=0;
  for(unsigned i=0;i<iasz/4;i++){
    uint32_t fn=tab[i];
    if(fn==0||fn==0xFFFFFFFFu){logmsg("CTOR %u skip value=0x%x",i,fn);continue;}
    uint32_t off=vb_img_off(fn&~1u);
    if(off==0xFFFFFFFFu||!(fn&1)){logmsg("CTOR %u outside_image_or_arm fn=0x%08x",i,fn);return done;}
    SceKernelFreeMemorySizeInfo fi={0};fi.size=sizeof(fi);sceKernelGetFreeMemorySize(&fi);
    {uint32_t lo,hi,spv=(uint32_t)(uintptr_t)__builtin_frame_address(0);vb_stack_bounds(spv,&lo,&hi);
     logmsg("CTOR_STACK sp~0x%08x block=[0x%08x,0x%08x) free=%u",(unsigned)spv,(unsigned)lo,(unsigned)hi,(unsigned)(spv-lo));}
    logmsg("CTOR_BEGIN %u fn=img+0x%08x free_user=%u live_threads=%u",i,(unsigned)off,(unsigned)fi.size_user,vb_pt_live_records());
    vb_ctor_ran=1;
    if(setjmp(vb_ctor_jb)==0){
      vb_in_ctor=1;
      int64_t t0=(int64_t)sceKernelGetProcessTimeWide();
      vb_ctor_t0=t0;vb_ctor_current=(int)i;
      ((void(*)(void))(uintptr_t)fn)();
      vb_in_ctor=0;
      int64_t us=(int64_t)sceKernelGetProcessTimeWide()-t0;
      sceKernelGetFreeMemorySize(&fi);
      vb_ctor_current=-1;
      logmsg("CTOR_END %u us=%lld free_user=%u heap_inuse=%d imports_called=%u",i,(long long)us,(unsigned)fi.size_user,mallinfo().uordblks,(unsigned)vb_ring_pos);
      done++;
    }else{
      vb_in_ctor=0;vb_ctor_current=-1;
      vb_trace_dump("trapped");
      logmsg("CTOR_TRAPPED %u import=%s caller=img+0x%08x",i,vb_trap_names[vb_trap_last],(unsigned)vb_trap_caller_off);
      *outcome=1;
      return done;
    }
  }
  *outcome=0;
  return done;
}
