#include <psp2/kernel/clib.h>
extern volatile uint32_t peak_mapped,cur_mapped,vb_vm35_enomem,vb_vm35_enomem_len;
extern volatile uint32_t vb_vm35_rwx_maps,vb_vm35_rwx_protects,vb_v8_flushes;
extern volatile uint32_t vb_vm35_mprot_fail,vb_vm35_mprot_fail_addr,vb_vm35_mprot_fail_len,vb_vm35_mprot_fail_prot,vb_vm35_mprot_fail_why;
struct vb_if{volatile uint32_t tid;const char*volatile what;volatile uint32_t a0,t_us;};extern struct vb_if vb_inflight[96];
/* Stage 35: lock-free stall watchdog. Uses no mutex, no malloc and no stdio
 * (its own hex writer), so it still reports if some lock or the heap is
 * wedged. Every 2 s it checks the import counter; when it did not move it
 * writes, once per stall, the last import of every thread (from vb_thr, which
 * the tracer fills without locks) to chromium27_stage35_dog.log. */
volatile uint32_t vb_in_at=0,vb_in_loops=0; /* input thread: where it is, how many loops */
static char vb_dog_buf[8192];static int vb_dog_n;
static void dog_s(const char*s){if(!s)s="-"; /* e.g. vb_pt_name_for_uid() of a thread with no musl name: a NULL here crashed the real Vita (02/12, crash-again) */
  while(*s&&vb_dog_n<(int)sizeof(vb_dog_buf)-1)vb_dog_buf[vb_dog_n++]=*s++;}
static void dog_x(uint32_t v){char t[9];for(int i=7;i>=0;i--){t[i]="0123456789abcdef"[v&15];v>>=4;}t[8]=0;dog_s(t);}
static void dog_flush(void){
  /* also through the emulator's own logger (no SceIo), in case file I/O is wedged */
  vb_dog_buf[vb_dog_n]=0;sceClibPrintf("VBDOG %s",vb_dog_buf);
  SceUID f=sceIoOpen("ux0:data/vitabrowser/chromium27_stage35_dog.log",SCE_O_WRONLY|SCE_O_CREAT|SCE_O_APPEND,0666);
  if(f>=0){sceIoWrite(f,vb_dog_buf,vb_dog_n);sceIoClose(f);}
  vb_dog_n=0;
}
static int stage35_dog(SceSize a,void*p){
  (void)a;(void)p;
  uint32_t last=vb_ring_pos,stalls=0;int reported=0;
  for(;;){
    sceKernelDelayThread(2000000);logflush();
    {static unsigned q=0;if(!VB_DIAG&&++q%5)continue;} /* one line and one kobj.log per 10 s */
    uint32_t now=(uint32_t)sceKernelGetProcessTimeLow(),pos=vb_ring_pos;
    dog_s("TICK t=");dog_x(now);dog_s(" calls=");dog_x(pos);dog_s(" gl_last=");dog_x(vb_gl_last);
    dog_s(" vm_cur=");dog_x(cur_mapped);dog_s(" vm_peak=");dog_x(peak_mapped);dog_s(" enomem=");dog_x(vb_vm35_enomem);dog_s("/");dog_x(vb_vm35_enomem_len);
    dog_s(" mprot_fail=");dog_x(vb_vm35_mprot_fail);dog_s(" at=");dog_x(vb_vm35_mprot_fail_addr);dog_s(" len=");dog_x(vb_vm35_mprot_fail_len);
    dog_s(" prot=");dog_x(vb_vm35_mprot_fail_prot);dog_s(" errno=");dog_x(vb_vm35_mprot_fail_why);dog_s(" rwx=");dog_x(vb_vm35_rwx_maps);dog_s("/");dog_x(vb_vm35_rwx_protects);dog_s(" icflush=");dog_x(vb_v8_flushes);dog_s(" in_at=");dog_x(vb_in_at);dog_s(" in_loops=");dog_x(vb_in_loops);
    {SceKernelFreeMemorySizeInfo fi={0};fi.size=sizeof(fi);sceKernelGetFreeMemorySize(&fi);dog_s(" free_user=");dog_x((uint32_t)fi.size_user);dog_s(" free_cdram=");dog_x((uint32_t)fi.size_cdram);}
    {extern volatile unsigned vb_pt_stack_live,vb_pt_stack_peak,vb_pt_threads_now,vb_pt_threads_peak,vb_pt_create_fail;
     dog_s(" thr=");dog_x(vb_pt_threads_now);dog_s("/");dog_x(vb_pt_threads_peak);dog_s(" stk=");dog_x(vb_pt_stack_live);dog_s("/");dog_x(vb_pt_stack_peak);dog_s(" thr_fail=");dog_x(vb_pt_create_fail);}
    {extern uint32_t vb_vm35_shm_pages(uint32_t*);uint32_t lv=0,pg=vb_vm35_shm_pages(&lv);dog_s(" shm=");dog_x(lv);dog_s("/");dog_x(pg);}
    {extern volatile uint32_t vb_vm35_tag_pages[8];extern uint32_t vb_vm35_none_pages(void);
     dog_s(" none=");dog_x(vb_vm35_none_pages());dog_s(" tags=");for(int k=0;k<8;k++){dog_x(vb_vm35_tag_pages[k]);dog_s(k<7?",":"");}}
    {extern volatile uint32_t vb_vm35_spills,vb_vm35_spill_bytes,vb_vm35_spill_fail;dog_s(" spill=");dog_x(vb_vm35_spills);dog_s("/");dog_x(vb_vm35_spill_bytes);dog_s("/");dog_x(vb_vm35_spill_fail);}
    dog_s("\n");
    {static unsigned k=0;extern void vb_pt_stack_hw_dump(void);extern void vbg_gltime_dump(void);{extern void vb_kobj_dump(void);vb_kobj_dump();}if(++k%(VB_DIAG?5:1)==0){vb_pt_stack_hw_dump();vbg_gltime_dump();}}
    if(VB_DIAG&&pos==last){
      stalls++;
      if(!reported){
        reported=1;
        dog_s("STALL threads:\n");
        for(int k=0;k<96&&vb_inflight[k].tid;k++){const char*w=vb_inflight[k].what;if(!w)continue;
          dog_s(" INFLIGHT tid=");dog_x(vb_inflight[k].tid);dog_s(" ");dog_s(w);dog_s(" a0=");dog_x(vb_inflight[k].a0);
          dog_s(" age_us=");dog_x(now-vb_inflight[k].t_us);dog_s(" ");dog_s(vb_pt_name_for_uid((SceUID)vb_inflight[k].tid));dog_s("\n");}
        for(int t=0;t<VB_THR&&vb_thr[t].tid;t++){
          dog_s(" tid=");dog_x(vb_thr[t].tid);dog_s(" imp=");dog_s(vb_trace_names[vb_thr[t].idx]);
          dog_s(" lr=img+");dog_x(vb_img_off(vb_thr[t].lr&~1u));dog_s(" a0=");dog_x(vb_thr[t].a0);
          dog_s(" n=");dog_x(vb_thr[t].n);dog_s(" age_us=");dog_x(now-vb_thr[t].t_us);
          {const char*mn=vb_pt_name_for_uid((SceUID)vb_thr[t].tid);if(mn){dog_s(" ");dog_s(mn);}}
          dog_s("\n");
          if(vb_dog_n>7000)dog_flush();
        }
      }
    }else reported=0;
    last=pos;
    dog_flush();
  }
  return 0;
}
/* Busy thread that never blocks: prints (sceClibPrintf only) every 2^26
 * iterations the guest clock and the import counter. If it keeps printing
 * while the dog is silent, guest threads still run but timed wakeups stopped;
 * if the clock value also stops moving, the emulated clock froze. */
static int stage35_spin(SceSize a,void*p){
  (void)a;(void)p;
  volatile uint32_t i=0;char b[96];
  for(;;){
    if((++i&0x3ffffff)==0){
      snprintf(b,sizeof b,"VBSPIN i=%08x t=%08x calls=%08x\n",(unsigned)i,(unsigned)sceKernelGetProcessTimeLow(),(unsigned)vb_ring_pos);
      sceClibPrintf("%s",b);
    }
  }
  return 0;
}
static void stage35_start_dog(void){
  if(VB_DIAG){SceUID s=sceKernelCreateThread("vb_spin",stage35_spin,191,0x2000,0,0,NULL);if(s>=0)sceKernelStartThread(s,0,NULL);}
  sceIoRemove("ux0:data/vitabrowser/chromium27_stage35_dog.log");
  SceUID t=sceKernelCreateThread("vb_dog",stage35_dog,64,0x4000,0,0,NULL);
  if(t>=0)sceKernelStartThread(t,0,NULL);
}
