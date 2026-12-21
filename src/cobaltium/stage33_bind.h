/* Stage 33 import table (stage 32 + VM arena): name -> tested adapter (through errno thunks).
 * Included once, by probe.c. Every entry has a real implementation;
 * names not listed here stay untouched in the Cobalt image. */
#ifndef VITABROWSER_STAGE33_BIND_H
#define VITABROWSER_STAGE33_BIND_H
#include <string.h>
#include <stdint.h>
typedef struct{const char*name;uintptr_t native;}BindEntry;
typedef struct{uint32_t jump,glob;unsigned count;}BindSlot;
ssize_t vb_t34_readv(int,const void*,int);
ssize_t vb_t34_writev(int,const void*,int);
int vb_t34_poll(void*,unsigned long,int);
int vb_t34_epoll_ctl(int,int,int,const void*);
int vb_t34_epoll_wait(int,void*,int,int);
int vb_t34_getifaddrs(void*);
void vb_t34_freeifaddrs(void*);
/* stage 35: window and GPU (sb_graphics35.c) */
#include <stdbool.h>
typedef struct{int width,height;float video_pixel_ratio;}s35_size;
typedef struct{s35_size size;bool windowed;const char*name;}s35_opts;
void vb_SbWindowSetDefaultOptions(s35_opts*);void*vb_SbWindowCreate(const s35_opts*);
bool vb_SbWindowDestroy(void*);bool vb_SbWindowGetSize(void*,s35_size*);
float vb_SbWindowGetDiagonalSizeInInches(void*);void*vb_SbWindowGetPlatformHandle(void*);
const void*vb_SbGetEglInterface(void);const void*vb_SbGetGlesInterface(void);
void*vb_SbStorageOpenRecord(const char*);bool vb_SbStorageCloseRecord(void*);
int64_t vb_SbStorageGetRecordSize(void*);int64_t vb_SbStorageReadRecord(void*,char*,int64_t);
bool vb_SbStorageDeleteRecord(const char*);
/* stage 35: SbPlayer, punch-out (sb_player35.c); Starboard types as void* here */
void*vb_SbPlayerCreate(void*,const void*,void*,void*,void*,void*,void*,void*);void vb_SbPlayerDestroy(void*);
bool vb_SbPlayerGetAudioConfiguration(void*,int,void*);void*vb_SbPlayerGetCurrentFrame(void*);void vb_SbPlayerGetInfo(void*,void*);
int vb_SbPlayerGetMaximumNumberOfSamplesPerWrite(void*,int);int vb_SbPlayerGetPreferredOutputMode(const void*);
void vb_SbPlayerSeek(void*,int64_t,int);void vb_SbPlayerSetBounds(void*,int,int,int,int,int);bool vb_SbPlayerSetPlaybackRate(void*,double);
void vb_SbPlayerSetVolume(void*,double);void vb_SbPlayerWriteEndOfStream(void*,int);void vb_SbPlayerWriteSamples(void*,int,const void*,int);
bool vb_SbDecodeTargetGetInfo(void*,void*);void vb_SbDecodeTargetRelease(void*);
int vb_SbMediaCanPlayMimeAndKeySystem(const char*,const char*);bool vb_SbMediaCanChangeType(const char*,const char*);
int vb_SbMediaGetBufferAllocationUnit(void);int vb_SbMediaGetAudioBufferBudget(void);int64_t vb_SbMediaGetBufferGarbageCollectionDurationThreshold(void);
int vb_SbMediaGetInitialBufferCapacity(void);bool vb_SbMediaIsBufferPoolAllocateOnDemand(void);int vb_SbMediaGetVideoBufferBudget(int,int,int,int);
int vb_SbMediaGetAudioOutputCount(void);bool vb_SbMediaGetAudioConfiguration(int,void*);
bool vb_SbSpeechSynthesisIsSupported(void);void vb_SbSpeechSynthesisCancel(void);
int vb35_getaddrinfo(const char*,const char*,const void*,void**);
void*vb_SbAudioSinkCreate(int,int,int,int,void**,int,void*,void*,void*);void vb_SbAudioSinkDestroy(void*);
int vb_SbMicrophoneGetAvailable(void*,int);void*vb_SbMicrophoneCreate(void*,int,int);bool vb_SbMicrophoneOpen(void*);int vb_SbMicrophoneRead(void*,void*,int);void vb_SbMicrophoneDestroy(void*);
int vb_SbAudioSinkGetMinBufferSizeInFrames(int,int,int);int vb_SbAudioSinkGetNearestSupportedSampleFrequency(int);bool vb_SbAudioSinkIsAudioSampleTypeSupported(int);
static const BindEntry bind_table[]={
  /* stage 35: audio sink on SceAudioOut (sb_audio35.c, adapted from YouTube On Vita) */
  {"SbAudioSinkCreate",(uintptr_t)&vb_SbAudioSinkCreate},
  {"SbAudioSinkDestroy",(uintptr_t)&vb_SbAudioSinkDestroy},
  {"SbAudioSinkGetMinBufferSizeInFrames",(uintptr_t)&vb_SbAudioSinkGetMinBufferSizeInFrames},
  {"SbAudioSinkGetNearestSupportedSampleFrequency",(uintptr_t)&vb_SbAudioSinkGetNearestSupportedSampleFrequency},
  {"SbAudioSinkIsAudioSampleTypeSupported",(uintptr_t)&vb_SbAudioSinkIsAudioSampleTypeSupported},
  /* stage 35: built-in microphone on sceAudioIn (sb_mic35.c, adapted from YouTube On Vita) */
  {"SbMicrophoneGetAvailable",(uintptr_t)&vb_SbMicrophoneGetAvailable},
  {"SbMicrophoneCreate",(uintptr_t)&vb_SbMicrophoneCreate},
  {"SbMicrophoneOpen",(uintptr_t)&vb_SbMicrophoneOpen},
  {"SbMicrophoneRead",(uintptr_t)&vb_SbMicrophoneRead},
  {"SbMicrophoneDestroy",(uintptr_t)&vb_SbMicrophoneDestroy},
  /* stage 35: media capability queries (sb_media35.c): no media pipeline yet */
  {"SbMediaCanPlayMimeAndKeySystem",(uintptr_t)&vb_SbMediaCanPlayMimeAndKeySystem},
  {"SbMediaCanChangeType",(uintptr_t)&vb_SbMediaCanChangeType},
  /* stage 35: media buffer configuration and audio output description */
  {"SbMediaGetBufferAllocationUnit",(uintptr_t)&vb_SbMediaGetBufferAllocationUnit},
  {"SbMediaGetAudioBufferBudget",(uintptr_t)&vb_SbMediaGetAudioBufferBudget},
  {"SbMediaGetBufferGarbageCollectionDurationThreshold",(uintptr_t)&vb_SbMediaGetBufferGarbageCollectionDurationThreshold},
  {"SbMediaGetInitialBufferCapacity",(uintptr_t)&vb_SbMediaGetInitialBufferCapacity},
  {"SbMediaIsBufferPoolAllocateOnDemand",(uintptr_t)&vb_SbMediaIsBufferPoolAllocateOnDemand},
  {"SbMediaGetVideoBufferBudget",(uintptr_t)&vb_SbMediaGetVideoBufferBudget},
  {"SbMediaGetAudioOutputCount",(uintptr_t)&vb_SbMediaGetAudioOutputCount},
  {"SbSpeechSynthesisIsSupported",(uintptr_t)&vb_SbSpeechSynthesisIsSupported},
  {"SbSpeechSynthesisCancel",(uintptr_t)&vb_SbSpeechSynthesisCancel},
  {"SbMediaGetAudioConfiguration",(uintptr_t)&vb_SbMediaGetAudioConfiguration},
  /* stage 35: SbPlayer punch-out (sb_player35.c) */
  {"SbPlayerCreate",(uintptr_t)&vb_SbPlayerCreate},
  {"SbPlayerDestroy",(uintptr_t)&vb_SbPlayerDestroy},
  {"SbPlayerGetAudioConfiguration",(uintptr_t)&vb_SbPlayerGetAudioConfiguration},
  {"SbPlayerGetCurrentFrame",(uintptr_t)&vb_SbPlayerGetCurrentFrame},
  {"SbPlayerGetInfo",(uintptr_t)&vb_SbPlayerGetInfo},
  {"SbPlayerGetMaximumNumberOfSamplesPerWrite",(uintptr_t)&vb_SbPlayerGetMaximumNumberOfSamplesPerWrite},
  {"SbPlayerGetPreferredOutputMode",(uintptr_t)&vb_SbPlayerGetPreferredOutputMode},
  {"SbPlayerSeek",(uintptr_t)&vb_SbPlayerSeek},
  {"SbPlayerSetBounds",(uintptr_t)&vb_SbPlayerSetBounds},
  {"SbPlayerSetPlaybackRate",(uintptr_t)&vb_SbPlayerSetPlaybackRate},
  {"SbPlayerSetVolume",(uintptr_t)&vb_SbPlayerSetVolume},
  {"SbPlayerWriteEndOfStream",(uintptr_t)&vb_SbPlayerWriteEndOfStream},
  {"SbPlayerWriteSamples",(uintptr_t)&vb_SbPlayerWriteSamples},
  {"SbDecodeTargetGetInfo",(uintptr_t)&vb_SbDecodeTargetGetInfo},
  {"SbDecodeTargetRelease",(uintptr_t)&vb_SbDecodeTargetRelease},
  /* stage 35: storage records (sb_storage35.c) */
  {"SbStorageOpenRecord",(uintptr_t)&vb_SbStorageOpenRecord},
  {"SbStorageCloseRecord",(uintptr_t)&vb_SbStorageCloseRecord},
  {"SbStorageGetRecordSize",(uintptr_t)&vb_SbStorageGetRecordSize},
  {"SbStorageReadRecord",(uintptr_t)&vb_SbStorageReadRecord},
  {"SbStorageDeleteRecord",(uintptr_t)&vb_SbStorageDeleteRecord},
  /* stage 35: window and GPU interfaces */
  {"SbWindowCreate",(uintptr_t)&vb_SbWindowCreate},
  {"SbWindowDestroy",(uintptr_t)&vb_SbWindowDestroy},
  {"SbWindowGetDiagonalSizeInInches",(uintptr_t)&vb_SbWindowGetDiagonalSizeInInches},
  {"SbWindowGetPlatformHandle",(uintptr_t)&vb_SbWindowGetPlatformHandle},
  {"SbWindowGetSize",(uintptr_t)&vb_SbWindowGetSize},
  {"SbWindowSetDefaultOptions",(uintptr_t)&vb_SbWindowSetDefaultOptions},
  {"SbGetEglInterface",(uintptr_t)&vb_SbGetEglInterface},
  {"SbGetGlesInterface",(uintptr_t)&vb_SbGetGlesInterface},
  /* stage 34: scatter/gather and poll */
  {"readv",(uintptr_t)&vb_t34_readv},
  {"writev",(uintptr_t)&vb_t34_writev},
  {"poll",(uintptr_t)&vb_t34_poll},
  {"getifaddrs",(uintptr_t)&vb_t34_getifaddrs},
  {"freeifaddrs",(uintptr_t)&vb_t34_freeifaddrs},
  /* stage 6..25 (now through errno thunks) */
  {"clock_gettime",(uintptr_t)&vb_t_clock_gettime},
  {"gettid",(uintptr_t)&vb_t_gettid},
  {"mmap",(uintptr_t)&vb_t_mmap},
  {"mprotect",(uintptr_t)&vb_t_mprotect},
  {"munmap",(uintptr_t)&vb_t_munmap},
  {"eventfd",(uintptr_t)&vb_t_eventfd},
  {"epoll_create1",(uintptr_t)&vb_t_epoll_create1},
  {"epoll_ctl",(uintptr_t)&vb_t_epoll_ctl},
  {"epoll_wait",(uintptr_t)&vb_t_epoll_wait},
  {"read",(uintptr_t)&vb_t32_read},
  {"write",(uintptr_t)&vb_t32_write},
  {"close",(uintptr_t)&vb_t32_close},
  {"socket",(uintptr_t)&vb_t_socket},
  {"bind",(uintptr_t)&vb_t_bind},
  {"sendto",(uintptr_t)&vb_t_sendto},
  {"getsockname",(uintptr_t)&vb_t_getsockname},
  {"listen",(uintptr_t)&vb_t_listen},
  {"connect",(uintptr_t)&vb_t_connect},
  {"accept",(uintptr_t)&vb_t_accept},
  {"recv",(uintptr_t)&vb_t_recv},
  {"getpeername",(uintptr_t)&vb_t_getpeername},
  {"fcntl",(uintptr_t)&vb_t32_fcntl},
  {"setsockopt",(uintptr_t)&vb_t_setsockopt},
  {"getsockopt",(uintptr_t)&vb_t_getsockopt},
  {"shutdown",(uintptr_t)&vb_t_shutdown},
  {"send",(uintptr_t)&vb_t_send},
  /* stage 26 */
  {"__errno_location",(uintptr_t)&vb_musl_errno_location},
  {"__clock_gettime64",(uintptr_t)&vb_t_clock_gettime}, /* musl time64: same 16-byte timespec */
  {"getaddrinfo",(uintptr_t)&vb35_getaddrinfo},
  {"freeaddrinfo",(uintptr_t)&vb_musl_freeaddrinfo},
  {"gai_strerror",(uintptr_t)&vb_musl_gai_strerror},
  {"socketpair",(uintptr_t)&vb_t_socketpair},
  /* stage 27: heap */
  {"malloc",(uintptr_t)&vb_m_malloc},
  {"calloc",(uintptr_t)&vb_m_calloc},
  {"realloc",(uintptr_t)&vb_m_realloc},
  {"free",(uintptr_t)&vb_m_free},
  {"aligned_alloc",(uintptr_t)&vb_m_aligned_alloc},
  {"posix_memalign",(uintptr_t)&vb_m_posix_memalign},
  {"malloc_usable_size",(uintptr_t)&vb_m_malloc_usable_size},
  /* stage 27: threads (return Linux error numbers) */
  {"pthread_attr_destroy",(uintptr_t)&vb_pt_attr_destroy},
  {"pthread_attr_getstack",(uintptr_t)&vb_pt_attr_getstack},
  {"pthread_attr_getstacksize",(uintptr_t)&vb_pt_attr_getstacksize},
  {"pthread_attr_init",(uintptr_t)&vb_pt_attr_init},
  {"pthread_attr_setdetachstate",(uintptr_t)&vb_pt_attr_setdetachstate},
  {"pthread_attr_setstacksize",(uintptr_t)&vb_pt_attr_setstacksize},
  {"pthread_cond_broadcast",(uintptr_t)&vb_pt_cond_broadcast},
  {"pthread_cond_destroy",(uintptr_t)&vb_pt_cond_destroy},
  {"pthread_cond_init",(uintptr_t)&vb_pt_cond_init},
  {"pthread_cond_signal",(uintptr_t)&vb_pt_cond_signal},
  {"pthread_cond_timedwait",(uintptr_t)&vb_pt_cond_timedwait},
  {"pthread_cond_wait",(uintptr_t)&vb_pt_cond_wait},
  {"pthread_condattr_destroy",(uintptr_t)&vb_pt_condattr_destroy},
  {"pthread_condattr_init",(uintptr_t)&vb_pt_condattr_init},
  {"pthread_condattr_setclock",(uintptr_t)&vb_pt_condattr_setclock},
  {"pthread_create",(uintptr_t)&vb_pt_create},
  {"pthread_detach",(uintptr_t)&vb_pt_detach},
  {"pthread_getattr_np",(uintptr_t)&vb_pt_getattr_np},
  {"pthread_getname_np",(uintptr_t)&vb_pt_getname_np},
  {"pthread_getschedparam",(uintptr_t)&vb_pt_getschedparam},
  {"pthread_getspecific",(uintptr_t)&vb_pt_getspecific},
  {"pthread_join",(uintptr_t)&vb_pt_join},
  {"pthread_key_create",(uintptr_t)&vb_pt_key_create},
  {"pthread_key_delete",(uintptr_t)&vb_pt_key_delete},
  {"pthread_mutex_destroy",(uintptr_t)&vb_pt_mutex_destroy},
  {"pthread_mutex_init",(uintptr_t)&vb_pt_mutex_init},
  {"pthread_mutex_lock",(uintptr_t)&vb_pt_mutex_lock},
  {"pthread_mutex_trylock",(uintptr_t)&vb_pt_mutex_trylock},
  {"pthread_mutex_unlock",(uintptr_t)&vb_pt_mutex_unlock},
  {"pthread_mutexattr_destroy",(uintptr_t)&vb_pt_mutexattr_destroy},
  {"pthread_mutexattr_init",(uintptr_t)&vb_pt_mutexattr_init},
  {"pthread_mutexattr_settype",(uintptr_t)&vb_pt_mutexattr_settype},
  {"pthread_once",(uintptr_t)&vb_pt_once},
  {"pthread_rwlock_destroy",(uintptr_t)&vb_pt_rwlock_destroy},
  {"pthread_rwlock_init",(uintptr_t)&vb_pt_rwlock_init},
  {"pthread_rwlock_rdlock",(uintptr_t)&vb_pt_rwlock_rdlock},
  {"pthread_rwlock_unlock",(uintptr_t)&vb_pt_rwlock_unlock},
  {"pthread_rwlock_wrlock",(uintptr_t)&vb_pt_rwlock_wrlock},
  {"pthread_self",(uintptr_t)&vb_pt_self},
  {"pthread_setname_np",(uintptr_t)&vb_pt_setname_np},
  {"pthread_setspecific",(uintptr_t)&vb_pt_setspecific},
  /* stage 27: semaphores and scheduler (errno thunks) */
  {"sem_destroy",(uintptr_t)&vb_t_sem_destroy},
  {"sem_init",(uintptr_t)&vb_t_sem_init},
  {"sem_post",(uintptr_t)&vb_t_sem_post},
  {"sem_timedwait",(uintptr_t)&vb_t_sem_timedwait},
  {"sem_wait",(uintptr_t)&vb_t_sem_wait},
  {"sched_yield",(uintptr_t)&vb_t_sched_yield},
  /* stage 28: process/system information and VM advice */
  {"getauxval",(uintptr_t)&vb_p_getauxval},
  {"sysconf",(uintptr_t)&vb_p_sysconf},
  {"getpid",(uintptr_t)&vb_p_getpid},
  {"getuid",(uintptr_t)&vb_p_getuid},
  {"geteuid",(uintptr_t)&vb_p_geteuid},
  {"getrlimit",(uintptr_t)&vb_p_getrlimit},
  {"uname",(uintptr_t)&vb_p_uname},
  {"getrandom",(uintptr_t)&vb_p_getrandom},
  {"clock_nanosleep",(uintptr_t)&vb_p_clock_nanosleep},
  {"sched_getaffinity",(uintptr_t)&vb_p_sched_getaffinity},
  {"madvise",(uintptr_t)&vb_t33_madvise},
  {"mincore",(uintptr_t)&vb_p_mincore},
  {"msync",(uintptr_t)&vb_p_msync},
  /* Weak undefined TLS wrapper of V8's trap handler: absent from this
     platform, so it resolves to address 0 exactly as ld.so would do. */
  {"_ZTHN2v88internal12trap_handler21g_thread_in_wasm_codeE",(uintptr_t)0},
  /* stage 29: signals (in-process model) and scheduling */
  {"sigaction",(uintptr_t)&vb_s_sigaction},
  {"signal",(uintptr_t)&vb_s_signal},
  {"pthread_sigmask",(uintptr_t)&vb_s_pthread_sigmask},
  {"pthread_kill",(uintptr_t)&vb_s_pthread_kill},
  {"pause",(uintptr_t)&vb_s_pause},
  {"prctl",(uintptr_t)&vb_q_prctl},
  {"setpriority",(uintptr_t)&vb_q_setpriority},
  {"sched_setscheduler",(uintptr_t)&vb_q_sched_setscheduler},
  /* stage 30: Starboard 18 core */
  {"SbEventCancel",(uintptr_t)&vb_SbEventCancel},
  {"SbEventSchedule",(uintptr_t)&vb_SbEventSchedule},
  {"SbLog",(uintptr_t)&vb_SbLog},
  {"SbLogRaw",(uintptr_t)&vb_SbLogRaw},
  {"SbSystemBreakIntoDebugger",(uintptr_t)&vb_SbSystemBreakIntoDebugger},
  {"SbSystemGetErrorString",(uintptr_t)&vb_SbSystemGetErrorString},
  {"SbSystemGetExtension",(uintptr_t)&vb_SbSystemGetExtension},
  {"SbSystemGetLastError",(uintptr_t)&vb_SbSystemGetLastError},
  {"SbSystemGetLocaleId",(uintptr_t)&vb_SbSystemGetLocaleId},
  {"SbSystemGetPath",(uintptr_t)&vb_SbSystemGetPath},
  {"SbSystemGetProperty",(uintptr_t)&vb_SbSystemGetProperty},
  {"SbSystemGetRandomUInt64",(uintptr_t)&vb_SbSystemGetRandomUInt64},
  {"SbSystemGetStack",(uintptr_t)&vb_SbSystemGetStack},
  {"SbSystemGetTotalCPUMemory",(uintptr_t)&vb_SbSystemGetTotalCPUMemory},
  {"SbSystemGetUsedCPUMemory",(uintptr_t)&vb_SbSystemGetUsedCPUMemory},
  {"SbSystemGetUsedGPUMemory",(uintptr_t)&vb_SbSystemGetUsedGPUMemory},
  {"SbSystemHasCapability",(uintptr_t)&vb_SbSystemHasCapability},
  {"SbSystemHideSplashScreen",(uintptr_t)&vb_SbSystemHideSplashScreen},
  {"SbSystemIsDebuggerAttached",(uintptr_t)&vb_SbSystemIsDebuggerAttached},
  {"SbSystemNetworkIsDisconnected",(uintptr_t)&vb_SbSystemNetworkIsDisconnected},
  {"SbSystemRaisePlatformError",(uintptr_t)&vb_SbSystemRaisePlatformError},
  {"SbSystemRequestConceal",(uintptr_t)&vb_SbSystemRequestConceal},
  {"SbSystemRequestStop",(uintptr_t)&vb_SbSystemRequestStop},
  {"SbSystemSignWithCertificationSecretKey",(uintptr_t)&vb_SbSystemSignWithCertificationSecretKey},
  {"SbSystemSymbolize",(uintptr_t)&vb_SbSystemSymbolize},
  {"SbTimeZoneGetName",(uintptr_t)&vb_SbTimeZoneGetName},
  /* stage 30: configuration constants, bound by address (data, no JUMP slot) */
  {"kSbFileMaxName",(uintptr_t)&vb_kSbFileMaxName},
  {"kSbFileMaxPath",(uintptr_t)&vb_kSbFileMaxPath},
  {"kSbFileSepChar",(uintptr_t)&vb_kSbFileSepChar},
  {"kSbFileSepString",(uintptr_t)&vb_kSbFileSepString},
  {"kSbMaxSystemPathCacheDirectorySize",(uintptr_t)&vb_kSbMaxSystemPathCacheDirectorySize},
  {"kSbMaxThreads",(uintptr_t)&vb_kSbMaxThreads},
  /* stage 32: POSIX filesystem (read/write/close/fcntl above now dispatch the fs range) */
  {"access",(uintptr_t)&vb_t_access},
  {"chmod",(uintptr_t)&vb_t_chmod},
  {"closedir",(uintptr_t)&vb_t_closedir},
  {"dup",(uintptr_t)&vb_t_dup},
  {"fchmod",(uintptr_t)&vb_t_fchmod},
  {"fchown",(uintptr_t)&vb_t_fchown},
  {"fdatasync",(uintptr_t)&vb_t_fdatasync},
  {"fdopendir",(uintptr_t)&vb_t_fdopendir},
  {"fstat",(uintptr_t)&vb_t_fstat},
  {"fstatat",(uintptr_t)&vb_t_fstatat},
  {"fsync",(uintptr_t)&vb_t_fsync},
  {"ftruncate",(uintptr_t)&vb_t_ftruncate},
  {"getcwd",(uintptr_t)&vb_t_getcwd},
  {"isatty",(uintptr_t)&vb_t_isatty},
  {"lseek",(uintptr_t)&vb_t_lseek},
  {"mkdir",(uintptr_t)&vb_t_mkdir},
  {"mkdtemp",(uintptr_t)&vb_t_mkdtemp},
  {"mkstemp",(uintptr_t)&vb_t_mkstemp},
  {"openat",(uintptr_t)&vb_t_openat},
  {"opendir",(uintptr_t)&vb_t_opendir},
  {"pathconf",(uintptr_t)&vb_t_pathconf},
  {"pipe",(uintptr_t)&vb_t_pipe},
  {"pipe2",(uintptr_t)&vb_t_pipe2},
  {"pread",(uintptr_t)&vb_t_pread},
  {"pwrite",(uintptr_t)&vb_t_pwrite},
  {"readdir",(uintptr_t)&vb_t_readdir},
  {"readdir_r",(uintptr_t)&vb_t_readdir_r},
  {"readlink",(uintptr_t)&vb_t_readlink},
  {"realpath",(uintptr_t)&vb_t_realpath},
  {"rename",(uintptr_t)&vb_t_rename},
  {"statvfs",(uintptr_t)&vb_t_statvfs},
  {"symlink",(uintptr_t)&vb_t_symlink},
  {"unlinkat",(uintptr_t)&vb_t_unlinkat},
  {"utimensat",(uintptr_t)&vb_t_utimensat},
};
#define BIND_COUNT (sizeof(bind_table)/sizeof(bind_table[0]))
static BindSlot bind_slots[sizeof(bind_table)/sizeof(bind_table[0])];
static int bind_index(const char*name){
  for(unsigned i=0;i<BIND_COUNT;i++)if(strcmp(bind_table[i].name,name)==0)return (int)i;
  return -1;
}
#define SLOT(n) (bind_slots[bind_index(n)].jump)
#endif
