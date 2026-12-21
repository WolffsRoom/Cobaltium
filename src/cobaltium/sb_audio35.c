/* Stage 35: Starboard 18 audio sink on the Vita's audio output, adapted from
 * YouTube On Vita's port_audio_sink.cpp (Starboard 15, read-only source in
 * WolffsRoom/YouTubeOnVita):
 *  - one SceAudioOut MAIN port per sink, 48 kHz stereo S16, 512-frame blocks;
 *  - pre-buffer of 8 blocks after a start or an underrun (no crackling from
 *    alternating short blocks and silence), port volume 0 dB, float samples
 *    clamped before the S16 conversion;
 *  - 16384 frames (~340 ms) reported as the minimum buffer.
 * The feeder runs Cobalt's callbacks (they take Cobalt's own locks), so it is
 * a thread of Cobalt's pthread layer (vb_pt_create, musl_pthread34.c), not a
 * raw kernel thread. */
#include <psp2/audioout.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/kernel/clib.h>
#include <psp2/io/fcntl.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef void**SbAudioSinkFrameBuffers;
typedef void(*SbAudioSinkUpdateSourceStatusFunc)(int*frames_in_buffer,int*offset_in_frames,bool*is_playing,bool*is_eos_reached,void*context);
typedef void(*SbAudioSinkConsumeFramesFunc)(int frames_consumed,void*context);
enum{kInt16=0,kFloat32=1};          /* SbMediaAudioSampleType */
enum{kInterleaved=0,kPlanar=1};     /* SbMediaAudioFrameStorageType */
#define HZ 48000
#define BLOCK 512
#define MIN_BUFFER (32*BLOCK) /* ~340 ms: fewer underruns while a page loads on the Vita */
#define MAX_SINKS 4

typedef struct vb_sink{
  int port,channels,capacity,type,storage;
  SbAudioSinkFrameBuffers src;SbAudioSinkUpdateSourceStatusFunc status;SbAudioSinkConsumeFramesFunc consume;void*ctx;
  uint32_t thread;volatile int stopping,done;
}vb_sink;
static vb_sink*volatile g_sinks[MAX_SINKS];
volatile unsigned vb_audio_sinks_created=0,vb_audio_blocks=0,vb_audio_underruns=0;

typedef uint32_t vb_musl_pthread_t;
extern int vb_pt_create(vb_musl_pthread_t*t,const void*a,void*(*fn)(void*),void*arg);
extern int vb_pt_join(vb_musl_pthread_t t,void**res);

/* NaN (x!=x) would make the conversion undefined: loud noise */
static inline int16_t to_s16(float x){if(!(x==x))x=0.f;if(x>1.f)x=1.f;if(x<-1.f)x=-1.f;return (int16_t)(x*32767.f);}
static inline int16_t fetch(const vb_sink*s,int index,int ch){
  if(s->channels==1)ch=0;int i=index%s->capacity;
  if(s->storage==kInterleaved){
    if(s->type==kFloat32)return to_s16(((const float*)s->src[0])[i*s->channels+ch]);
    return ((const int16_t*)s->src[0])[i*s->channels+ch];
  }
  if(s->type==kFloat32)return to_s16(((const float*)s->src[ch])[i]);
  return ((const int16_t*)s->src[ch])[i];
}
static void*feeder(void*arg){
  vb_sink*s=(vb_sink*)arg;
  sceKernelChangeThreadPriority(0,64);
  static int16_t pcm_[MAX_SINKS][BLOCK*2]__attribute__((aligned(64)));
  int slot=0;for(int i=0;i<MAX_SINKS;i++)if(g_sinks[i]==s)slot=i;
  int16_t*pcm=pcm_[slot];
  const int resume=BLOCK*8<s->capacity/2?BLOCK*8:s->capacity/2;
  int buffering=1,buffering_was=0;
  while(!s->stopping){
    int frames=0,offset=0;bool playing=false,eos=false;
    s->status(&frames,&offset,&playing,&eos,s->ctx);
    if(s->stopping)break;
    if(!playing){buffering=1;sceKernelDelayThread(4000);continue;}
    if(frames>s->capacity)frames=s->capacity;
    if(offset<0||offset>=s->capacity)offset=0;
    if(buffering&&!eos&&frames<resume){buffering_was=1;sceKernelDelayThread(2000);continue;}
    buffering=0;
    int take=0;
    if(frames>=BLOCK)take=BLOCK;
    else if(eos&&frames>0)take=frames;
    else if(!eos){buffering=1;continue;}
    memset(pcm,0,BLOCK*4);
    for(int i=0;i<take;i++){pcm[2*i]=fetch(s,offset+i,0);pcm[2*i+1]=fetch(s,offset+i,1);}
#ifdef VB_AUDIO_DUMP
    {static SceUID fd=-1;static unsigned n=0;if(n<VB_AUDIO_DUMP){if(fd<0)fd=sceIoOpen("ux0:data/vitabrowser/audio_dump.raw",SCE_O_WRONLY|SCE_O_CREAT|SCE_O_TRUNC,0666);
      if(fd>=0){sceIoWrite(fd,pcm,BLOCK*4);if(++n==VB_AUDIO_DUMP)sceIoClose(fd);}}}
#endif
    if(sceAudioOutOutput(s->port,pcm)<0)break; /* blocks: the pacing */
    vb_audio_blocks++;
    if(buffering_was){vb_audio_underruns++;buffering_was=0;}
    if(take>0)s->consume(take,s->ctx);
    else sceKernelDelayThread(4000);
  }
  sceAudioOutOutput(s->port,NULL);
  s->done=1;
  return NULL;
}
int vb_SbAudioSinkGetNearestSupportedSampleFrequency(int hz){return hz>0?HZ:-1;}
bool vb_SbAudioSinkIsAudioSampleTypeSupported(int type){return type==kFloat32||type==kInt16;}
int vb_SbAudioSinkGetMinBufferSizeInFrames(int channels,int type,int hz){
  if(channels<1||channels>2||hz!=HZ||!vb_SbAudioSinkIsAudioSampleTypeSupported(type))return -1;
  return MIN_BUFFER;
}
void*vb_SbAudioSinkCreate(int channels,int hz,int type,int storage,SbAudioSinkFrameBuffers src,int capacity,
                          SbAudioSinkUpdateSourceStatusFunc status,SbAudioSinkConsumeFramesFunc consume,void*ctx){
  if(channels<1||channels>2||hz!=HZ||!vb_SbAudioSinkIsAudioSampleTypeSupported(type)||(storage!=kInterleaved&&storage!=kPlanar)||
     capacity<BLOCK||!src||!src[0]||(storage==kPlanar&&channels==2&&!src[1])||!status||!consume){
    sceClibPrintf("VB_AUDIO_SINK_REJECT ch=%d hz=%d type=%d storage=%d cap=%d\n",channels,hz,type,storage,capacity);return NULL;}
  int slot=-1;for(int i=0;i<MAX_SINKS;i++)if(!g_sinks[i]){slot=i;break;}
  if(slot<0)return NULL;
  int port=sceAudioOutOpenPort(SCE_AUDIO_OUT_PORT_TYPE_MAIN,BLOCK,HZ,SCE_AUDIO_OUT_MODE_STEREO);
  sceClibPrintf("VB_AUDIO_SINK_CREATE ch=%d hz=%d type=%d storage=%d cap=%d port=0x%x\n",channels,hz,type,storage,capacity,(unsigned)port);
  if(port<0)return NULL;
  int vol[2]={SCE_AUDIO_VOLUME_0DB,SCE_AUDIO_VOLUME_0DB};
  sceAudioOutSetVolume(port,(SceAudioOutChannelFlag)(SCE_AUDIO_VOLUME_FLAG_L_CH|SCE_AUDIO_VOLUME_FLAG_R_CH),vol);
  vb_sink*s=(vb_sink*)calloc(1,sizeof*s);if(!s){sceAudioOutReleasePort(port);return NULL;}
  s->port=port;s->channels=channels;s->capacity=capacity;s->type=type;s->storage=storage;
  s->src=src;s->status=status;s->consume=consume;s->ctx=ctx;
  g_sinks[slot]=s;
  if(vb_pt_create(&s->thread,NULL,feeder,s)!=0){g_sinks[slot]=NULL;free(s);sceAudioOutReleasePort(port);return NULL;}
  vb_audio_sinks_created++;
  return s;
}
void vb_SbAudioSinkDestroy(void*p){
  vb_sink*s=(vb_sink*)p;int slot=-1;
  for(int i=0;i<MAX_SINKS;i++)if(g_sinks[i]==s)slot=i;
  if(slot<0)return;
  s->stopping=1;
  vb_pt_join(s->thread,NULL); /* no callbacks after this returns */
  sceAudioOutReleasePort(s->port);
  g_sinks[slot]=NULL;free(s);
  sceClibPrintf("VB_AUDIO_SINK_DESTROY slot=%d\n",slot);
}
