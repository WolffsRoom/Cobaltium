/* Stage 35: Starboard media capability queries for Cobalt 27.
 *
 * 25/11: the media pipeline is sb_player35.c (SbPlayer punch-out, H.264 +
 * AAC-LC) and sb_audio35.c; DRM stays a named trap. The queries below give
 * the answer that matches what the player decodes (canPlayType,
 * isTypeSupported):
 *  - SbMediaCanPlayMimeAndKeySystem: vb_player_can_play (sb_player35.c);
 *  - SbMediaCanChangeType: false (a new player is made for a new type).
 * Every query is counted and its MIME string kept for the log. */
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
volatile uint32_t vb_media_queries=0;
char vb_media_last_mime[96];
char vb_media_last_keysys[64];
volatile int vb_media_last_answer=0;
#include <psp2/kernel/clib.h>
static void keep(char*dst,size_t cap,const char*s){
  if(!s){strcpy(dst,"(null)");return;}
  size_t i=0;for(;i+1<cap&&s[i];i++)dst[i]=(s[i]>=0x20&&s[i]<0x7f)?s[i]:'?';
  dst[i]=0;
}
int vb_player_can_play(const char*,const char*);
int vb_SbMediaCanPlayMimeAndKeySystem(const char*mime,const char*key_system){
  vb_media_queries++;
  keep(vb_media_last_mime,sizeof(vb_media_last_mime),mime);
  keep(vb_media_last_keysys,sizeof(vb_media_last_keysys),key_system);
  int r=vb_player_can_play(mime,key_system); /* sb_player35.c: H.264 + AAC-LC in MP4, no key systems */
  vb_media_last_answer=r;
  {static int n;if(n<40&&strncmp(vb_media_last_mime,"text/",5)){n++;sceClibPrintf("VB_MEDIA_CANPLAY '%s' ks='%s' -> %d\n",vb_media_last_mime,vb_media_last_keysys,r);}}
  return r;
}
bool vb_SbMediaCanChangeType(const char*current_mime,const char*new_mime){
  (void)current_mime;(void)new_mime;
  vb_media_queries++;
  return false;
}

/* Media buffer configuration (media.h, Starboard 18). No media pipeline
 * exists yet, so these only size the media stack's bookkeeping; the values
 * are the Starboard reference defaults, reduced for the Vita's 512 MiB:
 *  - allocation unit 0 and initial capacity 0: no pool, every media buffer
 *    is a plain malloc (nothing reserved at start-up);
 *  - pool on demand: true (no pool memory is kept);
 *  - garbage collection threshold 170 s (the value media.h recommends);
 *  - audio budget 2 MiB, video budget 8 MiB (reference: 5 MiB and 30 MiB
 *    up to 1080p; the Vita screen is 960x544). */
volatile uint32_t vb_media_buffer_queries=0;
int vb_SbMediaGetBufferAllocationUnit(void){vb_media_buffer_queries++;return 0;}
int vb_SbMediaGetAudioBufferBudget(void){vb_media_buffer_queries++;return 2*1024*1024;}
int64_t vb_SbMediaGetBufferGarbageCollectionDurationThreshold(void){vb_media_buffer_queries++;return (int64_t)170*1000000;}
int vb_SbMediaGetInitialBufferCapacity(void){vb_media_buffer_queries++;return 0;}
bool vb_SbMediaIsBufferPoolAllocateOnDemand(void){vb_media_buffer_queries++;return true;}
int vb_SbMediaGetVideoBufferBudget(int codec,int w,int h,int bpp){
  (void)codec;(void)w;(void)h;(void)bpp;vb_media_buffer_queries++;return 8*1024*1024;
}
/* Audio outputs: one built-in stereo PCM output (the Vita speaker/headset
 * jack through SceAudio). struct SbMediaAudioConfiguration, ARM EABI:
 * connector@0 (enum, 4 B), latency@8 (int64, 8-aligned), coding_type@16,
 * number_of_channels@20, sizeof 24. */
typedef struct{int connector;int64_t latency;int coding_type;int number_of_channels;}vb_sb_audio_config;
_Static_assert(sizeof(vb_sb_audio_config)==24,"SbMediaAudioConfiguration is 24 bytes on ARM");
int vb_SbMediaGetAudioOutputCount(void){vb_media_buffer_queries++;return 1;}
bool vb_SbMediaGetAudioConfiguration(int index,void*vout){
  vb_sb_audio_config*out=vout;
  vb_media_buffer_queries++;
  if(index!=0||!out)return false;
  out->connector=3;        /* kSbMediaAudioConnectorBuiltIn */
  out->latency=0;          /* unknown */
  out->coding_type=10;     /* kSbMediaAudioCodingTypePcm */
  out->number_of_channels=2;
  return true;
}

/* Starboard 18 speech_synthesis.h. The Vita has no system text-to-speech
 * engine reachable from user code, so synthesis is reported unsupported
 * (the API contract: Speak/Cancel are only used when IsSupported is true).
 * Cancel with nothing queued is a no-op by definition; Speak stays a named
 * trap so an unexpected call is visible. */
volatile uint32_t vb_speech_queries=0;
bool vb_SbSpeechSynthesisIsSupported(void){vb_speech_queries++;return false;}
void vb_SbSpeechSynthesisCancel(void){vb_speech_queries++;}
