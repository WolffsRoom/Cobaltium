/* Stage 35 start animation (included by stage35_ui.inc, drawn by ui_compose).
 * While the first page loads, four Chromium-blue dots bounce (1.2 s loop,
 * 0.15 s between dots). When it has loaded they gather, morph and turn 360
 * degrees into the Chromium logo (three blue ring sectors + blue centre, 2 s,
 * played once). The logo then stays still for a moment and fades into the page.
 * Shapes are 192-point polygons (same construction as the HTML version),
 * filled on the CPU with 4x vertical / exact horizontal coverage into a
 * 448x352 canvas, uploaded as a texture and drawn centred.
 * Background: dark grey or white, from the theme setting. */
#define SPL_N 192
#define SPL_W 448
#define SPL_H 352
#define SPL_K 1.6f /* SVG units -> screen pixels */
#define SPL_TAU 6.28318531f
static float spl_tg[4][SPL_N][2],spl_src[4][SPL_N][2],spl_ctr[4][2],spl_pos[4],spl_org[4][2];
static uint32_t spl_px[SPL_W*SPL_H];
/* Left-to-right dot order: dark -> vivid -> medium -> light blue */
static const int spl_order[4]={0,3,2,1};
/* Chromium logo palette: top (#1967D2), right (#AECBFA), left (#669DF6), centre (#4285F4) */
static const uint32_t spl_col[4]={RGB(0x19,0x67,0xD2),RGB(0xAE,0xCB,0xFA),RGB(0x66,0x9D,0xF6),RGB(0x42,0x85,0xF4)};
static volatile int vb_spl_on=1,vb_spl_req=0;
static int64_t vb_spl_t0=0,vb_spl_fin=0;
static int spl_ready=0,spl_static_done=0;

static float spl_clamp(float x){return x<0?0:x>1?1:x;}
static float spl_mix(float a,float b,float t){return a+(b-a)*t;}
static float spl_ease(float x){x=spl_clamp(x);return x*x*x*(10+x*(-15+6*x));}
static float spl_cos(float a){return __builtin_cosf(a);}
static float spl_sin(float a){return __builtin_sinf(a);}
static void spl_polar(float r,float deg,float*o){float a=deg*SPL_TAU/360.f;o[0]=r*spl_cos(a);o[1]=r*spl_sin(a);}
/* the outline of one ring sector, 192 points before resampling */
static int spl_sector(float a,float(*o)[2]){
  const float R=52,r=27,off=__builtin_acosf(r/R)*360.f/SPL_TAU;int n=0;
  for(int i=0;i<64;i++)spl_polar(R,spl_mix(a,a+120,i/64.f),o[n++]);
  float p[2],q[2];spl_polar(R,a+120,p);spl_polar(r,a+120-off,q);
  for(int i=0;i<32;i++){o[n][0]=spl_mix(p[0],q[0],i/32.f);o[n][1]=spl_mix(p[1],q[1],i/32.f);n++;}
  for(int i=0;i<64;i++)spl_polar(r,spl_mix(a+120-off,a-off,i/64.f),o[n++]);
  spl_polar(r,a-off,p);spl_polar(R,a,q);
  for(int i=0;i<32;i++){o[n][0]=spl_mix(p[0],q[0],i/32.f);o[n][1]=spl_mix(p[1],q[1],i/32.f);n++;}
  return n;
}
/* evenly spaced along the outline */
static void spl_resample(float(*in)[2],int n,float(*out)[2]){
  static float len[SPL_N*2+1];len[0]=0;
  for(int i=0;i<n;i++){float*p=in[i],*q=in[(i+1)%n];float dx=q[0]-p[0],dy=q[1]-p[1];len[i+1]=len[i]+__builtin_sqrtf(dx*dx+dy*dy);}
  int j=0;
  for(int i=0;i<SPL_N;i++){
    float d=len[n]*i/SPL_N;
    while(j<n-1&&len[j+1]<d)j++;
    float*p=in[j],*q=in[(j+1)%n];float seg=len[j+1]-len[j];float t=(d-len[j])/(seg?seg:1);
    out[i][0]=spl_mix(p[0],q[0],t);out[i][1]=spl_mix(p[1],q[1],t);
  }
}
static void spl_circle(float r,float a,float(*o)[2]){
  for(int i=0;i<SPL_N;i++){float t=a+SPL_TAU*i/SPL_N;o[i][0]=r*spl_cos(t);o[i][1]=r*spl_sin(t);}
}
static void spl_init(void){
  static float tmp[SPL_N*2][2];
  const float starts[3]={210,-30,90};
  for(int i=0;i<3;i++){int n=spl_sector(starts[i],tmp);spl_resample(tmp,n,spl_tg[i]);}
  spl_circle(22,0,tmp);spl_resample(tmp,SPL_N,spl_tg[3]);
  for(int i=0;i<4;i++){
    float cx=0,cy=0;for(int j=0;j<SPL_N;j++){cx+=spl_tg[i][j][0]/SPL_N;cy+=spl_tg[i][j][1]/SPL_N;}
    spl_ctr[i][0]=cx;spl_ctr[i][1]=cy;
    spl_circle(9,__builtin_atan2f(spl_tg[i][0][1]-cy,spl_tg[i][0][0]-cx),spl_src[i]);
    spl_pos[i]=(spl_order[i]-1.5f)*(9*2+8);
  }
  spl_ready=1;
}
static float spl_bounce_y(float t,int i){
  const float dur=1.2f;float delay=spl_order[i]*0.15f;
  float w=__builtin_fmodf(__builtin_fmodf(t-delay,dur)+dur,dur);
  return -15.f*(0.5f-0.5f*spl_cos(SPL_TAU*w/dur));
}
static uint32_t spl_bg(void){return vb_set[S_THEME]?RGB(255,255,255):RGB(32,33,36);}

/* polygon fill with anti-aliased edges (even-odd) */
static void spl_fill(float(*pt)[2],uint32_t col){
  static float cov[SPL_W+1];static float px[SPL_N][2];
  float y0=1e9f,y1=-1e9f,x0=1e9f,x1=-1e9f;
  for(int i=0;i<SPL_N;i++){float x=SPL_W/2.f+pt[i][0]*SPL_K,y=SPL_H/2.f+pt[i][1]*SPL_K;px[i][0]=x;px[i][1]=y;
    if(y<y0)y0=y;if(y>y1)y1=y;if(x<x0)x0=x;if(x>x1)x1=x;}
  int ya=(int)y0;if(ya<0)ya=0;int yb=(int)y1+1;if(yb>SPL_H)yb=SPL_H;
  int xa=(int)x0;if(xa<0)xa=0;int xb=(int)x1+1;if(xb>SPL_W-1)xb=SPL_W-1;
  for(int y=ya;y<yb;y++){
    for(int x=xa;x<=xb;x++)cov[x]=0;
    for(int s=0;s<4;s++){
      float sy=y+(s+0.5f)/4.f;float xs[32];int nx=0;
      for(int i=0;i<SPL_N&&nx<32;i++){
        const float*a=px[i],*b=px[(i+1)%SPL_N];
        if((a[1]<=sy)!=(b[1]<=sy))xs[nx++]=a[0]+(sy-a[1])*(b[0]-a[0])/(b[1]-a[1]);
      }
      for(int i=1;i<nx;i++){float v=xs[i];int j=i-1;while(j>=0&&xs[j]>v){xs[j+1]=xs[j];j--;}xs[j+1]=v;}
      for(int k=0;k+1<nx;k+=2){
        float l=xs[k],r=xs[k+1];if(l<xa)l=(float)xa;if(r>xb+1)r=(float)(xb+1);if(r<=l)continue;
        int il=(int)l,ir=(int)r;if(ir>xb)ir=xb;
        for(int x=il;x<=ir;x++){float o=(r<x+1?r:x+1)-(l>x?l:x);if(o>0)cov[x]+=0.25f*o;}
      }
    }
    uint32_t*row=spl_px+y*SPL_W;
    for(int x=xa;x<=xb;x++){float c=cov[x];if(c<=0.002f)continue;if(c>1)c=1;row[x]=mix(row[x],col,(unsigned)(c*255.f+0.5f));}
  }
}
static void spl_clear(void){uint32_t c=spl_bg();for(int i=0;i<SPL_W*SPL_H;i++)spl_px[i]=c;}
static void spl_draw_bounce(float t){
  static float pts[SPL_N][2];
  spl_clear();
  for(int i=0;i<4;i++){float x=spl_pos[i],y=spl_bounce_y(t,i);
    for(int j=0;j<SPL_N;j++){pts[j][0]=spl_src[i][j][0]+x;pts[j][1]=spl_src[i][j][1]+y;}
    spl_fill(pts,spl_col[i]);}
}
static void spl_draw_transition(float t){
  static float pts[SPL_N][2];
  float pr=spl_clamp(t/2.f),gather=spl_ease(pr/0.55f),morph=spl_ease((pr-0.15f)/0.85f),ang=SPL_TAU*spl_ease(pr);
  float ca=spl_cos(ang),sa=spl_sin(ang);
  static const float orb_deg[3]={270,30,150};
  spl_clear();
  for(int i=0;i<4;i++){
    float orb[2]={0,0};if(i<3)spl_polar(34,orb_deg[i],orb);
    float cx=spl_mix(spl_org[i][0],orb[0],gather),cy=spl_mix(spl_org[i][1],orb[1],gather);
    cx=spl_mix(cx,spl_ctr[i][0],morph);cy=spl_mix(cy,spl_ctr[i][1],morph);
    for(int j=0;j<SPL_N;j++){
      float x=cx+spl_mix(spl_src[i][j][0],spl_tg[i][j][0]-spl_ctr[i][0],morph);
      float y=cy+spl_mix(spl_src[i][j][1],spl_tg[i][j][1]-spl_ctr[i][1],morph);
      pts[j][0]=x*ca-y*sa;pts[j][1]=x*sa+y*ca;
    }
    spl_fill(pts,spl_col[i]);
  }
}
static void spl_draw_logo(void){spl_clear();for(int i=0;i<4;i++)spl_fill(spl_tg[i],spl_col[i]);}

/* 20/12: the dots are one small white disc drawn four times by the GPU with a
 * tint. Filling and uploading the 448x352 canvas 30 times a second took about
 * half a CPU core on a real Vita exactly while the first page was starting. */
#define SPL_DOT 36
static GLuint spl_dot_tex=0;
static int spl_dots_only(void){return vb_spl_on&&vb_spl_t0&&!vb_spl_fin;}
static void spl_draw_dots(float t); /* stage35_ui.inc, after ui_quad */

/* the first page has loaded (any thread) */
static void vb_splash_loaded(void){if(vb_spl_on&&!vb_spl_req){vb_spl_req=1;}}
/* GPU thread, once per composed frame: updates the canvas and returns the
   opacity to draw it with (0 = finished) */
#define SPL_HOLD 2.8f /* end of the still logo */
#define SPL_FADE 0.5f
static float vb_splash_frame(int64_t now){
  if(!vb_spl_on)return 0;
  if(!spl_ready)spl_init();
  if(!vb_spl_t0){vb_spl_t0=now;uilog("UI_SPLASH start theme=%d",vb_set[S_THEME]);}
  float t=(float)(now-vb_spl_t0)/1e6f;
  if(!vb_spl_fin&&(vb_spl_req||t>120.f)){
    for(int i=0;i<4;i++){spl_org[i][0]=spl_pos[i];spl_org[i][1]=spl_bounce_y(t,i);}
    vb_spl_fin=now;uilog("UI_SPLASH loaded after=%.1fs%s",t,vb_spl_req?"":" (timeout)");
  }
  if(!vb_spl_fin)return 1; /* ui_compose draws the dots */
  float u=(float)(now-vb_spl_fin)/1e6f;
  if(u<2.f){spl_draw_transition(u);return 1;}
  if(!spl_static_done){spl_static_done=1;spl_draw_logo();}
  if(u<SPL_HOLD)return 1;
  if(u<SPL_HOLD+SPL_FADE)return 1.f-(u-SPL_HOLD)/SPL_FADE;
  vb_spl_on=0;uilog("UI_SPLASH done");
  if(vb_set[S_HINTS]==1){vb_help_until=vb_now()+12000000;vb_hud_dirty=1;} /* the hints show after the animation */
  return 0;
}
