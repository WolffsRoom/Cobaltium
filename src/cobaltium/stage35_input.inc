#include <math.h>
/* Stage 35: input for Cobalt 27 (touch, buttons) and the Vita keyboard for
 * text fields.
 *
 * Input goes in the only way Cobalt 27 takes it: SbEventHandle with
 * kSbEventTypeInput (9) and an SbInputData, dispatched on the Starboard loop
 * thread (vb_SbEventSchedule). The layout and the device dispatch were read
 * from Cobalt's own handler (platform_event_source, img+0x7443fc):
 *   device 2/4 keyboard/remote -> img+0x7440cc (press/unpress, SbKey at +16,
 *     modifiers at +28 with Shift = 1<<3, the character field is ignored)
 *   device 3 mouse -> img+0x74422c (move/press/unpress, kSbKeyMouse1 0x7000 = left button)
 *   event type 3 wheel -> img+0x744164 (delta at +40/+44 times a global)
 *
 * Cobalt 27 has no Starboard hook for the on-screen keyboard (no SbWindow
 * keyboard import, no keyboard extension), so focus on a text field is read
 * at content::TextInputManager::UpdateTextInputState (img+0x1c2d798): the
 * entry is redirected to vb_tis_hook (sb_textinput_hook35.S), which records
 * the ui::TextInputType (state+4; 0 = NONE) and continues the original code.
 * When a tap lands on a field (or Triangle is pressed while one has focus),
 * sceImeDialog opens and the confirmed text is typed as key events
 * (Ctrl+A first, so it replaces the field's contents). Only characters that
 * have a US-layout key are typed; others are counted and skipped. */
#include <psp2/ctrl.h>
#include <psp2/touch.h>
#include <psp2/ime_dialog.h>
#include <psp2/common_dialog.h>

typedef struct{
  void*window;int type,device_type,device_id,key;uint32_t character;int key_location;uint32_t key_modifiers;
  float px,py,dx,dy,pressure,sx,sy,tx,ty;
}vb_SbInputData;
_Static_assert(sizeof(vb_SbInputData)==68,"SbInputData ARM layout");
enum{VB_IN_MOVE=0,VB_IN_PRESS=1,VB_IN_UNPRESS=2,VB_IN_WHEEL=3};
enum{VB_DEV_KEYBOARD=2,VB_DEV_MOUSE=3};
#define VB_KEY_MOUSE1 0x7000 /* kSbKeyMouse1: left button (0x7001 arrived as the middle one) */
#define VB_MOD_CTRL (1u<<1)
#define VB_MOD_SHIFT (1u<<3)
#ifndef VB_TEST_TAPS
#define VB_TEST_TAPS "" /* test only: "sec:x,y/sec:x,y" taps after the loop starts */
#endif
#ifndef VB_TEST_IME_INIT
#define VB_TEST_IME_INIT "" /* test only: initial text of the keyboard dialog */
#endif

extern void*vb_gfx35_window(void);
volatile int vb_ime_active=0; /* read by vb_own_eglSwapBuffers: common dialog update */
static volatile unsigned vb_in_events=0,vb_in_taps=0,vb_in_keys=0,vb_in_wheels=0;

static void vb_input_dispatch(void*ctx){
  vb_SbInputData*d=(vb_SbInputData*)ctx;
  vb_SbEvent ev={9,(int64_t)sceKernelGetProcessTimeWide(),d};
  vb_cobalt_event(&ev);
  vb_in_events++;
  free(d);
}
static void vb_input_post(int type,int dev,int key,uint32_t mods,float x,float y,float dx,float dy){
  vb_SbInputData*d=(vb_SbInputData*)calloc(1,sizeof(*d));
  if(!d)return;
  d->window=vb_gfx35_window();d->type=type;d->device_type=dev;d->device_id=dev==VB_DEV_MOUSE?1:0;
  /* kSbKeyModifiersPointerButtonLeft (1<<4): the button held while pressed */
  if(dev==VB_DEV_MOUSE&&key==VB_KEY_MOUSE1&&type==VB_IN_PRESS)mods|=1u<<4;
  /* screen -> page: the page starts under the address bar */
  if(dev==VB_DEV_MOUSE){y-=40.f;if(y<0)y=0;}
  d->key=key;d->key_modifiers=mods;d->px=x;d->py=y;d->dx=dx;d->dy=dy;d->pressure=type==VB_IN_PRESS?1.0f:0.0f;
  if(!vb_SbEventSchedule(vb_input_dispatch,d,0))free(d);
}
static void vb_key(int key,uint32_t mods){
  vb_input_post(VB_IN_PRESS,VB_DEV_KEYBOARD,key,mods,0,0,0,0);
  vb_input_post(VB_IN_UNPRESS,VB_DEV_KEYBOARD,key,mods,0,0,0,0);
  vb_in_keys++;
}
static int64_t vb_last_tap_us=0;
static void vb_bar_tap(float x); /* stage35_ui.inc: address bar */
static void vb_tap(float x,float y){
  if(y<40.f){vb_bar_tap(x);logmsg("INPUT_BAR_TAP x=%d",(int)x);return;}
  vb_input_post(VB_IN_MOVE,VB_DEV_MOUSE,0,0,x,y,0,0);
  vb_input_post(VB_IN_PRESS,VB_DEV_MOUSE,VB_KEY_MOUSE1,0,x,y,0,0);
  vb_input_post(VB_IN_UNPRESS,VB_DEV_MOUSE,VB_KEY_MOUSE1,0,x,y,0,0);
  vb_in_taps++;vb_last_tap_us=(int64_t)sceKernelGetProcessTimeWide();
  logmsg("INPUT_TAP x=%d y=%d",(int)x,(int)y);
}

/* ---- text field focus (called on Chromium's UI thread by vb_tis_hook) ---- */
volatile int vb_tis_type=0;volatile unsigned vb_tis_calls=0;
static volatile int64_t vb_tis_us=0;
#define VB_TIS_MAX 2048u
static uint16_t vb_tis_val[VB_TIS_MAX+1];static volatile unsigned vb_tis_len=0;static volatile int vb_tis_val_ok=0;
extern void vb_tis_hook(void);extern uint32_t vb_tis_ret;
void vb_tis_note(void*view,const uint32_t*st){
  unsigned n=++vb_tis_calls;
  int t=(int)st[1];
  if(t!=vb_tis_type||n<=4)
    logmsg("TEXT_INPUT_STATE n=%u view=%p type=%d mode=%d action=%d flags=0x%x w0=0x%x b56=%u",
           n,view,t,(int)st[2],(int)st[3],(unsigned)st[4],(unsigned)st[0],(unsigned)((const uint8_t*)st)[56]);
  /* the field's text: std::optional<std::u16string> value at state+20
     (libc++ alternate layout, verified with a 1-char value: short form =
     chars at +0 and size in the low 7 bits of byte 11; long form = top bit
     of byte 11 set, data pointer at +0, size at +4), engaged flag at +32, then
     the selection range at +36/+40, which must lie inside the text. */
  {const uint8_t*b=(const uint8_t*)st;unsigned len=0;const uint16_t*d=NULL;
   if(b[32]){
     if(b[31]&0x80){d=(const uint16_t*)(uintptr_t)st[5];len=st[6];}
     else{len=b[31]&0x7f;d=(const uint16_t*)(b+20);}
   }
   if(len>VB_TIS_MAX||(len&&(!d||((uintptr_t)d&1)))||st[9]>len||st[10]>len){len=0;d=NULL;vb_tis_val_ok=0;}
   else vb_tis_val_ok=1;
   for(unsigned i=0;i<len;i++)vb_tis_val[i]=d[i];
   vb_tis_val[len]=0;vb_tis_len=len;
   if(t!=vb_tis_type||n<=4){char a[64];unsigned k=0;for(;k<len&&k<63;k++)a[k]=d[k]>=0x20&&d[k]<0x80?(char)d[k]:'?';a[k]=0;
     logmsg("TEXT_INPUT_VALUE ok=%d len=%u sel=%u..%u text=\"%s\"",vb_tis_val_ok,len,(unsigned)st[9],(unsigned)st[10],a);}}
  vb_tis_type=t;vb_tis_us=(int64_t)sceKernelGetProcessTimeWide();
}
/* Entry redirect, done while the text segment is still writable. */
static int stage35_textinput_hook(uint8_t*base){
  const uint32_t site=0x1c2d798u,island=0x1f69264u; /* island: unused 0xd4 padding (8 B) */
  uint16_t*p=(uint16_t*)(base+site);uint8_t*isl=base+island;
  int pad=1;for(int k=0;k<8;k++)if(isl[k]!=0xd4)pad=0;
  if(p[0]!=0xb5f0||p[1]!=0xaf03||p[2]!=0xe92d||!pad){
    logmsg("TEXTINPUT_HOOK rejected hw=%04x %04x %04x pad=%d",p[0],p[1],p[2],pad);return 0;}
  uint16_t ldr[2]={0xf8df,0xf000};memcpy(isl,ldr,4);
  uint32_t h=(uint32_t)(uintptr_t)vb_tis_hook|1u;memcpy(isl+4,&h,4);
  vb_tis_ret=(uint32_t)(uintptr_t)(base+site+4)|1u;
  int32_t off=(int32_t)(island-(site+4));
  uint32_t S=(off>>24)&1,I1=(off>>23)&1,I2=(off>>22)&1,imm10=(off>>12)&0x3ff,imm11=(off>>1)&0x7ff;
  uint32_t J1=(~(I1^S))&1,J2=(~(I2^S))&1;
  p[0]=(uint16_t)(0xf000|(S<<10)|imm10);p[1]=(uint16_t)(0x9000|(J1<<13)|(J2<<11)|imm11);
  logmsg("TEXTINPUT_HOOK site=img+0x%08x island=img+0x%08x handler=%p",site,island,(void*)vb_tis_hook);
  return 1;
}

/* ---- typing: US-layout SbKey (= Windows VK) for an ASCII character ---- */
static int vb_ascii_key(unsigned c,uint32_t*mods){
  static const char sh_digits[]=")!@#$%^&*(";
  static const struct{char c,s;int k;}pun[]={{'-','_',0xBD},{'=','+',0xBB},{'[','{',0xDB},{']','}',0xDD},
    {'\\','|',0xDC},{';',':',0xBA},{'\'','"',0xDE},{',','<',0xBC},{'.','>',0xBE},{'/','?',0xBF},{'`','~',0xC0}};
  *mods=0;
  if(c>='a'&&c<='z')return 0x41+(int)(c-'a');
  if(c>='A'&&c<='Z'){*mods=VB_MOD_SHIFT;return 0x41+(int)(c-'A');}
  if(c>='0'&&c<='9')return 0x30+(int)(c-'0');
  if(c==' ')return 0x20;
  if(c=='\n')return 0x0D;
  if(c=='\t')return 0x09;
  for(int i=0;i<10;i++)if((unsigned char)sh_digits[i]==c){*mods=VB_MOD_SHIFT;return 0x30+i;}
  for(unsigned i=0;i<sizeof(pun)/sizeof(pun[0]);i++){
    if((unsigned char)pun[i].c==c)return pun[i].k;
    if((unsigned char)pun[i].s==c){*mods=VB_MOD_SHIFT;return pun[i].k;}
  }
  return 0;
}

/* ---- browser menu (stage35_ui.inc, included after this file) ---- */
extern volatile int vb_ui_open;
static int vb_ime_ui_purpose;
static void vb_ui_ime_result(int entered,const SceWChar16*t,unsigned len);
static int vb_ui_pad(uint32_t b,uint32_t prev,const SceTouchData*td);
static void vb_ui_show(void);
static void vb_ui_test_step(int64_t elapsed_us);
static int vb_pinch_base(void);static int vb_pinch_show(int base,float ratio);static void vb_pinch_apply(int pct); /* stage35_extra.inc */
extern volatile int vb_msg_active;extern volatile int vb_cvis;static int vb_msg_poll(void);static int vb_dlg_poll(void); /* JS dialogs (stage35_dialogs.inc) */
static int vb_page_pad(uint32_t b,uint32_t prev,const SceCtrlData*pad,int64_t now);
static void vb_cursor_hide(void);
extern volatile float vb_cx,vb_cy;

/* ---- Vita keyboard (sceImeDialog) ---- */
static SceWChar16 vb_ime_title[SCE_IME_DIALOG_MAX_TITLE_LENGTH+1],vb_ime_init[VB_TIS_MAX+1],vb_ime_buf[SCE_IME_DIALOG_MAX_TEXT_LENGTH+1];
static unsigned vb_ime_prev_len=0;
static void vb_w16(SceWChar16*d,const char*s,unsigned cap){unsigned i=0;for(;s[i]&&i<cap-1;i++)d[i]=(unsigned char)s[i];d[i]=0;}
static int vb_ime_open(int tis){
  SceImeDialogParam p;sceImeDialogParamInit(&p);
  p.supportedLanguages=0;p.languagesForced=SCE_FALSE;
  p.type=tis==5?SCE_IME_TYPE_NUMBER:tis==7?SCE_IME_TYPE_URL:tis==4?SCE_IME_TYPE_MAIL:tis==6?SCE_IME_TYPE_EXTENDED_NUMBER:SCE_IME_TYPE_DEFAULT;
  p.option=tis==14||tis==15?SCE_IME_OPTION_MULTILINE:0;
  p.dialogMode=SCE_IME_DIALOG_DIALOG_MODE_WITH_CANCEL;
  p.textBoxMode=tis==2?SCE_IME_DIALOG_TEXTBOX_MODE_PASSWORD:SCE_IME_DIALOG_TEXTBOX_MODE_WITH_CLEAR;
  p.enterLabel=tis==3?SCE_IME_ENTER_LABEL_SEARCH:tis==7?SCE_IME_ENTER_LABEL_GO:SCE_IME_ENTER_LABEL_DEFAULT;
  vb_w16(vb_ime_title,"Cobaltium",32);
  /* the dialog starts with the field's current text (password fields: empty) */
  if(VB_TEST_IME_INIT[0]&&!vb_tis_len)vb_w16(vb_ime_init,VB_TEST_IME_INIT,VB_TIS_MAX+1);
  else{unsigned n=tis==2?0:vb_tis_len;memcpy(vb_ime_init,vb_tis_val,n*2);vb_ime_init[n]=0;}
  vb_ime_prev_len=vb_tis_len;
  memset(vb_ime_buf,0,sizeof(vb_ime_buf));
  p.title=vb_ime_title;p.maxTextLength=SCE_IME_DIALOG_MAX_TEXT_LENGTH;p.initialText=vb_ime_init;p.inputTextBuffer=vb_ime_buf;
  int r=sceImeDialogInit(&p);
  logmsg("IME_DIALOG_OPEN text_input_type=%d ime_type=%u rc=0x%08x",tis,(unsigned)p.type,(unsigned)r);
  if(r<0)return 0;
  vb_ime_active=1;return 1;
}
static void vb_ime_finish(void){
  SceImeDialogResult res;memset(&res,0,sizeof(res));
  int r=sceImeDialogGetResult(&res);
  sceImeDialogTerm();vb_ime_active=0;
  unsigned len=0;while(len<SCE_IME_DIALOG_MAX_TEXT_LENGTH&&vb_ime_buf[len])len++;
  char shown[96];unsigned sn=0;for(unsigned i=0;i<len&&sn<sizeof(shown)-1;i++)shown[sn++]=vb_ime_buf[i]<0x80&&vb_ime_buf[i]>=0x20?(char)vb_ime_buf[i]:'?';shown[sn]=0;
  logmsg("IME_DIALOG_RESULT rc=0x%08x result=%d button=%d len=%u text=\"%s\"",(unsigned)r,(int)res.result,(int)res.button,len,shown);
  if(vb_ime_ui_purpose){vb_ui_ime_result(r>=0&&res.button==SCE_IME_DIALOG_BUTTON_ENTER,vb_ime_buf,len);return;} /* address bar */
  if(r<0||res.button!=SCE_IME_DIALOG_BUTTON_ENTER)return; /* cancelled: field unchanged */
  /* the dialog text replaces the field: select all, and in case the page
     does not honour it, go to the end and erase what the field held */
  vb_key(0x23,VB_MOD_CTRL);
  for(unsigned i=0;i<vb_ime_prev_len;i++)vb_key(0x08,0);
  vb_key(0x41,VB_MOD_CTRL);vb_key(0x08,0);
  if(!len)return;
  unsigned typed=0,skipped=0;
  for(unsigned i=0;i<len;i++){uint32_t m;int k=vb_ascii_key(vb_ime_buf[i],&m);if(k){vb_key(k,m);typed++;}else skipped++;}
  logmsg("IME_TEXT_TYPED keys=%u skipped_non_ascii=%u",typed,skipped);
}

/* ---- polling thread ---- */
static int vb_wheel_scale=0;
static void vb_parse_taps(const char*s,int*sec,int*x,int*y,int*n,int max){
  *n=0;
  while(*s&&*n<max){
    int a=0,b=0,c=0;const char*q=s;
    while(*q>='0'&&*q<='9')a=a*10+(*q++-'0');if(*q++!=':')break;
    while(*q>='0'&&*q<='9')b=b*10+(*q++-'0');if(*q++!=',')break;
    while(*q>='0'&&*q<='9')c=c*10+(*q++-'0');
    sec[*n]=a;x[*n]=b;y[*n]=c;(*n)++;
    if(*q==';'||*q=='/')q++;s=q;
  }
}
static int stage35_input_thread(SceSize a,void*p){
  (void)a;(void)p;
  sceCtrlSetSamplingMode(SCE_CTRL_MODE_ANALOG);
  sceTouchSetSamplingState(SCE_TOUCH_PORT_FRONT,SCE_TOUCH_SAMPLING_STATE_START);
  sceTouchSetSamplingState(SCE_TOUCH_PORT_BACK,SCE_TOUCH_SAMPLING_STATE_START);
  int pinching=0,pz0=100,pz=100;float pd0=1;int rtouch=0;float r_lx=0,r_ly=0;
  int tsec[8],tx[8],ty[8],tn=0,tnext=0;vb_parse_taps(VB_TEST_TAPS,tsec,tx,ty,&tn,8);
  int64_t t0=(int64_t)sceKernelGetProcessTimeWide();
  logmsg("INPUT_THREAD_START wheel_scale=%d test_taps=%d",vb_wheel_scale,tn);
  uint32_t prev=0,latch=0;int64_t rep_us=0;
  int touching=0,scrolling=0;float t_x0=0,t_y0=0,t_lx=0,t_ly=0;
  int64_t pending_tap=0;
  static const struct{uint32_t btn;int key;}map[]={
    {SCE_CTRL_UP,0x26},{SCE_CTRL_DOWN,0x28},{SCE_CTRL_LEFT,0x25},{SCE_CTRL_RIGHT,0x27},
    {SCE_CTRL_CROSS,0x0D}}; /* keys released when the menu opens */
  for(;;){
    sceKernelDelayThread(16000);
    int64_t now=(int64_t)sceKernelGetProcessTimeWide();vb_in_loops++;vb_in_at=1;
    if(vb_msg_active){if(vb_msg_poll())latch=1;else vb_ui_test_step(now-t0); /* log flush, saves, test W */continue;}
    if(vb_ime_active){
      if(sceImeDialogGetStatus()==SCE_COMMON_DIALOG_STATUS_FINISHED){vb_ime_finish();latch=1;}
      continue;
    }
    vb_in_at=2;if(vb_dlg_poll())continue;vb_in_at=3; /* a page's alert/confirm/prompt */
    /* scripted taps (test builds only) */
    if(tnext<tn&&now-t0>=(int64_t)tsec[tnext]*1000000){vb_tap((float)tx[tnext],(float)ty[tnext]);pending_tap=now;tnext++;}
    SceCtrlData pad;memset(&pad,0,sizeof(pad));sceCtrlPeekBufferPositive(0,&pad,1);
    uint32_t b=pad.buttons;
    SceTouchData td;memset(&td,0,sizeof(td));
    int touch_ok=sceTouchPeek(SCE_TOUCH_PORT_FRONT,&td,1)>=0;
    if(latch){if((b&~SCE_CTRL_INTERCEPTED)||(touch_ok&&td.reportNum>0))continue;latch=0;touching=0;prev=b;}
    vb_in_at=4;vb_ui_test_step(now-t0);vb_in_at=5;
    /* START: browser menu (address bar and tabs); while it is open the
       buttons and the touch screen belong to it, not to the page */
    if(!vb_ui_open&&(b&SCE_CTRL_START)&&!(prev&SCE_CTRL_START)){
      for(unsigned i=0;i<sizeof(map)/sizeof(map[0]);i++)if(prev&map[i].btn)vb_input_post(VB_IN_UNPRESS,VB_DEV_KEYBOARD,map[i].key,0,0,0,0,0);
      if(prev&SCE_CTRL_CROSS)vb_input_post(VB_IN_UNPRESS,VB_DEV_MOUSE,VB_KEY_MOUSE1,0,vb_cx,vb_cy,0,0);
      vb_ui_show();prev=b;touching=0;pending_tap=0;continue;
    }
    vb_in_at=6;if(vb_ui_open){if(vb_ui_pad(b,prev,touch_ok?&td:NULL))latch=1;prev=b;continue;} /* wait until the dialog's buttons and touch are released */
    /* buttons and sticks on the page (stage35_ui.inc) */
    vb_in_at=7;if(vb_page_pad(b,prev,&pad,now))pending_tap=now;vb_in_at=8;
    prev=b;
    /* front touch: two fingers = page zoom (applied when they lift) */
    if(touch_ok&&td.reportNum>=2){
      float dx=(float)(td.report[0].x-td.report[1].x),dy=(float)(td.report[0].y-td.report[1].y),d=sqrtf(dx*dx+dy*dy);
      if(!pinching){pinching=1;pd0=d>40?d:40;pz0=pz=vb_pinch_base();touching=1;scrolling=1;}
      else{int z=vb_pinch_show(pz0,d/pd0);if(z)pz=z;}
      continue;
    }
    if(pinching){if(touch_ok&&td.reportNum>0)continue;pinching=0;touching=0;if(pz!=pz0)vb_pinch_apply(pz);continue;}
    /* rear touch: drag = wheel scroll, like a finger on the page */
    {SceTouchData rd;memset(&rd,0,sizeof rd);
     if(sceTouchPeek(SCE_TOUCH_PORT_BACK,&rd,1)>=0&&rd.reportNum>0){
       float x=rd.report[0].x*0.5f,y=rd.report[0].y*0.5f;
       if(rtouch&&(x!=r_lx||y!=r_ly)){float k=vb_wheel_scale>0?(float)vb_wheel_scale:1.0f;
         vb_input_post(VB_IN_WHEEL,VB_DEV_MOUSE,0,0,vb_cvis?vb_cx:480,vb_cvis?vb_cy:272,-(x-r_lx)*1.5f/k,-(y-r_ly)*1.5f/k);vb_in_wheels++;}
       rtouch=1;r_lx=x;r_ly=y;
     }else rtouch=0;}
    /* front touch: tap = mouse click, drag = wheel scroll */
    if(touch_ok){
      if(td.reportNum>0){
        float x=td.report[0].x*0.5f,y=td.report[0].y*0.5f;
        if(!touching){touching=1;scrolling=0;t_x0=t_lx=x;t_y0=t_ly=y;vb_cursor_hide();}
        else{
          if(!scrolling&&((x-t_x0)*(x-t_x0)+(y-t_y0)*(y-t_y0))>144.0f)scrolling=1;
          if(scrolling&&(x!=t_lx||y!=t_ly)){
            float k=vb_wheel_scale>0?(float)vb_wheel_scale:1.0f;
            vb_input_post(VB_IN_WHEEL,VB_DEV_MOUSE,0,0,x,y,-(x-t_lx)/k,-(y-t_ly)/k);vb_in_wheels++;
            t_lx=x;t_ly=y;
          }
        }
      }else if(touching){
        touching=0;
        if(!scrolling){vb_tap(t_x0,t_y0);pending_tap=now;}
      }
    }
    /* a tap that gave a text field focus opens the keyboard */
    if(pending_tap){
      if(vb_tis_type&&now-pending_tap>=500000&&vb_tis_us>=pending_tap-2000000){pending_tap=0;vb_ime_open(vb_tis_type);}
      else if(now-pending_tap>6000000)pending_tap=0;
    }
  }
  return 0;
}
static void stage35_input_start(void){
  /* the wheel handler multiplies the SbInputData delta by this global
     (img+0x7441a2: ldr r0,[GOT img+0x3e76d34]; vldr s0,[r0]) */
  uint32_t gp=*(volatile uint32_t*)(img+0x3e76d34u);
  if(gp)vb_wheel_scale=*(volatile int*)(uintptr_t)gp;
  SceUID t=sceKernelCreateThread("vb_input",stage35_input_thread,0x10000100,0x4000,0,0,NULL);
  if(t>=0)sceKernelStartThread(t,0,NULL);
  logmsg("INPUT_START thread=0x%08x",(unsigned)t);
}
