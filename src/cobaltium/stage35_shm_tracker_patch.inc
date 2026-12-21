/* Stage 35: base::SharedMemoryTracker::DecrementMemoryUsage (img+0x1f62ac8)
 * looks the mapping's address up in std::map<void*,UsageInfo> under its lock
 * and CHECKs that it is there (bkpt at img+0x1f62b6c on the three not-found
 * branches). Our mmap gives every MAP_SHARED view of one /dev/shm region the
 * same pages AND the same address (no second virtual view: Vita3K does not
 * implement kubridge mirrors, see STAGE35_MIRROR), so the second view's
 * IncrementMemoryUsage is a no-op insert and its Decrement finds nothing.
 * The tracker only feeds memory-infra dumps; the not-found branch is sent to
 * the function's own epilogue (unlock + return) instead of IMMEDIATE_CRASH.
 * Applied while shm views share addresses; the halfwords are checked first. */
volatile unsigned vb_shm_tracker_patched=0;
static void stage35_shm_tracker_patch(uint8_t*base){
  uint16_t*p=(uint16_t*)(base+0x1f62b6c);
  const uint16_t*ep=(const uint16_t*)(base+0x1f62b5c);
  if(p[0]==0xbe00&&p[1]==0xde00&&ep[0]==0x4640&&ep[1]==0xe8bd){
    p[0]=0xe7f6; /* b.n img+0x1f62b5c: mov r0,r8; pop; b.w unlock */
    vb_shm_tracker_patched=1;
  }
  logmsg("SHM_TRACKER_PATCH site=img+0x1f62b6c patched=%u mirror_ok=%d",vb_shm_tracker_patched,vb_mirror_ok);
}

/* Stage 35 (25/11): GLES2DecoderPassthroughImpl::Initialize (img+0x2887508)
 * calls gl::InitializeGLDebugLogging (img+0x285d998) unconditionally at
 * img+0x28875ae, because the passthrough decoder assumes ANGLE, where
 * GL_KHR_debug always exists. vitaGL has no GL_KHR_debug, so DriverGL never
 * binds glDebugMessageControl and the call jumps to address 0: the GPU
 * thread dies when the renderer creates its media context (MSE stalls, the
 * page freezes). The validating decoder only calls it when
 * feature_flags().khr_debug is set; here the call is removed (NOP.W), which
 * is what that check gives on a driver without the extension: no driver
 * debug messages. The halfwords are checked first. */
volatile unsigned vb_gldebug_patched=0;
static void stage35_gldebug_patch(uint8_t*base){
  uint16_t*p=(uint16_t*)(base+0x28875ae);
  if(p[0]==0xf7d6&&p[1]==0xf9f3){p[0]=0xf3af;p[1]=0x8000;vb_gldebug_patched=1;}
  logmsg("GLDEBUG_PATCH site=img+0x28875ae patched=%u",vb_gldebug_patched);
}

/* Stage 35 (20/12): RenderFrameHostImpl::CreateNewWindow (img+0x1be76f0) reads
 * WebPreferences::supports_multiple_windows at img+0x1be7978 and, when it is
 * false, answers kReuse (2): Blink then loads the URL in the window that asked,
 * as Android WebView does. Content shell leaves it true, so a target=_blank
 * link or window.open() made a second Shell, whose SbWindowCreate returns NULL
 * (one screen, one window) and PlatformWindowStarboard CHECKs: bkpt at
 * img+0x74548c, the crash of 20/12 on a real Vita while searching. The
 * conditional branch to the kReuse answer becomes unconditional. */
#ifndef VB_POPUP_REUSE
#define VB_POPUP_REUSE 1
#endif
volatile unsigned vb_popup_patched=0;
static void stage35_popup_patch(uint8_t*base){
  uint16_t*p=(uint16_t*)(base+0x1be7978);
  /* ldrb.w r6,[sp,#0x27c]; bl; cmp r6,#0; beq img+0x1be7a3e */
  if(VB_POPUP_REUSE&&p[0]==0xf89d&&p[1]==0x627c&&p[4]==0x2e00&&p[5]==0xd05c){p[5]=0xe05c;vb_popup_patched=1;}
  logmsg("POPUP_PATCH site=img+0x1be7982 patched=%u",vb_popup_patched);
}
/* A <select> list, date or colour picker is a popup widget: in
 * WebContentsImpl::ShowCreatedWidget, RenderWidgetHostViewAura::InitAsPopup
 * makes a views desktop widget, i.e. a second SbWindow, and the same CHECK
 * fires (dump 1797807109 of 20/12, DuckDuckGo Lite, before the page script
 * that opens our own list was there). The function already has a path that
 * drops a popup outside the screen (ShutdownAndDestroyWidget(true), the
 * renderer is told the popup closed): "bne" before it becomes "b" to it, so
 * every popup widget takes that path. Dropdowns keep working through the
 * page script and the native list (stage35_dialogs.inc). */
#ifndef VB_POPUPW_DROP
#define VB_POPUPW_DROP 1
#endif
volatile unsigned vb_popupw_patched=0;
static void stage35_popupw_patch(uint8_t*base){
  uint16_t*p=(uint16_t*)(base+0x1cc573a);
  /* ldrb.w r0,[sp,#0x18]; cmp r0,#1; bne img+0x1cc5756 */
  if(VB_POPUPW_DROP&&p[0]==0xf89d&&p[1]==0x0018&&p[2]==0x2801&&p[3]==0xd109&&p[9]==0x4640&&p[10]==0x2101){p[3]=0xe004;vb_popupw_patched=1;}
  logmsg("POPUPW_PATCH site=img+0x1cc5740 patched=%u",vb_popupw_patched);
}
