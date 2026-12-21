/* Stage 35: emulator-only patch for 64-bit saturating NEON (see
 * gen_neon64_patch35.py). Runs after the internal relocations and before the
 * text segment becomes RX. Applied only when the NEON64 self-test shows that
 * this CPU core gets one of the forms wrong (Vita3K R25 skips all of them);
 * on a core that executes them exactly (physical Vita) nothing is changed. */
typedef struct{uint32_t site;uint16_t hw1,hw2;uint32_t island;void(*handler)(void);}vb_neon64_site;
extern const vb_neon64_site vb_neon64_sites[];
extern const unsigned vb_neon64_count,vb_neon64_skipped,vb_neon64_tail_used;
extern const uint32_t vb_neon64_tail_page;
extern uint32_t vb_neon64_ret[];
volatile unsigned vb_neon64_patched=0;
static int stage35_neon64_patch(uint8_t*base,uint32_t text_start,uint32_t text_end,uint32_t image_end,uint32_t cap){
  {uint32_t bi=0,bo=0,bw=0;unsigned pb=stage35_premul_selftest(&bi,&bo,&bw);
   logmsg("NEON_PREMUL_SELFTEST bad=%u first_in=%08x got=%08x want=%08x",pb,(unsigned)bi,(unsigned)bo,(unsigned)bw);
   logmsg("NEON_PREMUL_STEPS bad_mask=0x%x (1 vmull.u8, 2 vrshr.u16, 4 vraddhn.u16, 8 vld4/vst4)",stage35_premul_steps());}
  unsigned ok=stage35_neon_selftest();
  if(ok==0xffu){logmsg("NEON64_PATCH not_needed (all 8 forms exact on this CPU core)");return 1;}
  unsigned bad=0;
  for(unsigned i=0;i<vb_neon64_count;i++){
    const vb_neon64_site*s=&vb_neon64_sites[i];
    int tail=s->island>=vb_neon64_tail_page;
    if(s->site<text_start||s->site+4>text_end||(s->island&3)||
       (!tail&&(s->island<text_start||s->island+8>text_end))||
       (tail&&(vb_neon64_tail_page<image_end||s->island+8>vb_neon64_tail_page+4096u||vb_neon64_tail_page+4096u>cap))){bad++;continue;}
    uint16_t*p=(uint16_t*)(base+s->site);
    uint8_t*isl=base+s->island;
    int pad=1;for(int k=0;k<8;k++)if(isl[k]!=(tail?0x00:0xd4))pad=0;
    if(p[0]!=s->hw1||p[1]!=s->hw2||!pad){bad++;continue;}
    /* island: ldr.w pc,[pc,#0] ; .word handler (Thumb bit set) */
    uint16_t ldr[2]={0xf8df,0xf000};
    memcpy(isl,ldr,4);
    uint32_t h=(uint32_t)(uintptr_t)s->handler|1u;
    memcpy(isl+4,&h,4);
    vb_neon64_ret[i]=(uint32_t)(uintptr_t)(base+s->site+4)|1u;
    /* site: b.w island (T4) */
    int32_t off=(int32_t)(s->island-(s->site+4));
    uint32_t S=(off>>24)&1,I1=(off>>23)&1,I2=(off>>22)&1,imm10=(off>>12)&0x3ff,imm11=(off>>1)&0x7ff;
    uint32_t J1=(~(I1^S))&1,J2=(~(I2^S))&1;
    p[0]=(uint16_t)(0xf000|(S<<10)|imm10);
    p[1]=(uint16_t)(0x9000|(J1<<13)|(J2<<11)|imm11);
    vb_neon64_patched++;
  }
  if(vb_neon64_tail_used){
    /* the islands past the image end: one page, read+exec only (W^X) */
    int rc=kuKernelMemProtect(base+vb_neon64_tail_page,4096,KU_KERNEL_PROT_READ|KU_KERNEL_PROT_EXEC);
    kuKernelFlushCaches(base+vb_neon64_tail_page,4096);
    logmsg("NEON64_TAIL_PAGE img+0x%08x islands=%u rx_rc=0x%08x",vb_neon64_tail_page,vb_neon64_tail_used,(unsigned)rc);
    if(rc<0)bad++;
  }
  logmsg("NEON64_PATCH selftest_ok_mask=0x%02x sites=%u patched=%u rejected=%u skipped_at_build=%u",
         ok,vb_neon64_count,(unsigned)vb_neon64_patched,bad,vb_neon64_skipped);
  return bad==0;
}
/* Stage 35: emulator-only patch for VRADDHN.I16 (gen_vraddhn_patch35.py):
 * applied only when stage35_premul_steps() shows the wrong vraddhn result and
 * the vadd/vshrn replacement is exact on this core. Same site/island checks
 * as the NEON64 patch above (the text segment is still writable here). */
extern const vb_neon64_site vb_vrhn_sites[];
extern const unsigned vb_vrhn_count;
extern uint32_t vb_vrhn_ret[];
volatile unsigned vb_vrhn_patched=0;
static int stage35_vraddhn_patch(uint8_t*base,uint32_t text_start,uint32_t text_end){
  unsigned steps=stage35_premul_steps(),repl=stage35_vraddhn_replacement_ok();
  if(!(steps&4)||!repl){logmsg("VRADDHN_PATCH not_applied steps_bad=0x%x replacement_ok=%u",steps,repl);return 1;}
  unsigned bad=0;
  for(unsigned i=0;i<vb_vrhn_count;i++){
    const vb_neon64_site*s=&vb_vrhn_sites[i];
    if(s->site<text_start||s->site+4>text_end||(s->island&3)||s->island<text_start||s->island+8>text_end){bad++;continue;}
    uint16_t*p=(uint16_t*)(base+s->site);
    uint8_t*isl=base+s->island;
    int pad=1;for(int k=0;k<8;k++)if(isl[k]!=0xd4)pad=0;
    if(p[0]!=s->hw1||p[1]!=s->hw2||!pad){bad++;continue;}
    uint16_t ldr[2]={0xf8df,0xf000};
    memcpy(isl,ldr,4);
    uint32_t h=(uint32_t)(uintptr_t)s->handler|1u;
    memcpy(isl+4,&h,4);
    vb_vrhn_ret[i]=(uint32_t)(uintptr_t)(base+s->site+4)|1u;
    int32_t off=(int32_t)(s->island-(s->site+4));
    uint32_t S=(off>>24)&1,I1=(off>>23)&1,I2=(off>>22)&1,imm10=(off>>12)&0x3ff,imm11=(off>>1)&0x7ff;
    uint32_t J1=(~(I1^S))&1,J2=(~(I2^S))&1;
    p[0]=(uint16_t)(0xf000|(S<<10)|imm10);
    p[1]=(uint16_t)(0x9000|(J1<<13)|(J2<<11)|imm11);
    vb_vrhn_patched++;
  }
  logmsg("VRADDHN_PATCH steps_bad=0x%x sites=%u patched=%u rejected=%u",steps,vb_vrhn_count,(unsigned)vb_vrhn_patched,bad);
  return bad==0;
}
