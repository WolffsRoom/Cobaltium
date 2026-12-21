/* Stage 35: Starboard 18 microphone on the Vita's built-in mic (sceAudioIn),
 * adapted from YouTube On Vita's port_microphone.cpp (Starboard 15,
 * read-only source in WolffsRoom/YouTubeOnVita):
 *  - one microphone, VOICE port, 16 kHz mono S16, 256-sample grain;
 *  - the blocking sceAudioInInput runs on its own thread and fills a ring
 *    that SbMicrophoneRead drains without blocking;
 *  - the port is open only between Open and Destroy; PCM never touches storage.
 * Differences: C, and the ring is single-producer/single-consumer with
 * atomic counters, so the capture thread is a plain kernel thread that takes
 * no lock (it never calls into Cobalt). When the ring is full the newest
 * grain is dropped. libcobalt 27 imports Create/Destroy/GetAvailable/Open/Read
 * only (no Close): Destroy closes. */
#include <psp2/audioin.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/kernel/clib.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

#define RATE 16000
#define GRAIN 256
typedef struct{void*id;int type;int max_sample_rate_hz;int min_read_size;char label[256];}vb_mic_info; /* SbMicrophoneInfo */
enum{kSbMicrophoneUnknown=4};
static int g_builtin_id;                 /* the one microphone id: its address */
typedef struct vb_mic{
  int16_t*ring;uint32_t cap;             /* samples */
  volatile uint32_t head,tail;           /* written / read sample counters */
  volatile int stop,open,running;SceUID thread;int port;
}vb_mic;
static vb_mic*volatile g_mic;
volatile unsigned vb_mic_grains=0,vb_mic_errors=0,vb_mic_dropped=0,vb_mic_opens=0;

static int capture(SceSize a,void*p){
  (void)a;vb_mic*m=*(vb_mic**)p;
  static int16_t pcm[GRAIN]__attribute__((aligned(64)));
  while(!__atomic_load_n(&m->stop,__ATOMIC_ACQUIRE)){
    if(sceAudioInInput(m->port,pcm)<0){vb_mic_errors++;sceKernelDelayThread(16000);continue;}
    uint32_t h=__atomic_load_n(&m->head,__ATOMIC_RELAXED),t=__atomic_load_n(&m->tail,__ATOMIC_ACQUIRE);
    if(m->cap-(h-t)<GRAIN){vb_mic_dropped++;continue;}
    for(int i=0;i<GRAIN;i++)m->ring[(h+i)%m->cap]=pcm[i];
    __atomic_store_n(&m->head,h+GRAIN,__ATOMIC_RELEASE);vb_mic_grains++;
  }
  __atomic_store_n(&m->running,0,__ATOMIC_RELEASE);
  return 0;
}
int vb_SbMicrophoneGetAvailable(vb_mic_info*out,int n){
  if(n<0)return -1;
  if(out&&n>=1){memset(&out[0],0,sizeof out[0]);out[0].id=&g_builtin_id;out[0].type=kSbMicrophoneUnknown;
    out[0].max_sample_rate_hz=RATE;out[0].min_read_size=GRAIN*2;snprintf(out[0].label,sizeof out[0].label,"PS Vita microphone");}
  return 1;
}
void*vb_SbMicrophoneCreate(void*id,int hz,int bytes){
  sceClibPrintf("VB_MIC_CREATE hz=%d bytes=%d\n",hz,bytes);
  if(id!=&g_builtin_id||hz!=RATE||bytes<GRAIN*2)return NULL;
  vb_mic*m=(vb_mic*)calloc(1,sizeof*m);if(!m)return NULL;
  m->cap=(uint32_t)bytes/2;if(m->cap<GRAIN*4)m->cap=GRAIN*4;
  m->ring=(int16_t*)malloc(m->cap*2);if(!m->ring){free(m);return NULL;}
  m->port=-1;m->thread=-1;
  vb_mic*expect=NULL;
  if(!__atomic_compare_exchange_n(&g_mic,&expect,m,0,__ATOMIC_ACQ_REL,__ATOMIC_ACQUIRE)){free(m->ring);free(m);return NULL;}
  return m;
}
bool vb_SbMicrophoneOpen(void*p){
  vb_mic*m=(vb_mic*)p;if(!m)return false;if(m->open)return true;
  m->port=sceAudioInOpenPort(SCE_AUDIO_IN_PORT_TYPE_VOICE,GRAIN,RATE,SCE_AUDIO_IN_PARAM_FORMAT_S16_MONO);
  sceClibPrintf("VB_MIC_OPEN port=0x%x\n",(unsigned)m->port);
  if(m->port<0){m->port=-1;return false;}
  m->head=m->tail=0;m->stop=0;
  m->thread=sceKernelCreateThread("VbMic",capture,96,0x4000,0,0,NULL);
  if(m->thread<0){sceAudioInReleasePort(m->port);m->port=-1;return false;}
  m->running=1;vb_mic*arg=m;sceKernelStartThread(m->thread,sizeof arg,&arg);
  m->open=1;vb_mic_opens++;return true;
}
static void vb_mic_close(vb_mic*m){
  if(!m->open)return;
  __atomic_store_n(&m->stop,1,__ATOMIC_RELEASE);
  for(int i=0;i<200&&__atomic_load_n(&m->running,__ATOMIC_ACQUIRE);i++)sceKernelDelayThread(5000); /* one grain is 16 ms */
  if(!__atomic_load_n(&m->running,__ATOMIC_ACQUIRE))sceKernelDeleteThread(m->thread);
  sceAudioInReleasePort(m->port);m->port=-1;m->open=0;
}
int vb_SbMicrophoneRead(void*p,void*out,int bytes){
  vb_mic*m=(vb_mic*)p;if(!m||!out||bytes<0||!m->open)return -1;
  uint32_t t=__atomic_load_n(&m->tail,__ATOMIC_RELAXED),h=__atomic_load_n(&m->head,__ATOMIC_ACQUIRE);
  uint32_t n=(uint32_t)bytes/2;if(n>h-t)n=h-t;
  int16_t*d=(int16_t*)out;for(uint32_t i=0;i<n;i++)d[i]=m->ring[(t+i)%m->cap];
  __atomic_store_n(&m->tail,t+n,__ATOMIC_RELEASE);
  return (int)n*2;
}
void vb_SbMicrophoneDestroy(void*p){
  vb_mic*m=(vb_mic*)p;if(!m)return;
  vb_mic_close(m);
  if(__atomic_load_n(&m->running,__ATOMIC_ACQUIRE))return; /* capture thread stuck in the driver: leak rather than free under it */
  vb_mic*expect=m;__atomic_compare_exchange_n(&g_mic,&expect,NULL,0,__ATOMIC_ACQ_REL,__ATOMIC_ACQUIRE);
  free(m->ring);free(m);
  sceClibPrintf("VB_MIC_DESTROY\n");
}
