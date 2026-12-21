/* Stage 35 browser features over the page (included by stage35_ui.inc after
 * stage35_pages.inc):
 *  - new tab page (chrome://newtab/): an HTML page built here from the search
 *    engine, the favorites and the most visited sites, loaded as a data: URL;
 *    it is also the start page;
 *  - favorites (ux0:data/vitabrowser/favorites35.txt), star in the omnibox;
 *  - reopen closed tab (last 10 closed tabs, in RAM);
 *  - page zoom per site (CSS zoom, ux0:data/vitabrowser/zoom35.txt);
 *  - find in page (window.find, count by text search);
 *  - QR code of the address (byte mode, ECC M, versions 1-10);
 *  - the Chrome-style "⋮" menu that reaches all of them. */
#include <math.h>
static int vb_ime_open_text(const char*init,int purpose);
static void vb_ui_close(void);

/* ---------------- favorites ---------------- */
#define VB_FAV_FILE "ux0:data/vitabrowser/favorites35.txt"
#define VB_FAV_MAX 60
typedef struct{char url[300];char title[96];}vb_fav_t;
static vb_fav_t vb_favs[VB_FAV_MAX];static volatile int vb_fav_n=0,vb_fav_dirty=0;
static int vb_fav_find(const char*url){for(int i=0;i<vb_fav_n;i++)if(!strcmp(vb_favs[i].url,url))return i;return -1;}
static void vb_fav_save(void){
  static char b[VB_FAV_MAX*400];int n=0;
  st_lock();for(int i=0;i<vb_fav_n;i++)n+=snprintf(b+n,sizeof b-n,"%s\t%s\n",vb_favs[i].url,vb_favs[i].title);st_unlock();
  sceIoMkdir("ux0:data/vitabrowser",0777);vb_write_file(VB_FAV_FILE,b,n);
}
static void vb_fav_load(void){
  static char b[VB_FAV_MAX*400+1];SceUID f=sceIoOpen(VB_FAV_FILE,SCE_O_RDONLY,0);if(f<0)return;
  int n=sceIoRead(f,b,sizeof b-1);sceIoClose(f);if(n<=0)return;b[n]=0;int k=0;
  for(char*p=b;*p&&k<VB_FAV_MAX;){char*e=strchr(p,'\n');if(e)*e=0;char*t=strchr(p,'\t');
    if(t){*t++=0;if(!strncmp(p,"http",4)){vb_scpy(vb_favs[k].url,p,sizeof vb_favs[k].url);vb_scpy(vb_favs[k].title,t,sizeof vb_favs[k].title);k++;}}
    if(!e)break;p=e+1;}
  vb_fav_n=k;
}
/* adds or removes the page; returns 1 when it is now a favorite */
static int vb_fav_toggle(const char*url,const char*title){
  if(strncmp(url,"http",4)||strlen(url)>=sizeof vb_favs[0].url)return 0;
  int on;st_lock();int i=vb_fav_find(url);
  if(i>=0){memmove(&vb_favs[i],&vb_favs[i+1],sizeof(vb_fav_t)*(vb_fav_n-i-1));vb_fav_n--;on=0;}
  else{if(vb_fav_n==VB_FAV_MAX){memmove(&vb_favs[0],&vb_favs[1],sizeof(vb_fav_t)*(VB_FAV_MAX-1));vb_fav_n--;}
    vb_scpy(vb_favs[vb_fav_n].url,url,sizeof vb_favs[0].url);vb_scpy(vb_favs[vb_fav_n].title,title&&title[0]?title:url,sizeof vb_favs[0].title);vb_fav_n++;on=1;}
  st_unlock();vb_fav_dirty=1;
  vb_toast(on?L_("Adicionado aos favoritos","Added to favorites"):L_("Removido dos favoritos","Removed from favorites"));
  uilog("UI_FAV %s %s",on?"add":"remove",url);return on;
}
static void vb_fav_del(int i){st_lock();if(i>=0&&i<vb_fav_n){memmove(&vb_favs[i],&vb_favs[i+1],sizeof(vb_fav_t)*(vb_fav_n-i-1));vb_fav_n--;}st_unlock();vb_fav_dirty=1;}

/* ---------------- closed tabs ---------------- */
#define VB_CLOSED_MAX 10
static struct{char url[400];char title[96];}vb_closed[VB_CLOSED_MAX];static int vb_closed_n=0;
static void vb_closed_push(const char*url,const char*title){
  if(!url[0]||vb_is_ntp(url))return;
  if(vb_closed_n==VB_CLOSED_MAX){memmove(&vb_closed[0],&vb_closed[1],sizeof vb_closed[0]*(VB_CLOSED_MAX-1));vb_closed_n--;}
  vb_scpy(vb_closed[vb_closed_n].url,url,sizeof vb_closed[0].url);vb_scpy(vb_closed[vb_closed_n].title,title,sizeof vb_closed[0].title);vb_closed_n++;
}

/* ---------------- zoom per site ---------------- */
#define VB_ZOOM_FILE "ux0:data/vitabrowser/zoom35.txt"
#define VB_ZOOM_MAX 40
static const short vb_zoom_steps[]={50,67,75,80,90,100,110,125,150,175,200};
#define VB_NZOOM ((int)(sizeof vb_zoom_steps/sizeof vb_zoom_steps[0]))
static struct{char host[64];short pct;}vb_zooms[VB_ZOOM_MAX];static int vb_zoom_n=0;static volatile int vb_zoom_dirty=0;
static int vb_zoom_get(const char*url){char h[96];vb_host_of(url,h,sizeof h);for(int i=0;i<vb_zoom_n;i++)if(!strcmp(vb_zooms[i].host,h))return vb_zooms[i].pct;return 100;}
static void vb_zoom_apply(int pct){
  char js[160];snprintf(js,sizeof js,"document.documentElement.style.zoom='%d%%'",pct);vb_js_run(js);
}
static void vb_zoom_set(const char*url,int pct){
  char h[96];vb_host_of(url,h,sizeof h);if(!h[0]||strlen(h)>=sizeof vb_zooms[0].host)return;
  int i=0;for(;i<vb_zoom_n;i++)if(!strcmp(vb_zooms[i].host,h))break;
  if(pct==100){if(i<vb_zoom_n){memmove(&vb_zooms[i],&vb_zooms[i+1],sizeof vb_zooms[0]*(vb_zoom_n-i-1));vb_zoom_n--;}}
  else{if(i==vb_zoom_n){if(vb_zoom_n==VB_ZOOM_MAX){memmove(&vb_zooms[0],&vb_zooms[1],sizeof vb_zooms[0]*(VB_ZOOM_MAX-1));vb_zoom_n--;i=vb_zoom_n;}
      vb_scpy(vb_zooms[i].host,h,sizeof vb_zooms[0].host);vb_zoom_n++;}
    vb_zooms[i].pct=(short)pct;}
  vb_zoom_dirty=1;vb_zoom_apply(pct);uilog("UI_ZOOM %s %d%%",h,pct);
}
static void vb_zoom_step(int d){
  const char*u=vb_tabs[vb_cur].url;int z=vb_zoom_get(u),k=0;
  for(int i=0;i<VB_NZOOM;i++)if(vb_zoom_steps[i]<=z)k=i;
  k+=d;if(k<0)k=0;if(k>=VB_NZOOM)k=VB_NZOOM-1;vb_zoom_set(u,vb_zoom_steps[k]);
  char t[48];snprintf(t,sizeof t,"Zoom %d%%",vb_zoom_steps[k]);vb_toast(t);
}
/* pinch on the front screen (input thread) */
static int vb_pinch_base(void){return vb_zoom_get(vb_tabs[vb_cur].url);}
static int vb_pinch_snap(float z){int b=vb_zoom_steps[0];for(int i=0;i<VB_NZOOM;i++)if(fabsf(vb_zoom_steps[i]-z)<fabsf(b-z))b=vb_zoom_steps[i];return b;}
static int vb_pinch_show(int base,float ratio){
  if(strncmp(vb_tabs[vb_cur].url,"http",4))return 0;
  static int last=0;int z=vb_pinch_snap(base*ratio);
  if(z!=last){last=z;char t[48];snprintf(t,sizeof t,"Zoom %d%%",z);vb_toast(t);}
  return z;
}
static void vb_pinch_apply(int pct){if(!strncmp(vb_tabs[vb_cur].url,"http",4)){vb_zoom_set(vb_tabs[vb_cur].url,pct);uilog("UI_PINCH zoom=%d",pct);}}
static void vb_zoom_save(void){
  char b[VB_ZOOM_MAX*80];int n=0;for(int i=0;i<vb_zoom_n;i++)n+=snprintf(b+n,sizeof b-n,"%s\t%d\n",vb_zooms[i].host,vb_zooms[i].pct);
  vb_write_file(VB_ZOOM_FILE,b,n);
}
static void vb_zoom_load(void){
  char b[VB_ZOOM_MAX*80+1];SceUID f=sceIoOpen(VB_ZOOM_FILE,SCE_O_RDONLY,0);if(f<0)return;
  int n=sceIoRead(f,b,sizeof b-1);sceIoClose(f);if(n<=0)return;b[n]=0;int k=0;
  for(char*p=b;*p&&k<VB_ZOOM_MAX;){char*e=strchr(p,'\n');if(e)*e=0;char*t=strchr(p,'\t');
    if(t){*t++=0;int z=atoi(t);if(z>=25&&z<=300&&strlen(p)<sizeof vb_zooms[0].host){vb_scpy(vb_zooms[k].host,p,sizeof vb_zooms[0].host);vb_zooms[k].pct=(short)z;k++;}}
    if(!e)break;p=e+1;}
  vb_zoom_n=k;
}

/* ---------------- find in page ---------------- */
static volatile int vb_find_on=0,vb_find_n=-1,vb_find_i=0;static char vb_find_s[64];
static void vb_js_str(char*o,int cap,const char*s){ /* JS string literal body, quotes escaped */
  int n=0;for(;*s&&n+3<cap;s++){unsigned char c=(unsigned char)*s;if(c=='\''||c=='\\'){o[n++]='\\';o[n++]=(char)c;}else if(c>=0x20)o[n++]=(char)c;}o[n]=0;
}
static void vb_find_go(int back){
  char q[140],js[600];vb_js_str(q,sizeof q,vb_find_s);
  snprintf(js,sizeof js,"var q='%s';if(!window.find(q,false,%s,true)){window.getSelection().removeAllRanges();window.find(q,false,%s,true);}"
    "var r=window.getSelection();if(r.rangeCount){var e=r.getRangeAt(0).startContainer.parentElement;if(e&&e.scrollIntoView)e.scrollIntoView({block:'center'});}",
    q,back?"true":"false",back?"true":"false");
  vb_js_run(js);
}
static void vb_find_start(const char*s){
  vb_scpy(vb_find_s,s,sizeof vb_find_s);vb_find_on=1;vb_find_n=-1;vb_find_i=1;vb_hud_dirty=1;vb_ui_redraw=1;
  char q[140],js[700];vb_js_str(q,sizeof q,s);
  snprintf(js,sizeof js,"var q='%s'.toLowerCase(),b=(document.body&&document.body.innerText||'').toLowerCase(),n=0,i=0;"
    "if(q)while((i=b.indexOf(q,i))>=0){n++;i+=q.length;}"
    "var t=document.title;document.title=String.fromCharCode(57344)+'VBF'+n;document.title=t;"
    "window.getSelection().removeAllRanges();if(n)window.find('%s',false,false,true);"
    "var r=window.getSelection();if(r.rangeCount){var e=r.getRangeAt(0).startContainer.parentElement;if(e&&e.scrollIntoView)e.scrollIntoView({block:'center'});}",q,q);
  vb_js_run(js);uilog("UI_FIND start \"%s\"",s);
}
static void vb_find_result(const char*r){vb_find_n=atoi(r);if(vb_find_n<=0)vb_find_i=0;vb_hud_dirty=1;vb_ui_redraw=1;uilog("UI_FIND count=%d",vb_find_n);}
static void vb_find_next(int d){
  if(vb_find_n<=0)return;vb_find_i+=d;if(vb_find_i>vb_find_n)vb_find_i=1;if(vb_find_i<1)vb_find_i=vb_find_n;
  vb_find_go(d<0);vb_hud_dirty=1;vb_ui_redraw=1;
}
static void vb_find_stop(void){vb_find_on=0;vb_js_run("window.getSelection().removeAllRanges()");vb_hud_dirty=1;vb_ui_redraw=1;}
/* drawn on the HUD canvas */
static void vb_find_hud(int y){
  char t[120];
  if(vb_find_n<0)snprintf(t,sizeof t,"\"%s\"  ·  %s",vb_find_s,L_("procurando","searching"));
  else if(vb_find_n==0)snprintf(t,sizeof t,"\"%s\"  ·  %s",vb_find_s,L_("nenhum resultado","no results"));
  else snprintf(t,sizeof t,"\"%s\"  ·  %d / %d",vb_find_s,vb_find_i,vb_find_n);
  int tw=ui_text_w(&F_M,t),hw=ui_text_w(&F_S,L_("Anterior","Previous"))+ui_text_w(&F_S,L_("Próximo","Next"))+ui_text_w(&F_S,L_("Fechar","Close"))+130;
  int w=24+20+8+tw+24+hw+20,x=(UW-w)/2;
  ui_rrect(x,y,w,38,19,RGB(32,33,36),240);
  ui_icon(&I_M_FIND,x+16,y+9,RGB(138,180,248));
  ui_text(&F_M,x+44,y+6,t,RGB(240,240,240),tw+4);
  int hx=x+44+tw+24,hy=y+8;uint32_t hc=RGB(200,202,206);
  hx+=ui_hint(hx,hy,&G_L,NULL,L_("Anterior","Previous"),hc);hx+=ui_hint(hx,hy,&G_R,NULL,L_("Próximo","Next"),hc);ui_hint(hx,hy,&G_CIRCLE,NULL,L_("Fechar","Close"),hc);
}

/* ---------------- QR code (byte mode, ECC M, version 1..10) ---------------- */
#define QR_MAXV 10
#define QR_MAXS (QR_MAXV*4+17)
static unsigned char qr_m[QR_MAXS][QR_MAXS],qr_f[QR_MAXS][QR_MAXS];static int qr_size=0;
static const signed char qr_ecc[QR_MAXV+1]={-1,10,16,26,18,24,16,18,22,22,26};
static const signed char qr_blocks[QR_MAXV+1]={-1,1,1,1,2,2,4,4,4,5,5};
static int qr_raw_modules(int v){int r=(16*v+128)*v+64;if(v>=2){int na=v/7+2;r-=(25*na-10)*na-55;if(v>=7)r-=36;}return r;}
static unsigned qr_mul(unsigned x,unsigned y){unsigned z=0;for(int i=7;i>=0;i--){z=(z<<1)^((z>>7)*0x11D);z^=((y>>i)&1)*x;}return z&0xFF;}
static void qr_set(int x,int y,int on){qr_m[y][x]=(unsigned char)on;qr_f[y][x]=1;}
static void qr_rs(const unsigned char*d,int n,int deg,unsigned char*out){
  unsigned char div[32];memset(div,0,sizeof div);div[deg-1]=1;unsigned root=1;
  for(int i=0;i<deg;i++){for(int j=0;j<deg;j++){div[j]=(unsigned char)qr_mul(div[j],root);if(j+1<deg)div[j]^=div[j+1];}root=qr_mul(root,2);}
  memset(out,0,(size_t)deg);
  for(int k=0;k<n;k++){unsigned f=d[k]^out[0];memmove(out,out+1,(size_t)deg-1);out[deg-1]=0;for(int i=0;i<deg;i++)out[i]^=(unsigned char)qr_mul(div[i],f);}
}
static int qr_make(const char*text){
  int len=(int)strlen(text),v=1;
  for(;v<=QR_MAXV;v++){int cap=qr_raw_modules(v)/8-qr_ecc[v]*qr_blocks[v];int bits=4+(v<10?8:16)+8*len;if(bits<=cap*8)break;}
  if(v>QR_MAXV)return 0;
  int size=v*4+17;qr_size=size;memset(qr_m,0,sizeof qr_m);memset(qr_f,0,sizeof qr_f);
  /* function patterns */
  for(int i=0;i<size;i++){qr_set(6,i,i%2==0);qr_set(i,6,i%2==0);}
  int fp[3][2]={{3,3},{size-4,3},{3,size-4}};
  for(int k=0;k<3;k++)for(int dy=-4;dy<=4;dy++)for(int dx=-4;dx<=4;dx++){
    int x=fp[k][0]+dx,y=fp[k][1]+dy;if(x<0||y<0||x>=size||y>=size)continue;
    int ad=abs(dx)>abs(dy)?abs(dx):abs(dy);qr_set(x,y,ad!=2&&ad!=4);}
  if(v>=2){int na=v/7+2,step=(v*4+na*2+1)/(na*2-2)*2,pos[8];pos[0]=6;
    for(int i=na-1,p=v*4+10;i>=1;i--,p-=step)pos[i]=p;
    for(int i=0;i<na;i++)for(int j=0;j<na;j++){
      if((i==0&&j==0)||(i==0&&j==na-1)||(i==na-1&&j==0))continue;
      for(int dy=-2;dy<=2;dy++)for(int dx=-2;dx<=2;dx++){int ad=abs(dx)>abs(dy)?abs(dx):abs(dy);qr_set(pos[i]+dx,pos[j]+dy,ad!=1);}}}
  /* reserve format areas (written after masking) */
  for(int i=0;i<9;i++){qr_f[8][i]=1;qr_f[i][8]=1;}
  for(int i=0;i<8;i++){qr_f[8][size-1-i]=1;qr_f[size-1-i][8]=1;}
  if(v>=7){int r=v;for(int i=0;i<12;i++)r=(r<<1)^((r>>11)*0x1F25);long bits=(long)v<<12|r;
    for(int i=0;i<18;i++){int bit=(bits>>i)&1,a=size-11+i%3,b=i/3;qr_set(a,b,bit);qr_set(b,a,bit);}}
  /* data codewords */
  int raw=qr_raw_modules(v)/8,nb=qr_blocks[v],ecl=qr_ecc[v],cap=raw-ecl*nb;
  static unsigned char dat[400];memset(dat,0,sizeof dat);int bl=0;
  #define QR_PUT(val,nbits) do{for(int _i=(nbits)-1;_i>=0;_i--){if(((val)>>_i)&1)dat[bl>>3]|=(unsigned char)(0x80>>(bl&7));bl++;}}while(0)
  QR_PUT(4,4);QR_PUT(len,v<10?8:16);for(int i=0;i<len;i++)QR_PUT((unsigned char)text[i],8);
  int term=cap*8-bl;if(term>4)term=4;bl+=term;bl=(bl+7)&~7;
  for(int pad=0xEC;bl<cap*8;pad^=0xEC^0x11)QR_PUT(pad,8);
  /* blocks + interleave */
  static unsigned char blk[8][160],all[400];int nshort=nb-raw%nb,slen=raw/nb,off=0;
  for(int i=0;i<nb;i++){int dl=slen-ecl+(i<nshort?0:1);memcpy(blk[i],dat+off,(size_t)dl);off+=dl;
    unsigned char e[32];qr_rs(blk[i],dl,ecl,e);int p=dl;if(i<nshort)blk[i][p++]=0;memcpy(blk[i]+p,e,(size_t)ecl);}
  int k=0;for(int i=0;i<=slen;i++)for(int j=0;j<nb;j++)if(i!=slen-ecl||j>=nshort)all[k++]=blk[j][i];
  /* zigzag, mask 0 */
  int bi=0;
  for(int right=size-1;right>=1;right-=2){if(right==6)right=5;
    for(int vert=0;vert<size;vert++)for(int j=0;j<2;j++){
      int x=right-j,up=((right+1)&2)==0,y=up?size-1-vert:vert;if(qr_f[y][x])continue;
      int bit=bi<raw*8?(all[bi>>3]>>(7-(bi&7)))&1:0;bi++;qr_m[y][x]=(unsigned char)(bit^((x+y)%2==0));}}
  /* format: ECC M (00), mask 0 */
  int data=0<<3|0,r=data;for(int i=0;i<10;i++)r=(r<<1)^((r>>9)*0x537);int fb=(data<<10|r)^0x5412;
  for(int i=0;i<=5;i++)qr_set(8,i,(fb>>i)&1);qr_set(8,7,(fb>>6)&1);qr_set(8,8,(fb>>7)&1);qr_set(7,8,(fb>>8)&1);
  for(int i=9;i<15;i++)qr_set(14-i,8,(fb>>i)&1);
  for(int i=0;i<8;i++)qr_set(size-1-i,8,(fb>>i)&1);
  for(int i=8;i<15;i++)qr_set(8,size-15+i,(fb>>i)&1);
  qr_set(8,size-8,1);
  return v;
}

/* ---------------- new tab page ---------------- */
static void vb_ntp_esc(char*o,int cap,const char*s){ /* HTML text */
  int n=0;for(;*s&&n+7<cap;s++){char c=*s;
    if(c=='<'){memcpy(o+n,"&lt;",4);n+=4;}else if(c=='>'){memcpy(o+n,"&gt;",4);n+=4;}else if(c=='&'){memcpy(o+n,"&amp;",5);n+=5;}
    else if(c=='"'){memcpy(o+n,"&quot;",6);n+=6;}else o[n++]=c;}
  o[n]=0;
}
/* builds the data: URL (CrBrowserMain thread) */
static void vb_ntp_build(char*out,int cap){
  static char h[4500];int n=0;int dark=!vb_set[S_THEME];
  const vb_engine_t*e=&vb_engines[vb_set[S_ENGINE]];
  char act[160],par[8]="q";{extern volatile int vb_js_off;vb_scpy(act,(vb_set[S_LITE]||vb_js_off)?VB_LITE_SEARCH:e->search,sizeof act);}
  {char*q=strchr(act,'?');if(q){char*eq=strchr(q,'=');if(eq&&eq-q-1<(int)sizeof par){memcpy(par,q+1,(size_t)(eq-q-1));par[eq-q-1]=0;}*q=0;}}
  n+=snprintf(h+n,sizeof h-n,"<!--vbntp--><html><head><meta charset=utf-8><title>%s</title><style>"
    "body{margin:0;background:%s;color:%s;font-family:sans-serif;text-align:center}"
    ".l{font-size:56px;font-weight:bold;margin:48px 0 20px;letter-spacing:-2px}"
    "form{margin:0 auto;width:640px;display:flex;gap:10px}input{flex:1;min-width:0;box-sizing:border-box;font-size:20px;padding:12px 22px;border-radius:26px;border:1px solid %s;background:%s;color:%s;outline:none}"
    "button{font-size:18px;padding:0 22px;border-radius:26px;border:0;background:#1a73e8;color:#fff;font-weight:bold}"
    ".g{width:820px;margin:34px auto 0;display:flex;flex-wrap:wrap;justify-content:center}"
    ".t{display:block;width:112px;height:104px;margin:6px;text-decoration:none;color:%s;border-radius:12px}"
    ".i{width:52px;height:52px;border-radius:26px;margin:8px auto 8px;line-height:52px;font-size:24px;color:#fff;font-weight:bold}"
    ".n{font-size:13px;white-space:nowrap;overflow:hidden;text-overflow:ellipsis;padding:0 6px}"
    ".h{font-size:13px;color:%s;margin-top:26px}</style></head><body>",
    L_("Nova aba","New tab"),dark?"#202124":"#ffffff",dark?"#e8eaed":"#202124",dark?"#5f6368":"#dadce0",dark?"#303134":"#ffffff",
    dark?"#e8eaed":"#202124",dark?"#e8eaed":"#3c4043",dark?"#9aa0a6":"#5f6368");
  if(vb_set[S_ENGINE]==0)n+=snprintf(h+n,sizeof h-n,"<div class=l><span style=color:#4285f4>G</span><span style=color:#ea4335>o</span>"
    "<span style=color:#fbbc05>o</span><span style=color:#4285f4>g</span><span style=color:#34a853>l</span><span style=color:#ea4335>e</span></div>");
  else n+=snprintf(h+n,sizeof h-n,"<div class=l style=color:#8ab4f8>%s</div>",e->name);
  n+=snprintf(h+n,sizeof h-n,"<form action=\"%s\"><input name=%s placeholder=\"%s\"><button type=submit>%s</button></form><div class=g>",act,par,
    L_("Pesquise ou digite um endereço","Search or type a URL"),L_("Pesquisar","Search"));
  /* tiles: favorites first, then the most visited sites from the history */
  static const char*const pal[6]={"#4285f4","#db4437","#0f9d58","#f4a000","#ab47bc","#00acc1"};
  char seen[12][64];int nt=0;
  st_lock();
  for(int i=vb_fav_n-1;i>=0&&nt<8&&n<(int)sizeof h-900;i--){
    char host[96],t[200],u[320];vb_host_of(vb_favs[i].url,host,sizeof host);vb_ntp_esc(t,sizeof t,vb_favs[i].title);vb_ntp_esc(u,sizeof u,vb_favs[i].url);
    unsigned hh=0;for(const char*p=host;*p;p++)hh=hh*31+(unsigned char)*p;
    n+=snprintf(h+n,sizeof h-n,"<a class=t href=\"%s\"><div class=i style=background:%s>%c</div><div class=n>%s</div></a>",u,pal[hh%6],
      host[0]?(host[0]>='a'&&host[0]<='z'?host[0]-32:host[0]):'?',t);
    vb_scpy(seen[nt++],host,64);
  }
  for(int pass=0;pass<6&&nt<8;pass++){ /* most frequent hosts */
    int best=-1,bc=0;
    for(int i=vb_hg_n-1;i>=0&&i>=vb_hg_n-150;i--){
      char hi[96];vb_host_of(vb_hg[i].url,hi,sizeof hi);int dup=0;for(int s=0;s<nt;s++)if(!strcmp(seen[s],hi))dup=1;if(dup||!hi[0])continue;
      int c=0;for(int j=vb_hg_n-1;j>=0&&j>=vb_hg_n-150;j--){char hj[96];vb_host_of(vb_hg[j].url,hj,sizeof hj);if(!strcmp(hi,hj))c++;}
      if(c>bc){bc=c;best=i;}
    }
    if(best<0||n>=(int)sizeof h-900)break;
    char host[96],t[200],u[320];vb_host_of(vb_hg[best].url,host,sizeof host);
    vb_ntp_esc(t,sizeof t,vb_hg[best].title[0]?vb_hg[best].title:host);
    snprintf(u,sizeof u,"%.*s",(int)(strstr(vb_hg[best].url,host)-vb_hg[best].url+strlen(host)),vb_hg[best].url);
    unsigned hh=0;for(const char*p=host;*p;p++)hh=hh*31+(unsigned char)*p;
    n+=snprintf(h+n,sizeof h-n,"<a class=t href=\"%s/\"><div class=i style=background:%s>%c</div><div class=n>%s</div></a>",u,pal[hh%6],
      host[0]>='a'&&host[0]<='z'?host[0]-32:host[0],t);
    vb_scpy(seen[nt++],host,64);
  }
  st_unlock();
  n+=snprintf(h+n,sizeof h-n,"</div><div class=h>%s</div></body></html>",nt?"":L_("Os sites favoritos e mais visitados aparecem aqui.","Favorite and most visited sites show up here."));
  if(n>(int)sizeof h-1)n=(int)sizeof h-1;
  /* base64: the page starts with "<!--vbntp-->", so the URL starts with VB_NTP_MARK */
  static const char b64[]="ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  int k=snprintf(out,cap,"data:text/html;charset=utf-8;base64,");
  for(int i=0;i<n&&k+5<cap;i+=3){
    unsigned v=(unsigned char)h[i]<<16|(i+1<n?(unsigned char)h[i+1]<<8:0)|(i+2<n?(unsigned char)h[i+2]:0);
    out[k++]=b64[v>>18];out[k++]=b64[(v>>12)&63];out[k++]=i+1<n?b64[(v>>6)&63]:'=';out[k++]=i+2<n?b64[v&63]:'=';
  }
  out[k]=0;
  uilog("UI_NTP html=%d url=%d tiles=%d",n,k,nt);
}
/* ---------------- desktop site (session-wide) ----------------
 * Cobalt 27 has no --user-agent switch and its HTTP User-Agent is built at
 * start-up, so this mode lays the page out 1280 px wide (CSS zoom 75%) and
 * gives the page's scripts a desktop Chrome navigator.userAgent/platform. */
static volatile int vb_desk=0;
static int vb_desktop_on(void){return vb_desk;}
static void vb_page_extras(void){ /* after each load (vb_lstop_note) */
  const char*u=vb_tabs[vb_cur].url;if(strncmp(u,"http",4))return;
  int z=vb_zoom_get(u);if(vb_desk&&z==100)z=75;
  char js[600];int n=0;
  if(z!=100)n+=snprintf(js+n,sizeof js-n,"document.documentElement.style.zoom='%d%%'~",z);
  if(vb_desk)n+=snprintf(js+n,sizeof js-n,"try{var N=navigator,D='Mozilla/5.0 (Windows NT 10.0~ Win64~ x64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/138.0.0.0 Safari/537.36'~"
    "Object.defineProperty(N,'userAgent',{get:function(){return D}})~Object.defineProperty(N,'platform',{get:function(){return 'Win32'}})~"
    "Object.defineProperty(N,'maxTouchPoints',{get:function(){return 0}})}catch(e){}");
  if(!n)return;for(char*c=js;*c;c++)if(*c=='~')*c=';';
  vb_js_run(js);
}
static void vb_desktop_toggle(void){
  vb_desk=!vb_desk;uilog("UI_DESKTOP %d",vb_desk);
  vb_toast(vb_desk?L_("Versão para computador ligada","Desktop site on"):L_("Versão para computador desligada","Desktop site off"));
  vb_ui_reload();
}
/* ---------------- "⋮" menu ---------------- */
enum{MI_NEWTAB,MI_REOPEN,MI_STAR,MI_FIND,MI_ZOOM,MI_DESKTOP,MI_QR,MI_COOKIES,MI_FAVS,MI_HIST,MI_DL,MI_SET,MI_N};
static volatile int vb_pop_open=0,vb_pop_sel=0,vb_qr_on=0;
#define POP_X 600
#define POP_Y 58
#define POP_W 344
#define POP_RH 36
static const char*vb_pop_label(int i){
  switch(i){
    case MI_NEWTAB:return L_("Nova aba","New tab");
    case MI_REOPEN:return L_("Reabrir aba fechada","Reopen closed tab");
    case MI_STAR:return vb_fav_find(vb_tabs[vb_cur].url)>=0?L_("Remover dos favoritos","Remove from favorites"):L_("Adicionar aos favoritos","Add to favorites");
    case MI_FIND:return L_("Localizar na página","Find in page");
    case MI_ZOOM:return "Zoom";
    case MI_DESKTOP:return L_("Versão para computador","Desktop site");
    case MI_QR:return L_("Compartilhar por QR Code","Share with QR code");
    case MI_COOKIES:return L_("Cookies do site","Site cookies");
    case MI_FAVS:return L_("Favoritos","Favorites");
    case MI_HIST:return L_("Histórico","History");
    case MI_DL:return "Downloads";
    default:return L_("Configurações","Settings");
  }
}
static const vb_icon*vb_pop_icon(int i){
  static const vb_icon*const ic[MI_N]={&I_M_NEWTAB,&I_M_RESTORE,&I_M_STAR,&I_M_FIND,&I_M_ZOOM,&I_M_DESKTOP,&I_M_QR,&I_COOKIE,&I_M_BOOKMARKS,&I_M_HISTORY,&I_M_DOWNLOAD,&I_M_SETTINGS};
  return ic[i];
}
static void vb_pop_render(void){
  int h=MI_N*POP_RH+16,y0=POP_Y;
  ui_rrect(POP_X-1,y0-1,POP_W+2,h+2,10,RGB(60,64,67),255);ui_rrect(POP_X,y0,POP_W,h,10,RGB(41,42,45),255);
  for(int i=0;i<MI_N;i++){
    int y=y0+8+i*POP_RH,sel=vb_pop_sel==i;
    int dis=(i==MI_REOPEN&&!vb_closed_n)||((i==MI_STAR||i==MI_FIND||i==MI_ZOOM||i==MI_QR||i==MI_DESKTOP||i==MI_COOKIES)&&strncmp(vb_tabs[vb_cur].url,"http",4));
    if(sel)ui_fill(POP_X,y,POP_W,POP_RH,RGB(60,64,67),255);
    uint32_t c=dis?RGB(110,114,118):RGB(232,234,237);
    const vb_icon*ic=vb_pop_icon(i);if(i==MI_STAR&&vb_fav_find(vb_tabs[vb_cur].url)>=0)ic=&I_STAR_ON;
    ui_icon(ic,POP_X+16,y+(POP_RH-ic->h)/2,i==MI_STAR&&ic==&I_STAR_ON?RGB(138,180,248):c);
    ui_text(&F_M,POP_X+50,y+4,vb_pop_label(i),c,POP_W-70);
    if(i==MI_ZOOM){char z[16];snprintf(z,sizeof z,"%d%%",vb_zoom_get(vb_tabs[vb_cur].url));
      int zx=POP_X+POP_W-130;ui_icon(&I_M_MINUS,zx,y+9,c);ui_text(&F_M,zx+58-ui_text_w(&F_M,z)/2,y+5,z,c,80);ui_icon(&I_M_PLUS,zx+96,y+9,c);}
    if(i==MI_DESKTOP){int on=vb_desktop_on(),bx=POP_X+POP_W-58,by=y+11;
      ui_rrect(bx,by,36,16,8,on?RGB(138,180,248):RGB(95,99,104),255);ui_disc(on?bx+28:bx+8,by+8,10,on?RGB(232,234,237):RGB(189,193,198),255);}
    if(i==MI_REOPEN||i==MI_FIND||i==MI_COOKIES)ui_fill(POP_X+12,y+POP_RH,POP_W-24,1,RGB(70,72,76),255);
  }
}
static void vb_qr_render(void){
  const char*u=vb_tabs[vb_cur].url;
  ui_fill(0,TB_H,UW,HELP_Y-TB_H,RGB(24,25,27),245);
  int v=qr_make(u);
  if(!v){ui_text(&F_B,UW/2-ui_text_w(&F_B,L_("Endereço longo demais para o QR Code","Address too long for a QR code"))/2,200,
    L_("Endereço longo demais para o QR Code","Address too long for a QR code"),RGB(232,234,237),UW);}
  else{
    int q=(HELP_Y-TB_H-110)/(qr_size+8);if(q>9)q=9;int side=(qr_size+8)*q,x0=(UW-side)/2,y0=TB_H+20;
    ui_rrect(x0-6,y0-6,side+12,side+12,14,RGB(255,255,255),255);
    for(int y=0;y<qr_size;y++)for(int x=0;x<qr_size;x++)if(qr_m[y][x])ui_fill(x0+(x+4)*q,y0+(y+4)*q,q,q,RGB(0,0,0),255);
    const char*t=L_("Aponte a câmera do celular para abrir este endereço","Point a phone camera here to open this address");
    ui_text(&F_M,UW/2-ui_text_w(&F_M,t)/2,y0+side+16,t,RGB(232,234,237),UW);
    ui_text(&F_S,UW/2-ui_text_w(&F_S,u)/2>16?UW/2-ui_text_w(&F_S,u)/2:16,y0+side+44,u,RGB(154,160,166),UW-32);
  }
  ui_fill(0,HELP_Y,UW,UH-HELP_Y,RGB(32,33,36),255);ui_fill(0,HELP_Y,UW,1,RGB(60,64,67),255);
  ui_hint(16,HELP_Y+7,&G_CIRCLE,NULL,L_("Voltar","Back"),RGB(189,193,198));
}
static void vb_pg_set(int p);
static void vb_ui_new_tab(void);
static void vb_cookie_ask(void);
static void vb_pop_activate(int dx){
  int i=vb_pop_sel;const char*u=vb_tabs[vb_cur].url;int web=!strncmp(u,"http",4);
  if(i==MI_ZOOM){if(web)vb_zoom_step(dx?dx:1);vb_ui_dirty=1;return;}
  if(dx)return;
  vb_pop_open=0;vb_ui_dirty=1;
  switch(i){
    case MI_NEWTAB:if(vb_ntabs>=VB_TABS_MAX){vb_ui_new_tab();vb_pop_open=0;return;}vb_ui_close();vb_state_then(A_NEWTAB,0,VB_NTP_URL);break;
    case MI_REOPEN:if(vb_closed_n){vb_closed_n--;char t[400];vb_scpy(t,vb_closed[vb_closed_n].url,sizeof t);uilog("UI_REOPEN %s",t);
        if(vb_ntabs>=VB_TABS_MAX){vb_ui_close();vb_state_then(A_LOAD,0,t);}else{vb_ui_close();vb_state_then(A_NEWTAB,0,t);}}break;
    case MI_STAR:if(web)vb_fav_toggle(u,vb_tabs[vb_cur].title);break;
    case MI_FIND:if(web){vb_ui_close();vb_ime_open_text(vb_find_s,3);}break;
    case MI_DESKTOP:if(web)vb_desktop_toggle();break;
    case MI_QR:if(web){vb_qr_on=1;uilog("UI_QR v=%d url=%.120s",qr_make(u),u);}break;
    case MI_COOKIES:if(web){vb_ui_close();vb_cookie_ask();}break;
    case MI_FAVS:vb_pg_set(1);break;
    case MI_HIST:vb_pg_set(2);break;
    case MI_DL:vb_pg_set(3);break;
    default:vb_pg_set(4);break;
  }
}
/* 1 when the popup used the buttons */
static int vb_pop_pad(uint32_t dn,uint32_t step){
  if(vb_qr_on){if(dn&(SCE_CTRL_CIRCLE|SCE_CTRL_CROSS)){vb_qr_on=0;vb_ui_dirty=1;}return 1;}
  if(!vb_pop_open)return 0;
  if(step&SCE_CTRL_UP){vb_pop_sel=(vb_pop_sel+MI_N-1)%MI_N;vb_ui_dirty=1;}
  if(step&SCE_CTRL_DOWN){vb_pop_sel=(vb_pop_sel+1)%MI_N;vb_ui_dirty=1;}
  if(step&SCE_CTRL_LEFT)vb_pop_activate(-1);
  if(step&SCE_CTRL_RIGHT)vb_pop_activate(1);
  if(dn&SCE_CTRL_CROSS)vb_pop_activate(0);
  if(dn&SCE_CTRL_CIRCLE){vb_pop_open=0;vb_ui_dirty=1;}
  return 1;
}
static int vb_pop_touch(int x,int y){
  if(vb_qr_on){vb_qr_on=0;vb_ui_dirty=1;return 1;}
  if(!vb_pop_open)return 0;
  if(x>=POP_X&&x<POP_X+POP_W&&y>=POP_Y+8&&y<POP_Y+8+MI_N*POP_RH){
    vb_pop_sel=(y-POP_Y-8)/POP_RH;
    if(vb_pop_sel==MI_ZOOM&&x>=POP_X+POP_W-140)vb_pop_activate(x<POP_X+POP_W-80?-1:1);else vb_pop_activate(0);
  }else{vb_pop_open=0;vb_ui_dirty=1;}
  return 1;
}
