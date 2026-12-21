/* Stage 35 menu animations (included by stage35_ui.inc before ui_compose).
 * Everything here is GPU quads cut out of the menu canvas (ui_tex), so an
 * animation never redraws the 960x544 CPU canvas (slow on a real Vita).
 *  - open: the page shrinks into the card of its tab, the toolbar and the
 *    other cards come in one after the other; close: the chosen tab grows back
 *  - focus: the blue frame glides between the cards, the focused card grows
 *  - a closed tab: the other cards move to their new places
 *  - sections (L/R): the new content slides in from the side, the chip marker glides
 * Times are measured, not counted in frames: a slow frame skips, the length
 * stays. The clocks start after the canvas was drawn. */
#ifndef AN_SLOW
#define AN_SLOW 1 /* test only: -DAN_SLOW=10 = ten times slower, for screenshots */
#endif
#define AN_OPEN_US (300000.f*AN_SLOW)
#define AN_CLOSE_US (220000.f*AN_SLOW)
#define AN_SLIDE_US (240000.f*AN_SLOW)
#define AN_LAG_US (25000.f*AN_SLOW) /* between two cards */
#define AN_STRIP_B 100     /* end of the chip strip */
#define AN_N (VB_TABS_MAX+1)
static GLuint an_disc=0;
static float an_sc[AN_N],an_x[AN_N],an_y[AN_N],an_rx,an_ry,an_ra=0,an_px=0,an_pw=0;
static unsigned char an_seen[AN_N];
static int64_t an_last=0,an_open0=0,an_close0=0,an_slide0=0,an_hold0=0;
static int an_page=0,an_from=0,an_dir=1,an_live=0,an_was_loading=0;
static unsigned an_frames=0;
static float an_out(float x){x=x<0?0:x>1?1:x;x=1-x;return 1-x*x*x;}
static float an_mix(float a,float b,float t){return a+(b-a)*t;}
static int an_busy(int64_t now){(void)now;return vb_an_close_req||an_close0||an_hold0;}
/* GPU rounded rectangle: four quarters of a white disc and three boxes */
static void an_rr(float x,float y,float w,float h,float r,uint32_t c,float a){
  if(!an_disc){
    static uint32_t d[64*64];
    for(int j=0;j<64;j++)for(int i=0;i<64;i++){float dx=i+0.5f-32,dy=j+0.5f-32,v=32.f-__builtin_sqrtf(dx*dx+dy*dy);v=v<0?0:v>1?1:v;d[j*64+i]=0x00ffffffu|((uint32_t)(v*255.f+0.5f)<<24);}
    an_disc=ui_mktex(64,64,d,GL_LINEAR);
  }
  float R=(c&255)/255.f,G=((c>>8)&255)/255.f,B=((c>>16)&255)/255.f;
  ui_quad(an_disc,x,y,r,r,0,0,0.5f,0.5f,R,G,B,a);ui_quad(an_disc,x+w-r,y,r,r,0.5f,0,0.5f,0.5f,R,G,B,a);
  ui_quad(an_disc,x,y+h-r,r,r,0,0.5f,0.5f,0.5f,R,G,B,a);ui_quad(an_disc,x+w-r,y+h-r,r,r,0.5f,0.5f,0.5f,0.5f,R,G,B,a);
  ui_quad(white_tex,x+r,y,w-2*r,r,0,0,1,1,R,G,B,a);ui_quad(white_tex,x+r,y+h-r,w-2*r,r,0,0,1,1,R,G,B,a);
  if(h>2*r)ui_quad(white_tex,x,y+r,w,h-2*r,0,0,1,1,R,G,B,a);
}
/* a part of a canvas texture, drawn somewhere else and scaled around its middle */
static void an_cut(GLuint tex,float sx,float sy,float w,float h,float x,float y,float s,float a){
  ui_quad(tex,x-w*(s-1)/2,y-h*(s-1)/2,w*s,h*s,sx/UW,sy/UH,w/UW,h/UH,1,1,1,a);
}
#define AN_CU ((float)THUMB_W*UH/((float)THUMB_H*UW)) /* page width shown in a thumbnail */
/* picture of the tab in a slot: the live page, its thumbnail or nothing */
static int an_shot(int slot,float x,float y,float w,float h,float us,float k){
  if(slot<0||slot>=VB_TABS_MAX)return 0;
  if(slot==an_live&&vb_page_tex){glDisable(GL_BLEND);ui_page(x,y,w,h,0,us,k);}
  else if(vb_thumb_ok[slot]){glDisable(GL_BLEND);ui_quad(vb_thumb_tex[slot],x,y,w,h,0,VB_PAGE_FLIP?1:0,us,VB_PAGE_FLIP?-1:1,k,k,k,1);}
  else return 0;
  glEnable(GL_BLEND);return 1;
}
static void an_step(void){
  int64_t now=vb_now();float dt=(float)(now-an_last)/1e6f;an_last=now;if(dt>0.1f)dt=an_frames<2?0:0.1f;if(dt<0)dt=0;
  float q=1.f-__builtin_expf(-16.f/AN_SLOW*dt);
  int nc=vb_ntabs+(vb_ntabs<VB_TABS_MAX?1:0),g=vb_ui_gsel,on=vb_ui_zone==1&&vb_ui_page==0&&g>=0&&g<nc;
  unsigned char now_seen[AN_N];memset(now_seen,0,sizeof now_seen);
  for(int i=0;i<nc;i++){
    int k=i<vb_ntabs?vb_tabs[i].slot:VB_TABS_MAX,x,y;if(k<0||k>=AN_N)continue;
    card_xy(i,&x,&y);float st=on&&g==i?1.03f:1.f;
    if(!an_seen[k]){an_x[k]=x;an_y[k]=y;an_sc[k]=st;}
    an_x[k]+=(x-an_x[k])*q;an_y[k]+=(y-an_y[k])*q;an_sc[k]+=(st-an_sc[k])*q;now_seen[k]=1;
  }
  memcpy(an_seen,now_seen,sizeof an_seen);
  if(on){int x,y;card_xy(g,&x,&y);if(an_ra<0.05f){an_rx=x;an_ry=y;}an_rx+=(x-an_rx)*q;an_ry+=(y-an_ry)*q;}
  an_ra+=((on?1.f:0.f)-an_ra)*q;
  float px=vb_chip_x[vb_ui_page],pw=vb_chip_w[vb_ui_page];
  if(an_pw<1){an_px=px;an_pw=pw;}
  an_px+=(px-an_px)*q;an_pw+=(pw-an_pw)*q;
}
/* the cards of the tabs section; p: opening progress, xo: sideways offset */
static void an_cards(GLuint tex,float p,float xo,float k,int64_t t,int fly){
  int nc=vb_ntabs+(vb_ntabs<VB_TABS_MAX?1:0);
  float ra=an_ra*p*k;
  if(ra>0.01f){float gx=CARD_W*0.015f+4,gy=CARD_H*0.015f+4;an_rr(an_rx+xo-gx,an_ry-gy,CARD_W+2*gx,CARD_H+2*gy,16,RGB(138,180,248),ra);}
  for(int i=0;i<nc;i++){
    int s=i<vb_ntabs?vb_tabs[i].slot:VB_TABS_MAX,sx,sy;if(s<0||s>=AN_N||!an_seen[s])continue;
    card_xy(i,&sx,&sy);
    float pi=p>=1?1:t>=0?an_out(((float)t-AN_LAG_US*i)/(220000.f*AN_SLOW)):p;float a=pi*k;
    float x=an_x[s]+xo,y=an_y[s]+(1-pi)*36.f,z=an_sc[s]*(0.94f+0.06f*pi);
    if(a<=0.01f)continue;
    an_cut(tex,sx,sy,CARD_W,CARD_H,x,y,z,a);
    if(i>=vb_ntabs||s==fly)continue;
    float cx=x+CARD_W/2.f,cy=y+CARD_H/2.f;
    if(a>0.35f)an_shot(s,cx+(THUMB_X-CARD_W/2.f)*z,cy+(THUMB_Y-CARD_H/2.f)*z,THUMB_W*z,THUMB_H*z,AN_CU,a);
  }
}
static void an_chips(float a,float strip){
  if(strip>0.01f)ui_quad(white_tex,0,TB_H,UW,AN_STRIP_B-TB_H,0,0,1,1,24/255.f,25/255.f,27/255.f,0.94f*strip*a);
  for(int p=0;p<PG_N;p++)if(vb_chip_w[p])an_rr(vb_chip_x[p],CH_Y,vb_chip_w[p],CH_H,CH_H/2,RGB(48,49,52),a);
  if(an_pw>CH_H)an_rr(an_px,CH_Y,an_pw,CH_H,CH_H/2,RGB(138,180,248),a);
}
/* the tab that shrinks into / grows out of its card. e: 0 card .. 1 full page */
static void an_fly(int slot,float e){
  float x=0,y=VB_BAR_H,w=UW,h=UH-VB_BAR_H,us=1;
  if(e<1&&slot>=0&&slot<AN_N){
    float tx=an_x[slot],ty=an_y[slot],tw=CARD_W,th=CARD_H;
    if(slot<VB_TABS_MAX){tx+=THUMB_X;ty+=THUMB_Y;tw=THUMB_W;th=THUMB_H;us=an_mix(AN_CU,1,e);}
    x=an_mix(tx,0,e);y=an_mix(ty,VB_BAR_H,e);w=an_mix(tw,UW,e);h=an_mix(th,UH-VB_BAR_H,e);
  }
  if(!an_shot(slot,x,y,w,h,us,1))ui_quad(white_tex,x,y,w,h,0,0,1,1,32/255.f,33/255.f,36/255.f,1);
}
static void an_bar(float a){
  if(vb_bar_changed()){vb_bar_render();glBindTexture(GL_TEXTURE_2D,bar_tex);glTexSubImage2D(GL_TEXTURE_2D,0,0,0,UW,VB_BAR_H,GL_RGBA,GL_UNSIGNED_BYTE,vb_bar_px);}
  ui_quad(bar_tex,0,0,UW,VB_BAR_H,0,0,1,1,1,1,1,a);
}
/* one frame of the menu. Called with vb_ui_open, or while it closes */
static void ui_menu_draw(int closing){
  if(!closing){
    an_hold0=0;an_close0=0;vb_an_close_req=0;
    an_live=vb_tabs[vb_cur].slot;
    if(an_was_loading!=vb_loading){an_was_loading=vb_loading;vb_ui_dirty=1;}
    if(vb_ui_dirty){
      vb_ui_dirty=0;int pg=vb_ui_page;
      if(pg!=an_page&&!vb_an_open_req){an_from=an_page;an_slide0=1;an_dir=vb_pg_dir;}
      vb_ui_render();
      glBindTexture(GL_TEXTURE_2D,ui_tex);glTexSubImage2D(GL_TEXTURE_2D,0,0,0,UW,UH,GL_RGBA,GL_UNSIGNED_BYTE,vb_ui_px);
      if(an_slide0==1)an_slide0=vb_now();
    }
    if(vb_an_open_req){vb_an_open_req=0;an_open0=vb_now();an_slide0=0;an_ra=0;an_pw=0;memset(an_seen,0,sizeof an_seen);an_frames=0;an_page=vb_ui_page;}
  }
  if(!closing)an_step();
  int64_t now=vb_now(),t=-1;float p=1;int fly=-1;
  if(closing){p=1.f-an_out((float)(now-an_close0)/AN_CLOSE_US);fly=vb_an_tab;}
  else if(an_open0){t=now-an_open0;p=an_out((float)t/AN_OPEN_US);if(p<1)fly=an_live;
    if((float)t>=AN_OPEN_US+AN_LAG_US*AN_N){uilog("UI_ANIM open frames=%u ms=%u",an_frames,(unsigned)(t/1000));an_open0=0;p=1;fly=-1;t=-1;}}
  an_frames++;
  glDisable(GL_BLEND);
  /* the page behind: from its place under the address bar to the dim backdrop */
  ui_page(0,VB_BAR_H*(1-p),UW,UH-VB_BAR_H*(1-p),0,1,an_mix(1,0.24f,p));
  glEnable(GL_BLEND);glBlendEquation(GL_FUNC_ADD);glBlendFuncSeparate(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA,GL_ONE,GL_ONE_MINUS_SRC_ALPHA);
  if(vb_pick_on&&!closing){ui_quad(ui_tex,0,0,UW,UH,0,0,1,1,1,1,1,1);glDisable(GL_BLEND);return;}
  int pg=closing?an_page:vb_ui_page,flat=!closing&&vb_qr_on;
  /* sideways slide between two sections */
  float sl=1;
  if(an_slide0>1){sl=an_out((float)(now-an_slide0)/AN_SLIDE_US);if(now-an_slide0>=(int64_t)AN_SLIDE_US){an_slide0=0;sl=1;}}
  if(closing||flat)sl=1;
  an_chips(p,an_mix(sl<1?an_from!=0:pg!=0,pg!=0,sl));
  if(flat){
    if(pg==0&&an_ra>0.01f)an_rr(an_rx-4,an_ry-4,CARD_W+8,CARD_H+8,16,RGB(138,180,248),an_ra);
    ui_quad(ui_tex,0,0,UW,UH,0,0,1,1,1,1,1,1); /* as before: no motion under a popup */
  }else{
    const float H=HELP_Y-AN_STRIP_B;
    if(sl<1){
      /* only the new section moves: keeping a picture of the old one would
         cost a second 2 MiB texture */
      float xn=an_dir*160.f*(1-sl),bk=an_mix(an_from!=0,pg!=0,sl);
      if(bk>0.01f)ui_quad(white_tex,0,AN_STRIP_B,UW,H,0,0,1,1,24/255.f,25/255.f,27/255.f,0.94f*bk);
      if(pg==0)an_cards(ui_tex,1,xn,sl,-1,-1);else ui_quad(ui_tex,xn,AN_STRIP_B,UW,H,0,AN_STRIP_B/(float)UH,1,H/UH,1,1,1,sl);
    }else if(pg==0)an_cards(ui_tex,p,0,1,t,fly);
    else ui_quad(ui_tex,0,AN_STRIP_B+(1-p)*30,UW,H,0,AN_STRIP_B/(float)UH,1,H/UH,1,1,1,p);
    ui_quad(ui_tex,0,TB_H,UW,AN_STRIP_B-TB_H,0,TB_H/(float)UH,1,(AN_STRIP_B-TB_H)/(float)UH,1,1,1,p);
    if(pg==0&&vb_ui_status[0]&&!closing){float w=ui_text_w(&F_M,vb_ui_status)+40;an_cut(ui_tex,(UW-w)/2,HELP_Y-48,w,38,(UW-w)/2,HELP_Y-48,1,1);}
    /* the tab that flies between its card and the whole screen */
    if(fly>=0&&p<1)an_fly(fly,1-p);
    ui_quad(ui_tex,0,-TB_H*(1-p),UW,TB_H,0,0,1,TB_H/(float)UH,1,1,1,1);
    ui_quad(ui_tex,0,HELP_Y+(UH-HELP_Y)*(1-p),UW,UH-HELP_Y,0,HELP_Y/(float)UH,1,(UH-HELP_Y)/(float)UH,1,1,1,1);
    if(p<1)an_bar(1-p);
  }
  if(vb_pop_open&&!closing&&!flat)an_cut(ui_tex,POP_X-1,POP_Y-1,POP_W+2,MI_N*POP_RH+18,POP_X-1,POP_Y-1,1,1);
  if(p>=1&&vb_loading){float lt=(float)(now-vb_load_t0),f=lt/(lt+1500000.f);ui_quad(white_tex,0,TB_H-3,UW*(0.1f+0.85f*f),3,0,0,1,1,0.54f,0.71f,0.97f,1);}
  if(!closing)an_page=vb_ui_page;
  glDisable(GL_BLEND);
}
/* page view: 1 while the closing animation draws the frame */
static int ui_menu_closing(void){
  if(vb_an_close_req){vb_an_close_req=0;an_close0=vb_now();an_open0=0;an_slide0=0;an_frames=0;an_hold0=vb_an_hold?an_close0:0;}
  if(!an_close0)return 0;
  int64_t t=vb_now()-an_close0;
  if((float)t>=AN_CLOSE_US||!vb_page_tex){uilog("UI_ANIM close frames=%u ms=%u",an_frames,(unsigned)(t/1000));an_close0=0;vb_ui_redraw=1;return 0;}
  ui_menu_draw(1);return 1;
}
/* another tab was chosen: its picture stays until its page has committed */
static int ui_menu_hold(void){
  if(!an_hold0)return 0;
  if(vb_commit_n!=vb_an_commit||vb_now()-an_hold0>4000000){an_hold0=0;vb_ui_redraw=1;return 0;}
  /* no picture of that tab (never shown in the menu): the page as it is */
  int s=vb_an_tab;if(s<0||s>=VB_TABS_MAX||!vb_thumb_ok[s]){an_hold0=0;return 0;}
  int live=an_live;an_live=-1;an_fly(s,1);an_live=live;return 1;
}
