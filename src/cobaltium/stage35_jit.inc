/* Stage 35: V8 JIT support. V8's ARM FlushICache (img+0x134a1f0) is an
 * inline Linux syscall: r7 = __ARM_NR_cacheflush (0xf0002), svc #0. On the
 * Vita, svc #0 is the kernel call gate with the number in r12, so the whole
 * function is replaced (entry -> island -> vb_v8_flush_icache) by a
 * kubridge cache flush of [start, start+size). Arguments: r0 = start,
 * r1 = size (the original adds them into the end address). */
volatile uint32_t vb_v8_flushes=0;
void vb_v8_flush_icache(void*start,size_t size){
  vb_v8_flushes++;
  if(size)kuKernelFlushCaches(start,size);
}
static int stage35_v8_flush_patch(uint8_t*base){
  const uint32_t site=0x134a1f0u,island=0x1f692b4u; /* unused 0xd4 padding (8 B) */
  static const uint16_t want[]={0xb580,0x466f,0x4401,0x2200,0xb480,0x4f02,0xdf00,0xbc80,0xbd80};
  uint16_t*p=(uint16_t*)(base+site);uint8_t*isl=base+island;
  int pad=1;for(int k=0;k<8;k++)if(isl[k]!=0xd4)pad=0;
  int same=1;for(unsigned k=0;k<sizeof(want)/2;k++)if(p[k]!=want[k])same=0;
  uint32_t nr;memcpy(&nr,base+0x134a204u,4);
  if(!same||nr!=0xf0002u||!pad){logmsg("V8_FLUSH_PATCH rejected same=%d nr=0x%x pad=%d",same,(unsigned)nr,pad);return 0;}
  uint16_t ldr[2]={0xf8df,0xf000};memcpy(isl,ldr,4);
  uint32_t h=(uint32_t)(uintptr_t)vb_v8_flush_icache|1u;memcpy(isl+4,&h,4);
  int32_t off=(int32_t)(island-(site+4));
  uint32_t S=(off>>24)&1,I1=(off>>23)&1,I2=(off>>22)&1,imm10=(off>>12)&0x3ff,imm11=(off>>1)&0x7ff;
  uint32_t J1=(~(I1^S))&1,J2=(~(I2^S))&1;
  p[0]=(uint16_t)(0xf000|(S<<10)|imm10);p[1]=(uint16_t)(0x9000|(J1<<13)|(J2<<11)|imm11);
  logmsg("V8_FLUSH_PATCH site=img+0x%08x island=img+0x%08x",site,island);
  return 1;
}
