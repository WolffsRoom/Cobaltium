#ifndef VITABROWSER_STARBOARD_CORE_H
#define VITABROWSER_STARBOARD_CORE_H
/* Stage 30: Starboard 18 core imports of Cobalt 27 (system, log, event,
 * time zone, configuration constants). Signatures follow
 * reference27/headers/{system,log,event,time_zone}.h; AAPCS: bool returns
 * in r0, int64 arguments in even register pairs, int64 returns in r0:r1,
 * enums are 4 bytes. The types of the kSb* data imports were confirmed in
 * libcobalt's own ARM code (CHROMIUM_PROGRESS_2026-11-24_STAGE30.md). */
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#ifdef __cplusplus
extern "C" {
#endif
/* SbEventType values (event.h order) */
#define VB_SB_EVENT_CONCEAL 4
#define VB_SB_EVENT_STOP 8
#define VB_SB_EVENT_SCHEDULED 11
typedef struct{int type;int64_t timestamp;void*data;}vb_SbEvent; /* 24 B, ARM EABI */
_Static_assert(sizeof(vb_SbEvent)==24,"SbEvent layout");
typedef void(*vb_SbEventCallback)(void*context);
typedef void(*vb_SbEventHandler)(const vb_SbEvent*event);
typedef void(*vb_SbPlatformErrorCallback)(int response,void*user_data);

/* --- configuration constants (bound by address: GLOB_DAT/ABS32) --- */
extern const int32_t vb_kSbFileMaxName;
extern const int32_t vb_kSbFileMaxPath;
extern const char vb_kSbFileSepChar;
extern const char*const vb_kSbFileSepString;
extern const uint32_t vb_kSbMaxSystemPathCacheDirectorySize;
extern const uint32_t vb_kSbMaxThreads;

/* --- setup used by the loader (not Cobalt imports) --- */
int vb_sb_init(void);   /* main thread: AppUtil, memory baselines, log file */
void vb_sb_register_module(const uint8_t*base,uint32_t size,const void*exidx,int exidx_count,
                           const void*dynsym,unsigned nsyms,const char*strtab,uint32_t strsz);
void vb_sb_unregister_module(void);
void vb_sb_module_get(const void**exidx,int*nexidx,const uint8_t**dynsym,const char**strtab);
void vb_sb_set_event_handler(vb_SbEventHandler h); /* lifecycle events */
/* Stage 32: report paths in the Linux-style namespace ("/ux0/...") used by
 * the POSIX filesystem layer. Off by default (stage 30 behaviour). */
void vb_sb_set_posix_paths(int on);
/* Runs the main Starboard loop on the calling thread for at most max_us
 * microseconds. Returns the number of callbacks/events dispatched; sets
 * *stopped when SbSystemRequestStop was called (and *exit_code). */
int vb_sb_loop_run(int64_t max_us,int*stopped,int*exit_code);
void vb_sb_loop_reset_stop(void);
uint32_t vb_sb_log_bytes(void);
int vb_sb_splash_hidden(void);

/* --- Starboard imports --- */
void vb_SbLog(int priority,const char*message);
void vb_SbLogRaw(const char*message);
bool vb_SbSystemGetPath(int path_id,char*out_path,int path_length);
bool vb_SbSystemGetProperty(int property_id,char*out_value,int value_length);
bool vb_SbSystemHasCapability(int capability_id);
const char*vb_SbSystemGetLocaleId(void);
uint64_t vb_SbSystemGetRandomUInt64(void);
int vb_SbSystemGetLastError(void);
int vb_SbSystemGetErrorString(int error,char*out_string,int string_length);
int vb_SbSystemGetStack(void**out_stack,int stack_size);
bool vb_SbSystemSymbolize(const void*address,char*out_buffer,int buffer_size);
int64_t vb_SbSystemGetTotalCPUMemory(void);
int64_t vb_SbSystemGetUsedCPUMemory(void);
int64_t vb_SbSystemGetUsedGPUMemory(void);
bool vb_SbSystemNetworkIsDisconnected(void);
bool vb_SbSystemIsDebuggerAttached(void);
void vb_SbSystemBreakIntoDebugger(void);
bool vb_SbSystemRaisePlatformError(int type,vb_SbPlatformErrorCallback cb,void*user_data);
void vb_SbSystemRequestConceal(void);
void vb_SbSystemRequestStop(int error_level);
void vb_SbSystemHideSplashScreen(void);
const void*vb_SbSystemGetExtension(const char*name);
bool vb_SbSystemSignWithCertificationSecretKey(const uint8_t*message,size_t message_size,
                                               uint8_t*digest,size_t digest_size);
const char*vb_SbTimeZoneGetName(void);
uint32_t vb_SbEventSchedule(vb_SbEventCallback callback,void*context,int64_t delay);
void vb_SbEventCancel(uint32_t event_id);
/* Unwinder hook (libgcc weak reference), exported for the tests. */
void*__gnu_Unwind_Find_exidx(uint32_t pc,int*nrec);
#ifdef __cplusplus
}
#endif
#endif
