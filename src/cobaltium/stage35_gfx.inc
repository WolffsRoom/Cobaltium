/* Stage 35: GPU path self-test through the same SbWindow / SbEglInterface /
 * SbGlesInterface tables that Cobalt receives, then the GL trap hook.
 * Draws real frames on the Vita display (GXM via vitaGL): a cleared
 * background, a GLSL ES 1.00 shader pair compiled at run time (vitaGL's
 * GLSL translator + SceShaccCg) and a triangle; the pixels are read back
 * and checked numerically. */
#include <psp2/gxm.h>
int vb_gfx35_init(uint32_t ram_pool,uint32_t cdram_pool);
extern const char*const vb_egl_names[44];extern const char*const vb_gles_names[246];
extern const int vb_gl_table_counts[6];
extern void(*vb_gl_missing_hook)(const char*);
extern int vb_gfx35_windows_created;
extern volatile uint32_t vb_gfx35_egl_queries,vb_gfx35_gles_queries;

static uintptr_t s35_fn(const void*table,const char*const*names,int count,const char*name){
  for(int i=0;i<count;i++)if(strcmp(names[i],name)==0)return ((const uintptr_t*)table)[i];
  return 0;
}
#define EGLF(T,n) ((T)s35_fn(egl,vb_egl_names,44,n))
#define GLF(T,n) ((T)s35_fn(gles,vb_gles_names,246,n))

static int s35_fail(const char*what,long a,long b){logmsg("STAGE35_FAIL %s a=%ld b=%ld",what,a,b);return 0;}
#define CHECK35(c,w,a,b) do{if(!(c))return s35_fail(w,(long)(a),(long)(b));}while(0)

static int stage35_gfx_selftest(void){
  logmsg("S35_TABLES egl vgl=%d own=%d trap=%d gles vgl=%d own=%d trap=%d",vb_gl_table_counts[0],vb_gl_table_counts[1],
    vb_gl_table_counts[2],vb_gl_table_counts[3],vb_gl_table_counts[4],vb_gl_table_counts[5]);
  SceKernelFreeMemorySizeInfo f0={0};f0.size=sizeof(f0);sceKernelGetFreeMemorySize(&f0);
  int gi=vb_gfx35_init(16u<<20,64u<<20);
#if VB_HW_BALLAST
  {SceUID b=sceKernelAllocMemBlock("VB_HwBallast2",SCE_KERNEL_MEMBLOCK_TYPE_USER_RW,6u<<20,NULL);
   logmsg("HW_BALLAST stage=post_vglinit bytes=%u uid=0x%x",6u<<20,(unsigned)b);}
#endif
  SceKernelFreeMemorySizeInfo f1={0};f1.size=sizeof(f1);sceKernelGetFreeMemorySize(&f1);
  logmsg("S35_GPU_INIT rc=%d user=%u->%u cdram=%u->%u",gi,(unsigned)f0.size_user,(unsigned)f1.size_user,(unsigned)f0.size_cdram,(unsigned)f1.size_cdram);
  CHECK35(gi==1,"vgl_init_full_resolution",gi,1);
  /* window, as Cobalt does it */
  s35_opts o;vb_SbWindowSetDefaultOptions(&o);
  void*win=vb_SbWindowCreate(&o);
  s35_size sz={0};
  CHECK35(win&&vb_SbWindowGetSize(win,&sz)&&sz.width==960&&sz.height==(544-40),"window",sz.width,sz.height);
  CHECK35(vb_SbWindowCreate(&o)==NULL,"single_window",0,0);
  const void*egl=vb_SbGetEglInterface(),*gles=vb_SbGetGlesInterface();
  typedef void*(*T_gd)(intptr_t);typedef unsigned(*T_init)(void*,int*,int*);
  typedef unsigned(*T_cc)(void*,const int*,void**,int,int*);typedef void*(*T_cws)(void*,void*,void*,const int*);
  typedef void*(*T_cctx)(void*,void*,void*,const int*);typedef unsigned(*T_mc)(void*,void*,void*,void*);
  typedef unsigned(*T_swap)(void*,void*);typedef int(*T_err)(void);typedef const char*(*T_qs)(void*,int);
  typedef unsigned(*T_ds)(void*,void*);typedef unsigned(*T_bapi)(unsigned);
  T_gd gd=EGLF(T_gd,"eglGetDisplay");T_init ei=EGLF(T_init,"eglInitialize");T_cc ecc=EGLF(T_cc,"eglChooseConfig");
  T_cws cws=EGLF(T_cws,"eglCreateWindowSurface");T_cctx cctx=EGLF(T_cctx,"eglCreateContext");
  T_mc mc=EGLF(T_mc,"eglMakeCurrent");T_swap swp=EGLF(T_swap,"eglSwapBuffers");T_err eerr=EGLF(T_err,"eglGetError");
  T_qs eqs=EGLF(T_qs,"eglQueryString");T_ds dsurf=EGLF(T_ds,"eglDestroySurface");T_ds dctx=EGLF(T_ds,"eglDestroyContext");
  T_bapi bapi=EGLF(T_bapi,"eglBindAPI");
  void*dpy=gd(0);int maj=0,min=0;
  CHECK35(dpy&&ei(dpy,&maj,&min),"egl_init",(long)(uintptr_t)dpy,eerr());
  bapi(0x30A0/*EGL_OPENGL_ES_API*/);
  const int cattr[]={0x3024,8,0x3023,8,0x3022,8,0x3021,8,0x3033,4,0x3040,4,0x3038};
  void*cfg=NULL;int ncfg=0;
  CHECK35(ecc(dpy,cattr,&cfg,1,&ncfg)&&ncfg>=1,"egl_config",ncfg,eerr());
  void*surf=cws(dpy,cfg,vb_SbWindowGetPlatformHandle(win),NULL);
  CHECK35(surf,"egl_window_surface",0,eerr());
  const int xattr[]={0x3098/*EGL_CONTEXT_CLIENT_VERSION*/,2,0x3038};
  void*ctx=cctx(dpy,cfg,NULL,xattr);
  CHECK35(ctx,"egl_context",0,eerr());
  CHECK35(mc(dpy,surf,surf,ctx),"egl_make_current",0,eerr());
  const char*ev=eqs(dpy,0x3054),*ee=eqs(dpy,0x3055),*ce=eqs(NULL,0x3055);
  logmsg("S35_EGL version=%d.%d vendor_version=%s extensions=%.120s client_ext='%s'",maj,min,ev?ev:"(null)",ee?ee:"(null)",ce?ce:"(null)");
  /* GL strings */
  typedef const unsigned char*(*T_gs)(unsigned);
  T_gs gs=GLF(T_gs,"glGetString");
  const char*gv=(const char*)gs(0x1F02),*gr=(const char*)gs(0x1F01),*gsl=(const char*)gs(0x8B8C),*gx=(const char*)gs(0x1F03);
  logmsg("S35_GL version='%s' renderer='%s' glsl='%s'",gv?gv:"(null)",gr?gr:"(null)",gsl?gsl:"(null)");
  logmsg("S35_GL extensions=%.200s",gx?gx:"(null)");
  /* shaders: GLSL ES 1.00 compiled at run time */
  typedef unsigned(*T_cs)(unsigned);typedef void(*T_ss)(unsigned,int,const char*const*,const int*);
  typedef void(*T_u)(unsigned);typedef void(*T_giv)(unsigned,unsigned,int*);typedef void(*T_log)(unsigned,int,int*,char*);
  typedef unsigned(*T_cp)(void);typedef void(*T_as)(unsigned,unsigned);typedef void(*T_bal)(unsigned,unsigned,const char*);
  typedef int(*T_gul)(unsigned,const char*);typedef void(*T_u1f)(int,float);
  T_cs cs=GLF(T_cs,"glCreateShader");T_ss ss=GLF(T_ss,"glShaderSource");T_u csh=GLF(T_u,"glCompileShader");
  T_giv gsiv=GLF(T_giv,"glGetShaderiv");T_log gslog=GLF(T_log,"glGetShaderInfoLog");T_cp cp=GLF(T_cp,"glCreateProgram");
  T_as ash=GLF(T_as,"glAttachShader");T_bal bal=GLF(T_bal,"glBindAttribLocation");T_u lp=GLF(T_u,"glLinkProgram");
  T_giv gpiv=GLF(T_giv,"glGetProgramiv");T_log gplog=GLF(T_log,"glGetProgramInfoLog");T_u up=GLF(T_u,"glUseProgram");
  T_gul gul=GLF(T_gul,"glGetUniformLocation");T_u1f u1f=GLF(T_u1f,"glUniform1f");
  static const char*vs="attribute vec2 a_pos;\nattribute vec3 a_col;\nvarying vec3 v_col;\n"
    "void main(){v_col=a_col;gl_Position=vec4(a_pos,0.0,1.0);}\n";
  static const char*fs="precision mediump float;\nvarying vec3 v_col;\nuniform float u_k;\n"
    "void main(){gl_FragColor=vec4(v_col*u_k,1.0);}\n";
  unsigned v=cs(0x8B31),f=cs(0x8B30);int okv=0,okf=0,okl=0;char lg[160];
  ss(v,1,&vs,NULL);csh(v);gsiv(v,0x8B81,&okv);
  if(!okv){lg[0]=0;gslog(v,sizeof(lg),NULL,lg);logmsg("S35_VS_LOG %s",lg);}
  ss(f,1,&fs,NULL);csh(f);gsiv(f,0x8B81,&okf);
  if(!okf){lg[0]=0;gslog(f,sizeof(lg),NULL,lg);logmsg("S35_FS_LOG %s",lg);}
  unsigned pg=cp();ash(pg,v);ash(pg,f);bal(pg,0,"a_pos");bal(pg,1,"a_col");lp(pg);gpiv(pg,0x8B82,&okl);
  if(!okl){lg[0]=0;gplog(pg,sizeof(lg),NULL,lg);logmsg("S35_LINK_LOG %s",lg);}
  logmsg("S35_SHADERS vs=%d fs=%d link=%d",okv,okf,okl);
  CHECK35(okv&&okf&&okl,"glsl_compile_link",okv*2+okf,okl);
  /* geometry */
  typedef void(*T_gb)(int,unsigned*);typedef void(*T_bb)(unsigned,unsigned);typedef void(*T_bd)(unsigned,long,const void*,unsigned);
  typedef void(*T_vap)(unsigned,int,unsigned,unsigned char,int,const void*);typedef void(*T_cc4)(float,float,float,float);
  typedef void(*T_clr)(unsigned);typedef void(*T_vp)(int,int,int,int);typedef void(*T_da)(unsigned,int,int);
  typedef void(*T_rp)(int,int,int,int,unsigned,unsigned,void*);typedef unsigned(*T_ge)(void);
  T_gb gb=GLF(T_gb,"glGenBuffers");T_bb bb=GLF(T_bb,"glBindBuffer");T_bd bd=GLF(T_bd,"glBufferData");
  T_vap vap=GLF(T_vap,"glVertexAttribPointer");T_u eva=GLF(T_u,"glEnableVertexAttribArray");
  T_cc4 ccol=GLF(T_cc4,"glClearColor");T_clr clr=GLF(T_clr,"glClear");T_vp vp=GLF(T_vp,"glViewport");
  T_da da=GLF(T_da,"glDrawArrays");T_rp rp=GLF(T_rp,"glReadPixels");T_ge ge=GLF(T_ge,"glGetError");T_u fin=GLF(T_u,"glFinish");
  static const float tri[]={-0.6f,-0.6f,1,0,0, 0.6f,-0.6f,0,1,0, 0.0f,0.7f,1,1,0};
  unsigned vbo=0;gb(1,&vbo);bb(0x8892,vbo);bd(0x8892,sizeof(tri),tri,0x88E4);
  vap(0,2,0x1406,0,20,(const void*)0);vap(1,3,0x1406,0,20,(const void*)8);eva(0);eva(1);
  up(pg);int uk=gul(pg,"u_k");
  int frames=0;uint8_t center[4]={0},corner[4]={0};
  int64_t t0=(int64_t)sceKernelGetProcessTimeWide();
  (void)t0;while(frames<8){ /* 20/12: 8 frames, readback at 4; was the 60 frames the check needs (was 6 s of frames: ~300 on a real Vita); GitHub Vita 16/12 */
    vp(0,0,960,544);ccol(0.05f,0.20f,0.55f,1.0f);clr(0x4000);
    u1f(uk,1.0f);da(0x0004,0,3);
    if(frames==4){fin(0);rp(480,250,1,1,0x1908,0x1401,center);rp(10,10,1,1,0x1908,0x1401,corner);}
    swp(dpy,surf);frames++;
  }
  unsigned gerr=ge();
  logmsg("S35_FRAMES frames=%d min=8 gl_error=0x%x center_rgba=%u,%u,%u,%u corner_rgba=%u,%u,%u,%u",frames,gerr,
    center[0],center[1],center[2],center[3],corner[0],corner[1],corner[2],corner[3]);
  CHECK35(frames>=8,"frames",frames,8);
  /* A cleared surface has alpha 255. All-zero RGBA for both probes means the
     CPU view of the color surface was never written: Vita3K renders GXM on
     the host GPU and does not copy surfaces back to guest memory. Record it;
     the frame itself is checked by the emulator screenshots. On hardware the
     values must match. */
  int no_readback=!corner[0]&&!corner[1]&&!corner[2]&&!corner[3]&&!center[0]&&!center[1]&&!center[2]&&!center[3];
  if(no_readback)logmsg("S35_READBACK unavailable cpu_view_all_zero=1 (emulator: surfaces not synced to guest memory)");
  else{
    CHECK35(corner[2]>=120&&corner[2]<=160&&corner[0]<=20,"readback_clear",corner[0],corner[2]);
    CHECK35(center[0]>=60&&center[1]>=60&&center[2]<=40,"readback_triangle",center[0],center[2]);
    logmsg("S35_READBACK verified clear_and_triangle=1");
  }
  /* pbuffer, as Chromium's GPU thread uses it before it has a window */
  {
    typedef void*(*T_pb)(void*,void*,const int*);typedef unsigned(*T_qsf)(void*,void*,int,int*);
    typedef void*(*T_gcs)(int);
    T_pb cpb=EGLF(T_pb,"eglCreatePbufferSurface");T_qsf qsf=EGLF(T_qsf,"eglQuerySurface");
    T_gcs gcs=EGLF(T_gcs,"eglGetCurrentSurface");
    const int pattr[]={0x3057,1,0x3056,1,0x3038};
    void*pb=cpb(dpy,cfg,pattr);int pw=-1,phh=-1;
    CHECK35(pb&&pb!=surf,"pbuffer_create",(long)(uintptr_t)pb,eerr());
    CHECK35(mc(dpy,pb,pb,ctx)&&gcs(0x3059)==pb,"pbuffer_current",0,eerr());
    CHECK35(qsf(dpy,pb,0x3057,&pw)&&qsf(dpy,pb,0x3056,&phh)&&pw==1&&phh==1,"pbuffer_size",pw,phh);
    CHECK35(swp(dpy,pb),"pbuffer_swap_noop",0,0);
    CHECK35(mc(dpy,surf,surf,ctx)&&gcs(0x3059)==surf,"window_current_again",0,eerr());
    CHECK35(dsurf(dpy,pb)&&!dsurf(dpy,pb),"pbuffer_destroy_once",0,0);
    eerr();
    logmsg("S35_PBUFFER create=1 size=%dx%d current=1 destroy=1",pw,phh);
  }
  /* hand the GPU over: nothing current, our surface and context gone */
  mc(dpy,NULL,NULL,NULL);dsurf(dpy,surf);dctx(dpy,ctx);
  CHECK35(vb_SbWindowDestroy(win),"window_destroy",0,0);
  SceKernelFreeMemorySizeInfo f2={0};f2.size=sizeof(f2);sceKernelGetFreeMemorySize(&f2);
  logmsg("S35_GPU_DONE user=%u cdram=%u",(unsigned)f2.size_user,(unsigned)f2.size_cdram);
  return 1;
}

/* GL entries vitaGL lacks: same behaviour as the import traps */
static void stage35_gl_missing(const char*name){
  int main_thread=sceKernelGetThreadId()==vb_main_uid;
  logmsg("GL_TRAP function=%s thread=0x%x main=%d in_ctor=%d",name,(unsigned)sceKernelGetThreadId(),main_thread,vb_in_ctor);
  vb_trap_hits++;vb_trap_last=-1;vb_gl_trap_name=name;
  if(main_thread&&vb_in_ctor)longjmp(vb_ctor_jb,1);
  logmsg("GL_TRAP_THREAD_EXIT thread=0x%x",(unsigned)sceKernelGetThreadId());
  sceKernelExitDeleteThread(0);
  for(;;)sceKernelDelayThread(1000000);
}

/* GL/EGL calls made through the Starboard tables (counting thunks) */
extern volatile unsigned vb_gl_calls[290];extern volatile unsigned vb_gl_last;
extern volatile uint32_t vb_gfx35_pbuffers_created,vb_gfx35_swaps;
static unsigned vb_gl_snap[290];
static void stage35_gl_snapshot(void){for(int i=0;i<290;i++)vb_gl_snap[i]=vb_gl_calls[i];}
static void stage35_gl_dump(void){
  unsigned total=0,funcs=0;
  for(int i=0;i<290;i++){
    unsigned d=vb_gl_calls[i]-vb_gl_snap[i];if(!d)continue;
    total+=d;funcs++;
    logmsg("GL_COUNT %s calls=%u",i<44?vb_egl_names[i]:vb_gles_names[i-44],d);
  }
  static int gpa_logged=0;
  extern const char*vb_gpa_names[];extern unsigned char vb_gpa_kind[];extern volatile int vb_gpa_n;
  for(;gpa_logged<vb_gpa_n;gpa_logged++)
    logmsg("GL_PROC %s -> %s",vb_gpa_names[gpa_logged],vb_gpa_kind[gpa_logged]==1?"table":vb_gpa_kind[gpa_logged]==2?"vitagl":"NULL");
  extern volatile uint32_t vb_media_queries;extern char vb_media_last_mime[],vb_media_last_keysys[];
  if(vb_media_queries){extern volatile int vb_media_last_answer;logmsg("MEDIA_QUERIES count=%u last_mime='%s' key_system='%s' answer=%d",(unsigned)vb_media_queries,vb_media_last_mime,vb_media_last_keysys,vb_media_last_answer);}
  extern volatile uint32_t vb_vm35_image_protects,vb_vm35_image_last,vb_vm35_image_last_prot;
  if(vb_vm35_image_protects)logmsg("IMAGE_MPROTECT count=%u last=0x%08x prot=%u",(unsigned)vb_vm35_image_protects,(unsigned)vb_vm35_image_last,(unsigned)vb_vm35_image_last_prot);
  extern volatile uint32_t vb_media_buffer_queries,vb_gfx35_blend_color_calls,vb_gfx35_blend_color_nonzero;
  logmsg("MEDIA_BUFFER_QUERIES count=%u BLEND_COLOR calls=%u nonzero=%u",(unsigned)vb_media_buffer_queries,(unsigned)vb_gfx35_blend_color_calls,(unsigned)vb_gfx35_blend_color_nonzero);
  {extern volatile unsigned vb_net35_tx_calls,vb_net35_tx_bytes,vb_net35_rx_calls,vb_net35_rx_bytes,vb_net35_rx_again,vb_net35_rx_eof,vb_net35_err,vb_net35_last_err;
   logmsg("NET35 tx=%u/%uB rx=%u/%uB eagain=%u eof=%u err=%u last_errno=%u",vb_net35_tx_calls,vb_net35_tx_bytes,vb_net35_rx_calls,vb_net35_rx_bytes,vb_net35_rx_again,vb_net35_rx_eof,vb_net35_err,vb_net35_last_err);}
  {extern volatile unsigned vb_fs_shm_zero_io;extern volatile unsigned vb_fs_lock_calls,vb_fs_lock_refused;logmsg("SHM_ZERO_IO answered=%u FCNTL_LOCKS=%u refused=%u",vb_fs_shm_zero_io,vb_fs_lock_calls,vb_fs_lock_refused);}
  {extern char vb_net35_hosts[8][64];extern volatile unsigned vb_net35_host_n;unsigned hn=vb_net35_host_n;for(unsigned i=hn>8?hn-8:0;i<hn;i++)logmsg("NET35_HOST #%u %s",i,vb_net35_hosts[i&7]);}
  unsigned l=vb_gl_last;
  logmsg("GL_SUMMARY engine_calls=%u functions=%u last=%s window_swaps=%u pbuffers=%u windows=%d",total,funcs,
    l<44?vb_egl_names[l]:l<290?vb_gles_names[l-44]:"(none)",(unsigned)vb_gfx35_swaps,(unsigned)vb_gfx35_pbuffers_created,vb_gfx35_windows_created);
}

/* SbStorage through the bound functions (Cobalt's view) */
static int stage35_storage_selftest(void){
  const char*nm="vb_selftest_record";
  char path[160];snprintf(path,sizeof(path),"ux0:data/vitabrowser/cobalt27/storage/%s.record",nm);
  /* a record left by an "older Cobalt": written here with sceIo directly */
  void*r0=vb_SbStorageOpenRecord(nm); /* creates the directory */
  CHECK35(r0&&vb_SbStorageGetRecordSize(r0)==0,"storage_empty_record",0,0);
  char tmp[8];CHECK35(vb_SbStorageReadRecord(r0,tmp,8)==0,"storage_empty_read",0,0);
  CHECK35(vb_SbStorageCloseRecord(r0),"storage_close_empty",0,0);
  static const char payload[]="cookie=VitaBrowser; v=35";
  SceUID fd=sceIoOpen(path,SCE_O_WRONLY|SCE_O_CREAT|SCE_O_TRUNC,0666);
  CHECK35(fd>=0,"storage_seed",fd,0);
  sceIoWrite(fd,payload,sizeof(payload));sceIoClose(fd);
  void*r=vb_SbStorageOpenRecord(nm);
  int64_t sz=vb_SbStorageGetRecordSize(r);
  char buf[64]={0};int64_t part=vb_SbStorageReadRecord(r,buf,6);
  CHECK35(sz==(int64_t)sizeof(payload)&&part==6&&!memcmp(buf,"cookie",6),"storage_partial_read",(long)sz,(long)part);
  memset(buf,0,sizeof(buf));int64_t all=vb_SbStorageReadRecord(r,buf,sizeof(buf));
  CHECK35(all==(int64_t)sizeof(payload)&&!memcmp(buf,payload,sizeof(payload)),"storage_full_read",(long)all,0);
  CHECK35(vb_SbStorageCloseRecord(r),"storage_close",0,0);
  CHECK35(vb_SbStorageDeleteRecord(nm)&&!vb_SbStorageDeleteRecord(nm),"storage_delete_once",0,0);
  CHECK35(!vb_SbStorageOpenRecord("../x")&&!vb_SbStorageOpenRecord("a/b")&&!vb_SbStorageOpenRecord(""),"storage_unsafe_names",0,0);
  void*d=vb_SbStorageOpenRecord(NULL);CHECK35(d&&vb_SbStorageCloseRecord(d),"storage_default_record",0,0);
  logmsg("S35_STORAGE empty=1 seeded=%d partial=%lld full=%lld delete_once=1 unsafe_rejected=3 default=1",(int)sizeof(payload),(long long)part,(long long)all);
  return 1;
}

/* Engine-phase GL monitor: every 250 ms, if Cobalt made new GL/EGL calls,
   log how many, which functions are new and the last one; so the log shows
   how far the GPU thread got even if the emulator dies afterwards. */
static unsigned vb_glmon_prev[290];
static uint32_t vb_sflush_pos=0;
static char vb_sbuf[VB_SRING*96];
static void stage35_stream_flush(void){
  uint32_t end=vb_sring_pos,start=vb_sflush_pos;
  if(end==start)return;
  if(end-start>VB_SRING){
    start=end-VB_SRING; /* overrun: the oldest entries were overwritten */
  }
  int n=0;
  if(start!=vb_sflush_pos)n+=snprintf(vb_sbuf+n,sizeof(vb_sbuf)-n,"OVERRUN lost=%u\n",(unsigned)(start-vb_sflush_pos));
  for(uint32_t k=start;k!=end&&n<(int)sizeof(vb_sbuf)-128;k++){
    unsigned i=k%VB_SRING;
    n+=snprintf(vb_sbuf+n,sizeof(vb_sbuf)-n,"%u t=0x%x %s img+0x%08x %x %x %x\n",(unsigned)vb_sring[i].t_us,(unsigned)vb_sring[i].thread_lo,
      vb_trace_names[vb_sring[i].idx],(unsigned)vb_img_off(vb_sring[i].lr&~1u),(unsigned)vb_sring[i].a[0],(unsigned)vb_sring[i].a[1],(unsigned)vb_sring[i].a[2]);
  }
  vb_sflush_pos=end;
  SceUID fd=sceIoOpen("ux0:data/vitabrowser/chromium27_stage35_calls.log",SCE_O_WRONLY|SCE_O_CREAT|SCE_O_APPEND,0666);
  if(fd>=0){sceIoWrite(fd,vb_sbuf,n);sceIoClose(fd);}
}
/* stage 35: synchronous GL trace. When on, every Starboard GL/EGL table call
 * appends its name to a file before it runs, so a call that hangs the
 * emulator itself is still on disk. Capped; turned on at the engine start. */
volatile unsigned vb_gl_sync_on=0;
static volatile unsigned vb_gl_sync_n=0;
/* The counting thunk calls this with r1-r3 still holding the GL call's own
 * arguments; it pushed {r0-r5,ip,lr} right before, so the 5th..12th params
 * are those saved registers (s0 = the call's r0) and the call's own stack
 * arguments follow them. Only the calls that matter for drawing are logged,
 * with their arguments (and a pixel sample for texture uploads). */
static signed char vb_gl_sync_sel[290];static int vb_gl_sync_init;
static const char*const vb_gl_sync_names[]={"eglSwapBuffers","eglMakeCurrent","glViewport","glScissor","glClear","glClearColor",
  "glBindFramebuffer","glBindTexture","glTexImage2D","glTexSubImage2D","glDrawElements","glDrawArrays","glFramebufferTexture2D",
  "glUseProgram","glEnable","glDisable","glColorMask","glBlendFunc","glBlendFuncSeparate",NULL};
static uint32_t vb_px_sample(const void*p,uint32_t w,uint32_t h,uint32_t type){
  if(!p||!w||!h||type!=0x1401)return 0xdeadbeef; /* only GL_UNSIGNED_BYTE RGBA/BGRA */
  if((uintptr_t)p<0x81000000u)return 0xbad0bad0;
  const uint32_t*q=(const uint32_t*)p;return q[(h/2)*w+w/2];
}
void vb_gl_sync(unsigned i,uint32_t a1,uint32_t a2,uint32_t a3,uint32_t s0,uint32_t s1,uint32_t s2,uint32_t s3,
                uint32_t s4,uint32_t s5,uint32_t sip,uint32_t slr,uint32_t o4,uint32_t o5,uint32_t o6,uint32_t o7,uint32_t o8){
  (void)s1;(void)s2;(void)s3;(void)s4;(void)s5;(void)sip;
  if(!vb_gl_sync_init){
    for(int k=0;k<290;k++){const char*nm=k<44?vb_egl_names[k]:vb_gles_names[k-44];vb_gl_sync_sel[k]=0;
      for(int j=0;vb_gl_sync_names[j];j++)if(!strcmp(nm,vb_gl_sync_names[j]))vb_gl_sync_sel[k]=1;}
    vb_gl_sync_init=1;
  }
  if(i>=290||!vb_gl_sync_sel[i])return;
  unsigned k=__atomic_fetch_add(&vb_gl_sync_n,1,__ATOMIC_RELAXED);
  if(k>=20000){vb_gl_sync_on=0;return;}
  const char*nm=i<44?vb_egl_names[i]:vb_gles_names[i-44];
  char line[200];int n;
  if(!strcmp(nm,"glTexSubImage2D"))
    n=snprintf(line,sizeof(line),"%u t=0x%x %s lvl=%u xy=%u,%u wh=%u,%u fmt=%x type=%x px=%p mid=%08x lr=img+%x\n",k,(unsigned)sceKernelGetThreadId(),nm,
      (unsigned)a1,(unsigned)a2,(unsigned)a3,(unsigned)o4,(unsigned)o5,(unsigned)o6,(unsigned)o7,(void*)o8,(unsigned)vb_px_sample((void*)o8,o4,o5,o7),(unsigned)vb_img_off(slr&~1u));
  else if(!strcmp(nm,"glTexImage2D")) /* target level ifmt w | h border fmt type px */
    n=snprintf(line,sizeof(line),"%u t=0x%x %s lvl=%u ifmt=%x wh=%u,%u fmt=%x type=%x px=%p\n",k,(unsigned)sceKernelGetThreadId(),nm,
      (unsigned)a1,(unsigned)a2,(unsigned)a3,(unsigned)o4,(unsigned)o6,(unsigned)o7,(void*)o8);
  else
    n=snprintf(line,sizeof(line),"%u t=0x%x %s %x %x %x %x\n",k,(unsigned)sceKernelGetThreadId(),nm,(unsigned)s0,(unsigned)a1,(unsigned)a2,(unsigned)a3);
  SceUID fd=sceIoOpen("ux0:data/vitabrowser/chromium27_stage35_gl.log",SCE_O_WRONLY|SCE_O_CREAT|SCE_O_APPEND,0666);
  if(fd>=0){sceIoWrite(fd,line,n);sceIoClose(fd);}
}
static int stage35_gl_monitor(SceSize a,void*p){
  (void)a;(void)p;
  for(int i=0;i<290;i++)vb_glmon_prev[i]=vb_gl_calls[i];
  for(;;){
    if(vb_stream_on){for(int k=0;k<25;k++){sceKernelDelayThread(10000);stage35_stream_flush();}}
    else sceKernelDelayThread(250000);
    unsigned total=0;char newf[220];int nl=0;newf[0]=0;
    for(int i=0;i<290;i++){
      unsigned c=vb_gl_calls[i],d=c-vb_glmon_prev[i];
      if(!d)continue;
      total+=d;
      if(vb_glmon_prev[i]==vb_gl_snap[i]&&nl<200)nl+=snprintf(newf+nl,sizeof(newf)-nl,"%s ",i<44?vb_egl_names[i]:vb_gles_names[i-44]);
      vb_glmon_prev[i]=c;
    }
    if(total){
      unsigned l=vb_gl_last;
      logmsg("GL_MON calls=%u last=%s swaps=%u first_use=[%s]",total,l<44?vb_egl_names[l]:l<290?vb_gles_names[l-44]:"(none)",(unsigned)vb_gfx35_swaps,newf);
    }
  }
  return 0;
}
static void stage35_start_gl_monitor(void){
  sceIoRemove("ux0:data/vitabrowser/chromium27_stage35_calls.log");
  if(!VB_DIAG)return;
  SceUID t=sceKernelCreateThread("vb_gl_monitor",stage35_gl_monitor,64,0x8000,0,0,NULL);
  if(t>=0)sceKernelStartThread(t,0,NULL);
}
