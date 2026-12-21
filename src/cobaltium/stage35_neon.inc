/* Stage 35: which 64-bit saturating NEON forms does this CPU core execute?
 * Each form runs in its own thread (a core that cannot decode it stops that
 * thread); the result is checked against the exact saturated value. */
typedef void(*vb_neon_fn)(const int64_t*,const int64_t*,int64_t*);
extern void vb_neon_vqsub_s64_q(const int64_t*,const int64_t*,int64_t*),vb_neon_vqadd_s64_q(const int64_t*,const int64_t*,int64_t*),
 vb_neon_vqsub_u64_q(const int64_t*,const int64_t*,int64_t*),vb_neon_vqadd_u64_q(const int64_t*,const int64_t*,int64_t*),
 vb_neon_vqsub_s64_d(const int64_t*,const int64_t*,int64_t*),vb_neon_vqadd_s64_d(const int64_t*,const int64_t*,int64_t*),
 vb_neon_vqsub_u64_d(const int64_t*,const int64_t*,int64_t*),vb_neon_vqadd_u64_d(const int64_t*,const int64_t*,int64_t*);
static struct{const char*name;vb_neon_fn fn;int q,sub,uns;}vb_neon_forms[8]={
 {"vqsub.s64 q",vb_neon_vqsub_s64_q,1,1,0},{"vqadd.s64 q",vb_neon_vqadd_s64_q,1,0,0},
 {"vqsub.u64 q",vb_neon_vqsub_u64_q,1,1,1},{"vqadd.u64 q",vb_neon_vqadd_u64_q,1,0,1},
 {"vqsub.s64 d",vb_neon_vqsub_s64_d,0,1,0},{"vqadd.s64 d",vb_neon_vqadd_s64_d,0,0,0},
 {"vqsub.u64 d",vb_neon_vqsub_u64_d,0,1,1},{"vqadd.u64 d",vb_neon_vqadd_u64_d,0,0,1}};
static volatile int vb_neon_cur,vb_neon_done[8];
static int64_t vb_neon_out[8][2] __attribute__((aligned(16)));
static const int64_t vb_neon_a[2] __attribute__((aligned(16)))={INT64_MIN+5,(int64_t)0x7000000000000000ll};
static const int64_t vb_neon_b[2] __attribute__((aligned(16)))={10,(int64_t)0x2000000000000000ll};
static int stage35_neon_thread(SceSize n,void*p){(void)n;(void)p;int i=vb_neon_cur;
  vb_neon_forms[i].fn(vb_neon_a,vb_neon_b,vb_neon_out[i]);vb_neon_done[i]=1;return sceKernelExitDeleteThread(0);}
static int64_t vb_sat(int64_t a,int64_t b,int sub,int uns){
  if(uns){uint64_t x=(uint64_t)a,y=(uint64_t)b;
    if(sub)return (int64_t)(x<y?0:x-y);
    return (int64_t)(x+y<x?UINT64_MAX:x+y);}
  int64_t r;
  if(sub)return __builtin_sub_overflow(a,b,&r)?(a<0?INT64_MIN:INT64_MAX):r;
  return __builtin_add_overflow(a,b,&r)?(a<0?INT64_MIN:INT64_MAX):r;
}
static unsigned stage35_neon_selftest(void){
  unsigned ok_mask=0;
  for(int i=0;i<8;i++){
    vb_neon_cur=i;vb_neon_done[i]=0;
    SceUID t=sceKernelCreateThread("vb_neon64",stage35_neon_thread,64,0x4000,0,0,NULL);
    if(t<0){logmsg("NEON64 %s create_failed 0x%08x",vb_neon_forms[i].name,(unsigned)t);continue;}
    sceKernelStartThread(t,0,NULL);
    for(int w=0;w<50&&!vb_neon_done[i];w++)sceKernelDelayThread(10000);
    if(!vb_neon_done[i]){logmsg("NEON64 %s executed=0 (thread stopped: form not supported by this CPU core)",vb_neon_forms[i].name);continue;}
    int lanes=vb_neon_forms[i].q?2:1,good=1;
    for(int l=0;l<lanes;l++)if(vb_neon_out[i][l]!=vb_sat(vb_neon_a[l],vb_neon_b[l],vb_neon_forms[i].sub,vb_neon_forms[i].uns))good=0;
    logmsg("NEON64 %s executed=1 exact=%d out=%016llx,%016llx",vb_neon_forms[i].name,good,
      (unsigned long long)vb_neon_out[i][0],(unsigned long long)vb_neon_out[i][1]);
    if(good)ok_mask|=1u<<i;
  }
  logmsg("NEON64_SUMMARY ok_mask=0x%02x",ok_mask);
  return ok_mask;
}
/* Stage 35: Skia's NEON premultiply (SkSwizzler_opts RGBA_to_rgbA: vld4.8,
 * vmull.u8, vrshr.u16 #8, vraddhn.u16, vst4.8) against the scalar formula.
 * Transparent PNG pixels showed their raw colour in Vita3K. */
#include <arm_neon.h>
static uint8_t vb_div255(unsigned x){return (uint8_t)((x+127u)/255u);}
static unsigned stage35_premul_selftest(uint32_t*first_bad_in,uint32_t*first_bad_out,uint32_t*want){
  static uint8_t src[32] __attribute__((aligned(16))),dst[32] __attribute__((aligned(16)));
  static const uint8_t px[8][4]={{255,0,255,0},{0,255,0,0},{200,100,50,128},{10,20,30,255},{255,255,255,1},{90,180,40,77},{255,0,0,254},{1,2,3,4}};
  for(int i=0;i<8;i++)for(int c=0;c<4;c++)src[i*4+c]=px[i][c];
  uint8x8x4_t rgba=vld4_u8(src);
  uint8x8_t a=rgba.val[3];
  for(int c=0;c<3;c++){
    uint16x8_t prod=vmull_u8(rgba.val[c],a);
    rgba.val[c]=vraddhn_u16(prod,vrshrq_n_u16(prod,8));
  }
  vst4_u8(dst,rgba);
  unsigned bad=0;
  for(int i=0;i<8;i++)for(int c=0;c<4;c++){
    uint8_t w=c==3?px[i][3]:vb_div255(px[i][c]*px[i][3]);
    if(dst[i*4+c]!=w){if(!bad){*first_bad_in=*(uint32_t*)&src[i*4];*first_bad_out=*(uint32_t*)&dst[i*4];
      *want=(uint32_t)(c==0?vb_div255(px[i][0]*px[i][3]):0)|((uint32_t)vb_div255(px[i][1]*px[i][3])<<8)|((uint32_t)vb_div255(px[i][2]*px[i][3])<<16)|((uint32_t)px[i][3]<<24);}bad++;}
  }
  return bad;
}
/* which of the premultiply's NEON steps is wrong (bit0 vmull.u8, bit1 vrshr.u16 #8,
 * bit2 vraddhn.u16, bit3 vld4/vst4 round trip) */
static unsigned stage35_premul_steps(void){
  static uint8_t a8[8] __attribute__((aligned(16)))={200,10,255,1,90,0,128,77},b8[8] __attribute__((aligned(16)))={128,255,255,4,77,9,2,200};
  static uint16_t o16[8] __attribute__((aligned(16)));static uint8_t o8[32] __attribute__((aligned(16)));
  unsigned bad=0;
  vst1q_u16(o16,vmull_u8(vld1_u8(a8),vld1_u8(b8)));
  for(int i=0;i<8;i++)if(o16[i]!=(uint16_t)(a8[i]*b8[i]))bad|=1;
  uint16x8_t p=vld1q_u16(o16);
  uint16_t r16[8] __attribute__((aligned(16)));vst1q_u16(r16,vrshrq_n_u16(p,8));
  for(int i=0;i<8;i++)if(r16[i]!=(uint16_t)((o16[i]+128u)>>8))bad|=2;
  uint8_t n8[8] __attribute__((aligned(16)));vst1_u8(n8,vraddhn_u16(p,vld1q_u16(r16)));
  for(int i=0;i<8;i++)if(n8[i]!=(uint8_t)((o16[i]+r16[i]+128u)>>8))bad|=4;
  uint8_t s[32] __attribute__((aligned(16)));for(int i=0;i<32;i++)s[i]=(uint8_t)(i*7+1);
  vst4_u8(o8,vld4_u8(s));for(int i=0;i<32;i++)if(o8[i]!=s[i])bad|=8;
  return bad;
}
/* the replacement used by sb_vraddhn_patch35.S: vadd.i16 + vmov.i16 #0x80 +
 * vadd.i16 + vshrn.i16 #8 must match the exact vraddhn result */
static unsigned stage35_vraddhn_replacement_ok(void){
  static uint16_t a[8] __attribute__((aligned(16)))={0x1234,0xffff,0x8000,0x00ff,0x7f80,0x0080,0xfe01,0x4321};
  static uint16_t b[8] __attribute__((aligned(16)))={0x0012,0x0001,0x8000,0x0001,0x0080,0x0000,0x01fe,0x8765};
  uint8_t o[8] __attribute__((aligned(8)));
  uint16x8_t s=vaddq_u16(vld1q_u16(a),vld1q_u16(b));
  s=vaddq_u16(s,vdupq_n_u16(0x80));
  vst1_u8(o,vshrn_n_u16(s,8));
  for(int i=0;i<8;i++)if(o[i]!=(uint8_t)((uint16_t)(a[i]+b[i]+0x80u)>>8))return 0;
  return 1;
}
