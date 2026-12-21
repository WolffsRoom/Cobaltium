static const char*volatile vb_gl_trap_name="(gl)";
/* Stage 34: start the Cobalt 27 engine through its exported Starboard entry.
 *
 * Evergreen contract (reference27/headers/event.h): the platform owns the
 * main Starboard thread and calls the library's SbEventHandle(const SbEvent*)
 * with kSbEventTypeStart first; data is SbEventStartData {argv, argc, link}
 * and is owned by the platform until the call returns. Later events (the
 * callbacks of SbEventSchedule and lifecycle requests) run on the same
 * thread from the stage 30 loop.
 *
 * Here the main Starboard thread is a dedicated 2 MiB thread. A named trap
 * hit on that thread longjmps back to this harness (same as constructors);
 * a trap on any other Cobalt thread ends only that thread. */
#define VB_SB_EVENT_PRELOAD 0
#define VB_SB_EVENT_START 1
#define VB_START_PHASE 100
#define VB_SB_MAIN_STACK (2u*1024u*1024u)
#define VB_SB_LOOP_US 400000000
#ifndef VB_START_URL
#define VB_START_URL "https://www.youtube.com/tv"
#endif
#ifndef VB_GL_SYNC
#define VB_GL_SYNC 0
#endif
typedef struct{char**argument_values;int argument_count;const char*link;}vb_SbEventStartData;
_Static_assert(sizeof(vb_SbEventStartData)==12,"SbEventStartData ARM layout");
typedef void(*vb_T_SbEventHandle)(const vb_SbEvent*);
static vb_T_SbEventHandle vb_cobalt_event=NULL;
static volatile int vb_start_result=-1; /* 0 start+loop returned, 1 trapped */
static volatile int vb_events_forwarded=0;

static uint32_t vb_dynsym_lookup(uint32_t syma,uint32_t strtab,uint32_t strsz,unsigned count,const char*name,int want_func){
  for(unsigned i=1;i<count;i++){
    const Elf32_Sym*s=(const Elf32_Sym*)(img+syma+i*sizeof(Elf32_Sym));
    if(s->st_name>=strsz||s->st_shndx==SHN_UNDEF||!s->st_value)continue;
    if(want_func&&ELF32_ST_TYPE(s->st_info)!=STT_FUNC)continue;
    if(strcmp((const char*)(img+strtab+s->st_name),name)==0)return s->st_value;
  }
  return 0;
}

static void stage35_input_start(void);
static void vb_forward_event(const vb_SbEvent*e){
  vb_events_forwarded++;
  logmsg("SB_EVENT_FORWARD type=%d",e->type);
  vb_cobalt_event(e);
  logmsg("SB_EVENT_FORWARD_DONE type=%d",e->type);
}

static int vb_sb_main_thread(SceSize a,void*p){
  (void)a;(void)p;
  vb_main_uid=sceKernelGetThreadId();
  {extern void*vitasdk_get_pthread_data(unsigned);void**pd=vitasdk_get_pthread_data(0);logmsg("SB_MAIN_PTHREAD_DATA self=%p",pd?*pd:NULL);}
  static char a0[]="/app0/cobalt";
  static char a1[1]; /* replaced below by vb_start_url: Cobalt 27 ignores --url=: the start URL is the first positional argument (stage35_cmdline.inc buffer) */
  static char a2[]="--log-level=0";
#ifndef VB_JS_FLAGS
/* JIT on (stage 35: RWX arena pages, V8 FlushICache patched), baseline tier
   only: Maglev/TurboFan and the default young generation ran the 104 MiB arena
   out of memory on reddit.com (a PartitionAlloc 2 MiB super page failed ->
   OnNoMemory). --optimize-for-size/--max-old-space-size=48: on reddit.com the
   V8 pages alone reached ~63 MiB of the arena. "--jitless ..." goes back to
   the interpreter. */
#define VB_JS_FLAGS "--no-decommit-pooled-pages --no-concurrent-marking --max-semi-space-size=1 --no-maglev --no-turbofan --optimize-for-size --max-old-space-size=48 --stack-size=400"
#endif
  static char a3[]="--js-flags=" VB_JS_FLAGS;
#ifndef VB_EXTRA_ARG
/* imageAnimationPolicy=1: animated GIF/WebP play once (less CPU on the Vita);
   scriptEnabled=false is appended when the "JavaScript" setting is off */
#define VB_EXTRA_ARG "--blink-settings=forceDarkModeEnabled=false,imageAnimationPolicy=1"
#endif
  static char a4[160];
  {extern volatile int vb_js_off;snprintf(a4,sizeof a4,"%s%s",VB_EXTRA_ARG,vb_js_off&&!strncmp(VB_EXTRA_ARG,"--blink-settings=",17)?",scriptEnabled=false":"");}
#ifndef VB_RASTER_ARG
/* GPU raster (-DVB_RASTER_ARG=--enable-gpu-rasterization) now runs (the old
   transfer-cache failure is gone with the shm tracker fix) and draws Reddit,
   but in Vita3K it is slower to the first frame (Google 46 s vs 39 s on CPU:
   every Skia program is compiled by vitaGL at first use) and drops some SVG
   icon/logo paths. Compositing is on the GPU either way. */
#define VB_RASTER_ARG "--disable-gpu-rasterization"
#endif
  static char a5[]=VB_RASTER_ARG;
  /* Cobalt 27's CobaltSecureNavigationThrottle (img+0x74b6a4/0x74b758) cancels
   * every navigation that is not https/h5vcc-embedded and every response
   * without a Content-Security-Policy header, unless these switches are
   * present with a value other than "true" (img+0x74b814/0x74b890). */
  static char a6[]="--https-enforcement=false";
  static char a7[]="--csp-enforcement=false";
#ifndef VB_MSAA_ARG
/* Cobalt 27 defaults GPU raster MSAA to 4 samples: 4x the raster memory and
   fill cost on a 960x544 screen; 0 = plain (analytic AA) Skia raster. */
#define VB_MSAA_ARG "--gpu-rasterization-msaa-sample-count=0"
#endif
  static char a8[]=VB_MSAA_ARG;
#ifndef VB_GPU_MEM_ARG
#ifndef VB_GPU_MEM_MB
#define VB_GPU_MEM_MB 32
#endif
#define VB_STR2(x) #x
#define VB_STR(x) VB_STR2(x)
#define VB_GPU_MEM_ARG "--force-gpu-mem-available-mb=" VB_STR(VB_GPU_MEM_MB)
#endif
  static char a9[]=VB_GPU_MEM_ARG;
#ifndef VB_SPATNAV_ARG
/* d-pad moves the focus between links and fields (Blink spatial navigation) */
#define VB_SPATNAV_ARG "--enable-spatial-navigation"
#endif
  static char a10[]=VB_SPATNAV_ARG;
/* single process: a page kept in the back-forward cache stays in the same
   136 MiB arena as the new one (Jovem Nerd after Reddit/Facebook ran out of
   aligned 2 MiB regions), so the cache is off; back/forward reloads instead */
#ifndef VB_EXTRA_ARG2
#define VB_EXTRA_ARG2 "--disable-back-forward-cache"
#endif
  static char a11[]=VB_EXTRA_ARG2;
#ifndef VB_EXTRA_ARG3
/* Chromium low-end device mode: smaller tile/image caches, more aggressive
   discarding, so the page in use keeps the arena (~98 MiB on a real Vita) */
#define VB_EXTRA_ARG3 "--enable-low-end-device-mode"
#endif
  static char a12[]=VB_EXTRA_ARG3;
  /* fewer animations: sites that honour prefers-reduced-motion drop them
     (the page helper script also shortens CSS animations/transitions) */
  static char a13[]="--force-prefers-reduced-motion";
  /* images decoded at most 1 MiB (~512x512 RGBA): bigger JPEG/WebP are
     downsampled while decoding, near the Vita's 960x544 screen */
  static char a14[]="--max-decoded-image-size-mb=1";
  /* grayscale text AA, whole-pixel glyph positions: Skia rasterizes text
     ~1.75x faster (GitHub Vita bench 16/12; -DVB_LCD_TEXT keeps the old text) */
#ifndef VB_LCD_TEXT
  static char a15[]="--disable-lcd-text",a16[]="--disable-font-subpixel-positioning";
#else
  static char a15[]="--mute-audio",a16[]="--mute-audio";
#endif
  /* 20/12: Cobalt's own splash page is a second WebContents that kept
     reloading h5vcc-embedded://splash.html next to our native animation */
#ifndef VB_SPLASH_ARG
#define VB_SPLASH_ARG "--enable-features=DisableSplashScreen"
#endif
  static char a17[]=VB_SPLASH_ARG;
#ifndef VB_TILE_W
#define VB_TILE_W 0
#define VB_TILE_H 0
#endif
#ifndef VB_STR
#define VB_STR2(x) #x
#define VB_STR(x) VB_STR2(x)
#endif
#if VB_TILE_W
  static char a18[]="--default-tile-width=" VB_STR(VB_TILE_W),a19[]="--default-tile-height=" VB_STR(VB_TILE_H);
#else
  static char a18[]="--vb-unused1",a19[]="--vb-unused2";
#endif
  static char*argv[]={a0,a1,a2,a3,a4,a5,a6,a7,a8,a9,a10,a11,a12,a13,a14,a15,a16,a17,a18,a19,NULL};
  argv[1]=vb_start_url;
  static vb_SbEventStartData sd;
  sd.argument_values=argv;sd.argument_count=(int)(sizeof argv/sizeof argv[0])-1;sd.link=NULL;
  if(setjmp(vb_ctor_jb)==0){
    vb_in_ctor=1;
    int64_t t0=(int64_t)sceKernelGetProcessTimeWide();
    vb_ctor_t0=t0;vb_ctor_current=VB_START_PHASE;
    vb_SbEvent ev={VB_SB_EVENT_START,t0,&sd};
    {extern volatile unsigned vb_gl_sync_on;sceIoRemove("ux0:data/vitabrowser/chromium27_stage35_gl.log");vb_gl_sync_on=VB_GL_SYNC;}
    logmsg("START_EVENT_BEGIN thread=0x%x stack=%u argv1=%s",(unsigned)vb_main_uid,VB_SB_MAIN_STACK,argv[1]);
    if(!VB_DIAG)vb_trace_on=0;
    vb_cobalt_event(&ev);
    SceKernelFreeMemorySizeInfo fi={0};fi.size=sizeof(fi);sceKernelGetFreeMemorySize(&fi);
    logmsg("START_EVENT_RETURNED us=%lld free_user=%u imports_called=%u live_threads=%u",
      (long long)((int64_t)sceKernelGetProcessTimeWide()-t0),(unsigned)fi.size_user,(unsigned)vb_ring_pos,vb_pt_live_records());
    stage35_dump_cmdline();
    if(VB_DIAG)vb_stream_enable(); /* stage 35: stream every import call from here on */
    vb_sb_set_event_handler(vb_forward_event);
    stage35_input_start();
    int stopped=0,code=0;
    int n=vb_sb_loop_run(VB_SB_LOOP_US,&stopped,&code);
    sceKernelGetFreeMemorySize(&fi);
    logmsg("SB_LOOP dispatched=%d stopped=%d exit_code=%d forwarded=%d free_user=%u imports_called=%u live_threads=%u",
      n,stopped,code,vb_events_forwarded,(unsigned)fi.size_user,(unsigned)vb_ring_pos,vb_pt_live_records());
    vb_in_ctor=0;vb_ctor_current=-1;
    vb_start_result=0;
  }else{
    vb_in_ctor=0;vb_ctor_current=-1;
    vb_trace_dump("start_trapped");
    logmsg("START_TRAPPED import=%s caller=img+0x%08x",vb_trap_last>=0?vb_trap_names[vb_trap_last]:vb_gl_trap_name,(unsigned)vb_trap_caller_off);
    vb_start_result=1;
  }
  return sceKernelExitDeleteThread(0);
}

/* Returns 1 if the start event returned and the loop ran, 0 otherwise. */
static int stage34_start_engine(uint32_t syma,uint32_t strtab,uint32_t strsz,unsigned count){
  uint32_t eh=vb_dynsym_lookup(syma,strtab,strsz,count,"SbEventHandle",1);
  uint32_t sabi=vb_dynsym_lookup(syma,strtab,strsz,count,"GetEvergreenSabiString",1);
  logmsg("STAGE34_ENTRY SbEventHandle=img+0x%08x GetEvergreenSabiString=img+0x%08x",eh,sabi);
  if(!eh||!(eh&1)||!has(eh&~1u,4,0)){logmsg("STAGE34_FAIL no_SbEventHandle");return 0;}
  if(sabi&&(sabi&1)&&has(sabi&~1u,4,0)){
    const char*s=((const char*(*)(void))(uintptr_t)(img+sabi))();
    char t[200];vb_arg_text((uint32_t)(uintptr_t)s,t,sizeof(t));
    logmsg("STAGE34_SABI %s",t[0]?t:"(unreadable)");
  }
  vb_cobalt_event=(vb_T_SbEventHandle)(uintptr_t)(img+eh);
  /* a newlib pthread, not sceKernelCreateThread: see vb_native_pthread_run (musl_pthread34.c) */
  extern int vb_native_pthread_run(int(*)(SceSize,void*),unsigned,unsigned,int*);
  int prc=0;int w=vb_native_pthread_run(vb_sb_main_thread,VB_SB_MAIN_STACK,(VB_SB_LOOP_US/1000000+8)*1000000u,&prc);
  if(w<0){logmsg("STAGE34_FAIL pthread_create=%d",prc);return 0;}
  logmsg("STAGE34_SB_MAIN_END wait=%s result=%d trap_hits=%d",w?"joined":"timeout",vb_start_result,vb_trap_hits);
  if(w==0)vb_trace_dump("start_timeout");
  return vb_start_result==0;
}

/* ---------------- stage 34 ABI fix-ups, tested through Cobalt's slots ---------------- */
typedef struct{uint32_t events;uint32_t pad;uint64_t data;}vb_ep16;
typedef struct{void*base;size_t len;}vb_iov34;
typedef struct{int fd;short events;short revents;}vb_pfd34;
static int vb_rebind_import(const char*name,uintptr_t native){
  for(int i=0;i<vb_trace_n;i++)if(strcmp(vb_trace_names[i],name)==0){vb_trace_targets[i]=(uint32_t)native;return 1;}
  int bi=bind_index(name);
  if(bi<0||!bind_slots[bi].jump)return 0;
  *(uint32_t*)(img+bind_slots[bi].jump)=(uint32_t)native;
  return 1;
}
static int stage34_abi_fixups(void){
  /* the regressions above used the 12-byte packed layout through these
     slots; from here on Cobalt's own 16-byte layout is in force */
  int a=vb_rebind_import("epoll_ctl",(uintptr_t)&vb_t34_epoll_ctl);
  int b=vb_rebind_import("epoll_wait",(uintptr_t)&vb_t34_epoll_wait);
  CHECK(a&&b,"rebind_epoll16",a,b);
  typedef int(*T_epc)(int);typedef int(*T_ec)(int,int,int,const vb_ep16*);typedef int(*T_ew)(int,vb_ep16*,int,int);
  typedef int(*T_efd)(unsigned,int);typedef int(*T_pair)(int,int,int,int*);typedef int(*T_cl)(int);
  typedef ssize_t(*T_wr)(int,const void*,size_t);
  typedef ssize_t(*T_rv)(int,const vb_iov34*,int);typedef int(*T_pl)(vb_pfd34*,unsigned long,int);
  T_epc epc=FN(T_epc,"epoll_create1");T_ec ec=FN(T_ec,"epoll_ctl");T_ew ew=FN(T_ew,"epoll_wait");
  T_efd efd=FN(T_efd,"eventfd");T_pair pair=FN(T_pair,"socketpair");T_cl cl=FN(T_cl,"close");
  T_wr wr=FN(T_wr,"write");T_rv rv=FN(T_rv,"readv");T_rv wv=FN(T_rv,"writev");T_pl pl=FN(T_pl,"poll");
  /* epoll: two ready fds, data read back at +8 like the message pump */
  int ep=epc(0),e1=efd(0,0),e2=efd(0,0);
  CHECK(ep>=0&&e1>=0&&e2>=0,"ep16_create",ep,e1);
  vb_ep16 in={1,0xdeadbeefu,0x1122334455667788ull};
  CHECK(ec(ep,1,e1,&in)==0,"ep16_add1",-1,0);
  in.data=0x99aabbccddeeff00ull;
  CHECK(ec(ep,1,e2,&in)==0,"ep16_add2",-1,0);
  uint64_t one=1;
  CHECK(wr(e1,&one,8)==8&&wr(e2,&one,8)==8,"ep16_signal",-1,0);
  vb_ep16 out[16];memset(out,0x5a,sizeof(out));
  int n=ew(ep,out,16,100);
  int seen1=0,seen2=0;
  for(int i=0;i<n;i++){if(out[i].data==0x1122334455667788ull&&(out[i].events&1))seen1=1;if(out[i].data==0x99aabbccddeeff00ull&&(out[i].events&1))seen2=1;}
  CHECK(n==2&&seen1&&seen2,"ep16_wait_data_at_8",n,seen1*2+seen2);
  CHECK(out[2].events==0x5a5a5a5au,"ep16_no_overrun",(long)out[2].events,0);
  cl(e1);cl(e2);cl(ep);
  /* writev -> readv over a stream socket pair, poll before and after */
  int sv[2]={-1,-1};
  CHECK(pair(1/*AF_UNIX*/,1/*SOCK_STREAM*/,0,sv)==0,"io_pair",-1,0);
  vb_pfd34 p[3]={{sv[0],1,0x77},{-1,1,0x77},{0x200000+250,1,0}};
  int pr=pl(p,2,0);
  CHECK(pr==0&&p[0].revents==0&&p[1].revents==0,"poll_not_ready",pr,p[0].revents);
  vb_iov34 w[2]={{(void*)"hello ",6},{(void*)"vita",4}};
  CHECK(wv(sv[1],w,2)==10,"writev",-1,10);
  pr=pl(p,3,1000);
  CHECK(pr==2&&(p[0].revents&1)&&p[1].revents==0&&p[2].revents==0x20,"poll_ready_nval",pr,p[0].revents*256+p[2].revents);
  char b1[3],b2[4],b3[8];memset(b3,0,sizeof(b3));
  vb_iov34 r[3]={{b1,3},{b2,4},{b3,8}};
  ssize_t got=rv(sv[0],r,3);
  CHECK(got==10&&memcmp(b1,"hel",3)==0&&memcmp(b2,"lo v",4)==0&&memcmp(b3,"ita",3)==0,"readv_scatter",(long)got,10);
  int64_t t0=(int64_t)sceKernelGetProcessTimeWide();
  pr=pl(p,1,30);
  int waited=(int)(((int64_t)sceKernelGetProcessTimeWide()-t0)/1000);
  CHECK(pr==0&&waited>=20,"poll_timeout",pr,waited);
  cl(sv[0]);cl(sv[1]);
  /* getifaddrs: loopback always, wlan0 when SceNetCtl reports a connection */
  typedef struct ifa34{struct ifa34*next;char*name;unsigned flags;uint8_t*addr;uint8_t*mask;void*b;void*d;}ifa34;
  typedef int(*T_gifa)(ifa34**);typedef void(*T_fifa)(ifa34*);
  T_gifa gifa=FN(T_gifa,"getifaddrs");T_fifa fifa=FN(T_fifa,"freeifaddrs");
  ifa34*list=NULL;
  CHECK(gifa(&list)==0&&list&&strcmp(list->name,"lo")==0&&list->addr[0]==2&&list->addr[4]==127,"getifaddrs_lo",0,0);
  int nif=0;char wl[20]="-";
  for(ifa34*q=list;q;q=q->next){nif++;if(q!=list)snprintf(wl,sizeof(wl),"%u.%u.%u.%u",q->addr[4],q->addr[5],q->addr[6],q->addr[7]);}
  fifa(list);
  logmsg("S34_IO epoll16 n=%d readv=%d poll_wait_ms=%d ifaddrs=%d wlan0=%s",n,(int)got,waited,nif,wl);
  return 1;
}
