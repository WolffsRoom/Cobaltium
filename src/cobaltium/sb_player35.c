/* Stage 35: Starboard 18 SbPlayer for Cobalt 27 on the Vita, PUNCH-OUT mode.
 *
 * Adapted from YouTube On Vita's port_player.cpp (Starboard 15, C++,
 * decode-to-texture; read-only source in WolffsRoom/YouTubeOnVita):
 *  - H.264 on SceAvcdec (game library, 1280x720 or 864x480), YUV420 raster
 *    output into a GXM-mapped pool of frames (PHYCONT, else CDRAM);
 *  - AAC-LC on SceAudiodec (ADTS header added when the sample has none),
 *    PCM ring drained by an output thread into a BGM SceAudioOut port at the
 *    stream rate; the audio clock (frames played, interpolated between
 *    blocks) is the media time; video-only streams use the system clock;
 *  - worker thread: sample queues, seek/preroll/presenting/end-of-stream,
 *    NeedsData with the current ticket, sample buffers given back to Cobalt.
 * Differences from the YouTube On Vita player:
 *  - C, Starboard 18 structs (reference27/headers through sbinc/);
 *  - punch-out: Cobalt draws a hole and calls SbPlayerSetBounds; the browser
 *    compositor (stage35_ui.inc) draws the current frame at those bounds
 *    with a YUV shader (vb_video_acquire, GPU thread). There are no decode
 *    targets: SbPlayerGetCurrentFrame returns kSbDecodeTargetInvalid, as the
 *    contract says for punch-out players;
 *  - no Full HD, no time stretching (rates other than 0 and 1 are refused),
 *    no DRM (key systems are not supported).
 * Threads: the worker calls Cobalt's callbacks, so it is a thread of the musl
 * pthread layer (vb_pt_create). The audio output thread never calls Cobalt:
 * a kernel thread. All shared state is under one LwMutex per player; Cobalt
 * callbacks are never made with it held. */
#include "starboard/player.h"
#include <psp2/videodec.h>
#include <psp2/audiodec.h>
#include <psp2/audioout.h>
#include <psp2/sysmodule.h>
#include <psp2/gxm.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/kernel/clib.h>
#include <malloc.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <ctype.h>

extern int sceAvcdecDecodeFlush(SceAvcdecCtrl*decoder); /* exported, missing from the headers */
typedef uint32_t vb_musl_pthread_t;
extern int vb_pt_create(vb_musl_pthread_t*t,const void*a,void*(*fn)(void*),void*arg);
extern int vb_pt_join(vb_musl_pthread_t t,void**res);

#define FRAMES 5
#define VQ 24
#define AQ 48
#define GRAIN 1024
#define RING (48000*2)
#define MAX_PLAYERS 4

_Static_assert(sizeof(SbMediaType)==4&&sizeof(SbPlayerState)==4,"Cobalt (musl ARM) enums are 4 bytes");
static inline uint64_t now_us(void){return sceKernelGetSystemTimeWide();}
static inline int align16(int v){return (v+15)&~15;}

/* ---------------- decoder libraries ---------------- */
static volatile int g_libs=0;             /* 0 not yet, 1 busy, 2 done */
static int g_video_lib,g_audio_lib,g_lib_w,g_lib_h,g_lib_refs=5,g_allow720;
static SceUID alloc_dev(const char*name,uint32_t size,void**base){
  SceUID u=sceKernelAllocMemBlock(name,SCE_KERNEL_MEMBLOCK_TYPE_USER_MAIN_PHYCONT_NC_RW,(size+0xFFFFF)&~0xFFFFFu,NULL);
  if(u<0)u=sceKernelAllocMemBlock(name,SCE_KERNEL_MEMBLOCK_TYPE_USER_CDRAM_RW,(size+0x3FFFF)&~0x3FFFFu,NULL);
  if(u>=0&&sceKernelGetMemBlockBase(u,base)<0){sceKernelFreeMemBlock(u);u=-1;}
  return u;
}
static void init_libs(void){
  int e=0;
  if(!__atomic_compare_exchange_n(&g_libs,&e,1,0,__ATOMIC_ACQ_REL,__ATOMIC_ACQUIRE)){
    while(__atomic_load_n(&g_libs,__ATOMIC_ACQUIRE)!=2)sceKernelDelayThread(1000);
    return;
  }
  sceSysmoduleLoadModule(SCE_SYSMODULE_AVCDEC);
  SceVideodecQueryInitInfoHwAvcdec vi;int v=-1;
  static const int sz[2][2]={{1280,720},{864,480}};
  for(int t=0;t<2&&v<0;t++)for(int r=0;r<2&&v<0;r++){
    memset(&vi,0,sizeof vi);vi.size=sizeof vi;vi.horizontal=sz[t][0];vi.vertical=sz[t][1];
    vi.numOfRefFrames=r==0?9:5;vi.numOfStreams=1;
    v=sceVideodecInitLibrary(SCE_VIDEODEC_TYPE_HW_AVCDEC,&vi);
    sceClibPrintf("VB_PLAYER videodec_init %dx%d refs=%d r=0x%x\n",sz[t][0],sz[t][1],(int)vi.numOfRefFrames,(unsigned)v);
    if(v>=0){g_lib_w=sz[t][0];g_lib_h=sz[t][1];g_lib_refs=(int)vi.numOfRefFrames;}
  }
  g_video_lib=v>=0;
  sceSysmoduleLoadModule(SCE_SYSMODULE_AUDIOCODEC);
  SceAudiodecInitParam ai;memset(&ai,0,sizeof ai);ai.size=sizeof ai.aac;ai.aac.totalStreams=1;
  int a=sceAudiodecInitLibrary(SCE_AUDIODEC_TYPE_AAC,&ai);
  g_audio_lib=a>=0;
  /* 720p only when the library took it and the device memory for a 720p
     decoder plus its frame pool is free right now */
  if(g_video_lib&&g_lib_w>=1280){
    SceAvcdecQueryDecoderInfo q={1280,720,5};SceAvcdecDecoderInfo need;memset(&need,0,sizeof need);
    SceKernelFreeMemorySizeInfo m;memset(&m,0,sizeof m);m.size=sizeof m;sceKernelGetFreeMemorySize(&m);
    if(sceAvcdecQueryDecoderMemSize(SCE_VIDEODEC_TYPE_HW_AVCDEC,&q,&need)>=0&&need.frameMemSize)
      g_allow720=(uint32_t)m.size_phycont+(uint32_t)m.size_cdram>=need.frameMemSize+1280u*720u*3u/2u*FRAMES+(4u<<20);
    sceClibPrintf("VB_PLAYER mem phycont=%dKiB cdram=%dKiB need720=%uKiB allow720=%d\n",m.size_phycont/1024,m.size_cdram/1024,(unsigned)need.frameMemSize/1024,g_allow720);
  }
  sceClibPrintf("VB_PLAYER libs videodec=0x%x audiodec=0x%x\n",(unsigned)v,(unsigned)a);
  __atomic_store_n(&g_libs,2,__ATOMIC_RELEASE);
}

/* ---------------- media policy (SbMediaCanPlayMimeAndKeySystem) ---------------- */
volatile uint32_t vb_player_policy_yes=0,vb_player_policy_no=0;
static int avc_ok(const char*c,int n){
  /* avc1 / avc3 [.PPCCLL]: Baseline 42, Main 4d, High 64; level <= 4.2 */
  if(n<4||(strncmp(c,"avc1",4)&&strncmp(c,"avc3",4)))return -1;
  if(n==4)return 1;
  if(n!=11||c[4]!='.')return 0;
  char pp[3]={c[5],c[6],0},ll[3]={c[9],c[10],0};
  long p=strtol(pp,NULL,16),l=strtol(ll,NULL,16);
  return (p==0x42||p==0x4d||p==0x64)&&l>0&&l<=42;
}
static int aac_ok(const char*c,int n){
  if(n<4||strncmp(c,"mp4a",4))return -1;
  return n==4||(n==9&&!strncmp(c,"mp4a.40.2",9))||(n==7&&!strncmp(c,"mp4a.40",7));
}
static long attr_num(const char*m,const char*key){
  const char*p=strstr(m,key);if(!p)return -1;p+=strlen(key);if(*p=='"')p++;return strtol(p,NULL,10);
}
int vb_player_can_play(const char*mime,const char*key_system){
  if(key_system&&*key_system)return 0;     /* no DRM */
  if(!mime)return 0;
  char m[320];size_t i=0;for(;mime[i]&&i+1<sizeof m;i++)m[i]=(char)tolower((unsigned char)mime[i]);m[i]=0;
  int video=!strncmp(m,"video/mp4",9),audio=!strncmp(m,"audio/mp4",9)||!strncmp(m,"audio/aac",9);
  if(!video&&!audio)return 0;
  init_libs();
  if(strstr(m,"decode-to-texture=true"))return 0;
  long w=attr_num(m,"width="),h=attr_num(m,"height="),fps=attr_num(m,"framerate="),ch=attr_num(m,"channels=");
  int maxw=g_allow720?1280:864,maxh=g_allow720?720:480;
  if(w>maxw||h>maxh||(w>0&&h>0&&w*h>(long)maxw*maxh))return 0;
  if(fps>60||(fps>30&&w*h>864L*480))return 0;
  if(ch>2)return 0;
  const char*c=strstr(m,"codecs=");
  if(!c)return video?(g_video_lib?1:0):(g_audio_lib?1:0); /* container only: maybe */
  c+=7;if(*c=='"')c++;
  int any=0;
  while(*c&&*c!='"'&&*c!=';'){
    while(*c==' '||*c==',')c++;
    int n=(int)strcspn(c,", \";");if(!n)break;
    int a=avc_ok(c,n),b=aac_ok(c,n);
    if(a>0&&video&&g_video_lib)any=1;
    else if(b>0&&g_audio_lib)any=1;
    else return 0;
    c+=n;
  }
  return any?2:0;
}

/* ---------------- player ---------------- */
typedef struct{const void*buf;int size;int64_t ts;int w,h;}vb_sample;
typedef struct{int used;int64_t pts;int w,h,pitch,h16;uint8_t*data;uint32_t retired_at;}vb_frame;
struct SbPlayerPrivate{
  SbPlayerDeallocateSampleFunc dealloc;SbPlayerDecoderStatusFunc dstatus;SbPlayerStatusFunc pstatus;SbPlayerErrorFunc perror;void*ctx;
  int has_video,has_audio;
  SceKernelLwMutexWork mtx;
  volatile int stopping;vb_musl_pthread_t worker;int worker_ok;SceUID athread;volatile int arunning;
  int ticket,seek_pending,eos_reported;int64_t seek_to;SbPlayerState state;double rate,volume;
  vb_sample vq[VQ];int vh,vn;vb_sample aq[AQ];int ah,an;
  int veos,aeos,vneed,aneed;
  /* video */
  SceAvcdecCtrl avc;int avc_ready;SceUID avc_mem,pool_mem;void*pool;uint32_t pool_size;int pool_mapped;
  int cap_w,cap_h,stream_w,stream_h;
  vb_frame fr[FRAMES];int displayed;int64_t pend[32];int npend;
  int total,dropped,shown,dec_errors;int64_t last_vpts;int vbroken;uint64_t dec_us;
  /* audio */
  int ch,hz;uint8_t prof,fidx,ach;SceAudiodecCtrl aac;SceAudiodecInfo ainfo;int aac_ready;
  uint8_t*es;int16_t*pcm;int16_t*ring;int rr,rc;int port;
  int64_t abase;int abase_set;uint64_t played,clk_us;int64_t step_us,last_media;uint32_t epoch;
  /* video-only clock */
  int64_t wall_base;uint64_t wall_start;int clock_running;
  /* punch-out */
  int bz,bx,by,bw,bh,active;uint32_t serial;uint64_t last_draw_us;
};
static SceKernelLwMutexWork g_lock;static volatile int g_lock_state=0;
static SbPlayer g_players[MAX_PLAYERS];
volatile uint32_t vb_video_swaps=0;         /* compositor presents (vb_video_on_swap) */
volatile int vb_video_active=0;             /* players presenting video with bounds */
volatile uint32_t vb_player_created=0,vb_player_frames=0,vb_player_audio_blocks=0;
static void glock(void){
  int e=0;
  if(__atomic_compare_exchange_n(&g_lock_state,&e,1,0,__ATOMIC_ACQ_REL,__ATOMIC_ACQUIRE)){
    sceKernelCreateLwMutex(&g_lock,"VbPlayers",0,0,NULL);__atomic_store_n(&g_lock_state,2,__ATOMIC_RELEASE);
  }else while(__atomic_load_n(&g_lock_state,__ATOMIC_ACQUIRE)!=2)sceKernelDelayThread(500);
  sceKernelLockLwMutex(&g_lock,1,NULL);
}
static void gunlock(void){sceKernelUnlockLwMutex(&g_lock,1);}
static void lock(SbPlayer p){sceKernelLockLwMutex(&p->mtx,1,NULL);}
static void unlock(SbPlayer p){sceKernelUnlockLwMutex(&p->mtx,1);}

static int64_t media_time_locked(SbPlayer p){
  if(p->state!=kSbPlayerStatePresenting&&p->state!=kSbPlayerStateEndOfStream)return p->seek_to;
  if(p->has_audio){
    if(!p->abase_set)return p->seek_to;
    int64_t t=p->abase+(int64_t)(p->played*1000000ull/(uint64_t)p->hz);
    if(p->rate>0.0&&p->state==kSbPlayerStatePresenting&&p->clk_us){
      int64_t extra=(int64_t)(now_us()-p->clk_us);
      if(extra>p->step_us)extra=p->step_us;
      if(extra>0)t+=extra;
    }
    if(t<p->last_media)t=p->last_media;
    p->last_media=t;return t;
  }
  if(!p->clock_running)return p->wall_base;
  return p->wall_base+(int64_t)((double)(now_us()-p->wall_start)*p->rate);
}
static int frame_free(const vb_frame*f){
  if(!f->data||f->used)return 0;
  if(!f->retired_at)return 1;
  return (int32_t)(__atomic_load_n(&vb_video_swaps,__ATOMIC_ACQUIRE)-f->retired_at)>=0;
}
static void set_active(SbPlayer p,int a){
  if(a==p->active)return;
  p->active=a;__atomic_add_fetch(&vb_video_active,a?1:-1,__ATOMIC_ACQ_REL);
}

/* ---- video ---- */
static int create_video_decoder(SbPlayer p,int w,int h){
  int cw,chh;
  if(w<=864&&h<=480&&g_lib_w>=864){cw=864;chh=480;}
  else if(w<=1280&&h<=720&&g_lib_w>=1280){cw=1280;chh=720;}
  else return 0;
  SceAvcdecQueryDecoderInfo q={(uint32_t)cw,(uint32_t)chh,5};SceAvcdecDecoderInfo need;memset(&need,0,sizeof need);
  int r=sceAvcdecQueryDecoderMemSize(SCE_VIDEODEC_TYPE_HW_AVCDEC,&q,&need);
  if(r<0||!need.frameMemSize){sceClibPrintf("VB_PLAYER avc_query %dx%d r=0x%x\n",cw,chh,(unsigned)r);return 0;}
  void*mem=NULL;p->avc_mem=alloc_dev("vb_avc_ref",need.frameMemSize,&mem);
  if(p->avc_mem<0){sceClibPrintf("VB_PLAYER avc_ref_alloc_failed %u\n",(unsigned)need.frameMemSize);return 0;}
  memset(&p->avc,0,sizeof p->avc);p->avc.frameBuf.pBuf=mem;p->avc.frameBuf.size=need.frameMemSize;
  r=sceAvcdecCreateDecoder(SCE_VIDEODEC_TYPE_HW_AVCDEC,&p->avc,&q);
  if(r<0){sceClibPrintf("VB_PLAYER avc_create %dx%d r=0x%x\n",cw,chh,(unsigned)r);sceKernelFreeMemBlock(p->avc_mem);p->avc_mem=-1;return 0;}
  uint32_t fb=(uint32_t)(cw*chh*3/2);
  p->pool_mem=alloc_dev("vb_avc_frames",fb*FRAMES,&p->pool);
  p->pool_size=(fb*FRAMES+0xFFFu)&~0xFFFu;
  /* the GPU samples the planes in place */
  if(p->pool_mem<0||sceGxmMapMemory(p->pool,p->pool_size,SCE_GXM_MEMORY_ATTRIB_READ)<0){
    sceClibPrintf("VB_PLAYER pool_failed mem=0x%x\n",(unsigned)p->pool_mem);
    if(p->pool_mem>=0)sceKernelFreeMemBlock(p->pool_mem);p->pool_mem=-1;
    sceAvcdecDeleteDecoder(&p->avc);sceKernelFreeMemBlock(p->avc_mem);p->avc_mem=-1;return 0;
  }
  p->pool_mapped=1;
  for(int i=0;i<FRAMES;i++){p->fr[i].data=(uint8_t*)p->pool+(size_t)fb*i;p->fr[i].used=0;p->fr[i].retired_at=0;}
  p->cap_w=cw;p->cap_h=chh;p->avc_ready=1;p->displayed=-1;
  sceClibPrintf("VB_PLAYER decoder capacity=%dx%d ref=%uKiB pool=%uKiB\n",cw,chh,(unsigned)need.frameMemSize/1024,(unsigned)p->pool_size/1024);
  return 1;
}
static void pend_add(SbPlayer p,int64_t t){if(p->npend<32)p->pend[p->npend++]=t;else{p->pend[31]=t;}}
static int pend_take(SbPlayer p,int64_t t,int64_t*out){
  if(!p->npend)return 0;
  int k=-1;for(int i=0;i<p->npend;i++)if(p->pend[i]==t){k=i;break;}
  if(k<0){k=0;for(int i=1;i<p->npend;i++)if(p->pend[i]<p->pend[k])k=i;}
  *out=p->pend[k];p->pend[k]=p->pend[--p->npend];return 1;
}
/* one sample; 0 = no free frame (try again later) */
static int decode_video(SbPlayer p,const vb_sample*s){
  if(p->vbroken)return 1;
  int slot=-1;for(int i=0;i<FRAMES;i++)if(frame_free(&p->fr[i])){slot=i;break;}
  if(slot<0)return 0;
  vb_frame*f=&p->fr[slot];
  int sw=s->w>0?s->w:p->stream_w,sh=s->h>0?s->h:p->stream_h;
  int lw=align16(sw),lh=align16(sh);
  if(lw>p->cap_w||lh>p->cap_h){sceClibPrintf("VB_PLAYER frame %dx%d above capacity\n",lw,lh);return 1;}
  SceAvcdecAu au;memset(&au,0,sizeof au);
  au.es.pBuf=(void*)s->buf;au.es.size=(uint32_t)s->size;
  uint64_t ts=(uint64_t)s->ts;au.pts.upper=au.dts.upper=(uint32_t)(ts>>32);au.pts.lower=au.dts.lower=(uint32_t)ts;
  SceAvcdecPicture pic;memset(&pic,0,sizeof pic);pic.size=sizeof pic;
  pic.frame.pixelType=SCE_AVCDEC_PIXELFORMAT_YUV420_RASTER;
  pic.frame.framePitch=(uint32_t)lw;pic.frame.frameWidth=(uint32_t)lw;pic.frame.frameHeight=(uint32_t)lh;
  pic.frame.pPicture[0]=f->data;pic.frame.pPicture[1]=f->data+(size_t)lw*lh;
  SceAvcdecPicture*pics[1]={&pic};SceAvcdecArrayPicture arr;memset(&arr,0,sizeof arr);arr.numOfElm=1;arr.pPicture=pics;
  uint64_t t0=now_us();
  int r=sceAvcdecDecode(&p->avc,&au,&arr);
  p->dec_us+=now_us()-t0;
  pend_add(p,s->ts);
  if(r<0){
    if(p->dec_errors++<8)sceClibPrintf("VB_PLAYER avc_decode error=0x%x size=%d layout=%dx%d\n",(unsigned)r,s->size,lw,lh);
    if(p->dec_errors>=60&&!p->total){p->vbroken=1;sceClibPrintf("VB_PLAYER video_broken: audio only\n");}
    return 1;
  }
  if(arr.numOfOutput>0){
    int64_t out=(int64_t)(((uint64_t)pic.info.pts.upper<<32)|pic.info.pts.lower),pts;
    if(!pend_take(p,out,&pts))pts=out;
    f->pts=pts;f->pitch=lw;f->h16=lh;
    f->w=pic.frame.horizontalSize?(int)pic.frame.horizontalSize:lw;f->h=pic.frame.verticalSize?(int)pic.frame.verticalSize:lh;
    if(f->w>lw)f->w=lw;if(f->h>lh)f->h=lh;
    f->used=1;p->total++;vb_player_frames++;
    if(pts>p->last_vpts)p->last_vpts=pts;
  }
  return 1;
}

/* ---- audio ---- */
static const int k_rates[13]={96000,88200,64000,48000,44100,32000,24000,22050,16000,12000,11025,8000,7350};
static int parse_audio(SbPlayer p,const SbMediaAudioStreamInfo*i){
  p->ch=i->number_of_channels>0?i->number_of_channels:2;p->hz=(int)i->samples_per_second;
  int obj=2,fi=-1,ch=p->ch;
  if(i->audio_specific_config_size>=2&&i->audio_specific_config){
    const uint8_t*c=(const uint8_t*)i->audio_specific_config;
    obj=c[0]>>3;fi=((c[0]&7)<<1)|(c[1]>>7);ch=(c[1]>>3)&15;
  }
  if(fi<0||fi>12){fi=-1;for(int k=0;k<13;k++)if(k_rates[k]==p->hz)fi=k;}
  if(fi<0||obj<1||obj>4||ch<1||ch>2)return 0;
  p->hz=k_rates[fi];p->ch=ch;p->prof=(uint8_t)(obj-1);p->fidx=(uint8_t)fi;p->ach=(uint8_t)ch;
  return 1;
}
static int create_audio(SbPlayer p){
  memset(&p->aac,0,sizeof p->aac);memset(&p->ainfo,0,sizeof p->ainfo);
  p->ainfo.aac.size=sizeof p->ainfo.aac;p->ainfo.aac.isAdts=1;p->ainfo.aac.ch=(SceUInt32)p->ch;
  p->ainfo.aac.samplingRate=(SceUInt32)p->hz;p->ainfo.aac.isSbr=0;
  p->aac.size=sizeof p->aac;p->aac.wordLength=SCE_AUDIODEC_WORD_LENGTH_16BITS;p->aac.pInfo=&p->ainfo;
  int r=sceAudiodecCreateDecoder(&p->aac,SCE_AUDIODEC_TYPE_AAC);
  if(r<0){sceClibPrintf("VB_PLAYER aac_create r=0x%x\n",(unsigned)r);return 0;}
  p->aac_ready=1;
  p->es=(uint8_t*)memalign(256,8192);p->pcm=(int16_t*)memalign(256,8192*2);p->ring=(int16_t*)malloc(sizeof(int16_t)*2*RING);
  return p->es&&p->pcm&&p->ring;
}
static int decode_audio(SbPlayer p,const vb_sample*s){
  if(RING-p->rc<2048)return 0;
  const uint8_t*in=(const uint8_t*)s->buf;
  int adts=s->size>=7&&in[0]==0xFF&&(in[1]&0xF6)==0xF0;
  int total=adts?s->size:s->size+7;
  if(total>8192)return 1;
  uint8_t*h=p->es;
  if(adts)memcpy(h,in,(size_t)s->size);
  else{
    h[0]=0xFF;h[1]=0xF1;h[2]=(uint8_t)((p->prof<<6)|(p->fidx<<2)|((p->ach>>2)&1));
    h[3]=(uint8_t)(((p->ach&3)<<6)|((total>>11)&3));h[4]=(uint8_t)((total>>3)&0xFF);h[5]=(uint8_t)(((total&7)<<5)|0x1F);h[6]=0xFC;
    memcpy(h+7,in,(size_t)s->size);
  }
  p->aac.pEs=h;p->aac.maxEsSize=(SceUInt32)total;p->aac.pPcm=p->pcm;p->aac.maxPcmSize=8192*2;
  int r=sceAudiodecDecode(&p->aac);
  if(r<0){static int n;if(n++<8)sceClibPrintf("VB_PLAYER aac_decode r=0x%x\n",(unsigned)r);return 1;}
  int frames=(int)(p->aac.outputPcmSize/(2*p->ch));
  if(!p->abase_set){p->abase=s->ts;p->abase_set=1;}
  for(int i=0;i<frames&&p->rc<RING;i++){
    int w=(p->rr+p->rc)%RING;int16_t l=p->pcm[i*p->ch],rr=p->ch>1?p->pcm[i*p->ch+1]:l;
    p->ring[2*w]=l;p->ring[2*w+1]=rr;p->rc++;
  }
  return 1;
}
static int audio_thread(SceSize n,void*argp){
  (void)n;SbPlayer p=*(SbPlayer*)argp;
  static int16_t blocks[MAX_PLAYERS][GRAIN*2]__attribute__((aligned(64)));
  int slot=(int)(p->serial%MAX_PLAYERS);int16_t*block=blocks[slot];
  int last_vol=-1;
  while(!p->stopping){
    lock(p);
    int playing=p->state==kSbPlayerStatePresenting&&p->rate>0.0&&!p->seek_pending;
    int draining=p->aeos&&!p->an,take=0;
    if(playing&&(p->rc>=GRAIN||(draining&&p->rc>0))){
      take=p->rc<GRAIN?p->rc:GRAIN;
      for(int i=0;i<take;i++){int rd=(p->rr+i)%RING;block[2*i]=p->ring[2*rd];block[2*i+1]=p->ring[2*rd+1];}
      p->rr=(p->rr+take)%RING;p->rc-=take;
    }
    int vol=(int)(p->volume*SCE_AUDIO_VOLUME_0DB);uint32_t ep=p->epoch;
    unlock(p);
    if(vol!=last_vol){int v[2]={vol,vol};sceAudioOutSetVolume(p->port,(SceAudioOutChannelFlag)(SCE_AUDIO_VOLUME_FLAG_L_CH|SCE_AUDIO_VOLUME_FLAG_R_CH),v);last_vol=vol;}
    if(!take){sceKernelDelayThread(4000);continue;}
    for(int i=take;i<GRAIN;i++)block[2*i]=block[2*i+1]=0;
    sceAudioOutOutput(p->port,block);vb_player_audio_blocks++;
    lock(p);
    if(!p->seek_pending&&p->epoch==ep){p->played+=(uint64_t)take;p->clk_us=now_us();p->step_us=(int64_t)take*1000000/p->hz;}
    unlock(p);
  }
  sceAudioOutOutput(p->port,NULL);
  __atomic_store_n(&p->arunning,0,__ATOMIC_RELEASE);
  return 0;
}

/* ---- worker ---- */
static void report(SbPlayer p,SbPlayerState s,int ticket){if(p->pstatus)p->pstatus(p,p->ctx,s,ticket);}
static void need(SbPlayer p,SbMediaType t,int ticket){if(p->dstatus)p->dstatus(p,p->ctx,t,kSbPlayerDecoderStateNeedsData,ticket);}
static void give_back(SbPlayer p,const void*b){if(p->dealloc&&b)p->dealloc(p,p->ctx,b);}
static void*worker(void*arg){
  SbPlayer p=(SbPlayer)arg;
  sceKernelChangeThreadPriority(0,96);
  report(p,kSbPlayerStateInitialized,SB_PLAYER_INITIAL_TICKET);
  const void*tofree[VQ+AQ+8];
  uint64_t last_stats=0;int prev_total=0,prev_shown=0,prev_drop=0;
  while(!p->stopping){
    int nf=0,did=0;
    lock(p);
    if(p->seek_pending){
      for(int i=0;i<p->vn;i++)tofree[nf++]=p->vq[(p->vh+i)%VQ].buf;
      for(int i=0;i<p->an;i++)tofree[nf++]=p->aq[(p->ah+i)%AQ].buf;
      p->vn=p->an=0;
      for(int i=0;i<FRAMES;i++)if(i!=p->displayed)p->fr[i].used=0;
      p->npend=0;
      if(p->avc_ready)sceAvcdecDecodeFlush(&p->avc);
      if(p->aac_ready)sceAudiodecClearContext(&p->aac);
      p->rr=p->rc=0;p->played=0;p->abase_set=0;p->clk_us=0;p->last_media=INT64_MIN;p->epoch++;
      p->wall_base=p->seek_to;p->clock_running=0;
      p->veos=p->aeos=0;p->vneed=p->aneed=0;p->eos_reported=0;p->last_vpts=-1;
      p->seek_pending=0;p->state=kSbPlayerStatePrerolling;set_active(p,0);
      int t=p->ticket;unlock(p);
      for(int i=0;i<nf;i++)give_back(p,tofree[i]);
      report(p,kSbPlayerStatePrerolling,t);
      continue;
    }
    if(p->state==kSbPlayerStateInitialized){unlock(p);sceKernelDelayThread(2000);continue;}
    int t=p->ticket;
    int ask_v=p->has_video&&!p->veos&&!p->vneed&&p->vn<VQ/2;
    int ask_a=p->has_audio&&!p->aeos&&!p->aneed&&p->an<AQ/2&&p->rc<p->hz;
    if(ask_v)p->vneed=1;if(ask_a)p->aneed=1;
    if(p->has_video&&p->vn){
      vb_sample*s=&p->vq[p->vh];
      if(decode_video(p,s)){tofree[nf++]=s->buf;p->vh=(p->vh+1)%VQ;p->vn--;did=1;}
    }
    for(int k=0;k<4&&p->has_audio&&p->an;k++){
      vb_sample*s=&p->aq[p->ah];
      if(!decode_audio(p,s))break;
      tofree[nf++]=s->buf;p->ah=(p->ah+1)%AQ;p->an--;did=1;
    }
    int start=0,eos=0;
    if(p->state==kSbPlayerStatePrerolling){
      int vr=!p->has_video||p->veos||p->vbroken;for(int i=0;i<FRAMES;i++)if(p->fr[i].used)vr=1;
      int ar=!p->has_audio||p->rc>=p->hz/4||(p->aeos&&!p->an);
      if(vr&&ar){p->state=kSbPlayerStatePresenting;p->wall_start=now_us();p->clock_running=1;start=1;}
    }
    if(p->state==kSbPlayerStatePresenting){
      int64_t mt=media_time_locked(p);
      /* frames the compositor will not reach in time (or never: no bounds,
         menu open) are dropped, so the decoder keeps running */
      for(int i=0;i<FRAMES;i++){vb_frame*f=&p->fr[i];
        if(f->used&&i!=p->displayed&&f->pts<mt-150000){f->used=0;f->retired_at=0;p->dropped++;}}
      if(!p->eos_reported){
        int vd=!p->has_video||p->vbroken||(p->veos&&!p->vn&&mt>=p->last_vpts);
        int ad=!p->has_audio||(p->aeos&&!p->an&&!p->rc);
        if(vd&&ad){p->state=kSbPlayerStateEndOfStream;p->eos_reported=1;eos=1;}
      }
    }
    set_active(p,p->has_video&&!p->vbroken&&p->state==kSbPlayerStatePresenting&&p->rate>0.0&&p->bw>0&&p->bh>0);
    uint64_t nt=now_us();
    if(p->has_video&&p->state==kSbPlayerStatePresenting&&nt-last_stats>5000000){
      last_stats=nt;
      sceClibPrintf("VB_PLAYER_STATS media_ms=%lld decoded=%d shown=%d dropped=%d dec_ms=%llu vin=%d ring=%d stream=%dx%d bounds=%d,%d %dx%d\n",
        (long long)(media_time_locked(p)/1000),p->total-prev_total,p->shown-prev_shown,p->dropped-prev_drop,(unsigned long long)(p->dec_us/1000),
        p->vn,p->rc,p->stream_w,p->stream_h,p->bx,p->by,p->bw,p->bh);
      prev_total=p->total;prev_shown=p->shown;prev_drop=p->dropped;p->dec_us=0;
    }
    unlock(p);
    for(int i=0;i<nf;i++)give_back(p,tofree[i]);
    if(start)report(p,kSbPlayerStatePresenting,t);
    if(eos)report(p,kSbPlayerStateEndOfStream,t);
    if(ask_v)need(p,kSbMediaTypeVideo,t);
    if(ask_a)need(p,kSbMediaTypeAudio,t);
    if(!did&&!ask_v&&!ask_a&&!start&&!eos)sceKernelDelayThread(3000);
  }
  return NULL;
}

/* ---------------- Starboard entry points ---------------- */
int vb_SbPlayerGetPreferredOutputMode(const SbPlayerCreationParam*param){
  (void)param;return kSbPlayerOutputModePunchOut;
}
static void free_player(SbPlayer p){
  if(p->avc_ready)sceAvcdecDeleteDecoder(&p->avc);p->avc_ready=0;
  if(p->avc_mem>=0)sceKernelFreeMemBlock(p->avc_mem);
  if(p->pool_mapped)sceGxmUnmapMemory(p->pool);
  if(p->pool_mem>=0)sceKernelFreeMemBlock(p->pool_mem);
  if(p->aac_ready)sceAudiodecDeleteDecoder(&p->aac);
  if(p->port>=0)sceAudioOutReleasePort(p->port);
  free(p->es);free(p->pcm);free(p->ring);
  sceKernelDeleteLwMutex(&p->mtx);
  free(p);
}
SbPlayer vb_SbPlayerCreate(SbWindow window,const SbPlayerCreationParam*param,SbPlayerDeallocateSampleFunc dealloc,
                           SbPlayerDecoderStatusFunc dstatus,SbPlayerStatusFunc pstatus,SbPlayerErrorFunc perror,
                           void*ctx,SbDecodeTargetGraphicsContextProvider*provider){
  (void)window;(void)provider;
  if(!param||!dealloc||!dstatus||!pstatus)return kSbPlayerInvalid;
  sceClibPrintf("VB_PLAYER_CREATE video=%d %dx%d audio=%d ch=%d hz=%d mode=%d drm=%p\n",(int)param->video_stream_info.codec,
    param->video_stream_info.frame_width,param->video_stream_info.frame_height,(int)param->audio_stream_info.codec,
    (int)param->audio_stream_info.number_of_channels,(int)param->audio_stream_info.samples_per_second,(int)param->output_mode,(void*)param->drm_system);
  if(param->drm_system!=kSbDrmSystemInvalid||param->output_mode!=kSbPlayerOutputModePunchOut)return kSbPlayerInvalid;
  init_libs();
  int hv=param->video_stream_info.codec==kSbMediaVideoCodecH264,ha=param->audio_stream_info.codec==kSbMediaAudioCodecAac;
  if(param->video_stream_info.codec!=kSbMediaVideoCodecNone&&!hv)return kSbPlayerInvalid;
  if(param->audio_stream_info.codec!=kSbMediaAudioCodecNone&&!ha)return kSbPlayerInvalid;
  if((!hv&&!ha)||(hv&&!g_video_lib)||(ha&&!g_audio_lib))return kSbPlayerInvalid;
  glock();int slot=-1;for(int i=0;i<MAX_PLAYERS;i++)if(!g_players[i]){slot=i;break;}gunlock();
  if(slot<0)return kSbPlayerInvalid;
  SbPlayer p=(SbPlayer)calloc(1,sizeof*p);if(!p)return kSbPlayerInvalid;
  p->dealloc=dealloc;p->dstatus=dstatus;p->pstatus=pstatus;p->perror=perror;p->ctx=ctx;
  p->has_video=hv;p->has_audio=ha;p->state=kSbPlayerStateInitialized;p->rate=1.0;p->volume=1.0;
  p->avc_mem=p->pool_mem=-1;p->port=-1;p->athread=-1;p->displayed=-1;p->last_vpts=-1;p->last_media=INT64_MIN;
  {static volatile uint32_t next=0;p->serial=__atomic_add_fetch(&next,1,__ATOMIC_ACQ_REL);}
  sceKernelCreateLwMutex(&p->mtx,"VbPlayer",0,0,NULL);
  int ok=1;
  if(hv){
    int w=param->video_stream_info.frame_width>0?param->video_stream_info.frame_width:854;
    int h=param->video_stream_info.frame_height>0?param->video_stream_info.frame_height:480;
    p->stream_w=w;p->stream_h=h;ok=create_video_decoder(p,w,h);
  }
  if(ok&&ha){
    ok=parse_audio(p,&param->audio_stream_info)&&create_audio(p);
    if(ok){
      p->port=sceAudioOutOpenPort(SCE_AUDIO_OUT_PORT_TYPE_BGM,GRAIN,p->hz,SCE_AUDIO_OUT_MODE_STEREO);
      sceClibPrintf("VB_PLAYER audio_port hz=%d ch=%d port=0x%x\n",p->hz,p->ch,(unsigned)p->port);
      if(p->port<0){p->port=-1;ok=0;}
    }
  }
  if(ok){
    if(ha){
      p->athread=sceKernelCreateThread("VbPlayerAudio",audio_thread,64,0x4000,0,0,NULL);
      if(p->athread>=0){p->arunning=1;SbPlayer arg=p;sceKernelStartThread(p->athread,sizeof arg,&arg);}else ok=0;
    }
  }
  if(ok){
    glock();g_players[slot]=p;gunlock();
    p->worker_ok=vb_pt_create(&p->worker,NULL,worker,p)==0;
    if(!p->worker_ok){glock();g_players[slot]=NULL;gunlock();ok=0;}
  }
  sceClibPrintf("VB_PLAYER_CREATE id=%u ok=%d\n",(unsigned)p->serial,ok);
  if(!ok){
    p->stopping=1;
    if(p->athread>=0){sceKernelWaitThreadEnd(p->athread,NULL,NULL);sceKernelDeleteThread(p->athread);}
    free_player(p);return kSbPlayerInvalid;
  }
  vb_player_created++;
  return p;
}
void vb_SbPlayerDestroy(SbPlayer p){
  if(!p)return;
  glock();for(int i=0;i<MAX_PLAYERS;i++)if(g_players[i]==p)g_players[i]=NULL;gunlock();
  /* no new compositor draws from here on */
  uint32_t sw=__atomic_load_n(&vb_video_swaps,__ATOMIC_ACQUIRE);
  sceClibPrintf("VB_PLAYER_DESTROY id=%u decoded=%d shown=%d dropped=%d\n",(unsigned)p->serial,p->total,p->shown,p->dropped);
  p->stopping=1;
  if(p->worker_ok)vb_pt_join(p->worker,NULL);
  if(p->athread>=0){sceKernelWaitThreadEnd(p->athread,NULL,NULL);sceKernelDeleteThread(p->athread);}
  lock(p);set_active(p,0);
  for(int i=0;i<p->vn;i++)give_back(p,p->vq[(p->vh+i)%VQ].buf);
  for(int i=0;i<p->an;i++)give_back(p,p->aq[(p->ah+i)%AQ].buf);
  p->vn=p->an=0;unlock(p);
  /* the GPU may still read the last frame: wait for presents, or for the
     time a queued frame takes, before the pool goes */
  for(int i=0;i<100;i++){
    if((uint32_t)(__atomic_load_n(&vb_video_swaps,__ATOMIC_ACQUIRE)-sw)>=3)break;
    if(now_us()-p->last_draw_us>250000)break;
    sceKernelDelayThread(5000);
  }
  free_player(p);
}
void vb_SbPlayerSeek(SbPlayer p,int64_t ts,int ticket){
  if(!p)return;
  lock(p);
  sceClibPrintf("VB_PLAYER_SEEK to=%lld ticket=%d state=%d\n",(long long)ts,ticket,(int)p->state);
  p->seek_to=ts;p->ticket=ticket;p->seek_pending=1;
  if(p->state==kSbPlayerStateInitialized)p->state=kSbPlayerStatePrerolling;
  unlock(p);
}
void vb_SbPlayerWriteSamples(SbPlayer p,SbMediaType type,const SbPlayerSampleInfo*in,int n){
  if(!p||!in||n<=0)return;
  static int logged_v,logged_a;int*lg=type==kSbMediaTypeVideo?&logged_v:&logged_a;
  if(*lg<4||(*lg%200)==0)sceClibPrintf("VB_PLAYER_WRITE type=%d ts=%lld size=%d n=%d\n",(int)type,(long long)in[0].timestamp,in[0].buffer_size,*lg);
  (*lg)++;
  const void*refuse[8];int nr=0;
  lock(p);
  for(int i=0;i<n;i++){
    vb_sample s={in[i].buffer,in[i].buffer_size,in[i].timestamp,0,0};
    if(type==kSbMediaTypeVideo){
      s.w=in[i].video_sample_info.stream_info.frame_width;s.h=in[i].video_sample_info.stream_info.frame_height;
      if(p->vn<VQ){p->vq[(p->vh+p->vn)%VQ]=s;p->vn++;}else if(nr<8)refuse[nr++]=s.buf;
    }else{
      if(p->an<AQ){p->aq[(p->ah+p->an)%AQ]=s;p->an++;}else if(nr<8)refuse[nr++]=s.buf;
    }
  }
  if(type==kSbMediaTypeVideo)p->vneed=0;else p->aneed=0;
  unlock(p);
  for(int i=0;i<nr;i++)give_back(p,refuse[i]); /* only past the queue size (never with NeedsData pacing) */
}
int vb_SbPlayerGetMaximumNumberOfSamplesPerWrite(SbPlayer p,SbMediaType type){(void)p;(void)type;return 1;}
void vb_SbPlayerWriteEndOfStream(SbPlayer p,SbMediaType type){
  if(!p)return;
  sceClibPrintf("VB_PLAYER_EOS_IN type=%d\n",(int)type);
  lock(p);
  if(type==kSbMediaTypeVideo){p->veos=1;p->vneed=0;}else{p->aeos=1;p->aneed=0;}
  unlock(p);
}
void vb_SbPlayerSetBounds(SbPlayer p,int z,int x,int y,int w,int h){
  if(!p)return;
  lock(p);
  if(p->bx!=x||p->by!=y||p->bw!=w||p->bh!=h){static int n;if(n++<40)sceClibPrintf("VB_PLAYER_BOUNDS id=%u z=%d %d,%d %dx%d\n",(unsigned)p->serial,z,x,y,w,h);}
  p->bz=z;p->bx=x;p->by=y;p->bw=w;p->bh=h;
  unlock(p);
}
bool vb_SbPlayerSetPlaybackRate(SbPlayer p,double rate){
  if(!p)return false;
  sceClibPrintf("VB_PLAYER_RATE %d/100\n",(int)(rate*100));
  if(rate!=0.0&&rate!=1.0)return false; /* no time stretching here */
  lock(p);
  if(!p->has_audio&&p->clock_running){p->wall_base=media_time_locked(p);p->wall_start=now_us();}
  p->rate=rate;
  unlock(p);
  return true;
}
void vb_SbPlayerSetVolume(SbPlayer p,double v){
  if(!p)return;
  lock(p);p->volume=v<0?0:v>1?1:v;unlock(p);
}
void vb_SbPlayerGetInfo(SbPlayer p,SbPlayerInfo*o){
  if(!p||!o)return;
  lock(p);
  memset(o,0,sizeof*o);
  o->current_media_timestamp=media_time_locked(p);
  o->duration=SB_PLAYER_NO_DURATION;
  o->frame_width=p->stream_w;o->frame_height=p->stream_h;
  o->is_paused=p->rate==0.0;o->volume=p->volume;
  o->total_video_frames=p->total;o->dropped_video_frames=p->dropped;o->corrupted_video_frames=0;
  o->playback_rate=p->rate;
  unlock(p);
}
/* punch-out: frames go to the screen through SetBounds, never as decode targets */
SbDecodeTarget vb_SbPlayerGetCurrentFrame(SbPlayer p){(void)p;return kSbDecodeTargetInvalid;}
bool vb_SbDecodeTargetGetInfo(SbDecodeTarget t,SbDecodeTargetInfo*o){(void)t;(void)o;return false;}
void vb_SbDecodeTargetRelease(SbDecodeTarget t){(void)t;}
bool vb_SbPlayerGetAudioConfiguration(SbPlayer p,int index,SbMediaAudioConfiguration*o){
  if(!p||index!=0||!o||!p->has_audio)return false;
  memset(o,0,sizeof*o);
  o->connector=kSbMediaAudioConnectorBuiltIn;o->latency=0;o->coding_type=kSbMediaAudioCodingTypePcm;o->number_of_channels=2;
  return true;
}

/* ---------------- compositor side (GPU thread) ---------------- */
typedef struct{const uint8_t*y,*u,*v;int pitch,h16,w,h,bx,by,bw,bh;}vb_video_out;
int vb_video_acquire(vb_video_out*o){
  int r=0;
  glock();
  SbPlayer p=NULL;
  for(int i=0;i<MAX_PLAYERS;i++){SbPlayer q=g_players[i];
    if(q&&q->has_video&&!q->vbroken&&q->bw>0&&q->bh>0&&(!p||q->serial>p->serial))p=q;}
  if(p){
    lock(p);
    int64_t t=media_time_locked(p);int best=-1;
    for(int i=0;i<FRAMES;i++){const vb_frame*f=&p->fr[i];
      if(f->used&&(f->pts<=t||p->state==kSbPlayerStatePrerolling)&&(best<0||f->pts>p->fr[best].pts))best=i;}
    if(best>=0&&best!=p->displayed){
      if(p->displayed>=0){p->fr[p->displayed].used=0;p->fr[p->displayed].retired_at=__atomic_load_n(&vb_video_swaps,__ATOMIC_ACQUIRE)+3;}
      p->displayed=best;p->shown++;
      for(int i=0;i<FRAMES;i++){vb_frame*f=&p->fr[i];
        if(i!=best&&f->used&&f->pts<p->fr[best].pts){f->used=0;f->retired_at=0;p->dropped++;}}
    }
    if(p->displayed>=0){
      const vb_frame*f=&p->fr[p->displayed];
      o->y=f->data;o->u=f->data+(size_t)f->pitch*f->h16;o->v=o->u+(size_t)(f->pitch/2)*(f->h16/2);
      o->pitch=f->pitch;o->h16=f->h16;o->w=f->w;o->h=f->h;
      o->bx=p->bx;o->by=p->by;o->bw=p->bw;o->bh=p->bh;
      p->last_draw_us=now_us();r=1;
    }
    unlock(p);
  }
  gunlock();
  return r;
}
void vb_video_on_swap(void){__atomic_add_fetch(&vb_video_swaps,1,__ATOMIC_ACQ_REL);}
