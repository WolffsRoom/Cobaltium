/* Stage 35 native controls for page widgets (included by stage35_ui.inc after
 * stage35_extra.inc):
 *  - dropdown lists (<select>): a script put on each page sends the options
 *    through the title channel ('P') instead of Blink's popup; the browser
 *    shows its own list and writes the choice back (selectedIndex + input/
 *    change events);
 *  - JS dialogs: alert/confirm/prompt must block the page's script, so the
 *    page's versions do a synchronous XMLHttpRequest to a small HTTP server
 *    of the browser on 127.0.0.1 (thread "VbDialog"), which answers once the
 *    Vita's own message dialog (alert/confirm) or keyboard (prompt) closes.
 *    The page versions are installed when a page stops loading, so a dialog a
 *    page opens while it is still loading is not seen. */
#include <psp2/message_dialog.h>
#include <psp2/net/net.h>

/* ---------------- dropdown picker ---------------- */
#define PK_MAX 80
static volatile int vb_pick_on=0;static int vb_pick_kind=0; /* 0 dropdown, 1 site cookies */
static char vb_pick_title[96];static int vb_pick_sel=0,vb_pick_top=0,vb_pick_n=0,vb_pick_idx=0,vb_pick_cur=0;
static char vb_pick_txt[PK_MAX][52];static unsigned char vb_pick_dis[PK_MAX];
static const char VB_JS_SELHOOK[]=
  "if(window.__vbsel)return;window.__vbsel=1;"
  "function O(s){var a=[];for(var i=0;i<s.options.length&&i<80;i++){var o=s.options[i];"
  "a.push((o.disabled?String.fromCharCode(57346):'')+(o.text||o.label||'').replace(/\\s+/g,' ').substr(0,48));}return a.join(String.fromCharCode(57345));}"
  "function P(e){var s=e.target;if(!s||s.tagName!='SELECT'||s.disabled||s.multiple)return;e.preventDefault();e.stopPropagation();try{s.focus()}catch(x){}"
  "var L=document.querySelectorAll('select'),i=Array.prototype.indexOf.call(L,s),t=document.title;"
  "document.title=String.fromCharCode(57344)+'VBP'+i+','+s.selectedIndex+String.fromCharCode(57345)+O(s);document.title=t;}"
  "document.addEventListener('mousedown',P,true);"
  "document.addEventListener('keydown',function(e){var s=e.target;if(s&&s.tagName=='SELECT'&&(e.key=='Enter'||e.key==' '))P(e)},true);";
/* page helpers in one script (vb_lstop_note): file links, dropdowns, dialogs */
/* "P<select index>,<selected>\n<option>\n<option>..." (CrBrowserMain) */
static void vb_pick_open(const char*r){
  int idx=atoi(r);const char*c=strchr(r,',');int cur=c?atoi(c+1):0;const char*p=strchr(r,'\n');
  int n=0;
  while(p&&n<PK_MAX){p++;const char*e=strchr(p,'\n');int len=e?(int)(e-p):(int)strlen(p);
    int dis=len&&p[0]==1;if(dis){p++;len--;}
    if(len>(int)sizeof vb_pick_txt[0]-1)len=(int)sizeof vb_pick_txt[0]-1;
    memcpy(vb_pick_txt[n],p,(size_t)len);vb_pick_txt[n][len]=0;vb_pick_dis[n]=(unsigned char)dis;n++;p=e;}
  if(!n)return;
  vb_pick_kind=0;vb_scpy(vb_pick_title,L_("Escolha uma opção","Choose an option"),sizeof vb_pick_title);
  vb_pick_n=n;vb_pick_idx=idx;vb_pick_cur=cur;vb_pick_sel=cur>=0&&cur<n?cur:0;vb_pick_top=0;
  vb_pick_on=1;vb_ui_page=0;vb_ui_dirty=1;vb_ui_open=1;
  uilog("UI_PICK open select=%d options=%d selected=%d",idx,n,cur);
}
static const char VB_JS_COOKIES_DEL[]=
  "var x='=;expires=Thu, 01 Jan 1970 00:00:00 GMT;path=',h=location.hostname.split('.'),P=['/',location.pathname],n=0;"
  "document.cookie.split('; ').forEach(function(c){var k=c.split('=')[0];if(!k)return;n++;"
  "for(var i=0;i<h.length-1;i++){var d=h.slice(i).join('.');P.forEach(function(p){document.cookie=k+x+p+';domain='+d;document.cookie=k+x+p;});}});"
  "var t=document.title;document.title=String.fromCharCode(57344)+'VBk'+n+' '+document.cookie.length;document.title=t;";
static void vb_pick_close(int choose){
  int k=vb_pick_sel;vb_pick_on=0;
  if(vb_pick_kind==1){
    if(choose&&k==0&&!vb_pick_dis[0]){vb_js_run(VB_JS_COOKIES_DEL);uilog("UI_COOKIES delete");}
    vb_ui_close();return;
  }
  if(choose&&k>=0&&k<vb_pick_n&&!vb_pick_dis[k]){
    char js[400];snprintf(js,sizeof js,"var s=document.querySelectorAll('select')[%d];if(s){s.selectedIndex=%d;"
      "s.dispatchEvent(new Event('input',{bubbles:true}));s.dispatchEvent(new Event('change',{bubbles:true}));}",vb_pick_idx,k);
    vb_js_run(js);uilog("UI_PICK chose %d \"%s\"",k,vb_pick_txt[k]);
  }else uilog("UI_PICK cancel");
  vb_ui_close();
}
#define PK_W 520
#define PK_RH 40
#define PK_VIS 9
static void vb_pick_render(void){
  int vis=vb_pick_n<PK_VIS?vb_pick_n:PK_VIS;
  if(vb_pick_sel<vb_pick_top)vb_pick_top=vb_pick_sel;if(vb_pick_sel>=vb_pick_top+vis)vb_pick_top=vb_pick_sel-vis+1;
  int h=vis*PK_RH+64,x=(UW-PK_W)/2,y=(HELP_Y-h)/2;
  ui_rrect(x-1,y-1,PK_W+2,h+2,14,RGB(60,64,67),255);ui_rrect(x,y,PK_W,h,14,RGB(41,42,45),255);
  ui_text(&F_B,x+20,y+12,vb_pick_title,RGB(232,234,237),PK_W-40);
  for(int i=0;i<vis;i++){
    int k=vb_pick_top+i,ry=y+52+i*PK_RH;
    if(k==vb_pick_sel)ui_fill(x,ry,PK_W,PK_RH,RGB(60,64,67),255);
    uint32_t c=vb_pick_dis[k]?RGB(110,114,118):RGB(232,234,237);
    if(vb_pick_kind==1){ui_icon(k==0?&I_CLOSE:&I_COOKIE,x+16,ry+(PK_RH-(k==0?18:22))/2,k==0&&!vb_pick_dis[0]?RGB(242,139,130):RGB(154,160,166));
      ui_text(&F_M,x+48,ry+7,vb_pick_txt[k],k==0&&!vb_pick_dis[0]?RGB(242,139,130):c,PK_W-70);continue;}
    if(k==vb_pick_cur){ui_disc(x+26.f,ry+PK_RH/2.f,8,RGB(138,180,248),255);ui_disc(x+26.f,ry+PK_RH/2.f,4,RGB(41,42,45),255);}
    else ui_disc(x+26.f,ry+PK_RH/2.f,8,RGB(154,160,166),255),ui_disc(x+26.f,ry+PK_RH/2.f,6,k==vb_pick_sel?RGB(60,64,67):RGB(41,42,45),255);
    ui_text(&F_M,x+48,ry+7,vb_pick_txt[k],c,PK_W-70);
  }
  if(vb_pick_n>vis){int th=vis*PK_RH,bh=th*vis/vb_pick_n,by=y+52+th*vb_pick_top/vb_pick_n;ui_rrect(x+PK_W-8,by,4,bh,2,RGB(95,99,104),255);}
  ui_fill(0,HELP_Y,UW,UH-HELP_Y,RGB(32,33,36),255);ui_fill(0,HELP_Y,UW,1,RGB(60,64,67),255);
  int hx=16,hy=HELP_Y+7;uint32_t hc=RGB(189,193,198);
  hx+=ui_hint(hx,hy,&G_CROSS,NULL,L_("Escolher","Choose"),hc);hx+=ui_hint(hx,hy,&G_UP,&G_DOWN,L_("Mover","Move"),hc);
  ui_hint(hx,hy,&G_CIRCLE,NULL,L_("Cancelar","Cancel"),hc);
}
static void vb_pick_pad(uint32_t dn,uint32_t step,const SceTouchData*td){
  static int touching=0;static float ty0,tx0;
  if(step&SCE_CTRL_UP&&vb_pick_sel>0){vb_pick_sel--;vb_ui_dirty=1;}
  if(step&SCE_CTRL_DOWN&&vb_pick_sel<vb_pick_n-1){vb_pick_sel++;vb_ui_dirty=1;}
  if(step&SCE_CTRL_LEFT){vb_pick_sel-=PK_VIS;if(vb_pick_sel<0)vb_pick_sel=0;vb_ui_dirty=1;}
  if(step&SCE_CTRL_RIGHT){vb_pick_sel+=PK_VIS;if(vb_pick_sel>=vb_pick_n)vb_pick_sel=vb_pick_n-1;vb_ui_dirty=1;}
  if(dn&SCE_CTRL_CROSS){vb_pick_close(1);return;}
  if(dn&(SCE_CTRL_CIRCLE|SCE_CTRL_START)){vb_pick_close(0);return;}
  if(td){
    if(td->reportNum>0){if(!touching){touching=1;tx0=td->report[0].x*0.5f;ty0=td->report[0].y*0.5f;}}
    else if(touching){touching=0;
      int vis=vb_pick_n<PK_VIS?vb_pick_n:PK_VIS,h=vis*PK_RH+64,x=(UW-PK_W)/2,y=(HELP_Y-h)/2;
      if(tx0<x||tx0>=x+PK_W||ty0<y||ty0>=y+h){vb_pick_close(0);return;}
      int i=((int)ty0-y-52)/PK_RH;if(ty0>=y+52&&i>=0&&i<vis){vb_pick_sel=vb_pick_top+i;vb_pick_close(1);}}
  }
}

/* ---------------- cookies of the site in the tab ----------------
 * What page scripts see (document.cookie: HttpOnly cookies are not listed);
 * the first row deletes them. "Apagar cookies" in Settings removes every
 * Cookies database when the browser starts again. */
static const char VB_JS_COOKIES[]=
  "var t=document.title;document.title=String.fromCharCode(57344)+'VBK'+location.hostname+String.fromCharCode(57345)+document.cookie.split('; ').join(String.fromCharCode(57345));document.title=t;";
static void vb_cookie_ask(void){vb_js_run(VB_JS_COOKIES);}
static void vb_cookie_open(const char*r){
  const char*p=strchr(r,'\n');char host[64];int hl=p?(int)(p-r):(int)strlen(r);if(hl>63)hl=63;memcpy(host,r,(size_t)hl);host[hl]=0;
  int n=1;
  while(p&&n<PK_MAX){p++;const char*e=strchr(p,'\n');int len=e?(int)(e-p):(int)strlen(p);
    if(len>0){if(len>(int)sizeof vb_pick_txt[0]-1)len=(int)sizeof vb_pick_txt[0]-1;memcpy(vb_pick_txt[n],p,(size_t)len);vb_pick_txt[n][len]=0;vb_pick_dis[n]=1;n++;}
    p=e;}
  if(n>1){snprintf(vb_pick_txt[0],sizeof vb_pick_txt[0],L_("Apagar os %d cookies deste site","Delete this site's %d cookies"),n-1);vb_pick_dis[0]=0;}
  else{vb_scpy(vb_pick_txt[0],L_("Nenhum cookie visível para este site","No cookies visible to this site"),sizeof vb_pick_txt[0]);vb_pick_dis[0]=1;}
  vb_pick_kind=1;snprintf(vb_pick_title,sizeof vb_pick_title,"Cookies  ·  %s",host);
  vb_pick_n=n;vb_pick_cur=-1;vb_pick_sel=0;vb_pick_top=0;vb_pick_on=1;vb_ui_page=0;vb_ui_dirty=1;vb_ui_open=1;
  uilog("UI_COOKIES host=%s visible=%d",host,n-1);
}
static void vb_cookie_deleted(const char*r){
  int n=atoi(r);const char*s=strchr(r,' ');int left=s?atoi(s+1):0;
  char t[96];snprintf(t,sizeof t,left?L_("%d cookies apagados (alguns o site protege)","%d cookies deleted (the site protects some)"):L_("%d cookies apagados","%d cookies deleted"),n);
  vb_toast(t);uilog("UI_COOKIES deleted=%d left_len=%d",n,left);
}
#define VB_CLEAR_COOKIES_FLAG "ux0:data/vitabrowser/clear_cookies35"
/* at start-up, before the engine opens them */
static void vb_cookies_clear_pending(void){
  SceIoStat st;if(sceIoGetstat(VB_CLEAR_COOKIES_FLAG,&st)<0)return;
  int n=0;SceUID d=sceIoDopen("ux0:data/vitabrowser/cobalt27/files");
  if(d>=0){SceIoDirent e;
    while(sceIoDread(d,&e)>0){if(e.d_name[0]=='.')continue;
      char p[300];snprintf(p,sizeof p,"ux0:data/vitabrowser/cobalt27/files/%s/Cookies",e.d_name);if(sceIoRemove(p)>=0)n++;
      snprintf(p,sizeof p,"ux0:data/vitabrowser/cobalt27/files/%s/Cookies-journal",e.d_name);sceIoRemove(p);}
    sceIoDclose(d);}
  sceIoRemove(VB_CLEAR_COOKIES_FLAG);
  uilog("UI_COOKIES cleared_at_start databases=%d",n);
}

/* ---------------- JS dialogs ---------------- */
#define VB_DLG_PORT 47231
static const char VB_JS_DIALOGS[]=
  "if(window.__vbdlg)return;window.__vbdlg=1;"
  "function V(t,m,d){try{var x=new XMLHttpRequest();x.open('POST','http://127.0.0.1:47231/'+t,false);"
  "x.setRequestHeader('Content-Type','text/plain');x.send(String(m==null?'':m)+String.fromCharCode(1)+String(d==null?'':d));"
  "return x.status==200?x.responseText:null}catch(e){return null}}"
  "window.alert=function(m){V('a',m,'')};"
  "window.confirm=function(m){return V('c',m,'')=='1'};"
  "window.prompt=function(m,d){var r=V('p',m,d);return r&&r.charAt(0)=='1'?r.substr(1):null};";
/* request from the server thread to the input thread, all with atomics:
   0 idle, 1 asked, 2 shown, 3 answered */
static volatile int vb_dlg_st=0;static char vb_dlg_type;static char vb_dlg_msg[1024],vb_dlg_def[512],vb_dlg_ans[1100];
volatile int vb_msg_active=0;
static void vb_dlg_answer(const char*a){vb_scpy(vb_dlg_ans,a,sizeof vb_dlg_ans);__atomic_store_n(&vb_dlg_st,3,__ATOMIC_RELEASE);}
static int vb_dlg_sendall(int s,const char*b,int n){while(n>0){int r=sceNetSend(s,b,(unsigned)n,0);if(r<=0)return 0;b+=r;n-=r;}return 1;}
static void vb_dlg_serve(int c){
  static char req[6144];int n=0,hl=-1,cl=0;
  while(n<(int)sizeof req-1){
    int r=sceNetRecv(c,req+n,(unsigned)(sizeof req-1-n),0);if(r<=0)break;n+=r;req[n]=0;
    if(hl<0){char*e=strstr(req,"\r\n\r\n");if(e){hl=(int)(e-req)+4;char*l=strstr(req,"Content-Length:");if(!l)l=strstr(req,"content-length:");cl=l?atoi(l+15):0;}}
    if(hl>=0&&n>=hl+cl)break;
  }
  static const char cors[]="Access-Control-Allow-Origin: *\r\nAccess-Control-Allow-Methods: POST, OPTIONS\r\nAccess-Control-Allow-Headers: *\r\n"
    "Access-Control-Allow-Private-Network: true\r\nConnection: close\r\n";
  char hd[400];
  if(hl<0){return;}
  if(!strncmp(req,"OPTIONS",7)){int k=snprintf(hd,sizeof hd,"HTTP/1.1 204 No Content\r\n%sContent-Length: 0\r\n\r\n",cors);vb_dlg_sendall(c,hd,k);return;}
  char t=req[0]=='P'&&req[5]=='/'?req[6]:'a';
  const char*body=req+hl;int bl=n-hl;if(bl<0)bl=0;
  const char*sep=memchr(body,1,(size_t)bl);int ml=sep?(int)(sep-body):bl;
  if(ml>(int)sizeof vb_dlg_msg-1)ml=(int)sizeof vb_dlg_msg-1;memcpy(vb_dlg_msg,body,(size_t)ml);vb_dlg_msg[ml]=0;
  vb_dlg_def[0]=0;if(sep){int dl=bl-ml-1;if(dl>(int)sizeof vb_dlg_def-1)dl=(int)sizeof vb_dlg_def-1;if(dl>0){memcpy(vb_dlg_def,sep+1,(size_t)dl);vb_dlg_def[dl]=0;}}
  vb_dlg_type=t;uilog("UI_DIALOG %c \"%.80s\"",t,vb_dlg_msg);
  __atomic_store_n(&vb_dlg_st,1,__ATOMIC_RELEASE);
  for(int w=0;__atomic_load_n(&vb_dlg_st,__ATOMIC_ACQUIRE)!=3&&w<600*20;w++)sceKernelDelayThread(50000);
  if(__atomic_load_n(&vb_dlg_st,__ATOMIC_ACQUIRE)!=3)vb_scpy(vb_dlg_ans,"0",sizeof vb_dlg_ans);
  int bn=(int)strlen(vb_dlg_ans);
  int k=snprintf(hd,sizeof hd,"HTTP/1.1 200 OK\r\n%sContent-Type: text/plain; charset=utf-8\r\nContent-Length: %d\r\n\r\n",cors,bn);
  vb_dlg_sendall(c,hd,k);vb_dlg_sendall(c,vb_dlg_ans,bn);
  uilog("UI_DIALOG answer %c \"%.60s\"",t,vb_dlg_ans);
  __atomic_store_n(&vb_dlg_st,0,__ATOMIC_RELEASE);
}
static int vb_dlg_thread(SceSize a,void*p){
  (void)a;(void)p;
  int s=sceNetSocket("vb_dialog",SCE_NET_AF_INET,SCE_NET_SOCK_STREAM,0);
  if(s<0){uilog("UI_DIALOG socket rc=0x%08x",(unsigned)s);return 0;}
  int one=1;sceNetSetsockopt(s,SCE_NET_SOL_SOCKET,SCE_NET_SO_REUSEADDR,&one,sizeof one);
  SceNetSockaddrIn ad;memset(&ad,0,sizeof ad);ad.sin_len=sizeof ad;ad.sin_family=SCE_NET_AF_INET;ad.sin_port=sceNetHtons(VB_DLG_PORT);ad.sin_addr.s_addr=sceNetHtonl(0x7f000001);
  int r=sceNetBind(s,(SceNetSockaddr*)&ad,sizeof ad);int l=r>=0?sceNetListen(s,4):r;
  uilog("UI_DIALOG server bind=0x%08x listen=0x%08x port=%d",(unsigned)r,(unsigned)l,VB_DLG_PORT);
  if(r<0||l<0){sceNetSocketClose(s);return 0;}
  for(;;){
    SceNetSockaddrIn from;unsigned fl=sizeof from;int c=sceNetAccept(s,(SceNetSockaddr*)&from,&fl);
    if(c<0){sceKernelDelayThread(100000);continue;}
    vb_dlg_serve(c);sceNetSocketClose(c);
  }
  return 0;
}
static void vb_dlg_start(void){
  SceUID th=sceKernelCreateThread("VbDialog",vb_dlg_thread,0x10000100+30,64*1024,0,0,NULL);
  if(th>=0)sceKernelStartThread(th,0,NULL);else uilog("UI_DIALOG thread rc=0x%08x",(unsigned)th);
}
/* input thread: opens the Vita dialog for a waiting request (1 = opened) */
static int vb_dlg_poll(void){
  if(__atomic_load_n(&vb_dlg_st,__ATOMIC_ACQUIRE)!=1)return 0;
  __atomic_store_n(&vb_dlg_st,2,__ATOMIC_RELEASE);
  if(vb_ui_open)vb_ui_close();
  if(vb_dlg_type=='p'){if(!vb_ime_open_text(vb_dlg_def,4))vb_dlg_answer("0");return 1;}
  static SceMsgDialogUserMessageParam um;static SceMsgDialogParam mp;static char msg[520];
  vb_scpy(msg,vb_dlg_msg[0]?vb_dlg_msg:" ",sizeof msg);
  memset(&um,0,sizeof um);um.buttonType=vb_dlg_type=='c'?SCE_MSG_DIALOG_BUTTON_TYPE_OK_CANCEL:SCE_MSG_DIALOG_BUTTON_TYPE_OK;um.msg=(SceChar8*)msg;
  sceMsgDialogParamInit(&mp);mp.mode=SCE_MSG_DIALOG_MODE_USER_MSG;mp.userMsgParam=&um;
  int r=sceMsgDialogInit(&mp);
  uilog("UI_DIALOG open %c rc=0x%08x",vb_dlg_type,(unsigned)r);
  if(r<0){vb_dlg_answer(vb_dlg_type=='a'?"1":"0");return 1;}
  vb_msg_active=1;return 1;
}
/* input thread, while the Vita message dialog is up */
static void vb_dlg_msg_finish(void);
static int vb_msg_poll(void){if(sceMsgDialogGetStatus()==SCE_COMMON_DIALOG_STATUS_FINISHED){vb_dlg_msg_finish();return 1;}return 0;}
static void vb_dlg_msg_finish(void){
  SceMsgDialogResult res;memset(&res,0,sizeof res);int r=sceMsgDialogGetResult(&res);sceMsgDialogTerm();vb_msg_active=0;
  int ok=r>=0&&res.buttonId==SCE_MSG_DIALOG_BUTTON_ID_OK;
  uilog("UI_DIALOG closed rc=0x%08x button=%d",(unsigned)r,(int)res.buttonId);
  vb_dlg_answer(vb_dlg_type=='a'||ok?"1":"0");
}
/* prompt text from the Vita keyboard (vb_ui_ime_result, purpose 4) */
static void vb_dlg_prompt_result(int entered,const char*u8){
  if(!entered){vb_dlg_answer("0");return;}
  char a[1100];snprintf(a,sizeof a,"1%s",u8);vb_dlg_answer(a);
}

/* always: CSS animations and transitions cut to ~0 (fewer repaints on the
   Vita); the end events still fire, so pages that wait for them go on */
static const char VB_JS_CALM[]=
  "if(document.getElementById('__vbrm'))return;var s=document.createElement('style');s.id='__vbrm';"
  "s.textContent='*,*::before,*::after{animation-duration:.01ms!important;animation-iteration-count:1!important;"
  "transition-duration:.01ms!important;transition-delay:0s!important;scroll-behavior:auto!important}';"
  "(document.head||document.documentElement).appendChild(s);";
/* lite mode: links to CNN/NPR (also behind DuckDuckGo's /l/?uddg=
   redirect) open the simple version; same map as vb_lite_rewrite */
static const char VB_JS_LITE[]=
  "if(window.__vblite)return;window.__vblite=1;"
  "document.addEventListener('click',function(e){var a=e.target&&e.target.closest&&e.target.closest('a[href]');if(!a)return;"
  "var u;try{u=new URL(a.href)}catch(x){return}"
  "if(/duckduckgo\\.com$/.test(u.hostname)&&u.pathname.indexOf('/l/')==0&&u.searchParams.get('uddg')){try{u=new URL(u.searchParams.get('uddg'))}catch(x){return}}"
  "var h=u.hostname,n=null,m;"
  "if(0){}"
  "else if((h=='www.cnn.com'||h=='cnn.com'||h=='edition.cnn.com')&&u.pathname=='/')n='lite.cnn.com';"
  "else if((h=='www.npr.org'||h=='npr.org')&&u.pathname=='/')n='text.npr.org';"
  "if(n){u.hostname=n}if(n||u.href!=a.href)a.href=u.href},true);";
static void vb_page_helpers(int dl){
  static char js[8192];int n=0;
  n+=snprintf(js+n,sizeof js-n,"(function(){%s})();",VB_JS_CALM);
  if(vb_set[S_LITE])n+=snprintf(js+n,sizeof js-n,"(function(){%s})();",VB_JS_LITE);
  if(dl)n+=snprintf(js+n,sizeof js-n,"(function(){%s})();",VB_JS_DLHOOK);
  n+=snprintf(js+n,sizeof js-n,"(function(){%s})();(function(){%s})();",VB_JS_SELHOOK,VB_JS_DIALOGS);
  vb_js_run(js);
}
