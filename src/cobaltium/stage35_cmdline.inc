/* stage 35: dumps base::CommandLine::ForCurrentProcess() after the Start
 * event. g_current_process_commandline_ is the pointer read by the getter at
 * img+0x1f534ec (ldr [pc]; literal -> img+0x3f169e4). Layout (libc++ ARM32):
 * argv_ = std::vector<std::string> {begin,end,cap}; std::string is 12 bytes,
 * long form when byte 11 has the top bit set (ptr at +0, size at +4). */
static void stage35_dump_cmdline(void){
  const uint32_t*slot=(const uint32_t*)(img+0x3f169e4);
  const uint8_t*cl=(const uint8_t*)(uintptr_t)*slot;
  logmsg("CMDLINE ptr=%p",cl);
  if(!cl)return;
  const uint8_t*b=(const uint8_t*)(uintptr_t)((const uint32_t*)cl)[0];
  const uint8_t*e=(const uint8_t*)(uintptr_t)((const uint32_t*)cl)[1];
  unsigned n=(unsigned)(e-b)/12;
  logmsg("CMDLINE argc=%u begin_args=%u",n,((const uint32_t*)cl)[3]);
  for(unsigned i=0;i<n&&i<64;i++){
    const uint8_t*s=b+i*12;const char*p;unsigned len;
    if(s[11]&0x80){p=(const char*)(uintptr_t)((const uint32_t*)s)[0];len=((const uint32_t*)s)[1];}
    else{p=(const char*)s;len=s[11];}
    logmsg("CMDLINE argv[%u]=%.*s",i,(int)(len>200?200:len),p);
  }
}

/* stage 35: start URL. Cobalt's GetInitialURL(const CommandLine&) at
 * img+0x1de0b1c returns the "url" switch when present and otherwise builds
 * std::string("https://www.youtube.com/tv") (ldr r1,[pc] at img+0x1de0b42,
 * add r1,pc at img+0x1de0b46, PC-relative literal at img+0x1de0b54). The
 * final command line carries our --url= switch but the shell still gets
 * youtube.com/tv as its positional startup URL, so the default literal is
 * pointed at VB_START_URL. Halfwords and the old literal are checked first. */
#ifndef VB_START_URL
#define VB_START_URL "https://www.youtube.com/tv"
#endif
/* stage 35 browser UI: a runtime buffer, so the active tab saved by the UI
 * (stage35_ui.inc, vb_ui_load_tabs) can replace the build's start URL */
static char vb_start_url[256]=VB_START_URL;
#define VB_START_URL_SIZE (strlen(vb_start_url)+1)
volatile unsigned vb_start_url_patched=0;
static void stage35_start_url_patch(uint8_t*base){
  const uint16_t*ld=(const uint16_t*)(base+0x1de0b42);
  uint32_t*lit=(uint32_t*)(base+0x1de0b54);
  uint32_t pcv=(uint32_t)(uintptr_t)(base+0x1de0b46+4);
  uint32_t old=(uint32_t)(uintptr_t)(base+0x3ad1b0)-pcv;
  if(ld[0]==0x4904&&ld[2]==0x4479&&*lit==old&&memcmp(base+0x3ad1b0,"https://www.youtube.com/tv",27)==0){
    *lit=(uint32_t)(uintptr_t)vb_start_url-pcv;vb_start_url_patched=1;
  }
  /* The shell's own startup URL (img+0x2d3ec90: no switch and no positional
   * argument -> std::string("https://www.youtube.com/tv", 26)): literal at
   * img+0x2d3eea0 (ldr r1 at +0x2d3ecbc, add r1,pc at +0x2d3ecc2) and the
   * length in "movs r2,#26" at img+0x2d3ecc0. Both are checked, then pointed
   * at VB_START_URL (up to 255 characters). The .rodata string is left as it
   * is, so Cobalt's own youtube.com/tv comparisons keep their meaning. */
  {
    uint16_t*mv=(uint16_t*)(base+0x2d3ecc0);
    const uint16_t*ld2=(const uint16_t*)(base+0x2d3ecbc);
    uint32_t*lit2=(uint32_t*)(base+0x2d3eea0);
    uint32_t pc2=(uint32_t)(uintptr_t)(base+0x2d3ecc2+4);
    uint32_t old2=(uint32_t)(uintptr_t)(base+0x3ad1b0)-pc2;
    /* .rodata copy (read elsewhere, e.g. the positional startup argument):
     * only when the URL fits the 26 bytes of the original string */
    if(VB_START_URL_SIZE<=27&&memcmp(base+0x3ad1b0,"https://www.youtube.com/tv",27)==0){
      memset(base+0x3ad1b0,0,27);memcpy(base+0x3ad1b0,vb_start_url,VB_START_URL_SIZE);vb_start_url_patched|=4;
    }
    if(ld2[0]==0x4978&&mv[0]==0x221a&&mv[1]==0x4479&&*lit2==old2&&VB_START_URL_SIZE-1<=255){
      *lit2=(uint32_t)(uintptr_t)vb_start_url-pc2;mv[0]=(uint16_t)(0x2200|(VB_START_URL_SIZE-1));
      vb_start_url_patched|=2;
    }
  }
  /* Two more readers of the .rodata string, so URLs longer than 26 bytes work
   * without the .rodata copy: img+0x1de8d48 (ldr r1, lit img+0x1de8ec4; movs
   * r2,#26 at +0x1de8d4c; add r1,pc at +0x1de8d4e: std::string(url,26) compared
   * with the startup URL) and InitCobalt's deep-link check img+0x7407ec (ldr r1,
   * lit img+0x740950; add r1,pc at +0x7407f4; std::string::find(const char*)).
   * The storage-partition reader (img+0x2d3a5dc) keeps youtube.com/tv so the
   * profile directory does not change. */
  {
    uint16_t*mv=(uint16_t*)(base+0x1de8d4c);
    const uint16_t*ld3=(const uint16_t*)(base+0x1de8d48);
    uint32_t*lit3=(uint32_t*)(base+0x1de8ec4);
    uint32_t pc3=(uint32_t)(uintptr_t)(base+0x1de8d4e + 4);
    if(ld3[0]==0x495e&&mv[0]==0x221a&&mv[1]==0x4479&&*lit3==(uint32_t)(uintptr_t)(base+0x3ad1b0)-pc3&&VB_START_URL_SIZE-1<=255){
      *lit3=(uint32_t)(uintptr_t)vb_start_url-pc3;mv[0]=(uint16_t)(0x2200|(VB_START_URL_SIZE-1));vb_start_url_patched|=8;
    }
    const uint16_t*ld4=(const uint16_t*)(base+0x7407ec);
    uint32_t*lit4=(uint32_t*)(base+0x740950);
    uint32_t pc4=(uint32_t)(uintptr_t)(base+0x7407f4+4);
    if(ld4[0]==0x4958&&*(const uint16_t*)(base+0x7407f4)==0x4479&&*lit4==(uint32_t)(uintptr_t)(base+0x3ad1b0)-pc4){
      *lit4=(uint32_t)(uintptr_t)vb_start_url-pc4;vb_start_url_patched|=16;
    }
  }
  logmsg("START_URL_PATCH site=img+0x1de0b54 patched=%u url=%s",vb_start_url_patched,vb_start_url);
}
