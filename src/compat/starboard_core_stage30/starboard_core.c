/* VitaBrowser stage 30: Starboard 18 core over SceKernel/SceAppUtil/SceNetCtl.
 * See starboard_core.h. Every answer comes from a Vita API, from a value
 * measured at init, or is a return value the Starboard header documents as
 * valid for an unsupported feature (NULL extension, false platform error,
 * false certification signature). */
#include "starboard_core.h"
#include "../errno_dns_stage26/musl_errno_abi.h"
#include "../posix_threads_stage27/musl_pthread_abi.h"
#include "../signals_sched_stage29/musl_signal_abi.h"
#include <psp2/kernel/threadmgr.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/kernel/modulemgr.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/rng.h>
#include <psp2/kernel/clib.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/apputil.h>
#include <psp2/system_param.h>
#include <psp2/net/netctl.h>
#include <pthread.h>
#include <malloc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unwind.h>

/* ---------------- configuration constants ---------------- */
const int32_t vb_kSbFileMaxName=256;   /* SceIoDirent d_name[256] */
const int32_t vb_kSbFileMaxPath=1024;  /* SceIo path buffer limit */
const char vb_kSbFileSepChar='/';
const char*const vb_kSbFileSepString="/";
const uint32_t vb_kSbMaxSystemPathCacheDirectorySize=24u<<20; /* 24 MiB on ux0 */
const uint32_t vb_kSbMaxThreads=64;

#define BASE_DIR "ux0:data/vitabrowser/cobalt27"
#define SCE_EXISTS 0x80010011

/* ---------------- init / baselines ---------------- */
static int apputil_ok=0;
static int64_t mem_budget=0;        /* user memory free at init */
static int64_t cdram_free_at_init=0;
static pthread_mutex_t log_lock=PTHREAD_MUTEX_INITIALIZER;
static SceUID log_fd=-1;
static volatile uint32_t log_bytes=0;
static volatile int splash_hidden=0;

static int64_t now_us(void){return (int64_t)sceKernelGetProcessTimeWide();}
static int mkdir_p(const char*path){
  char tmp[256];size_t n=strlen(path);
  if(n>=sizeof(tmp))return -1;
  memcpy(tmp,path,n+1);
  for(size_t i=5;i<=n;i++){ /* skip "ux0:" device prefix */
    if(tmp[i]=='/'||tmp[i]==0){
      char c=tmp[i];tmp[i]=0;
      int rc=sceIoMkdir(tmp,0777);
      tmp[i]=c;
      if(rc<0&&rc!=(int)SCE_EXISTS)return rc;
    }
  }
  return 0;
}
int vb_sb_init(void){
  SceAppUtilInitParam ip;SceAppUtilBootParam bp;
  memset(&ip,0,sizeof(ip));memset(&bp,0,sizeof(bp));
  int a=sceAppUtilInit(&ip,&bp);
  apputil_ok=(a>=0);
  SceKernelFreeMemorySizeInfo fi;memset(&fi,0,sizeof(fi));fi.size=sizeof(fi);
  if(sceKernelGetFreeMemorySize(&fi)>=0){mem_budget=fi.size_user;cdram_free_at_init=fi.size_cdram;}
  if(mkdir_p(BASE_DIR "/log")==0)
    log_fd=sceIoOpen(BASE_DIR "/log/starboard.log",SCE_O_WRONLY|SCE_O_CREAT|SCE_O_TRUNC,0666);
  return (apputil_ok&&mem_budget>0&&log_fd>=0)?0:-1;
}
uint32_t vb_sb_log_bytes(void){return log_bytes;}
int vb_sb_splash_hidden(void){return splash_hidden;}

/* ---------------- log ---------------- */
void vb_SbLogRaw(const char*message){
  if(!message)return;
  size_t n=strlen(message);
  pthread_mutex_lock(&log_lock);
  sceClibPrintf("%s",message);
  if(log_fd>=0&&n){int w=sceIoWrite(log_fd,message,n);if(w>0)log_bytes+=(uint32_t)w;}
  pthread_mutex_unlock(&log_lock);
}
/* Same as Starboard's POSIX SbLog: the priority filter lives in base/logging;
   the message is written as given, fatal messages are synced to storage. */
void vb_SbLog(int priority,const char*message){
  vb_SbLogRaw(message);
  if(priority==4){ /* kSbLogPriorityFatal: make it durable before the abort */
    pthread_mutex_lock(&log_lock);if(log_fd>=0)sceIoSyncByFd(log_fd,0);pthread_mutex_unlock(&log_lock);
  }
}

/* ---------------- paths ---------------- */
static bool put(const char*s,char*out,int len){
  if(!out||len<=0)return false;
  size_t n=strlen(s);
  if(n+1>(size_t)len)return false; /* out stays untouched */
  memcpy(out,s,n+1);return true;
}
static int posix_paths=0;
void vb_sb_set_posix_paths(int on){posix_paths=on;}
bool vb_SbSystemGetPath(int id,char*out,int len){
  const char*p=NULL;int writable=0;
  switch(id){
    case 0:p="app0:content";break;                  /* Content */
    case 1:p=BASE_DIR "/cache";writable=1;break;    /* Cache */
    case 2:p=BASE_DIR "/log";writable=1;break;      /* DebugOutput */
    case 3:p="app0:content/fonts";break;            /* Font */
    case 4:p="app0:content/fonts";break;            /* FontConfiguration */
    case 5:p=BASE_DIR "/tmp";writable=1;break;      /* Temp */
    case 6:p="app0:eboot.bin";break;                /* ExecutableFile */
    case 7:p=BASE_DIR "/storage";writable=1;break;  /* Storage */
    case 8:p=BASE_DIR "/files";writable=1;break;    /* Files */
    default:return false;
  }
  if(!out||len<=0||strlen(p)+1>(size_t)len)return false;
  if(writable&&mkdir_p(p)!=0)return false;
  if(posix_paths){ /* "ux0:data/x" -> "/ux0/data/x" (stage 32 namespace) */
    char q[256];const char*c=strchr(p,':');size_t dn=(size_t)(c-p);
    if(strlen(p)+2>sizeof(q))return false;
    q[0]='/';memcpy(q+1,p,dn);q[1+dn]='/';strcpy(q+2+dn,c+1);
    return put(q,out,len);
  }
  return put(p,out,len);
}

/* ---------------- properties / capabilities ---------------- */
/* Stage 35 browser setting "Identidade do aparelho": 1 = present the device
   as a PlayStation 4 in the User-Agent (YouTube serves its TV app to the PS4
   and a "not available" page to the Vita). Read when the engine builds its
   User-Agent, so a change applies on the next start. 0 in older stages. */
volatile int vb_sb_identity_ps4=0;
bool vb_SbSystemGetProperty(int id,char*out,int len){
  if(vb_sb_identity_ps4)switch(id){
    case 2:return put("12.00",out,len);          /* FirmwareVersion */
    case 4:return put("Sony",out,len);           /* ManufacturerName (= BrandName) */
    case 5:return put("PlayStation 4",out,len);  /* ModelName */
  }
  switch(id){
    case 2:{ /* FirmwareVersion */
      SceKernelSystemSwVersion v;memset(&v,0,sizeof(v));v.size=sizeof(v);
      if(sceKernelGetSystemSwVersion(&v)<0||!v.versionString[0])return false;
      char b[sizeof(v.versionString)+1];memcpy(b,v.versionString,sizeof(v.versionString));b[sizeof(v.versionString)]=0;
      return put(b,out,len);
    }
    case 3:return put("PS Vita",out,len);                                   /* FriendlyName */
    case 4:return put("Sony Interactive Entertainment",out,len);            /* ManufacturerName */
    case 5:return put(sceKernelIsPSVitaTV()?"PlayStation TV":"PlayStation Vita",out,len); /* ModelName */
    case 8:return put("PSVita",out,len);                                    /* PlatformName */
    case 12:return put("1",out,len); /* LimitAdTracking: there is no advertising id */
    case 13:return put("GAME",out,len);                                     /* DeviceType */
    default:return false; /* CertificationScope, Chipset, ModelYear, Integrator, SpeechApiKey, UA aux, AdvertisingId */
  }
}
bool vb_SbSystemHasCapability(int id){
  if(id==0){ /* ReversedEnterAndBack: system confirm button is circle */
    int v=-1;
    if(!apputil_ok||sceAppUtilSystemParamGetInt(SCE_SYSTEM_PARAM_ID_ENTER_BUTTON,&v)<0)return false;
    return v==SCE_SYSTEM_PARAM_ENTER_BUTTON_CIRCLE;
  }
  if(id==1)return true; /* CanQueryGPUMemoryStats: CDRAM is measured below */
  return false;
}

/* ---------------- locale / time zone ---------------- */
static const char*const locales[]={"ja_JP","en_US","fr_FR","es_ES","de_DE","it_IT","nl_NL","pt_PT",
  "ru_RU","ko_KR","zh_TW","zh_CN","fi_FI","sv_SE","da_DK","nb_NO","pl_PL","pt_BR","en_GB","tr_TR"};
const char*vb_SbSystemGetLocaleId(void){
  int v=-1;
  if(apputil_ok&&sceAppUtilSystemParamGetInt(SCE_SYSTEM_PARAM_ID_LANG,&v)>=0&&
     v>=0&&v<(int)(sizeof(locales)/sizeof(locales[0])))return locales[v];
  return "en_US"; /* AppUtil unavailable: the system's default language */
}
static const char*const etc_zones[]={ /* index = offset hours + 12 (east positive) */
  "Etc/GMT+12","Etc/GMT+11","Etc/GMT+10","Etc/GMT+9","Etc/GMT+8","Etc/GMT+7","Etc/GMT+6",
  "Etc/GMT+5","Etc/GMT+4","Etc/GMT+3","Etc/GMT+2","Etc/GMT+1","Etc/UTC","Etc/GMT-1",
  "Etc/GMT-2","Etc/GMT-3","Etc/GMT-4","Etc/GMT-5","Etc/GMT-6","Etc/GMT-7","Etc/GMT-8",
  "Etc/GMT-9","Etc/GMT-10","Etc/GMT-11","Etc/GMT-12","Etc/GMT-13","Etc/GMT-14"};
const char*vb_SbTimeZoneGetName(void){
  int m=0;
  if(!apputil_ok||sceAppUtilSystemParamGetInt(SCE_SYSTEM_PARAM_ID_TIME_ZONE,&m)<0)return "Etc/UTC";
  /* The Vita stores only an offset; whole hours map to IANA Etc zones,
     fractional offsets to the zone that uses that offset. */
  switch(m){
    case -570:return "Pacific/Marquesas";case -210:return "America/St_Johns";
    case 210:return "Asia/Tehran";case 270:return "Asia/Kabul";case 330:return "Asia/Kolkata";
    case 345:return "Asia/Kathmandu";case 390:return "Asia/Yangon";case 525:return "Australia/Eucla";
    case 570:return "Australia/Darwin";case 630:return "Australia/Lord_Howe";case 765:return "Pacific/Chatham";
    default:break;
  }
  if(m%60==0&&m>=-720&&m<=840)return etc_zones[m/60+12];
  return "Etc/UTC";
}

/* ---------------- random / errors ---------------- */
uint64_t vb_SbSystemGetRandomUInt64(void){
  uint64_t v=0;
  while(sceKernelGetRandomNumber(&v,sizeof(v))<0)sceKernelDelayThread(100);
  return v;
}
int vb_SbSystemGetLastError(void){return *vb_musl_errno_location();} /* POSIX Starboard: errno */
static const char*linux_strerror(int e){
  switch(e){
    case 0:return "Success";case 1:return "Operation not permitted";case 2:return "No such file or directory";
    case 3:return "No such process";case 4:return "Interrupted system call";case 5:return "I/O error";
    case 9:return "Bad file descriptor";case 11:return "Resource temporarily unavailable";
    case 12:return "Out of memory";case 13:return "Permission denied";case 14:return "Bad address";
    case 16:return "Resource busy";case 17:return "File exists";case 20:return "Not a directory";
    case 21:return "Is a directory";case 22:return "Invalid argument";case 24:return "No file descriptors available";
    case 28:return "No space left on device";case 32:return "Broken pipe";case 34:return "Result not representable";
    case 35:return "Resource deadlock would occur";case 36:return "Filename too long";
    case 38:return "Function not implemented";case 39:return "Directory not empty";
    case 88:return "Not a socket";case 95:return "Not supported";case 97:return "Address family not supported by protocol";
    case 98:return "Address in use";case 99:return "Address not available";case 100:return "Network is down";
    case 101:return "Network unreachable";case 103:return "Connection aborted";case 104:return "Connection reset by peer";
    case 105:return "No buffer space available";case 106:return "Socket is connected";case 107:return "Socket not connected";
    case 110:return "Operation timed out";case 111:return "Connection refused";case 113:return "Host is unreachable";
    case 114:return "Operation already in progress";case 115:return "Operation in progress";
    default:return NULL;
  }
}
int vb_SbSystemGetErrorString(int error,char*out,int len){
  char tmp[48];const char*s=linux_strerror(error);
  if(!s){snprintf(tmp,sizeof(tmp),"Unknown error %d",error);s=tmp;}
  int n=(int)strlen(s);
  if(out&&len>0){int c=n<len-1?n:len-1;memcpy(out,s,(size_t)c);out[c]=0;}
  return n;
}

/* ---------------- stack / symbols ---------------- */
extern const char __exidx_start[],__exidx_end[];
static struct{const uint8_t*base;uint32_t size;const void*exidx;int nexidx;
  const uint8_t*dynsym;unsigned nsyms;const char*strtab;uint32_t strsz;}mod;
void vb_sb_register_module(const uint8_t*base,uint32_t size,const void*exidx,int n,
                           const void*dynsym,unsigned nsyms,const char*strtab,uint32_t strsz){
  mod.base=base;mod.size=size;mod.exidx=exidx;mod.nexidx=n;
  mod.dynsym=(const uint8_t*)dynsym;mod.nsyms=nsyms;mod.strtab=strtab;mod.strsz=strsz;
}
void vb_sb_unregister_module(void){memset(&mod,0,sizeof(mod));}
void vb_sb_module_get(const void**e,int*n,const uint8_t**ds,const char**st){*e=mod.exidx;*n=mod.nexidx;*ds=mod.dynsym;*st=mod.strtab;}
/* libgcc asks this (weak) hook for the EHABI table covering pc: the
   equivalent of dl_iterate_phdr for the manually loaded libcobalt. */
void*__gnu_Unwind_Find_exidx(uint32_t pc,int*nrec){
  if(mod.base&&pc>=(uint32_t)(uintptr_t)mod.base&&pc<(uint32_t)(uintptr_t)mod.base+mod.size){
    *nrec=mod.nexidx;return (void*)mod.exidx;
  }
  *nrec=(int)((__exidx_end-__exidx_start)/8);
  return (void*)__exidx_start;
}
typedef struct{void**out;int max,n,skip;}Bt;
static _Unwind_Reason_Code bt_cb(struct _Unwind_Context*ctx,void*arg){
  Bt*b=(Bt*)arg;
  uintptr_t ip=_Unwind_GetIP(ctx);
  if(!ip)return _URC_END_OF_STACK;
  if(b->skip>0){b->skip--;return _URC_NO_REASON;}
  if(b->n>=b->max)return _URC_END_OF_STACK;
  b->out[b->n++]=(void*)ip;
  return _URC_NO_REASON;
}
__attribute__((noinline)) int vb_SbSystemGetStack(void**out,int size){
  if(!out||size<=0)return 0;
  Bt b={out,size,0,1}; /* skip this function's own frame */
  _Unwind_Backtrace(bt_cb,&b);
  return b.n;
}
bool vb_SbSystemSymbolize(const void*address,char*out,int len){
  if(!out||len<=0)return false;
  out[0]=0;
  uint32_t a=(uint32_t)(uintptr_t)address;
  if(!mod.base||a<(uint32_t)(uintptr_t)mod.base||a>=(uint32_t)(uintptr_t)mod.base+mod.size)return false;
  uint32_t off=a-(uint32_t)(uintptr_t)mod.base,best=0;const char*name=NULL;
  for(unsigned i=1;i<mod.nsyms;i++){
    const uint8_t*s=mod.dynsym+i*16;
    uint32_t nm,val,sz;memcpy(&nm,s,4);memcpy(&val,s+4,4);memcpy(&sz,s+8,4);
    uint16_t shndx;memcpy(&shndx,s+14,2);
    if(!shndx||(s[12]&15)!=2||nm>=mod.strsz)continue; /* defined STT_FUNC */
    val&=~1u;
    if(!sz||off<val||off>=val+sz)continue; /* only sized functions that contain it */
    if(val>=best){best=val;name=mod.strtab+nm;}
  }
  if(!name)return false;
  size_t n=strlen(name);if(n>(size_t)len-1)n=(size_t)len-1;
  memcpy(out,name,n);out[n]=0;
  return true;
}

/* ---------------- memory ---------------- */
int64_t vb_SbSystemGetTotalCPUMemory(void){return mem_budget;}
int64_t vb_SbSystemGetUsedCPUMemory(void){
  SceKernelFreeMemorySizeInfo fi;memset(&fi,0,sizeof(fi));fi.size=sizeof(fi);
  if(sceKernelGetFreeMemorySize(&fi)<0)return 0;
  struct mallinfo mi=mallinfo(); /* newlib heap was reserved before init */
  int64_t used=mem_budget-(int64_t)fi.size_user+(int64_t)mi.uordblks;
  return used<0?0:used;
}
int64_t vb_SbSystemGetUsedGPUMemory(void){
  SceKernelFreeMemorySizeInfo fi;memset(&fi,0,sizeof(fi));fi.size=sizeof(fi);
  if(sceKernelGetFreeMemorySize(&fi)<0)return 0;
  int64_t used=cdram_free_at_init-(int64_t)fi.size_cdram;
  return used<0?0:used;
}

/* ---------------- system misc ---------------- */
extern int vb_net_init(void) __attribute__((weak));
bool vb_SbSystemNetworkIsDisconnected(void){
  static int inited=0;
  /* sceNetCtlInit needs SceNet initialised: on a real PS Vita calling it
     after sceNetTerm (the socket self-tests end with one) faults inside
     SceNet (Vita3K tolerates it). The socket layer's init is idempotent. */
  if(!inited){
    if(vb_net_init&&vb_net_init()<0)return true;
    int r=sceNetCtlInit();inited=(r>=0||r==(int)0x80412102 /* already */);
    if(!inited)return true;
  }
  int st=-1;
  if(sceNetCtlInetGetState(&st)<0)return true;
  return st!=SCE_NETCTL_STATE_CONNECTED;
}
/* No debugger can attach to a retail Vita application. */
bool vb_SbSystemIsDebuggerAttached(void){return false;}
void vb_SbSystemBreakIntoDebugger(void){
  /* Without a debugger the header requires abort(): raise SIGABRT through
     the stage 29 model (a handler may run), then terminate. */
  vb_s_pthread_kill(vb_pt_self(),6);
  sceKernelExitProcess(128+6);
}
/* The platform does not show error dialogs yet: false = "not handled",
   the documented answer, and the callback is never called. */
bool vb_SbSystemRaisePlatformError(int type,vb_SbPlatformErrorCallback cb,void*u){(void)type;(void)cb;(void)u;return false;}
void vb_SbSystemHideSplashScreen(void){splash_hidden=1;} /* the Vita draws no splash after LiveArea */
static volatile unsigned ext_queries=0;
const void*vb_SbSystemGetExtension(const char*name){(void)name;ext_queries++;return NULL;} /* none implemented */
bool vb_SbSystemSignWithCertificationSecretKey(const uint8_t*m,size_t ms,uint8_t*d,size_t ds){
  (void)m;(void)ms;(void)d;(void)ds;return false; /* no certification secret on this platform */
}

/* ---------------- event loop ---------------- */
typedef struct Ev{uint32_t id;int64_t due;vb_SbEventCallback cb;void*ctx;struct Ev*next;}Ev;
static pthread_mutex_t ev_lock=PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t ev_cv=PTHREAD_COND_INITIALIZER;
static Ev*ev_head=NULL;
static uint32_t ev_next_id=1;
static int life_q[16],life_n=0;
static int stop_requested=0,stop_code=0;
static vb_SbEventHandler handler=NULL;

void vb_sb_set_event_handler(vb_SbEventHandler h){pthread_mutex_lock(&ev_lock);handler=h;pthread_mutex_unlock(&ev_lock);}
void vb_sb_loop_reset_stop(void){pthread_mutex_lock(&ev_lock);stop_requested=0;stop_code=0;pthread_mutex_unlock(&ev_lock);}

uint32_t vb_SbEventSchedule(vb_SbEventCallback cb,void*ctx,int64_t delay){
  if(!cb)return 0; /* kSbEventIdInvalid */
  Ev*e=(Ev*)calloc(1,sizeof(*e));
  if(!e)return 0;
  e->cb=cb;e->ctx=ctx;e->due=now_us()+(delay>0?delay:0);
  pthread_mutex_lock(&ev_lock);
  e->id=ev_next_id++;if(!ev_next_id)ev_next_id=1;
  Ev**pp=&ev_head;
  while(*pp&&(*pp)->due<=e->due)pp=&(*pp)->next; /* FIFO among equal due times */
  e->next=*pp;*pp=e;
  pthread_cond_broadcast(&ev_cv);
  uint32_t id=e->id;
  pthread_mutex_unlock(&ev_lock);
  return id;
}
void vb_SbEventCancel(uint32_t id){
  if(!id)return;
  pthread_mutex_lock(&ev_lock);
  for(Ev**pp=&ev_head;*pp;pp=&(*pp)->next)
    if((*pp)->id==id){Ev*d=*pp;*pp=d->next;free(d);break;}
  pthread_mutex_unlock(&ev_lock);
}
static void push_life(int type){
  pthread_mutex_lock(&ev_lock);
  if(life_n<16)life_q[life_n++]=type;
  pthread_cond_broadcast(&ev_cv);
  pthread_mutex_unlock(&ev_lock);
}
void vb_SbSystemRequestConceal(void){push_life(VB_SB_EVENT_CONCEAL);}
void vb_SbSystemRequestStop(int level){
  pthread_mutex_lock(&ev_lock);stop_code=level;pthread_mutex_unlock(&ev_lock);
  push_life(VB_SB_EVENT_STOP);
}
int vb_sb_loop_run(int64_t max_us,int*stopped,int*exit_code){
  int64_t end=now_us()+max_us;int n=0;
  if(stopped)*stopped=0;
  pthread_mutex_lock(&ev_lock);
  for(;;){
    if(life_n){
      int type=life_q[0];memmove(life_q,life_q+1,(size_t)(--life_n)*sizeof(int));
      vb_SbEventHandler h=handler;
      if(type==VB_SB_EVENT_STOP)stop_requested=1;
      pthread_mutex_unlock(&ev_lock);
      vb_SbEvent ev={type,now_us(),NULL};
      if(h)h(&ev);
      n++;
      pthread_mutex_lock(&ev_lock);
      if(type==VB_SB_EVENT_STOP)break;
      continue;
    }
    int64_t t=now_us();
    if(ev_head&&ev_head->due<=t){
      Ev*e=ev_head;ev_head=e->next;
      pthread_mutex_unlock(&ev_lock);
      e->cb(e->ctx);free(e);n++;
      pthread_mutex_lock(&ev_lock);
      continue;
    }
    if(t>=end)break;
    int64_t until=end;
    if(ev_head&&ev_head->due<until)until=ev_head->due;
    struct timespec ts;clock_gettime(CLOCK_REALTIME,&ts); /* VitaSDK conds use REALTIME */
    int64_t ns=(int64_t)ts.tv_nsec+(until-t)*1000;
    ts.tv_sec+=(time_t)(ns/1000000000LL);ts.tv_nsec=(long)(ns%1000000000LL);
    pthread_cond_timedwait(&ev_cv,&ev_lock,&ts);
  }
  if(stopped)*stopped=stop_requested;
  if(exit_code)*exit_code=stop_code;
  pthread_mutex_unlock(&ev_lock);
  return n;
}
