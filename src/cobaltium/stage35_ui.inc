/* set on every navigation: the old page's caches are purged (LowMemory)
   before the new page fills the arena (stage35_ui.inc vb_lowmem_check) */
static volatile int vb_lowmem_nav=0;
/* "JavaScript: Desligado" (setting js): read by the start arguments
   (stage34_start.inc) - Blink's scriptEnabled is only set at start */
volatile int vb_js_off=0;
#define VB_LITE_SEARCH "https://lite.duckduckgo.com/lite/?q="
/* Stage 35: native browser shell around Cobalt's single content::Shell.
 *
 * - Navigation: content::Shell::LoadURL(const GURL&) at img+0x2d3d574 with a
 *   GURL built by GURL::GURL(std::string_view) img+0x23a09b6 and destroyed by
 *   ~GURL img+0x23a0c36. The Shell* is recorded by an entry hook on LoadURL.
 *   Calls run on CrBrowserMain through vb_SbEventSchedule (a small queue, so
 *   a navigation and a script right after it both run).
 * - Page events (entry hooks, sb_ui_hooks35.S):
 *     WebContentsImpl::UpdateTitleForEntry img+0x1ccc7d8: page titles, and
 *       the results of our own scripts (titles that start with U+E000 "VB");
 *     WebContentsImpl::DidFinishNavigation img+0x1cc9930: committed URL of
 *       the main frame, which feeds the tab's own history list;
 *     WebContentsImpl::DidStartLoading img+0x1ccefcc / DidStopLoading
 *       img+0x1ccf104: loading bar, and the moment to restore scroll/forms.
 * - Scripts: javascript:void(function(){...}()) URLs loaded in the page. The
 *   state script returns scrollY and changed form fields through
 *   document.title and puts the title back.
 * - Tabs: one live page (RAM). Every tab keeps on the memory card its
 *   history (URL, title, scroll of each entry), the changed form fields of
 *   its current page and a 240x136 thumbnail:
 *     ux0:data/vitabrowser/tabs35.txt       active tab + URL/title list
 *     ux0:data/vitabrowser/tabs35/tN.txt    history/scroll/forms of tab N
 *     ux0:data/vitabrowser/tabs35/sN.rgba   thumbnail of slot N (when the
 *                                           GPU can be read back)
 *   Choosing a tab (or going back/forward) first saves the page state, then
 *   loads the URL, and after DidStopLoading puts scroll and fields back.
 * - Drawing: Chromium draws the page into an FBO (sb_graphics35.c); every
 *   frame the GPU thread composes that texture with the UI: loading bar,
 *   cursor and hints over the page, or the START menu (toolbar with back/
 *   forward/reload/address, grid of tab cards with GPU thumbnails) over the
 *   dimmed live page. The UI also presents frames while the page is idle
 *   (vb_gl_idle_hook in musl_pthread34.c).
 * - Page controls: D-pad moves between links/fields (spatial navigation),
 *   left stick moves a cursor (Cross clicks under it), right stick and
 *   touch drag scroll, touch tap clicks, Circle/L back, R forward, Square
 *   reload, Triangle keyboard (text field) or address bar, SELECT help,
 *   START tabs menu.
 */
#include "ui_font35.h"
#include "ui_glyphs35.h"
#include "ui_icons35.h"
#include <stdlib.h>
#include <vitaGL.h>
#include <psp2/kernel/clib.h>
#include <psp2/io/stat.h>
#ifndef VB_UI_DIAG
#define VB_UI_DIAG 0
#endif
/* UI log: sceClibPrintf (grep "VBUI") plus a RAM ring that the input thread
   appends to ux0:data/vitabrowser/chromium27_stage35_ui.log. CrBrowserMain
   and the GPU thread never wait on SceIo. */
static char vb_uilog_ring[65536];static volatile unsigned vb_uilog_n=0;static volatile int vb_uilog_lock=0;
static void vb_uilog_put(const char*b){
  unsigned l=(unsigned)strlen(b);
  while(__atomic_exchange_n(&vb_uilog_lock,1,__ATOMIC_ACQUIRE))sceKernelDelayThread(100);
  if(vb_uilog_n+l+1<sizeof vb_uilog_ring){memcpy(vb_uilog_ring+vb_uilog_n,b,l);vb_uilog_ring[vb_uilog_n+l]='\n';vb_uilog_n+=l+1;}
  __atomic_store_n(&vb_uilog_lock,0,__ATOMIC_RELEASE);
}
static void vb_uilog_flush(void){
  static char out[sizeof vb_uilog_ring];unsigned n;
  while(__atomic_exchange_n(&vb_uilog_lock,1,__ATOMIC_ACQUIRE))sceKernelDelayThread(100);
  n=vb_uilog_n;memcpy(out,vb_uilog_ring,n);vb_uilog_n=0;
  __atomic_store_n(&vb_uilog_lock,0,__ATOMIC_RELEASE);
  if(!n)return;
  SceUID f=sceIoOpen("ux0:data/vitabrowser/chromium27_stage35_ui.log",SCE_O_WRONLY|SCE_O_CREAT|SCE_O_APPEND,0666);
  if(f>=0){sceIoWrite(f,out,n);sceIoClose(f);}
}
#define uilog(...) do{char _b[300];int _t=(int)(sceKernelGetProcessTimeWide()/1000000ull);int _o=snprintf(_b,sizeof _b,"[%4d] ",_t);snprintf(_b+_o,sizeof _b-_o,__VA_ARGS__);sceClibPrintf("VBUI %s\n",_b);vb_uilog_put(_b);}while(0)
static int64_t vb_now(void){return (int64_t)sceKernelGetProcessTimeWide();}
static void vb_scpy(char*d,const char*s,size_t cap){size_t n=strlen(s);if(n>=cap)n=cap-1;memcpy(d,s,n);d[n]=0;}

/* ---------------- tabs and their history ---------------- */
#define VB_TABS_MAX 8
#define VB_HIST_MAX 12
#define VB_FORM_MAX 1200
typedef struct{char url[400];char title[96];int sy;}vb_hent;
typedef struct{
  char url[512];char title[128];   /* what the tab shows now (= h[hi]) */
  int nh,hi;vb_hent h[VB_HIST_MAX];/* own history: Chromium's single page mixes every tab */
  char form[VB_FORM_MAX];char form_url[400]; /* changed fields of form_url (JSON) */
  int slot;                        /* thumbnail slot */
  volatile int restore;            /* put scroll/fields back after the next load */
}vb_tab_t;
static vb_tab_t vb_tabs[VB_TABS_MAX];
static volatile int vb_ntabs=1,vb_cur=0;
static volatile int vb_tabs_lock_v=0;
static void tl_lock(void){while(__atomic_exchange_n(&vb_tabs_lock_v,1,__ATOMIC_ACQUIRE))sceKernelDelayThread(50);}
static void tl_unlock(void){__atomic_store_n(&vb_tabs_lock_v,0,__ATOMIC_RELEASE);}
volatile int vb_ui_open=0;
static volatile int vb_ui_tabs_dirty=0,vb_ui_dirty=1,vb_ui_redraw=1,vb_hud_dirty=1;
static volatile int vb_ui_zone=1,vb_ui_col=3,vb_ui_gsel=0; /* menu focus: toolbar (0) or grid (1) */
static char vb_ui_status[96];
static void*volatile vb_shell=NULL;
volatile uint32_t vb_ui_navs=0,vb_ui_titles=0,vb_ui_frames=0,vb_ui_idle_frames=0,vb_ui_js=0,vb_ui_restores=0;
static volatile int vb_hist_target=-1,vb_replace_next=1;
static volatile int vb_loading=0;static volatile int64_t vb_load_t0=0,vb_load_t1=0;
#define VB_TABS_FILE "ux0:data/vitabrowser/tabs35.txt"
#define VB_TABS_DIR "ux0:data/vitabrowser/tabs35"
/* Chrome's new tab page (stage35_extra.inc builds it as a data: URL) */
#define VB_NTP_URL "chrome://newtab/"
#define VB_NTP_MARK "data:text/html;charset=utf-8;base64,PCEtLXZibnRwLS0+" /* "<!--vbntp-->" */
static int vb_is_ntp(const char*u){return !strcmp(u,VB_NTP_URL)||!strncmp(u,VB_NTP_MARK,sizeof(VB_NTP_MARK)-1);}
static int vb_tab_url_ok(const char*u){return !strncmp(u,"http",4)||!strcmp(u,VB_NTP_URL);}
static void vb_ntp_build(char*out,int cap);
static volatile int vb_ntp_boot=0; /* 1: the start page is the NTP, loaded after about:blank; 2: asked */
static void vb_page_extras(void);
static void vb_find_result(const char*r);
static void vb_closed_push(const char*url,const char*title);
static void vb_pick_open(const char*r);static void vb_cookie_open(const char*r);static void vb_cookie_deleted(const char*r);static void vb_dlg_start(void);static void vb_page_helpers(int dl);
/* ---------------- browser settings (ux0:data/vitabrowser/settings35.txt) ---------------- */
#define VB_SET_FILE "ux0:data/vitabrowser/settings35.txt"
typedef struct{const char*name,*home,*search;}vb_engine_t;
static const vb_engine_t vb_engines[]={
  {"Google","https://www.google.com/","https://www.google.com/search?q="},
  {"DuckDuckGo","https://duckduckgo.com/","https://duckduckgo.com/?q="},
  {"Bing","https://www.bing.com/","https://www.bing.com/search?q="},
  {"Yahoo","https://search.yahoo.com/","https://search.yahoo.com/search?p="},
  {"Ecosia","https://www.ecosia.org/","https://www.ecosia.org/search?q="},
};
#define VB_NENG ((int)(sizeof vb_engines/sizeof vb_engines[0]))
enum{S_ENGINE,S_HINTS,S_CURSOR,S_SCROLL,S_STARTUP,S_THEME,S_DLLINKS,S_HISTSAVE,S_IDENTITY,S_LANG,S_ADBLOCK,S_LITE,S_JS,S_CLEARHIST,S_CLEARDL,S_CLEARCOOKIES,S_RESET,S_N};
#define S_NSAVED S_CLEARHIST /* the rest are actions */
static const char*const vb_set_key[S_N]={"engine","hints","cursor","scroll","startup","theme","dllinks","histsave","identity","lang","adblock","lite","js","clearhist","cleardl","clearcookies","reset"};
static const int vb_set_def[S_N]={0,1,1,1,0,0,0,0,0,0,0,0,0,0,0,0,0}; /* lang: see vb_lang_default */
static volatile int vb_set[S_N]={0,1,1,1,0,0,0,0,0,0,0,0,0,0,0,0,0};
/* interface text: Portuguese (Brazil) or English, setting "Idioma / Language" */
#define L_(pt,en) (vb_set[S_LANG]?(en):(pt))
static volatile int vb_set_dirty=0;
static int vb_set_count(int k){static const int n[S_N]={VB_NENG,3,3,3,2,2,2,2,2,2,2,2,2,1,1,1,1};return n[k];}
static const char*vb_set_label(int k){
  const char*const l[S_N]={L_("Buscador padrão","Default search engine"),L_("Comandos na tela","On-screen controls"),L_("Velocidade do cursor","Cursor speed"),L_("Velocidade da rolagem","Scroll speed"),L_("Ao abrir o navegador","On startup"),L_("Tema","Theme"),
    L_("Links de arquivos","File links"),L_("Salvar histórico","Save history"),L_("Identidade do aparelho","Device identity"),"Idioma / Language",L_("Bloquear anúncios","Block ads"),L_("Modo leve","Lite mode"),"JavaScript",L_("Limpar histórico","Clear history"),L_("Limpar lista de downloads","Clear download list"),L_("Apagar cookies","Delete cookies"),L_("Restaurar padrões","Restore defaults")};return l[k];}
extern volatile int vb_adblock_on;extern volatile unsigned vb_adblock_blocked,vb_adblock_n;
static const char*vb_adblock_desc(void){
  static char b[2][160];static int w=0;w^=1;
  snprintf(b[w],sizeof b[w],L_("%u domínios de anúncios e rastreadores · %u pedidos barrados. Lista extra: ux0:data/vitabrowser/adblock.txt",
    "%u ad and tracker domains · %u requests blocked. Extra list: ux0:data/vitabrowser/adblock.txt"),vb_adblock_n,vb_adblock_blocked);
  return b[w];
}
static const char*vb_set_desc(int k){
  const char*const d[S_N]={L_("Usado nas buscas da barra de endereço e da página de nova aba","Used for address bar and new tab page searches"),
    L_("Barra de botões sobre a página (SELECT mostra ou esconde)","Button bar over the page (SELECT shows or hides it)"),L_("Analógico esquerdo","Left stick"),L_("Analógico direito","Right stick"),
    L_("Abas da última vez ou só a página inicial","Last session's tabs or just the start page"),L_("Fundo da animação de abertura","Background of the opening animation"),
    L_("Ao clicar em .vpk, .zip, .pdf, .mp3 e outros","When clicking .vpk, .zip, .pdf, .mp3 and others"),L_("Guarda as páginas visitadas no cartão","Keeps visited pages on the memory card"),
    L_("Como o navegador se apresenta aos sites (o YouTube exige PS4). Vale ao reabrir","How the browser identifies itself to sites (YouTube needs PS4). Applies after restart"),
    L_("Idioma da interface do navegador","Language of the browser interface"),
    vb_adblock_desc(),
    L_("Pesquisa no DuckDuckGo Lite e versões simples de sites (CNN Lite, NPR texto)","DuckDuckGo Lite search and simple site versions (CNN Lite, NPR text)"),
    L_("Desligado: páginas abrem mais rápido e gastam menos memória, mas sites que dependem de scripts (Google, YouTube, Reddit) param; a pesquisa vai para o DuckDuckGo Lite. Vale ao reabrir","Off: pages open faster and use less memory, but sites that need scripts (Google, YouTube, Reddit) break; searches go to DuckDuckGo Lite. Applies after restart"),
    L_("Apaga todas as páginas do histórico","Deletes every page in the history"),L_("Os arquivos baixados continuam no cartão","Downloaded files stay on the memory card"),
    L_("Apaga os cookies de todos os sites quando o navegador for reaberto (sai das contas)","Deletes every site's cookies when the browser is reopened (signs you out)"),
    L_("Volta todas as opções ao padrão","Resets every option to its default")};return d[k];}
static const char*vb_set_value(int k){
  const char*const h[3]={L_("Sempre","Always"),L_("Por 12 s ao abrir","12 s after opening"),L_("Só com SELECT","Only with SELECT")};
  const char*const v[3]={L_("Lenta","Slow"),"Normal",L_("Rápida","Fast")};
  const char*const st[2]={L_("Reabrir as abas","Reopen tabs"),L_("Página inicial","Start page")};
  const char*const th[2]={L_("Escuro","Dark"),L_("Claro","Light")};
  const char*const dl[2]={L_("Baixar","Download"),L_("Abrir na página","Open in page")};
  const char*const yn[2]={L_("Sim","Yes"),L_("Não","No")};
  static const char*const id[2]={"PlayStation 4","PS Vita"};
  static const char*const lg[2]={"Português (Brasil)","English"};
  switch(k){case S_ENGINE:return vb_engines[vb_set[k]].name;case S_HINTS:return h[vb_set[k]];
    case S_CURSOR:case S_SCROLL:return v[vb_set[k]];case S_STARTUP:return st[vb_set[k]];case S_THEME:return th[vb_set[k]];
    case S_DLLINKS:return dl[vb_set[k]];case S_HISTSAVE:return yn[vb_set[k]];case S_IDENTITY:return id[vb_set[k]];case S_LANG:return lg[vb_set[k]];
    case S_ADBLOCK:return vb_set[k]?L_("Desligado","Off"):L_("Ligado","On");
    case S_LITE:return vb_set[k]?L_("Ligado","On"):L_("Desligado","Off");
    case S_JS:return vb_set[k]?L_("Desligado","Off"):L_("Ligado","On");}
  return "";
}
static const char*vb_home_url(void){return VB_NTP_URL;} /* Chrome: the new tab page */
static float vb_speed(int k){static const float f[3]={0.55f,1.f,1.7f};return f[vb_set[k]];}
#define VB_HOME_URL vb_home_url()
#define TW 240
#define TH 136
static uint32_t vb_thumb_px[VB_TABS_MAX][TW*TH];  /* RAM copy, for the memory card */
static volatile int vb_thumb_ok[VB_TABS_MAX],vb_thumb_up[VB_TABS_MAX],vb_thumb_save[VB_TABS_MAX],vb_thumb_want=-1;

static void vb_tab_reset(vb_tab_t*t,const char*url){
  vb_scpy(t->url,url,sizeof t->url);t->title[0]=0;t->nh=1;t->hi=0;
  vb_scpy(t->h[0].url,url,sizeof t->h[0].url);t->h[0].title[0]=0;t->h[0].sy=0;
  t->form[0]=0;t->form_url[0]=0;t->restore=0;
}
static int vb_free_slot(void){
  for(int s=0;s<VB_TABS_MAX;s++){int used=0;for(int i=0;i<vb_ntabs;i++)if(vb_tabs[i].slot==s)used=1;if(!used)return s;}
  return 0;
}
static void vb_hist_push(vb_tab_t*t,const char*url){
  int j=t->nh?t->hi+1:0;
  if(j>=VB_HIST_MAX){memmove(&t->h[0],&t->h[1],sizeof(vb_hent)*(VB_HIST_MAX-1));j=VB_HIST_MAX-1;}
  t->hi=j;t->nh=j+1;
  vb_scpy(t->h[j].url,url,sizeof t->h[j].url);t->h[j].title[0]=0;t->h[j].sy=0;
}

/* ---------------- memory card ---------------- */
static void vb_write_file(const char*path,const void*b,int n){
  sceIoRemove(path); /* Vita3K ignores O_TRUNC: a shorter file kept the old tail */
  SceUID f=sceIoOpen(path,SCE_O_WRONLY|SCE_O_CREAT|SCE_O_TRUNC,0666);
  if(f>=0){sceIoWrite(f,b,n);sceIoClose(f);}
}
/* "key=value" lines */
static int vb_lang_default(void){ /* English unless the Vita is set to Portuguese */
  extern const char*vb_SbSystemGetLocaleId(void);const char*l=vb_SbSystemGetLocaleId();return (l&&l[0]=='p'&&l[1]=='t')?0:1;
}
static void vb_set_load(void){
  vb_set[S_LANG]=vb_lang_default();
  char b[512];SceUID f=sceIoOpen(VB_SET_FILE,SCE_O_RDONLY,0);if(f<0)return;
  int n=sceIoRead(f,b,sizeof b-1);sceIoClose(f);if(n<=0)return;b[n]=0;
  for(char*p=b;*p;){
    char*e=strchr(p,'\n');if(e)*e=0;
    char*eq=strchr(p,'=');
    if(eq){*eq=0;for(int k=0;k<S_NSAVED;k++)if(!strcmp(p,vb_set_key[k])){int v=atoi(eq+1);if(v>=0&&v<vb_set_count(k))vb_set[k]=v;}}
    if(!e)break;p=e+1;
  }
}
static void vb_set_save(void){
  char b[256];int n=0;
  for(int k=0;k<S_NSAVED;k++)n+=snprintf(b+n,sizeof b-n,"%s=%d\n",vb_set_key[k],vb_set[k]);
  sceIoMkdir("ux0:data/vitabrowser",0777);vb_write_file(VB_SET_FILE,b,n);
}
#include "stage35_store.inc"
static void vb_ui_save_tabs(void){
  static char b[VB_TABS_MAX*700];static char tb[VB_HIST_MAX*520+VB_FORM_MAX+600];int n=0,nt;
  sceIoMkdir(VB_TABS_DIR,0777);
  tl_lock();
  nt=vb_ntabs;
  n+=snprintf(b+n,sizeof b-n,"%d\n",vb_cur);
  for(int i=0;i<nt&&n<(int)sizeof b-700;i++)n+=snprintf(b+n,sizeof b-n,"%s\t%s\n",vb_tabs[i].url,vb_tabs[i].title);
  tl_unlock();
  vb_write_file(VB_TABS_FILE,b,n);
  for(int i=0;i<VB_TABS_MAX;i++){
    char path[96];snprintf(path,sizeof path,VB_TABS_DIR "/t%d.txt",i);
    if(i>=nt){sceIoRemove(path);continue;}
    tl_lock();
    const vb_tab_t*t=&vb_tabs[i];int k=0;
    k+=snprintf(tb+k,sizeof tb-k,"VBTAB1\n%d\t%d\t%d\n",t->hi,t->nh,t->slot);
    for(int j=0;j<t->nh;j++)k+=snprintf(tb+k,sizeof tb-k,"%d\t%s\t%s\n",t->h[j].sy,t->h[j].url,t->h[j].title);
    k+=snprintf(tb+k,sizeof tb-k,"F\t%s\t%s\n",t->form_url,t->form);
    tl_unlock();
    if(k>(int)sizeof tb-1)k=(int)sizeof tb-1;
    vb_write_file(path,tb,k);
  }
  for(int s=0;s<VB_TABS_MAX;s++)if(vb_thumb_save[s]){
    vb_thumb_save[s]=0;char path[96];snprintf(path,sizeof path,VB_TABS_DIR "/s%d.rgba",s);
    vb_write_file(path,vb_thumb_px[s],TW*TH*4);
  }
}
/* one history line: "sy\turl\ttitle" */
static void vb_load_tab_file(int i){
  static char b[VB_HIST_MAX*520+VB_FORM_MAX+600];
  char path[96];snprintf(path,sizeof path,VB_TABS_DIR "/t%d.txt",i);
  SceUID f=sceIoOpen(path,SCE_O_RDONLY,0);if(f<0)return;
  int n=sceIoRead(f,b,sizeof b-1);sceIoClose(f);if(n<=0)return;b[n]=0;
  if(strncmp(b,"VBTAB1\n",7))return;
  char*p=b+7;int hi=0,nh=0,slot=-1;
  hi=atoi(p);p=strchr(p,'\t');if(!p)return;nh=atoi(++p);p=strchr(p,'\t');if(!p)return;slot=atoi(++p);
  p=strchr(p,'\n');if(!p)return;p++;
  vb_tab_t*t=&vb_tabs[i];vb_tab_t tmp;memset(&tmp,0,sizeof tmp);int k=0;
  while(*p){
    char*e=strchr(p,'\n');if(e)*e=0;
    if(p[0]=='F'&&p[1]=='\t'){char*q=p+2;char*u=strchr(q,'\t');if(u){*u++=0;vb_scpy(tmp.form_url,q,sizeof tmp.form_url);vb_scpy(tmp.form,u,sizeof tmp.form);}}
    else if(k<VB_HIST_MAX){
      char*u=strchr(p,'\t');char*ti=u?strchr(u+1,'\t'):NULL;
      if(u){*u++=0;if(ti)*ti++=0;
        if(vb_tab_url_ok(u)){tmp.h[k].sy=atoi(p);vb_scpy(tmp.h[k].url,u,sizeof tmp.h[k].url);vb_scpy(tmp.h[k].title,ti?ti:"",sizeof tmp.h[k].title);k++;}}
    }
    if(!e)break;p=e+1;
  }
  if(!k||nh!=k||hi<0||hi>=k)return;
  memcpy(t->h,tmp.h,sizeof t->h);t->nh=k;t->hi=hi;
  vb_scpy(t->form,tmp.form,sizeof t->form);vb_scpy(t->form_url,tmp.form_url,sizeof t->form_url);
  if(slot>=0&&slot<VB_TABS_MAX)t->slot=slot;
  /* the list file has the newest URL (redirects): keep it as the entry */
  vb_scpy(t->h[hi].url,t->url,sizeof t->h[hi].url);
}
static void vb_ui_load_tabs0(void){
  static char b[VB_TABS_MAX*700+1];
  for(int i=0;i<VB_TABS_MAX;i++){vb_tab_reset(&vb_tabs[i],VB_HOME_URL);vb_tabs[i].slot=i;}
#ifndef VB_START_URL_SET
  vb_scpy(vb_start_url,vb_home_url(),sizeof vb_start_url); /* the default start page is the chosen search engine */
#endif
  vb_ntabs=1;vb_cur=0;vb_tab_reset(&vb_tabs[0],vb_start_url);
  if(vb_set[S_STARTUP]==1){
    const char*h=vb_home_url();
    if(strlen(h)<sizeof(vb_start_url)){strcpy(vb_start_url,h);vb_tab_reset(&vb_tabs[0],h);}
    logmsg("UI_TABS home_only url=%s",vb_start_url);return;
  }
  SceUID f=sceIoOpen(VB_TABS_FILE,SCE_O_RDONLY,0);
  if(f<0){logmsg("UI_TABS none url=%s",vb_start_url);return;}
  int n=sceIoRead(f,b,sizeof b-1);sceIoClose(f);
  if(n<=0)return;
  b[n]=0;
  char*p=b;int cur=atoi(p);p=strchr(p,'\n');if(!p)return;p++;
  int k=0;
  while(*p&&k<VB_TABS_MAX){
    char*e=strchr(p,'\n');if(e)*e=0;
    char*t=strchr(p,'\t');if(t)*t++=0;
    if(vb_tab_url_ok(p)){
      vb_tab_reset(&vb_tabs[k],p);vb_scpy(vb_tabs[k].title,t?t:"",sizeof vb_tabs[k].title);
      vb_scpy(vb_tabs[k].h[0].title,vb_tabs[k].title,sizeof vb_tabs[k].h[0].title);k++;
    }
    if(!e)break;p=e+1;
  }
  if(!k)return;
  vb_ntabs=k;vb_cur=cur>=0&&cur<k?cur:0;
  for(int i=0;i<k;i++)vb_load_tab_file(i);
  /* slots must stay distinct */
  for(int i=0;i<k;i++)for(int j=0;j<i;j++)if(vb_tabs[i].slot==vb_tabs[j].slot)vb_tabs[i].slot=-1;
  for(int i=0;i<k;i++)if(vb_tabs[i].slot<0){vb_tabs[i].slot=99;int s=vb_free_slot();vb_tabs[i].slot=s;}
  for(int i=0;i<k;i++){
    char path[96];int s=vb_tabs[i].slot;snprintf(path,sizeof path,VB_TABS_DIR "/s%d.rgba",s);
    SceUID g=sceIoOpen(path,SCE_O_RDONLY,0);
    if(g>=0){if(sceIoRead(g,vb_thumb_px[s],TW*TH*4)==TW*TH*4)vb_thumb_up[s]=1;sceIoClose(g);}
  }
  /* the active tab is the start page (stage35_cmdline.inc buffer); its
     scroll and fields come back after the first load */
  if(strlen(vb_tabs[vb_cur].url)<sizeof(vb_start_url)){strcpy(vb_start_url,vb_tabs[vb_cur].url);}
  vb_tabs[vb_cur].restore=1;
  logmsg("UI_TABS loaded=%d cur=%d url=%s hist=%d/%d sy=%d",k,vb_cur,vb_start_url,vb_tabs[vb_cur].hi,vb_tabs[vb_cur].nh,vb_tabs[vb_cur].h[vb_tabs[vb_cur].hi].sy);
}

static void vb_ui_load_tabs(void){
  vb_ui_load_tabs0();
  /* the NTP is too long for the start URL buffer: start on about:blank and
     load it as soon as the shell exists (vb_shell_note) */
  if(vb_is_ntp(vb_start_url)){vb_ntp_boot=1;strcpy(vb_start_url,"about:blank");logmsg("UI_TABS start=ntp (about:blank first)");}
}
/* ---------------- URL text from the address bar ---------------- */
static int vb_hexv(int c){return c<10?'0'+c:'A'+c-10;}
static void vb_fix_url(const char*in,char*out,size_t cap){
  while(*in==' ')in++;
  size_t L=strlen(in);while(L&&in[L-1]==' ')L--;
  int has_scheme=0,space=0,dot=0;
  for(size_t i=0;i<L;i++){if(in[i]==' ')space=1;if(in[i]=='.')dot=1;}
  if((L>3&&strstr(in,"://")&&strstr(in,"://")<in+L)||strncmp(in,"about:",6)==0||strncmp(in,"data:",5)==0)has_scheme=1;
  size_t n=0;
  if(has_scheme){n=L<cap-1?L:cap-1;memcpy(out,in,n);out[n]=0;return;}
  if(!space&&dot&&in[0]!='.'){n=(size_t)snprintf(out,cap,"https://%.*s",(int)L,in);return;}
  n=(size_t)snprintf(out,cap,"%s",(vb_set[S_LITE]||vb_js_off)?VB_LITE_SEARCH:vb_engines[vb_set[S_ENGINE]].search);
  for(size_t i=0;i<L&&n+4<cap;i++){
    unsigned char c=(unsigned char)in[i];
    if(c==' ')out[n++]='+';
    else if((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='-'||c=='_'||c=='.'||c=='~')out[n++]=(char)c;
    else{out[n++]='%';out[n++]=(char)vb_hexv(c>>4);out[n++]=(char)vb_hexv(c&15);}
  }
  out[n]=0;
}

/* ---------------- navigation on CrBrowserMain ---------------- */
typedef void(*vb_gurl_ctor_t)(void*gurl,const char*p,size_t n);
typedef void(*vb_gurl_dtor_t)(void*gurl);
typedef void(*vb_loadurl_t)(void*shell,const void*gurl);
static volatile int64_t vb_nav_t0=0; /* start of the last page load we asked for */
#define VB_NAVQ 8
#define VB_NAVL 6144
/* Lite mode (setting lite): text search and the simple version of a few
   sites. Applied to the URLs the browser loads (address bar, search, tabs)
   and, through the page helper script, to links clicked in a page. */
static void vb_lite_rewrite(char*url,int cap){
  const char*p=strstr(url,"://");if(!p||strncmp(url,"http",4))return;p+=3;
  const char*he=p;while(*he&&*he!='/'&&*he!='?'&&*he!='#'&&*he!=':')he++;
  int hl=(int)(he-p);char host[128];if(hl<=0||hl>=(int)sizeof host)return;
  for(int i=0;i<hl;i++){char c=p[i];host[i]=(char)(c>='A'&&c<='Z'?c+32:c);}host[hl]=0;
  const char*rest=he;int root=!*rest||!strcmp(rest,"/");
  char nh[160];nh[0]=0;
  /* old.reddit.com is not used: logged out it now redirects to a login page (tested 2026-12-02) */
  /* m.wikipedia.org is not used either: with the PS4/Vita identity it redirects back to the desktop site */
  if(0){}
  else if((!strcmp(host,"cnn.com")||!strcmp(host,"www.cnn.com")||!strcmp(host,"edition.cnn.com"))&&root)vb_scpy(nh,"lite.cnn.com",sizeof nh);
  else if((!strcmp(host,"npr.org")||!strcmp(host,"www.npr.org"))&&root)vb_scpy(nh,"text.npr.org",sizeof nh);
  else if((!strcmp(host,"google.com")||!strcmp(host,"www.google.com")||!strncmp(host,"www.google.com.",15))&&!strncmp(rest,"/search?",8)){
    const char*q=strstr(rest,"q=");if(q&&(q[-1]=='?'||q[-1]=='&')){char t[VB_NAVL];const char*qe=strchr(q,'&');int ql=qe?(int)(qe-q-2):(int)strlen(q+2);
      snprintf(t,sizeof t,"%s%.*s",VB_LITE_SEARCH,ql,q+2);vb_scpy(url,t,cap);uilog("UI_LITE search");return;}}
  if(!nh[0])return;
  char t[VB_NAVL];snprintf(t,sizeof t,"https://%s%s",nh,rest);
  uilog("UI_LITE %s -> %s",host,nh);vb_scpy(url,t,cap);
}
static char vb_navq[VB_NAVQ][VB_NAVL];static volatile unsigned vb_navq_w=0,vb_navq_r=0;static volatile int vb_navq_lock=0;
static void vb_nav_cb(void*ctx){
  (void)ctx;static char url[VB_NAVL];
  while(__atomic_exchange_n(&vb_navq_lock,1,__ATOMIC_ACQUIRE))sceKernelDelayThread(50);
  int have=vb_navq_r!=vb_navq_w;if(have){memcpy(url,vb_navq[vb_navq_r%VB_NAVQ],VB_NAVL);vb_navq_r++;}
  __atomic_store_n(&vb_navq_lock,0,__ATOMIC_RELEASE);
  if(!have)return;
  if(!vb_shell){uilog("UI_NAV no_shell url=%.120s",url);return;}
  if(!strcmp(url,VB_NTP_URL))vb_ntp_build(url,VB_NAVL);
  else if(vb_set[S_LITE])vb_lite_rewrite(url,VB_NAVL);
  static uint64_t gurl[64]; /* GURL is < 96 bytes (Shell::CreateNewWindow frame) */
  memset(gurl,0,sizeof gurl);
  ((vb_gurl_ctor_t)(uintptr_t)(img+0x23a09b6u+1))(gurl,url,strlen(url));
  if(strncmp(url,"javascript:",11)){uilog("UI_NAV url=%.200s",url);vb_nav_t0=vb_now();vb_lowmem_nav=1;}
  ((vb_loadurl_t)(uintptr_t)(img+0x2d3d574u+1))(vb_shell,gurl);
  ((vb_gurl_dtor_t)(uintptr_t)(img+0x23a0c36u+1))(gurl);
  vb_ui_navs++;
}
static void vb_ui_navigate(const char*url){
  while(__atomic_exchange_n(&vb_navq_lock,1,__ATOMIC_ACQUIRE))sceKernelDelayThread(50);
  if(vb_navq_w-vb_navq_r>=VB_NAVQ)vb_navq_r++; /* full: the oldest goes */
  vb_scpy(vb_navq[vb_navq_w%VB_NAVQ],url,VB_NAVL);vb_navq_w++;
  __atomic_store_n(&vb_navq_lock,0,__ATOMIC_RELEASE);
  vb_SbEventSchedule(vb_nav_cb,NULL,0);
}
/* content::Shell::Reload img+0x2d3e132 (GoBackOrForward img+0x2d3e114 is not
   used: Chromium's history of the one page mixes all tabs) */
static void vb_reload_cb(void*ctx){
  (void)ctx;if(!vb_shell)return;
  vb_nav_t0=vb_now();
  typedef void(*rl_t)(void*);((rl_t)(uintptr_t)(img+0x2d3e132u+1))(vb_shell);
  uilog("UI_RELOAD");
}
static void vb_ui_reload(void){vb_SbEventSchedule(vb_reload_cb,NULL,0);}
/* script in the page: javascript:void(function(){CODE}()), the characters a
   URL would change percent-encoded (Blink decodes them before running) */
static void vb_js_run(const char*code){
  static char u[VB_NAVL];static volatile int lk=0;
  while(__atomic_exchange_n(&lk,1,__ATOMIC_ACQUIRE))sceKernelDelayThread(50);
  size_t n=(size_t)snprintf(u,sizeof u,"javascript:void(function(){");
  for(const unsigned char*c=(const unsigned char*)code;*c&&n+8<sizeof u;c++){
    unsigned v=*c;
    if(v<=0x20||v>=0x7f||v=='%'||v=='#'||v=='"'||v=='<'||v=='>'||v=='`'||v=='\\'||v=='^'||v=='|'){u[n++]='%';u[n++]=(char)vb_hexv(v>>4);u[n++]=(char)vb_hexv(v&15);}
    else u[n++]=(char)v;
  }
  n+=(size_t)snprintf(u+n,sizeof u-n,"}())");
  vb_ui_navigate(u);vb_ui_js++;
  __atomic_store_n(&lk,0,__ATOMIC_RELEASE);
}
/* page state -> title "VBS<scrollY> <json>" (changed fields only;
   passwords, hidden and file fields are never read) */
static const char VB_JS_CAPTURE[]=
  "var t=document.title,f=[],e=document.querySelectorAll('input,textarea,select');"
  "for(var i=0;i<e.length&&f.length<40;i++){var x=e[i],y=(x.type||'').toLowerCase();"
  "if(/^(password|hidden|file|submit|button|image|reset)$/.test(y))continue;"
  "if(y=='checkbox'||y=='radio'){if(x.checked!=x.defaultChecked)f.push([i,1,x.checked?1:0]);}"
  "else if(x.tagName=='SELECT'){var o=x.options[x.selectedIndex];if(o&&!o.defaultSelected)f.push([i,2,x.selectedIndex]);}"
  "else if(x.value!=x.defaultValue&&x.value.length<300)f.push([i,0,x.value]);}"
  "var s=JSON.stringify(f);if(s.length>1100)s='[]';"
  "document.title=String.fromCharCode(57344)+'VBS'+(Math.round(window.scrollY)||0)+' '+s;document.title=t;";
static void vb_js_restore(int sy,const char*form){
  static char js[VB_FORM_MAX+900];
  snprintf(js,sizeof js,
    "var F=%s,Y=%d;function a(){var e=document.querySelectorAll('input,textarea,select');"
    "for(var j=0;j<F.length;j++){var x=e[F[j][0]];if(!x)continue;var k=F[j][1],v=F[j][2];"
    "if(k==1)x.checked=!!v;else if(k==2)x.selectedIndex=v;else x.value=v;}"
    "if(Y>0)window.scrollTo(0,Y);}function b(){a();setTimeout(function(){if(Y>0&&Math.abs(window.scrollY-Y)>4)window.scrollTo(0,Y)},900)}"
    "if(document.readyState=='complete')setTimeout(b,30);else window.addEventListener('load',function(){setTimeout(b,30)});",
    form&&form[0]=='['?form:"[]",sy);
  vb_js_run(js);vb_ui_restores++;
}

/* ---------------- actions that first save the page state ---------------- */
enum{A_NONE,A_SWITCH,A_HIST,A_LOAD,A_NEWTAB};
static volatile int vb_act=0;static int vb_act_arg=0,vb_act_tab=0,vb_act_hi=0;static char vb_act_url[512];
static volatile int64_t vb_act_deadline=0;
static void vb_toast(const char*s);
static void vb_act_fire(int saved){
  int a=__atomic_exchange_n(&vb_act,0,__ATOMIC_ACQ_REL);if(!a)return;
  tl_lock();
  vb_tab_t*t;const char*go=NULL;
  switch(a){
    case A_SWITCH:
      if(vb_act_arg<0||vb_act_arg>=vb_ntabs)break;
      vb_cur=vb_act_arg;t=&vb_tabs[vb_cur];t->restore=1;vb_hist_target=-1;vb_replace_next=1;go=t->url;break;
    case A_HIST:{
      t=&vb_tabs[vb_cur];int j=t->hi+vb_act_arg;if(j<0||j>=t->nh)break;
      vb_hist_target=j;vb_replace_next=0;t->restore=1;
      vb_scpy(t->url,t->h[j].url,sizeof t->url);vb_scpy(t->title,t->h[j].title,sizeof t->title);go=t->url;break;}
    case A_LOAD:
      t=&vb_tabs[vb_cur];vb_hist_target=-1;vb_replace_next=0;t->restore=0;
      vb_scpy(t->url,vb_act_url,sizeof t->url);t->title[0]=0;go=vb_act_url;break;
    case A_NEWTAB:
      if(vb_ntabs>=VB_TABS_MAX)break;
      {int s=vb_free_slot();int i=vb_ntabs;vb_tab_reset(&vb_tabs[i],vb_act_url);vb_tabs[i].slot=s;vb_thumb_ok[s]=0;
       vb_ntabs=i+1;vb_cur=i;}
      vb_hist_target=-1;vb_replace_next=1;go=vb_act_url;break;
  }
  tl_unlock();
  uilog("UI_ACT %d arg=%d saved=%d tab=%d url=%.160s",a,vb_act_arg,saved,vb_cur,go?go:"(none)");
  if(go){char u[512];vb_scpy(u,go,sizeof u);vb_ui_navigate(u);}
  vb_ui_tabs_dirty=1;vb_ui_dirty=1;vb_hud_dirty=1;
}
static void vb_state_then(int act,int arg,const char*url){
  if(vb_act)return;
  vb_act_arg=arg;vb_act_tab=vb_cur;vb_act_hi=vb_tabs[vb_cur].hi;vb_scpy(vb_act_url,url?url:"",sizeof vb_act_url);
  vb_act_deadline=vb_now()+900000;
  __atomic_store_n(&vb_act,act,__ATOMIC_RELEASE);
  vb_js_run(VB_JS_CAPTURE);
}
static void vb_go_hist(int d){
  vb_tab_t*t=&vb_tabs[vb_cur];int j=t->hi+d;
  if(j<0||j>=t->nh){vb_toast(d<0?L_("Não há página anterior nesta aba","No previous page in this tab"):L_("Não há página seguinte nesta aba","No next page in this tab"));return;}
  vb_toast(d<0?L_("Voltar","Back"):L_("Avançar","Forward"));
  vb_state_then(A_HIST,d,NULL);
}

/* ---------------- hooks (CrBrowserMain) ---------------- */
static int vb_str_view(const uint8_t*s,const char**p,unsigned*n){ /* libc++ alternate std::string */
  if(s[11]&0x80){*p=(const char*)(uintptr_t)((const uint32_t*)s)[0];*n=((const uint32_t*)s)[1];}
  else{*p=(const char*)s;*n=s[11]&0x7f;}
  return 1;
}
void vb_shell_note(void*shell,const void*gurl){
  const char*p;unsigned n;vb_str_view((const uint8_t*)gurl,&p,&n);
  if(!vb_shell){vb_shell=shell;vb_nav_t0=vb_now();if(vb_ntp_boot==1){vb_ntp_boot=2;vb_ui_navigate(VB_NTP_URL);}}
  if(n<11||memcmp(p,"javascript:",11))uilog("UI_SHELL shell=%p loadurl=%.*s",shell,(int)(n>200?200:n),p);
}
static int vb_arena_ok(const void*p,size_t n){return p&&vb_vm_owned(p,n);}
extern volatile int vb_ime_active;
/* u16string (libc++ alternate layout): characters and length */
static int vb_u16_view(const void*str,const uint16_t**w,unsigned*n){
  const uint8_t*t=(const uint8_t*)str;
  if(t[11]&0x80){*w=(const uint16_t*)(uintptr_t)((const uint32_t*)t)[0];*n=((const uint32_t*)t)[1];}
  else{*w=(const uint16_t*)t;*n=t[11]&0x7f;}
  if(*n>8192||(*n&&*w!=(const uint16_t*)t&&!vb_arena_ok(*w,*n*2))){*n=0;return 0;}
  return 1;
}
/* UTF-16 -> UTF-8; tidy=1 folds typographic punctuation for the UI font */
static unsigned vb_u16_to_u8n(const uint16_t*w,unsigned n,char*tl,unsigned cap,int tidy){
  unsigned k=0;
  for(unsigned i=0;i<n&&k+5<cap;i++){
    unsigned c=w[i];
    if(c>=0xD800&&c<0xDC00&&i+1<n&&w[i+1]>=0xDC00&&w[i+1]<0xE000){c=0x10000+((c-0xD800)<<10)+(w[i+1]-0xDC00);i++;}
    if(tidy){if(c==0x2013||c==0x2014)c='-';else if(c==0x2018||c==0x2019)c='\'';else if(c==0x201c||c==0x201d)c='"';if(c<0x20)c=' ';}
    if(c<0x80)tl[k++]=(char)c;
    else if(c<0x800){tl[k++]=(char)(0xC0|(c>>6));tl[k++]=(char)(0x80|(c&63));}
    else if(c<0x10000){tl[k++]=(char)(0xE0|(c>>12));tl[k++]=(char)(0x80|((c>>6)&63));tl[k++]=(char)(0x80|(c&63));}
    else{tl[k++]=(char)(0xF0|(c>>18));tl[k++]=(char)(0x80|((c>>12)&63));tl[k++]=(char)(0x80|((c>>6)&63));tl[k++]=(char)(0x80|(c&63));}
  }
  tl[k]=0;return k;
}
static void vb_set_tab_title(const char*tl){
  tl_lock();
  vb_tab_t*t=&vb_tabs[vb_cur];
  if(strcmp(t->title,tl)){vb_scpy(t->title,tl,sizeof t->title);vb_ui_tabs_dirty=1;vb_ui_dirty=1;}
  if(t->nh)vb_scpy(t->h[t->hi].title,tl,sizeof t->h[t->hi].title);
  tl_unlock();
}
/* result of VB_JS_CAPTURE */
static void vb_state_result(const char*r){
  if(!vb_act){uilog("UI_STATE late %.60s",r);return;}
  int sy=atoi(r);const char*j=strchr(r,' ');j=j?j+1:"[]";
  tl_lock();
  if(vb_act_tab<vb_ntabs){
    vb_tab_t*t=&vb_tabs[vb_act_tab];
    if(vb_act_hi<t->nh){t->h[vb_act_hi].sy=sy<0?0:sy;
      int empty=!strcmp(j,"[]");
      if(strlen(j)<sizeof t->form&&(!empty||!strcmp(t->form_url,t->h[vb_act_hi].url))){vb_scpy(t->form,j,sizeof t->form);vb_scpy(t->form_url,t->h[vb_act_hi].url,sizeof t->form_url);}}
  }
  tl_unlock();
  uilog("UI_STATE tab=%d entry=%d scrollY=%d form=%.120s",vb_act_tab,vb_act_hi,sy,j);
  vb_act_fire(1);
}
void vb_title_note(void*wc,void*rfh,const void*title){(void)wc;(void)rfh;(void)title;} /* UpdateTitle: unused */
extern void vb_loadurl_hook(void),vb_finish_hook(void),vb_utfe_hook(void),vb_lstart_hook(void),vb_lstop_hook(void);
extern volatile uint32_t vb_loadurl_ret,vb_finish_ret,vb_utfe_ret,vb_lstart_ret,vb_lstop_ret;
/* WebContentsImpl::UpdateTitleForEntry(entry, const std::u16string& title) */
void vb_utfe_note(void*wc,void*entry,const void*title){
  (void)wc;const uint16_t*w;unsigned n;vb_u16_view(title,&w,&n);
  if(n>=3&&w[0]==0xE000&&w[1]=='V'&&w[2]=='B'){
    static char r[4800];vb_u16_to_u8n(w+3,n-3,r,sizeof r,0);
    {char*o=r;for(const char*q=r;*q;){if((unsigned char)q[0]==0xEE&&(unsigned char)q[1]==0x80&&((unsigned char)q[2]==0x81||(unsigned char)q[2]==0x82)){*o++=(unsigned char)q[2]==0x81?'\n':'\x01';q+=3;}else *o++=*q++;}*o=0;} /* U+E001 = line, U+E002 = disabled option: titles lose control chars */
    if(r[0]=='S')vb_state_result(r+1);
    else if(r[0]=='F')vb_find_result(r+1);
    else if(r[0]=='P')vb_pick_open(r+1);
    else if(r[0]=='K')vb_cookie_open(r+1);
    else if(r[0]=='k')vb_cookie_deleted(r+1);
    else if(r[0]=='D'){uilog("UI_DL link %.200s",r+1);if(!vb_set[S_DLLINKS])vb_dl_add(r+1);}
    else uilog("UI_JS_RESULT %.200s",r);
    return;
  }
  char tl[128];vb_u16_to_u8n(w,n,tl,sizeof tl,1);vb_ui_titles++;
  uilog("UI_TITLE_ENTRY entry=%p title=\"%s\"",entry,tl);
  if(tl[0]){vb_set_tab_title(tl);vb_hg_title(vb_tabs[vb_cur].url,tl);}
}
static void vb_dump_vt(const char*what,const void*obj,int n){
  uint32_t vp=*(const uint32_t*)obj;char b[200];int k=0;
  uilog("UI_VT %s obj=%p vptr=img+0x%x",what,obj,(unsigned)(vp-(uint32_t)(uintptr_t)img));
  for(int i=0;i<n;i++){
    uint32_t t=vp+*(const int32_t*)(uintptr_t)(vp+i*4)-(uint32_t)(uintptr_t)img;
    k+=snprintf(b+k,sizeof b-k,"%x:%x ",i*4,(unsigned)t);
    if(k>150||i==n-1){uilog("UI_VT %s %s",what,b);k=0;}
  }
}
/* entry of WebContentsImpl::DidFinishNavigation: NavigationHandle (relative
   vtable) +0x10 GetURL, +0x20 IsInPrimaryMainFrame, the two calls
   DidFinishNavigation itself makes at img+0x1cc9a7c and img+0x1cc9a98 */
static volatile int vb_dlhook_due=0; /* a page committed: put the file-link listener on it when it stops loading */
static volatile unsigned vb_commit_n=0;
static void vb_splash_loaded(void);
void vb_finish_note(void*wc,void*handle){
  {static int dumped=0;if(!dumped&&VB_UI_DIAG&16){dumped=1;
    typedef void*(*gc_t)(void*);uint32_t vp=*(const uint32_t*)wc;
    void*ctl=((gc_t)(uintptr_t)(vp+*(const int32_t*)(uintptr_t)(vp+0x14)))(wc);
    vb_dump_vt("wc",wc,200);vb_dump_vt("ctl",ctl,64);vb_dump_vt("handle",handle,64);}}
  const uint8_t*h=(const uint8_t*)handle;
  if(!vb_arena_ok(h,0x40))return;
  uint32_t vp=*(const uint32_t*)h;
  if(!((uintptr_t)vp>=(uintptr_t)img&&(uintptr_t)vp<(uintptr_t)img+0x4000000u))return;
  typedef int(*b_t)(const void*);typedef const void*(*u_t)(const void*);
  int main=((b_t)(uintptr_t)(vp+*(const int32_t*)(uintptr_t)(vp+0x20)))(handle)&1;
  const uint8_t*g=(const uint8_t*)((u_t)(uintptr_t)(vp+*(const int32_t*)(uintptr_t)(vp+0x10)))(handle);
  char url[512];url[0]=0;
  if(g){const char*p;unsigned n;vb_str_view(g,&p,&n);
    if(n>=sizeof(VB_NTP_MARK)-1&&vb_arena_ok(p,sizeof(VB_NTP_MARK)-1)&&!memcmp(p,VB_NTP_MARK,sizeof(VB_NTP_MARK)-1))strcpy(url,VB_NTP_URL);
    else if(n<sizeof url&&(n<12||vb_arena_ok(p,n))){memcpy(url,p,n);url[n]=0;}}
  int ntp=!strcmp(url,VB_NTP_URL);if(ntp&&main&&vb_ntp_boot){vb_ntp_boot=0;vb_splash_loaded();} /* its stop event can come before the commit */
  if(!main||(!ntp&&strncmp(url,"http://",7)&&strncmp(url,"https://",8))){if(main)uilog("UI_FINISH main=1 url=%.120s",url[0]?url:"(none)");return;}
  tl_lock();
  vb_tab_t*t=&vb_tabs[vb_cur];const char*how;
  if(vb_hist_target>=0&&vb_hist_target<t->nh){t->hi=vb_hist_target;vb_hist_target=-1;vb_scpy(t->h[t->hi].url,url,sizeof t->h[t->hi].url);how="history";}
  else if(vb_replace_next||(t->nh&&!strcmp(t->h[t->hi].url,url))){vb_scpy(t->h[t->hi].url,url,sizeof t->h[t->hi].url);how="same";}
  else{vb_hist_push(t,url);t->restore=0;how="push";}
  vb_replace_next=0;
  if(strcmp(t->url,url)){vb_scpy(t->url,url,sizeof t->url);vb_scpy(t->title,t->h[t->hi].title,sizeof t->title);}
  int hi=t->hi,nh=t->nh;
  tl_unlock();
  {extern volatile int vb_page_clear;vb_page_clear=1;}vb_commit_n++;
  uilog("UI_FINISH main=1 tab=%d %s hist=%d/%d url=%.160s",vb_cur,how,hi,nh,url);
  if(!ntp)vb_hg_add(url);vb_dlhook_due=!ntp;
  vb_ui_tabs_dirty=1;vb_ui_dirty=1;
}
static void vb_toast(const char*s);
void vb_lstart_note(void*wc){(void)wc;if(!vb_loading){vb_loading=1;vb_load_t0=vb_now();vb_ui_redraw=1;}}
static void vb_splash_loaded(void);
void vb_lstop_note(void*wc){
  (void)wc;vb_loading=0;vb_load_t1=vb_now();vb_ui_redraw=1;
  if(vb_nav_t0&&!vb_ntp_boot)vb_splash_loaded(); /* not for the about:blank before the NTP */
  if(vb_nav_t0){uilog("UI_LOAD_MS total=%d loading=%d url=%.120s",(int)((vb_load_t1-vb_nav_t0)/1000),(int)((vb_load_t1-vb_load_t0)/1000),vb_tabs[vb_cur].url);vb_nav_t0=0;}
  {static int dlg=0;if(!dlg){dlg=1;vb_dlg_start();}} /* the network is up by the first page */
  {int dl=vb_dlhook_due&&!vb_set[S_DLLINKS];vb_dlhook_due=0;vb_page_helpers(dl);}
  vb_page_extras(); /* zoom, desktop site */
  vb_tab_t*t=&vb_tabs[vb_cur];
  if(t->restore){
    t->restore=0;int sy=t->nh?t->h[t->hi].sy:0;
    const char*form=(t->nh&&!strcmp(t->form_url,t->h[t->hi].url))?t->form:"[]";
    int has_form=form[0]=='['&&form[1]&&form[1]!=']';
    uilog("UI_RESTORE tab=%d entry=%d scrollY=%d form=%.80s",vb_cur,t->hi,sy,form);
    if(sy>0||has_form)vb_js_restore(sy,form);
  }
}
static int vb_put_hook(uint8_t*base,uint32_t site,uint32_t island,uint16_t h0,uint16_t h1,void(*handler)(void),volatile uint32_t*ret){
  uint16_t*p=(uint16_t*)(base+site);uint8_t*isl=base+island;
  int pad=1;for(int k=0;k<8;k++)if(isl[k]!=0xd4)pad=0;
  if(p[0]!=h0||p[1]!=h1||!pad){uilog("UI_HOOK rejected site=img+0x%08x hw=%04x %04x pad=%d",site,p[0],p[1],pad);return 0;}
  uint16_t ldr[2]={0xf8df,0xf000};memcpy(isl,ldr,4);
  uint32_t h=(uint32_t)(uintptr_t)handler|1u;memcpy(isl+4,&h,4);
  *ret=(uint32_t)(uintptr_t)(base+site+4)|1u;
  int32_t off=(int32_t)(island-(site+4));
  uint32_t S=(off>>24)&1,I1=(off>>23)&1,I2=(off>>22)&1,imm10=(off>>12)&0x3ff,imm11=(off>>1)&0x7ff;
  uint32_t J1=(~(I1^S))&1,J2=(~(I2^S))&1;
  p[0]=(uint16_t)(0xf000|(S<<10)|imm10);p[1]=(uint16_t)(0x9000|(J1<<13)|(J2<<11)|imm11);
  uilog("UI_HOOK site=img+0x%08x island=img+0x%08x",site,island);
  return 1;
}
static void stage35_ui_hooks(uint8_t*base){
  vb_put_hook(base,0x2d3d574u,0x1f693d4u,0xb5b0,0xaf02,vb_loadurl_hook,&vb_loadurl_ret);
  vb_put_hook(base,0x1cc9930u,0x1f69558u,0xb5f0,0xaf03,vb_finish_hook,&vb_finish_ret);
  vb_put_hook(base,0x1ccc7d8u,0x1f694a4u,0xb5f0,0xaf03,vb_utfe_hook,&vb_utfe_ret);
  vb_put_hook(base,0x1ccefccu,0x0f91174u,0xb5f0,0xaf03,vb_lstart_hook,&vb_lstart_ret);
  vb_put_hook(base,0x1ccf104u,0x1f69324u,0xb5f0,0xaf03,vb_lstop_hook,&vb_lstop_ret);
}

/* ---------------- CPU canvases ---------------- */
#define UW 960
#define UH 544
#define VB_BAR_H 40 /* address bar on top of the page (same value in sb_graphics35.c) */
#define VB_PAGE_VH ((float)(UH-VB_BAR_H)/(float)UH) /* page rows in the FBO texture */
#define HUD_H 96
static uint32_t vb_ui_px[UW*UH];   /* START menu (with alpha) */
static uint32_t vb_hud_px[UW*HUD_H];/* hints and messages over the page */
static uint32_t*cv=vb_ui_px;static int cvh=UH;
#define RGB(r,g,b) (0xFF000000u|((uint32_t)(b)<<16)|((uint32_t)(g)<<8)|(uint32_t)(r))
/* source-over of colour c with coverage a onto d (d may be transparent) */
static uint32_t mix(uint32_t d,uint32_t c,unsigned a){
  unsigned da=d>>24;
  if(da==255){unsigned ia=255-a;
    unsigned r=((d&255)*ia+(c&255)*a)/255,g=(((d>>8)&255)*ia+((c>>8)&255)*a)/255,b=(((d>>16)&255)*ia+((c>>16)&255)*a)/255;
    return 0xFF000000u|(b<<16)|(g<<8)|r;}
  unsigned ca=(c>>24)*a/255;unsigned w=da*(255-ca)/255;unsigned oa=ca+w;if(!oa)return 0;
  unsigned r=((c&255)*ca+(d&255)*w)/oa,g=(((c>>8)&255)*ca+((d>>8)&255)*w)/oa,b=(((c>>16)&255)*ca+((d>>16)&255)*w)/oa;
  return (oa<<24)|(b<<16)|(g<<8)|r;
}
static void ui_fill(int x,int y,int w,int h,uint32_t c,unsigned a){
  if(x<0){w+=x;x=0;}if(y<0){h+=y;y=0;}if(x+w>UW)w=UW-x;if(y+h>cvh)h=cvh-y;
  for(int j=0;j<h;j++){uint32_t*r=cv+(y+j)*UW+x;for(int i=0;i<w;i++)r[i]=a>=255?c:mix(r[i],c,a);}
}
static void ui_rrect(int x,int y,int w,int h,int rad,uint32_t c,unsigned a){
  for(int j=0;j<h;j++){
    float in=0;
    if(j<rad){float dy=rad-j-0.5f;in=rad-__builtin_sqrtf((float)(rad*rad)-dy*dy);}
    else if(j>=h-rad){float dy=j-(h-rad)+0.5f;in=rad-__builtin_sqrtf((float)(rad*rad)-dy*dy);}
    int ii=(int)in;float fr=in-ii;
    ui_fill(x+ii+1,y+j,w-2*ii-2,1,c,a);
    unsigned ea=(unsigned)((1.f-fr)*a);ui_fill(x+ii,y+j,1,1,c,ea);ui_fill(x+w-ii-1,y+j,1,1,c,ea);
  }
}
static void ui_disc(float cx,float cy,float r,uint32_t c,unsigned a){
  for(int y=(int)(cy-r-1);y<=(int)(cy+r+1);y++)for(int x=(int)(cx-r-1);x<=(int)(cx+r+1);x++){
    if(x<0||y<0||x>=UW||y>=cvh)continue;
    float dx=x+0.5f-cx,dy=y+0.5f-cy,d=__builtin_sqrtf(dx*dx+dy*dy);
    float cov=r+0.5f-d;if(cov<=0)continue;if(cov>1)cov=1;
    uint32_t*p=cv+y*UW+x;*p=mix(*p,c,(unsigned)(cov*a));
  }
}
static void ui_line(float x0,float y0,float x1,float y1,float w,uint32_t c){
  float dx=x1-x0,dy=y1-y0,L=__builtin_sqrtf(dx*dx+dy*dy);int n=(int)(L*2)+1;
  for(int i=0;i<=n;i++){float t=(float)i/n;ui_disc(x0+dx*t,y0+dy*t,w*0.5f,c,255);}
}
/* filled triangle, 4x4 supersampled coverage */
static void ui_tri(float x0,float y0,float x1,float y1,float x2,float y2,uint32_t c){
  float mnx=x0<x1?(x0<x2?x0:x2):(x1<x2?x1:x2),mxx=x0>x1?(x0>x2?x0:x2):(x1>x2?x1:x2);
  float mny=y0<y1?(y0<y2?y0:y2):(y1<y2?y1:y2),mxy=y0>y1?(y0>y2?y0:y2):(y1>y2?y1:y2);
  float ar=(x1-x0)*(y2-y0)-(y1-y0)*(x2-x0);if(ar==0)return;
  for(int y=(int)mny;y<=(int)mxy;y++)for(int x=(int)mnx;x<=(int)mxx;x++){
    if(x<0||y<0||x>=UW||y>=cvh)continue;int in=0;
    for(int j=0;j<4;j++)for(int i=0;i<4;i++){float sx=x+(i+0.5f)/4,sy=y+(j+0.5f)/4;
      float w0=((x1-sx)*(y2-sy)-(y1-sy)*(x2-sx))/ar,w1=((x2-sx)*(y0-sy)-(y2-sy)*(x0-sx))/ar,w2=1-w0-w1;
      if(w0>=0&&w1>=0&&w2>=0)in++;}
    if(in){uint32_t*p=cv+y*UW+x;*p=mix(*p,c,in*255/16);}
  }
}
/* a Material Symbols coverage mask tinted with c */
static void ui_icon(const vb_icon*ic,int x,int y,uint32_t c){
  for(int j=0;j<ic->h;j++){int yy=y+j;if(yy<0||yy>=cvh)continue;
    for(int i=0;i<ic->w;i++){int xx=x+i;if(xx<0||xx>=UW)continue;unsigned a=ic->a[j*ic->w+i];if(!a)continue;
      uint32_t*d=cv+yy*UW+xx;*d=mix(*d,c|0xFF000000u,a);}}
}
static void ui_img(const vb_img*g,int x,int y){
  for(int j=0;j<g->h;j++){int yy=y+j;if(yy<0||yy>=cvh)continue;
    for(int i=0;i<g->w;i++){int xx=x+i;if(xx<0||xx>=UW)continue;uint32_t s=g->px[j*g->w+i];unsigned a=s>>24;if(!a)continue;
      uint32_t*d=cv+yy*UW+xx;*d=mix(*d,s|0xFF000000u,a);}}
}
typedef struct{const unsigned char*px;const vb_glyph*g;int asc;}ui_font;
static const ui_font F_S={vb_font_s_px,vb_font_s_g,VB_FONT_S_ASC},F_M={vb_font_m_px,vb_font_m_g,VB_FONT_M_ASC},F_B={vb_font_b_px,vb_font_b_g,VB_FONT_B_ASC};
/* next code point of a UTF-8 string, mapped to the font's Latin-1 range */
static unsigned ui_u8(const char**ps){
  const unsigned char*s=(const unsigned char*)*ps;unsigned c=*s++;
  if(c>=0xC0&&c<0xE0&&(*s&0xC0)==0x80){c=((c&31)<<6)|(*s++&63);}
  else if(c>=0xE0&&c<0xF0&&(s[0]&0xC0)==0x80&&(s[1]&0xC0)==0x80){c=((c&15)<<12)|((s[0]&63)<<6)|(s[1]&63);s+=2;}
  else if(c>=0xF0){while((*s&0xC0)==0x80)s++;c='?';}
  else if(c>=0x80)c='?';
  *ps=(const char*)s;
  if(c==0x2026)c='.';
  if(c<32||(c>=127&&c<160)||c>255)c='?';
  return c;
}
static int ui_text_w(const ui_font*f,const char*s){int w=0;while(*s){unsigned c=ui_u8(&s);w+=f->g[c-32].adv;}return w;}
/* draws Latin-1 text with its top at y; clipped at maxw with "..." */
static int ui_text(const ui_font*f,int x,int y,const char*s,uint32_t col,int maxw){
  int x0=x,ell=ui_text_w(f,"...");int full=ui_text_w(f,s)<=maxw;
  while(*s){
    unsigned c=ui_u8(&s);
    const vb_glyph*g=&f->g[c-32];
    if(!full&&x-x0+g->adv>maxw-ell){ui_text(f,x,y,"...",col,ell+4);return x-x0+ell;}
    for(int j=0;j<g->h;j++){
      int yy=y+g->by+j;if(yy<0||yy>=cvh)continue;
      const unsigned char*row=f->px+g->off+j*g->w;
      for(int i=0;i<g->w;i++){int xx=x+g->bx+i;if(xx<0||xx>=UW||!row[i])continue;
        uint32_t*d=cv+yy*UW+xx;*d=mix(*d,col,row[i]);}
    }
    x+=g->adv;
  }
  return x-x0;
}
/* glyph + label pairs of a hint bar; returns the width */
static int ui_hint(int x,int y,const vb_img*g1,const vb_img*g2,const char*label,uint32_t col){
  int x0=x;
  ui_img(g1,x,y+(22-g1->h)/2);x+=g1->w+2;
  if(g2){ui_img(g2,x,y+(22-g2->h)/2);x+=g2->w+2;}
  x+=4;x+=ui_text(&F_S,x,y,label,col,400);
  return x-x0+18;
}
static void vb_host_of(const char*url,char*host,int cap){
  const char*h=strstr(url,"://");h=h?h+3:url;if(!strncmp(h,"www.",4))h+=4;
  int n=0;while(h[n]&&h[n]!='/'&&h[n]!='?'&&h[n]!=':'&&n<cap-1){host[n]=h[n];n++;}host[n]=0;
}

/* ---------------- START menu layout ---------------- */
#define TB_H 64
#define GRID_X 16
#define GRID_Y 104
#define CARD_W 176
#define CARD_H 190
#define CARD_GAP 12
#define GRID_COLS 5
#define THUMB_X 6
#define THUMB_Y 36
#define THUMB_W 164
#define THUMB_H 118
#define HELP_Y 508
enum{TB_BACK,TB_FWD,TB_RELOAD,TB_OMNI,TB_STAR,TB_NEW,TB_MENU,TB_N};
static volatile int vb_an_open_req=0,vb_an_close_req=0,vb_an_hold=0,vb_an_tab=0,vb_pg_dir=1;static volatile unsigned vb_an_commit=0; /* stage35_menuanim.inc */
static volatile int vb_ui_page=0; /* menu section: tabs, history, downloads, settings (stage35_pages.inc) */
static void tb_rect(int k,int*x,int*y,int*w,int*h){
  static const short r[TB_N][4]={{14,12,40,40},{60,12,40,40},{106,12,40,40},{160,10,616,44},{728,12,40,40},{786,12,40,40},{880,12,40,40}};
  *x=r[k][0];*y=r[k][1];*w=r[k][2];*h=r[k][3];
}
static void card_xy(int i,int*x,int*y){*x=GRID_X+(i%GRID_COLS)*(CARD_W+CARD_GAP);*y=GRID_Y+(i/GRID_COLS)*(CARD_H+CARD_GAP);}
static uint32_t vb_host_color(const char*host){
  static const uint32_t pal[6]={RGB(66,133,244),RGB(219,68,55),RGB(15,157,88),RGB(244,160,0),RGB(171,71,188),RGB(0,172,193)};
  unsigned h=0;for(const char*p=host;*p;p++)h=h*31+(unsigned char)*p;return pal[h%6];
}
static void ui_toolbar_icon(int k,int cx,int cy,uint32_t c,uint32_t bg){ /* Material Symbols */
  (void)bg;static const vb_icon*const ic[TB_N]={&I_BACK,&I_FWD,&I_RELOAD,NULL,&I_STAR,&I_ADD,&I_MORE};
  if(k>=0&&k<TB_N&&ic[k])ui_icon(ic[k],cx-ic[k]->w/2,cy-ic[k]->h/2,c);
}
static void ui_chev(int cx,int cy,int dir,uint32_t c){const vb_icon*ic=dir<0?&I_CHEV_L:&I_CHEV_R;ui_icon(ic,cx-ic->w/2,cy-ic->h/2,c);}
#include "stage35_extra.inc"
#include "stage35_dialogs.inc"
#include "stage35_pages.inc"
static void vb_ui_render0(void){
  cv=vb_ui_px;cvh=UH;
  memset(vb_ui_px,0,sizeof vb_ui_px);
  const vb_tab_t*ct=&vb_tabs[vb_cur];
  /* toolbar */
  ui_fill(0,0,UW,TB_H,RGB(32,33,36),255);
  ui_fill(0,TB_H-1,UW,1,RGB(60,64,67),255);
  int zone=vb_ui_zone,col=vb_ui_col;
  for(int k=0;k<TB_N;k++){
    int x,y,w,h;tb_rect(k,&x,&y,&w,&h);int sel=zone==0&&col==k;
    if(k==TB_OMNI){
      ui_rrect(x,y,w,h,22,sel?RGB(138,180,248):RGB(48,49,52),255);
      ui_rrect(x+2,y+2,w-4,h-4,20,RGB(48,49,52),255);
      const char*u=ct->url;int secure=!strncmp(u,"https://",8);
      if(secure)u+=8;else if(!strncmp(u,"http://",7))u+=7;
      /* lock */
      int lx=x+18,ly=y+14;
      ui_icon(secure?&I_LOCK:&I_SEARCH,lx-1,ly,RGB(154,160,166));
      if(vb_is_ntp(ct->url)){ui_icon(&I_SEARCH,lx-1,ly,RGB(154,160,166));ui_text(&F_M,x+40,y+11,L_("Pesquise ou digite um endereço","Search or type a URL"),RGB(154,160,166),w-100);continue;}
      char host[96];vb_host_of(ct->url,host,sizeof host);
      const char*rest=strchr(u,'/');
      int tx=x+40;int hw=ui_text(&F_M,tx,y+11,host,RGB(232,234,237),w-100);
      if(rest&&rest[1])ui_text(&F_M,tx+hw,y+11,rest,RGB(154,160,166),w-100-hw);
      continue;
    }
    int can=1;
    if(k==TB_BACK)can=ct->hi>0;
    if(k==TB_FWD)can=ct->hi+1<ct->nh;
    if(k==TB_STAR)can=!strncmp(ct->url,"http",4);
    if(sel)ui_disc(x+w/2.f,y+h/2.f,20,RGB(66,133,244),255);
    if(k==TB_MENU&&vb_pop_open&&!sel)ui_disc(x+w/2.f,y+h/2.f,20,RGB(60,64,67),255);
    if(k==TB_STAR&&can&&vb_fav_find(ct->url)>=0){ui_icon(&I_STAR_ON,x+w/2-11,y+h/2-11,sel?RGB(255,255,255):RGB(138,180,248));continue;}
    ui_toolbar_icon(k,x+w/2,y+h/2,sel?RGB(255,255,255):can?RGB(232,234,237):RGB(95,99,104),RGB(32,33,36));
  }
  /* tab count, like Chrome's square */
  {int x=838,y=18;ui_rrect(x,y,28,28,6,RGB(232,234,237),255);ui_rrect(x+2,y+2,24,24,5,RGB(32,33,36),255);
   char n[4];snprintf(n,sizeof n,"%d",vb_ntabs);ui_text(&F_B,x+14-ui_text_w(&F_B,n)/2,y+1,n,RGB(232,234,237),28);}
  /* the loading line and the frame of the focused card are GPU quads */
  if(vb_ui_page!=PG_TABS){vb_pages_render(zone);return;}
  ui_chip_strip();
  /* cards */
  int ncards=vb_ntabs+(vb_ntabs<VB_TABS_MAX?1:0);
  for(int i=0;i<ncards;i++){
    int x,y;card_xy(i,&x,&y);
    if(i<vb_ntabs){
      const vb_tab_t*tb=&vb_tabs[i];int cur=i==vb_cur;
      ui_rrect(x,y,CARD_W,CARD_H,12,cur?RGB(41,59,92):RGB(48,49,52),255);
      char host[96];vb_host_of(tb->url,host,sizeof host);
      uint32_t hc=vb_host_color(host);
      ui_disc(x+18,y+18,10,hc,255);
      char ini[2]={host[0]?(char)(host[0]>='a'&&host[0]<='z'?host[0]-32:host[0]):'?',0};
      ui_text(&F_S,x+18-ui_text_w(&F_S,ini)/2,y+9,ini,RGB(255,255,255),20);
      const char*ti=tb->title[0]?tb->title:host[0]?host:L_("(sem título)","(untitled)");
      ui_text(&F_S,x+34,y+9,ti,RGB(232,234,237),CARD_W-62);
      ui_icon(&I_CLOSE,x+CARD_W-26,y+8,RGB(189,193,198));
      /* thumbnail area: the GPU draws the thumbnail over it when there is one */
      ui_rrect(x+THUMB_X,y+THUMB_Y,THUMB_W,THUMB_H,6,RGB(32,33,36),255);
      ui_disc(x+THUMB_X+THUMB_W/2.f,y+THUMB_Y+THUMB_H/2.f,26,hc,255);
      ui_text(&F_B,x+THUMB_X+THUMB_W/2-ui_text_w(&F_B,ini)/2,y+THUMB_Y+THUMB_H/2-14,ini,RGB(255,255,255),40);
      const char*tu=tb->url;if(!strncmp(tu,"https://",8))tu+=8;else if(!strncmp(tu,"http://",7))tu+=7;
      ui_text(&F_S,x+8,y+CARD_H-27,tu,cur?RGB(174,203,250):RGB(154,160,166),CARD_W-16);
    }else{
      ui_rrect(x,y,CARD_W,CARD_H,12,RGB(41,42,45),255);
      ui_rrect(x+2,y+2,CARD_W-4,CARD_H-4,11,RGB(36,37,40),255);
      ui_disc(x+CARD_W/2.f,y+CARD_H/2.f-14,26,RGB(48,49,52),255);
      ui_icon(&I_ADD_BIG,x+CARD_W/2-18,y+CARD_H/2-32,RGB(138,180,248));
      ui_text(&F_B,x+CARD_W/2-ui_text_w(&F_B,L_("Nova aba","New tab"))/2,y+CARD_H/2+22,L_("Nova aba","New tab"),RGB(138,180,248),CARD_W);
    }
  }
  /* message */
  if(vb_ui_status[0]){int w=ui_text_w(&F_M,vb_ui_status)+40;ui_rrect((UW-w)/2,HELP_Y-48,w,38,19,RGB(60,64,67),255);ui_text(&F_M,(UW-w)/2+20,HELP_Y-41,vb_ui_status,RGB(232,234,237),w);}
  /* hint bar with the PS buttons */
  ui_fill(0,HELP_Y,UW,UH-HELP_Y,RGB(32,33,36),255);
  ui_fill(0,HELP_Y,UW,1,RGB(60,64,67),255);
  int x=16,y=HELP_Y+7;uint32_t hc=RGB(189,193,198);
  x+=ui_hint(x,y,&G_CROSS,NULL,L_("Abrir","Open"),hc);
  if(zone==1&&vb_ui_gsel<vb_ntabs)x+=ui_hint(x,y,&G_SQUARE,NULL,L_("Fechar aba","Close tab"),hc);
  x+=ui_hint(x,y,&G_TRIANGLE,NULL,L_("Endereço","Address"),hc);
  x+=ui_hint(x,y,&G_L,&G_R,L_("Seções","Sections"),hc);
  x+=ui_hint(x,y,&G_CIRCLE,&G_START,L_("Voltar à página","Back to page"),hc);
}
static void vb_ui_render(void){
  if(vb_pick_on){cv=vb_ui_px;cvh=UH;memset(vb_ui_px,0,sizeof vb_ui_px);vb_pick_render();return;}
  if(vb_qr_on){vb_ui_render0();vb_qr_render();return;}
  vb_ui_render0();
  if(vb_pop_open)vb_pop_render();
}
/* hints and messages over the page (HUD canvas, drawn at y=UH-HUD_H) */
static char vb_toast_s[96];static volatile int64_t vb_toast_until=0;static volatile int64_t vb_help_until=0;static volatile int vb_help_on=0;
static void vb_toast(const char*s){vb_scpy(vb_toast_s,s,sizeof vb_toast_s);vb_toast_until=vb_now()+1400000;vb_hud_dirty=1;vb_ui_redraw=1;}
static int vb_hud_visible(int64_t now){return now<vb_toast_until||vb_help_on||now<vb_help_until||vb_find_on;}
static void vb_hud_render(int64_t now){
  cv=vb_hud_px;cvh=HUD_H;memset(vb_hud_px,0,sizeof vb_hud_px);
  if(vb_find_on){vb_find_hud(HUD_H-44);
    if(now<vb_toast_until&&vb_toast_s[0]){int w=ui_text_w(&F_M,vb_toast_s)+40;ui_rrect((UW-w)/2,HUD_H-84,w,36,18,RGB(60,64,67),240);ui_text(&F_M,(UW-w)/2+20,HUD_H-78,vb_toast_s,RGB(240,240,240),w);}
    return;}
  if(vb_help_on||now<vb_help_until){
    /* one line, centered: what the buttons do on the page */
    const struct{const vb_img*g1,*g2;const char*t;}it[6]={{&G_CROSS,NULL,L_("Clicar","Click")},{&G_CIRCLE,NULL,L_("Voltar","Back")},
      {&G_SQUARE,NULL,L_("Recarregar","Reload")},{&G_TRIANGLE,NULL,L_("Teclado / endereço","Keyboard / address")},{&G_L,&G_R,L_("Voltar / Avançar","Back / Forward")},{&G_START,NULL,L_("Abas","Tabs")}};
    int tw=0;for(int i=0;i<6;i++)tw+=it[i].g1->w+2+(it[i].g2?it[i].g2->w+2:0)+4+ui_text_w(&F_S,it[i].t)+18;
    tw-=18;int pw=tw+36,px=(UW-pw)/2;
    ui_rrect(px,HUD_H-42,pw,36,18,RGB(32,33,36),235);
    int x=px+18,y=HUD_H-35;uint32_t hc=RGB(220,222,226);
    for(int i=0;i<6;i++)x+=ui_hint(x,y,it[i].g1,it[i].g2,it[i].t,hc);
  }
  if(now<vb_toast_until&&vb_toast_s[0]){
    int w=ui_text_w(&F_M,vb_toast_s)+40,yy=(vb_help_on||now<vb_help_until)?HUD_H-84:HUD_H-44;
    ui_rrect((UW-w)/2,yy,w,36,18,RGB(60,64,67),240);ui_text(&F_M,(UW-w)/2+20,yy+6,vb_toast_s,RGB(240,240,240),w);
  }
}

#include "stage35_splash.inc"

/* ---------------- GPU thread: compose page + UI ---------------- */
extern GLuint vglUiCurrentVao(void);
extern GLuint vb_page_fbo,vb_page_tex;extern volatile uint32_t vb_page_binds;extern volatile int64_t vb_page_bind_us;
extern volatile uint32_t vb_gfx35_swaps;
#ifndef VB_PAGE_FLIP
#define VB_PAGE_FLIP 1 /* FBO texture rows bottom-up, as in GL */
#endif
static GLuint bar_tex=0,spl_tex=0,ui_prog=0,ui_tex=0,hud_tex=0,cur_tex=0,white_tex=0,ui_vbo=0,ui_vao=0;
static GLint u_r=-1,u_t=-1,u_c=-1,u_s=-1;
static GLuint vb_thumb_tex[VB_TABS_MAX],vb_thumb_fbo[VB_TABS_MAX];
static GLuint ui_mktex(int w,int h,const void*px,GLint filt){
  GLuint t=0;glGenTextures(1,&t);glBindTexture(GL_TEXTURE_2D,t);
  glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,filt);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,filt);
  glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
  glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,w,h,0,GL_RGBA,GL_UNSIGNED_BYTE,px);
  return t;
}
static int ui_gl_init(void){
  if(ui_prog)return 1;
  static int failed=0;if(failed)return 0;
  static const char*vs="attribute vec2 a_pos;uniform vec4 u_r;uniform vec4 u_t;varying vec2 v_uv;"
    "void main(){v_uv=u_t.xy+a_pos*u_t.zw;vec2 p=u_r.xy+a_pos*u_r.zw;gl_Position=vec4(p.x/480.0-1.0,1.0-p.y/272.0,0.0,1.0);}";
  static const char*fs="precision mediump float;uniform sampler2D u_tex;uniform vec4 u_c;varying vec2 v_uv;"
    "void main(){gl_FragColor=texture2D(u_tex,v_uv)*u_c;}";
  GLuint v=glCreateShader(GL_VERTEX_SHADER),f=glCreateShader(GL_FRAGMENT_SHADER);
  glShaderSource(v,1,&vs,NULL);glCompileShader(v);glShaderSource(f,1,&fs,NULL);glCompileShader(f);
  GLuint p=glCreateProgram();glAttachShader(p,v);glAttachShader(p,f);
  glBindAttribLocation(p,0,"a_pos");glLinkProgram(p);
  GLint ok=0;glGetProgramiv(p,GL_LINK_STATUS,&ok);
  uilog("UI_GL_PROGRAM link=%d page_fbo=0x%x",ok,(unsigned)vb_page_fbo);
  if(!ok){failed=1;return 0;}
  ui_prog=p;u_r=glGetUniformLocation(p,"u_r");u_t=glGetUniformLocation(p,"u_t");u_c=glGetUniformLocation(p,"u_c");u_s=glGetUniformLocation(p,"u_tex");
  ui_tex=ui_mktex(UW,UH,NULL,GL_NEAREST);hud_tex=ui_mktex(UW,HUD_H,NULL,GL_NEAREST);bar_tex=ui_mktex(UW,VB_BAR_H,NULL,GL_NEAREST);
  cur_tex=ui_mktex(G_CURSOR.w,G_CURSOR.h,G_CURSOR.px,GL_NEAREST);
  spl_tex=ui_mktex(SPL_W,SPL_H,NULL,GL_LINEAR);
  static const uint32_t w1=0xFFFFFFFFu;white_tex=ui_mktex(1,1,&w1,GL_NEAREST);
  static const float q[8]={0,0, 1,0, 0,1, 1,1};
  glGenVertexArrays(1,&ui_vao);glBindVertexArray(ui_vao);
  glGenBuffers(1,&ui_vbo);glBindBuffer(GL_ARRAY_BUFFER,ui_vbo);glBufferData(GL_ARRAY_BUFFER,sizeof q,q,GL_STATIC_DRAW);
  glEnableVertexAttribArray(0);glVertexAttribPointer(0,2,GL_FLOAT,GL_FALSE,8,(void*)0);
  return 1;
}
static void ui_quad(GLuint tex,float x,float y,float w,float h,float u0,float v0,float us,float vs,float r,float g,float b,float a){
  glBindTexture(GL_TEXTURE_2D,tex);
  glUniform4f(u_r,x,y,w,h);glUniform4f(u_t,u0,v0,us,vs);glUniform4f(u_c,r,g,b,a);
  glDrawArrays(GL_TRIANGLE_STRIP,0,4);
}
static void spl_draw_dots(float t){
  if(!spl_dot_tex){
    static uint32_t d[SPL_DOT*SPL_DOT];const float c=SPL_DOT/2.f,rad=9*SPL_K;
    for(int y=0;y<SPL_DOT;y++)for(int x=0;x<SPL_DOT;x++){
      float dx=x+0.5f-c,dy=y+0.5f-c,a=spl_clamp(rad+0.5f-__builtin_sqrtf(dx*dx+dy*dy));
      d[y*SPL_DOT+x]=0x00ffffffu|((uint32_t)(a*255.f+0.5f)<<24);
    }
    spl_dot_tex=ui_mktex(SPL_DOT,SPL_DOT,d,GL_LINEAR);
  }
  for(int i=0;i<4;i++){
    uint32_t c=spl_col[i];float x=UW/2.f+spl_pos[i]*SPL_K,y=UH/2.f+spl_bounce_y(t,i)*SPL_K;
    ui_quad(spl_dot_tex,x-SPL_DOT/2.f,y-SPL_DOT/2.f,SPL_DOT,SPL_DOT,0,0,1,1,(c&255)/255.f,((c>>8)&255)/255.f,((c>>16)&255)/255.f,1);
  }
}
/* the page texture (or a plain background without the page FBO) */
static void ui_page(float x,float y,float w,float h,float u0,float us,float k){
  if(vb_page_tex){
    /* Chromium draws the page in the bottom UH-VB_BAR_H rows of the FBO
       (window surface height), top row last */
    if(VB_PAGE_FLIP)ui_quad(vb_page_tex,x,y,w,h,u0,VB_PAGE_VH,us,-VB_PAGE_VH,k,k,k,1);
    else ui_quad(vb_page_tex,x,y,w,h,u0,0,us,VB_PAGE_VH,k,k,k,1);
  }else ui_quad(white_tex,x,y,w,h,0,0,1,1,0.09f*k,0.10f*k,0.12f*k,1);
}
static int vb_thumb_make(int s){
  if(vb_thumb_fbo[s])return 1;
  GLuint t=ui_mktex(TW,TH,NULL,GL_LINEAR),f=0;
  glGenFramebuffers(1,&f);glBindFramebuffer(GL_FRAMEBUFFER,f);
  glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,t,0);
  GLenum st=glCheckFramebufferStatus(GL_FRAMEBUFFER);
  if(st!=GL_FRAMEBUFFER_COMPLETE){uilog("UI_THUMB fbo status=0x%x",(unsigned)st);return 0;}
  vb_thumb_tex[s]=t;vb_thumb_fbo[s]=f;return 1;
}
static void ui_thumb_capture(int s){
  if(!vb_page_tex||!vb_gfx35_swaps||!vb_thumb_make(s))return;
  glBindFramebuffer(GL_FRAMEBUFFER,vb_thumb_fbo[s]);glViewport(0,0,TW,TH);
  /* drawn with the same mapping as on screen, so the thumbnail texture has
     the page texture's row order */
  ui_page(0,0,UW,UH,0,1,1);
  vb_thumb_ok[s]=1;
  /* copy for the memory card (zero on Vita3K: no GPU read-back there) */
  static uint32_t tmp[TW*TH];
  glReadPixels(0,0,TW,TH,GL_RGBA,GL_UNSIGNED_BYTE,tmp);
  uint32_t any=0;for(int i=0;i<TW*TH;i+=97)any|=tmp[i]&0xffffff;
  if(any){memcpy(vb_thumb_px[s],tmp,sizeof tmp);vb_thumb_save[s]=1;vb_ui_tabs_dirty=1;}
  uilog("UI_THUMB slot=%d readback=%d",s,any?1:0);
}
/* video of a punch-out SbPlayer (sb_player35.c), drawn over the page hole
   at the player's bounds: three GL_ALPHA plane textures whose GXM
   descriptors point at the decoder's YUV420 frame in place (no copy) */
#include <psp2/gxm.h>
typedef struct{const uint8_t*y,*u,*v;int pitch,h16,w,h,bx,by,bw,bh;}vb_video_out;
extern int vb_video_acquire(vb_video_out*);extern void vb_video_on_swap(void);extern volatile int vb_video_active;
extern SceGxmTexture*vglGetGxmTexture(GLenum);
static GLuint vid_prog=0,vid_tex[3];static int vid_pitch=0,vid_h16=0,vid_failed=0;static GLint vu_r=-1,vu_t=-1;
volatile uint32_t vb_video_draws=0;
static void ui_video(void){
  vb_video_out o;
  if(vid_failed||!vb_video_acquire(&o))return;
  if(!vid_prog){
    static const char*vs="attribute vec2 a_pos;uniform vec4 u_r;uniform vec4 u_t;varying vec2 v_uv;"
      "void main(){v_uv=u_t.xy+a_pos*u_t.zw;vec2 p=u_r.xy+a_pos*u_r.zw;gl_Position=vec4(p.x/480.0-1.0,1.0-p.y/272.0,0.0,1.0);}";
    static const char*fs="precision mediump float;uniform sampler2D t_y;uniform sampler2D t_u;uniform sampler2D t_v;varying vec2 v_uv;"
      "void main(){float y=1.1644*(texture2D(t_y,v_uv).a-0.0627);float u=texture2D(t_u,v_uv).a-0.5;float v=texture2D(t_v,v_uv).a-0.5;"
      "gl_FragColor=vec4(y+1.5960*v,y-0.3918*u-0.8130*v,y+2.0172*u,1.0);}";
    GLuint v=glCreateShader(GL_VERTEX_SHADER),f=glCreateShader(GL_FRAGMENT_SHADER);
    glShaderSource(v,1,&vs,NULL);glCompileShader(v);glShaderSource(f,1,&fs,NULL);glCompileShader(f);
    GLuint p=glCreateProgram();glAttachShader(p,v);glAttachShader(p,f);glBindAttribLocation(p,0,"a_pos");glLinkProgram(p);
    GLint ok=0;glGetProgramiv(p,GL_LINK_STATUS,&ok);uilog("UI_VIDEO program link=%d",ok);
    if(!ok){vid_failed=1;return;}
    vid_prog=p;vu_r=glGetUniformLocation(p,"u_r");vu_t=glGetUniformLocation(p,"u_t");
    glUseProgram(p);glUniform1i(glGetUniformLocation(p,"t_y"),0);glUniform1i(glGetUniformLocation(p,"t_u"),1);glUniform1i(glGetUniformLocation(p,"t_v"),2);
    glGenTextures(3,vid_tex);
  }
  GLint b1=0,b2=0;glActiveTexture(GL_TEXTURE1);glGetIntegerv(GL_TEXTURE_BINDING_2D,&b1);glActiveTexture(GL_TEXTURE2);glGetIntegerv(GL_TEXTURE_BINDING_2D,&b2);
  const uint8_t*pl[3]={o.y,o.u,o.v};
  for(int i=0;i<3;i++){
    int w=i?o.pitch/2:o.pitch,h=i?o.h16/2:o.h16;
    glActiveTexture(GL_TEXTURE0+i);glBindTexture(GL_TEXTURE_2D,vid_tex[i]);
    if(o.pitch!=vid_pitch||o.h16!=vid_h16){
      glTexImage2D(GL_TEXTURE_2D,0,GL_ALPHA,w,h,0,GL_ALPHA,GL_UNSIGNED_BYTE,NULL);
      glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
      glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
    }
    SceGxmTexture*g=vglGetGxmTexture(GL_TEXTURE_2D);
    if(g)sceGxmTextureInitLinear(g,pl[i],sceGxmTextureGetFormat(g),(unsigned)w,(unsigned)h,0);
  }
  if(o.pitch!=vid_pitch||o.h16!=vid_h16){uilog("UI_VIDEO layout=%dx%d picture=%dx%d bounds=%d,%d %dx%d",o.pitch,o.h16,o.w,o.h,o.bx,o.by,o.bw,o.bh);vid_pitch=o.pitch;vid_h16=o.h16;}
  glUseProgram(vid_prog);
  /* letterboxed into the bounds, keeping the picture's aspect */
  float bw=(float)o.bw,bh=(float)o.bh,ar=(float)o.w/(float)o.h,x=(float)o.bx,y=(float)o.by+VB_BAR_H;
  if(bw/bh>ar){float nw=bh*ar;x+=(bw-nw)/2;bw=nw;}else{float nh=bw/ar;y+=(bh-nh)/2;bh=nh;}
  glUniform4f(vu_r,x,y,bw,bh);glUniform4f(vu_t,0,0,(float)o.w/(float)o.pitch,(float)o.h/(float)o.h16);
  glDrawArrays(GL_TRIANGLE_STRIP,0,4);vb_video_draws++;
  glActiveTexture(GL_TEXTURE2);glBindTexture(GL_TEXTURE_2D,(GLuint)b2);glActiveTexture(GL_TEXTURE1);glBindTexture(GL_TEXTURE_2D,(GLuint)b1);
  glActiveTexture(GL_TEXTURE0);glUseProgram(ui_prog);
}
/* ---------------- address bar (always on top of the page) ----------------
 * Back, forward, reload, the address field (current URL; tap or Triangle
 * opens the keyboard: address or search) and the tab count (opens the tabs
 * menu, like START). Drawn on the GPU thread when its content changes; taps
 * are handled on the input thread (vb_bar_tap). */
static uint32_t vb_bar_px[UW*VB_BAR_H];
enum{BAR_BACK,BAR_FWD,BAR_RELOAD,BAR_OMNI,BAR_TABS,BAR_N};
static void bar_rect(int k,int*x,int*w){
  static const short r[BAR_N][2]={{4,36},{42,36},{80,36},{122,UW-122-56},{UW-50,44}};
  *x=r[k][0];*w=r[k][1];
}
static int bar_hit(float x){for(int k=0;k<BAR_N;k++){int bx,bw;bar_rect(k,&bx,&bw);if(x>=bx-2&&x<bx+bw+2)return k;}return -1;}
static unsigned vb_bar_sig=0;
static int vb_bar_changed(void){
  const vb_tab_t*ct=&vb_tabs[vb_cur];unsigned h=2166136261u;
  for(const char*p=ct->url;*p;p++)h=(h^(unsigned char)*p)*16777619u;
  h=(h^(unsigned)ct->hi)*16777619u;h=(h^(unsigned)ct->nh)*16777619u;h=(h^(unsigned)vb_ntabs)*16777619u;
  h=(h^(unsigned)vb_loading)*16777619u;
  if(h==vb_bar_sig)return 0;vb_bar_sig=h;return 1;
}
static void vb_bar_render(void){
  uint32_t*sv=cv;int svh=cvh;cv=vb_bar_px;cvh=VB_BAR_H;
  const vb_tab_t*ct=&vb_tabs[vb_cur];
  ui_fill(0,0,UW,VB_BAR_H,RGB(32,33,36),255);
  ui_fill(0,VB_BAR_H-1,UW,1,RGB(60,64,67),255);
  int cy=VB_BAR_H/2;
  for(int k=0;k<BAR_N;k++){
    int x,w;bar_rect(k,&x,&w);
    if(k==BAR_OMNI){
      int y=5,h=VB_BAR_H-10;
      ui_rrect(x,y,w,h,h/2,RGB(48,49,52),255);
      const char*u=ct->url;int secure=!strncmp(u,"https://",8);
      if(vb_is_ntp(u)||!u[0]){ui_icon(&I_SEARCH,x+12,cy-9,RGB(154,160,166));ui_text(&F_M,x+38,y+3,L_("Pesquise no Google ou digite um endereço","Search Google or type a URL"),RGB(154,160,166),w-50);continue;}
      ui_icon(secure?&I_LOCK:&I_SEARCH,x+12,cy-(secure?8:9),RGB(154,160,166));
      if(secure)u+=8;else if(!strncmp(u,"http://",7))u+=7;
      char host[96];vb_host_of(ct->url,host,sizeof host);
      const char*rest=strchr(u,'/');
      int hw=ui_text(&F_M,x+38,y+3,host[0]?host:u,RGB(232,234,237),w-50);
      if(host[0]&&rest&&rest[1])ui_text(&F_M,x+38+hw,y+3,rest,RGB(154,160,166),w-50-hw);
      continue;
    }
    if(k==BAR_TABS){
      int bx=x+(w-26)/2,by=cy-13;ui_rrect(bx,by,26,26,6,RGB(232,234,237),255);ui_rrect(bx+2,by+2,22,22,5,RGB(32,33,36),255);
      char n[4];snprintf(n,sizeof n,"%d",vb_ntabs);ui_text(&F_B,bx+13-ui_text_w(&F_B,n)/2,by,n,RGB(232,234,237),26);
      continue;
    }
    int can=k==BAR_BACK?ct->hi>0:k==BAR_FWD?ct->hi+1<ct->nh:1;
    ui_toolbar_icon(k==BAR_BACK?TB_BACK:k==BAR_FWD?TB_FWD:TB_RELOAD,x+w/2,cy,can?RGB(232,234,237):RGB(95,99,104),RGB(32,33,36));
  }
  cv=sv;cvh=svh;
}
#include "stage35_menuanim.inc"
static void ui_compose(void){
  GLint prog=0,atex=GL_TEXTURE0,tex0=0,abuf=0,fbo=0,vp[4]={0,0,UW,UH},rowlen=0,bs=0,bd=0,bsa=0,bda=0,be=0,bea=0;GLboolean cm[4]={1,1,1,1};
  GLboolean e_blend=glIsEnabled(GL_BLEND),e_sc=glIsEnabled(GL_SCISSOR_TEST),e_dt=glIsEnabled(GL_DEPTH_TEST),e_st=glIsEnabled(GL_STENCIL_TEST),e_cf=glIsEnabled(GL_CULL_FACE);
  glGetIntegerv(GL_CURRENT_PROGRAM,&prog);glGetIntegerv(GL_ACTIVE_TEXTURE,&atex);
  glActiveTexture(GL_TEXTURE0);glGetIntegerv(GL_TEXTURE_BINDING_2D,&tex0);
  glGetIntegerv(GL_ARRAY_BUFFER_BINDING,&abuf);glGetIntegerv(GL_FRAMEBUFFER_BINDING,&fbo);
  glGetIntegerv(GL_VIEWPORT,vp);glGetBooleanv(GL_COLOR_WRITEMASK,cm);glGetIntegerv(GL_UNPACK_ROW_LENGTH,&rowlen);
  glGetIntegerv(GL_BLEND_SRC_RGB,&bs);glGetIntegerv(GL_BLEND_DST_RGB,&bd);glGetIntegerv(GL_BLEND_SRC_ALPHA,&bsa);glGetIntegerv(GL_BLEND_DST_ALPHA,&bda);
  glGetIntegerv(GL_BLEND_EQUATION_RGB,&be);glGetIntegerv(GL_BLEND_EQUATION_ALPHA,&bea);
  GLuint vao=vglUiCurrentVao();
  static int ndraw=0;int trace=ndraw++<2;
  if(ui_gl_init()){
    glDisable(GL_BLEND);glDisable(GL_SCISSOR_TEST);glDisable(GL_DEPTH_TEST);glDisable(GL_STENCIL_TEST);glDisable(GL_CULL_FACE);
    glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);glPixelStorei(GL_UNPACK_ROW_LENGTH,0);
    glUseProgram(ui_prog);glUniform1i(u_s,0);glBindVertexArray(ui_vao);
    /* thumbnails: loaded from the card, or taken from the live page */
    for(int s=0;s<VB_TABS_MAX;s++)if(vb_thumb_up[s]&&vb_thumb_make(s)){vb_thumb_up[s]=0;glBindTexture(GL_TEXTURE_2D,vb_thumb_tex[s]);glTexSubImage2D(GL_TEXTURE_2D,0,0,0,TW,TH,GL_RGBA,GL_UNSIGNED_BYTE,vb_thumb_px[s]);vb_thumb_ok[s]=1;}
    {int s=vb_thumb_want;if(s>=0){vb_thumb_want=-1;ui_thumb_capture(s);}}
    glBindFramebuffer(GL_FRAMEBUFFER,0);glViewport(0,0,UW,UH);
    int64_t now=vb_now();
    if(vb_ui_open){
      ui_menu_draw(0);
    }else if(!ui_menu_closing()){
      ui_page(0,VB_BAR_H,UW,UH-VB_BAR_H,0,1,1);
      ui_video();ui_menu_hold();
      if(vb_bar_changed()){vb_bar_render();glBindTexture(GL_TEXTURE_2D,bar_tex);glTexSubImage2D(GL_TEXTURE_2D,0,0,0,UW,VB_BAR_H,GL_RGBA,GL_UNSIGNED_BYTE,vb_bar_px);}
      ui_quad(bar_tex,0,0,UW,VB_BAR_H,0,0,1,1,1,1,1,1);
      glEnable(GL_BLEND);glBlendEquation(GL_FUNC_ADD);glBlendFuncSeparate(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA,GL_ONE,GL_ONE_MINUS_SRC_ALPHA);
      /* loading bar (Chrome's thin blue line) at the bottom of the address
         bar, then a short full-width flash */
      if(vb_loading){int64_t t=now-vb_load_t0;float f=(float)t/(float)(t+1500000);ui_quad(white_tex,0,VB_BAR_H-3,UW*(0.1f+0.85f*f),3,0,0,1,1,0.54f,0.71f,0.97f,1);}
      else if(now-vb_load_t1<250000&&vb_load_t1)ui_quad(white_tex,0,VB_BAR_H-3,UW,3,0,0,1,1,0.54f,0.71f,0.97f,1.f-(float)(now-vb_load_t1)/250000.f);
      extern volatile int vb_cvis;extern volatile float vb_cx,vb_cy;
      if(vb_cvis)ui_quad(cur_tex,vb_cx-2,vb_cy-2,G_CURSOR.w,G_CURSOR.h,0,0,1,1,1,1,1,1);
      {static int key=-1;int k=(now<vb_toast_until)|((vb_help_on||now<vb_help_until)<<1)|(vb_find_on<<2);if(k!=key){key=k;vb_hud_dirty=1;}}
      if(vb_hud_visible(now)){
        if(vb_hud_dirty){vb_hud_dirty=0;vb_hud_render(now);glBindTexture(GL_TEXTURE_2D,hud_tex);glTexSubImage2D(GL_TEXTURE_2D,0,0,0,UW,HUD_H,GL_RGBA,GL_UNSIGNED_BYTE,vb_hud_px);}
        ui_quad(hud_tex,0,UH-HUD_H,UW,HUD_H,0,0,1,1,1,1,1,1);
      }
      glDisable(GL_BLEND);
    }
    /* start animation over everything until the first page has loaded */
    if(vb_spl_on){float a=vb_splash_frame(now);
      if(a>0){uint32_t bg=spl_bg();
        int dots=spl_dots_only();static int still=0;
        if(!dots&&still<2){if(spl_static_done)still++;glBindTexture(GL_TEXTURE_2D,spl_tex);glTexSubImage2D(GL_TEXTURE_2D,0,0,0,SPL_W,SPL_H,GL_RGBA,GL_UNSIGNED_BYTE,spl_px);}
        glEnable(GL_BLEND);glBlendEquation(GL_FUNC_ADD);glBlendFuncSeparate(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA,GL_ONE,GL_ONE_MINUS_SRC_ALPHA);
        float br=(bg&255)/255.f,bgg=((bg>>8)&255)/255.f,bb=((bg>>16)&255)/255.f;const int sx=(UW-SPL_W)/2,sy=(UH-SPL_H)/2;
        if(dots){ui_quad(white_tex,0,0,UW,UH,0,0,1,1,br,bgg,bb,1);spl_draw_dots((float)(now-vb_spl_t0)/1e6f);}
        else{
        /* background around the canvas only: while fading, an overlap would show as a box */
        ui_quad(white_tex,0,0,UW,sy,0,0,1,1,br,bgg,bb,a);ui_quad(white_tex,0,sy+SPL_H,UW,UH-sy-SPL_H,0,0,1,1,br,bgg,bb,a);
        ui_quad(white_tex,0,sy,sx,SPL_H,0,0,1,1,br,bgg,bb,a);ui_quad(white_tex,sx+SPL_W,sy,UW-sx-SPL_W,SPL_H,0,0,1,1,br,bgg,bb,a);
        ui_quad(spl_tex,(UW-SPL_W)/2,(UH-SPL_H)/2,SPL_W,SPL_H,0,0,1,1,1,1,1,a);}
        glDisable(GL_BLEND);}}
    if(trace)uilog("UI_COMPOSE n=%d menu=%d page_tex=0x%x prev_fbo=0x%x err=0x%x",ndraw,vb_ui_open,(unsigned)vb_page_tex,(unsigned)fbo,glGetError());
  }
  /* give Chromium its state back */
  glBindVertexArray(vao);
  glBindTexture(GL_TEXTURE_2D,(GLuint)tex0);glActiveTexture((GLenum)atex);
  glUseProgram((GLuint)prog);glBindBuffer(GL_ARRAY_BUFFER,(GLuint)abuf);glBindFramebuffer(GL_FRAMEBUFFER,(GLuint)fbo);
  glViewport(vp[0],vp[1],vp[2],vp[3]);glColorMask(cm[0],cm[1],cm[2],cm[3]);glPixelStorei(GL_UNPACK_ROW_LENGTH,rowlen);
  glBlendFuncSeparate((GLenum)bs,(GLenum)bd,(GLenum)bsa,(GLenum)bda);glBlendEquationSeparate((GLenum)be,(GLenum)bea);
  if(e_blend)glEnable(GL_BLEND);else glDisable(GL_BLEND);
  if(e_sc)glEnable(GL_SCISSOR_TEST);if(e_dt)glEnable(GL_DEPTH_TEST);
  if(e_st)glEnable(GL_STENCIL_TEST);if(e_cf)glEnable(GL_CULL_FACE);
}
static int vb_ui_anim(int64_t now){
  return an_busy(now)||vb_video_active>0||vb_ime_active||vb_msg_active||vb_spl_on||vb_loading||(vb_load_t1&&now-vb_load_t1<300000)||now<vb_toast_until+100000||now<vb_help_until+100000;
}
static void vb_ui_present(void){
  extern void vglSwapBuffers(GLboolean);
  ui_compose();vglSwapBuffers(vb_ime_active||vb_msg_active?GL_TRUE:GL_FALSE);vb_ui_frames++;vb_video_on_swap();
}
/* called by vb_own_eglSwapBuffers: 1 = presented here */
int vb_ui_on_swap(void){
  int64_t now=vb_now();
  if(vb_page_fbo){vb_ui_redraw=0;vb_page_binds=0;vb_ui_present();return 1;}
  if(vb_ui_open){vb_ui_present();return 1;}
  return 0;
}
/* called from the GPU thread's condition waits (musl_pthread34.c) */
static int vb_ui_idle(int draw){
  if(VB_UI_DIAG&2)return 0;
  int64_t now=vb_now();
  int need;
  if(vb_page_fbo)need=vb_gfx35_swaps&&(!vb_page_binds||now-vb_page_bind_us>(an_busy(now)?50000:150000))&&(vb_ui_open||vb_ui_redraw||vb_ui_anim(now));
  else need=vb_ui_open;
  /* with the page FBO the GPU thread's waits stay short all the time: a
     wait that began before the menu opened would otherwise never see it */
  if(!draw)return vb_page_fbo?vb_gfx35_swaps!=0:need;
  /* the loading line alone does not need 30 frames a second */
  static int64_t bar_at=0;
  if(need&&vb_page_fbo&&vb_loading&&!vb_ui_open&&!an_busy(now)&&!vb_ui_redraw&&!vb_spl_on&&!vb_video_active&&!vb_ime_active&&!vb_msg_active&&now>=vb_toast_until&&now>=vb_help_until&&now-bar_at<120000)need=0;
  if(need){bar_at=now;vb_ui_redraw=0;vb_ui_present();vb_ui_idle_frames++;}
  return 0;
}

/* ---------------- menu actions (input thread) ---------------- */
static int vb_ime_ui_purpose=0; /* 1 = address of this tab, 2 = new tab */
static int vb_ime_open_text(const char*init,int purpose){
  SceImeDialogParam p;sceImeDialogParamInit(&p);
  p.supportedLanguages=0;p.languagesForced=SCE_FALSE;p.type=purpose>=3?SCE_IME_TYPE_DEFAULT:SCE_IME_TYPE_URL;p.option=0;
  p.dialogMode=SCE_IME_DIALOG_DIALOG_MODE_WITH_CANCEL;p.textBoxMode=SCE_IME_DIALOG_TEXTBOX_MODE_WITH_CLEAR;
  p.enterLabel=purpose==4?SCE_IME_ENTER_LABEL_DEFAULT:purpose==3?SCE_IME_ENTER_LABEL_SEARCH:SCE_IME_ENTER_LABEL_GO;
  {const char*tt=purpose==4?vb_dlg_msg:purpose==3?L_("Localizar na página","Find in page"):purpose==2?L_("Nova aba: endereço ou busca","New tab: address or search"):L_("Endereço ou busca","Address or search");unsigned i=0;while(*tt&&i<SCE_IME_DIALOG_MAX_TITLE_LENGTH-1)vb_ime_title[i++]=(SceWChar16)ui_u8(&tt);vb_ime_title[i]=0;}
  vb_w16(vb_ime_init,init,VB_TIS_MAX+1);
  memset(vb_ime_buf,0,sizeof(vb_ime_buf));
  p.title=vb_ime_title;p.maxTextLength=SCE_IME_DIALOG_MAX_TEXT_LENGTH;p.initialText=vb_ime_init;p.inputTextBuffer=vb_ime_buf;
  int r=sceImeDialogInit(&p);
  uilog("UI_IME_OPEN purpose=%d rc=0x%08x",purpose,(unsigned)r);
  if(r<0)return 0;
  vb_ime_ui_purpose=purpose;vb_ime_active=1;return 1;
}
/* without the page FBO a still page only shows again when Chromium draws:
   a 1 px wheel scroll down and back makes it repaint */
static void vb_ui_repaint_page(void){
  vb_input_post(VB_IN_WHEEL,VB_DEV_MOUSE,0,0,480,272,0,1.0f/120.0f);
  vb_input_post(VB_IN_WHEEL,VB_DEV_MOUSE,0,0,480,272,0,-1.0f/120.0f);
}
static void vb_ui_close(void){if(vb_ui_open){vb_an_hold=0;vb_an_tab=vb_tabs[vb_cur].slot;vb_an_close_req=1;}vb_ui_open=0;vb_ui_status[0]=0;vb_ui_redraw=1;uilog("UI_MENU close");if(!vb_page_fbo)vb_ui_repaint_page();}
static void vb_ui_show(void){
  vb_ui_page=0;vb_ui_zone=1;vb_ui_gsel=vb_cur;vb_ui_col=TB_OMNI;vb_ui_status[0]=0;vb_pop_open=0;vb_qr_on=0;vb_ui_dirty=1;
  vb_thumb_want=vb_tabs[vb_cur].slot;vb_an_open_req=1;vb_ui_open=1;
  uilog("UI_MENU open tabs=%d cur=%d hist=%d/%d",vb_ntabs,vb_cur,vb_tabs[vb_cur].hi,vb_tabs[vb_cur].nh);
}
static void vb_ui_switch(int i){
  if(i<0||i>=vb_ntabs)return;
  vb_ui_close();
  if(i!=vb_cur){vb_an_tab=vb_tabs[i].slot;vb_an_commit=vb_commit_n;vb_an_hold=1;vb_state_then(A_SWITCH,i,NULL);}
}
static void vb_ui_close_tab(int i){
  if(i<0||i>=vb_ntabs)return;
  vb_closed_push(vb_tabs[i].url,vb_tabs[i].title);
  if(vb_ntabs==1){
    tl_lock();vb_thumb_ok[vb_tabs[0].slot]=0;vb_tab_reset(&vb_tabs[0],VB_HOME_URL);vb_replace_next=1;vb_hist_target=-1;tl_unlock();
    vb_ui_navigate(VB_HOME_URL);vb_ui_tabs_dirty=1;vb_ui_dirty=1;return;
  }
  int reload=0;
  tl_lock();
  int s=vb_tabs[i].slot;vb_thumb_ok[s]=0;vb_thumb_up[s]=0;
  {char path[96];snprintf(path,sizeof path,VB_TABS_DIR "/s%d.rgba",s);sceIoRemove(path);}
  for(int k=i;k<vb_ntabs-1;k++)vb_tabs[k]=vb_tabs[k+1];
  vb_ntabs--;
  if(i==vb_cur){vb_cur=i<vb_ntabs?i:vb_ntabs-1;vb_tabs[vb_cur].restore=1;vb_replace_next=1;vb_hist_target=-1;reload=1;}
  else if(i<vb_cur)vb_cur--;
  tl_unlock();
  if(reload)vb_ui_navigate(vb_tabs[vb_cur].url);
  int nc=vb_ntabs+(vb_ntabs<VB_TABS_MAX?1:0);if(vb_ui_gsel>=nc)vb_ui_gsel=nc-1;
  vb_ui_tabs_dirty=1;vb_ui_dirty=1;
  uilog("UI_TAB_CLOSE index=%d tabs=%d cur=%d",i,vb_ntabs,vb_cur);
}
static void vb_ui_new_tab(void){
  if(vb_ntabs>=VB_TABS_MAX){snprintf(vb_ui_status,sizeof vb_ui_status,L_("Limite de %d abas: feche uma aba primeiro.","Limit of %d tabs: close a tab first."),VB_TABS_MAX);vb_ui_dirty=1;return;}
  vb_ui_close();vb_an_tab=VB_TABS_MAX;vb_an_commit=vb_commit_n;vb_an_hold=1;vb_state_then(A_NEWTAB,0,VB_NTP_URL); /* like Chrome: the new tab page */
}
static void vb_set_apply(int k){
  if(k==S_ADBLOCK)vb_adblock_on=vb_set[S_ADBLOCK]==0;
  if(k==S_LANG){vb_hud_dirty=1;vb_ui_redraw=1;}
  if(k==S_HINTS){vb_help_on=vb_set[S_HINTS]==0;vb_help_until=0;vb_hud_dirty=1;vb_ui_redraw=1;}
}
static void vb_set_change(int k,int d){
  if(k==S_RESET){
    for(int i=0;i<S_NSAVED;i++)vb_set[i]=vb_set_def[i];
    vb_set[S_LANG]=vb_lang_default();
    vb_set_apply(S_HINTS);vb_set_apply(S_ADBLOCK);snprintf(vb_ui_status,sizeof vb_ui_status,L_("Configurações padrão restauradas","Default settings restored"));
  }else if(k==S_CLEARHIST){
    vb_hg_clear();snprintf(vb_ui_status,sizeof vb_ui_status,L_("Histórico apagado","History cleared"));
  }else if(k==S_CLEARCOOKIES){
    vb_write_file(VB_CLEAR_COOKIES_FLAG,"1",1);snprintf(vb_ui_status,sizeof vb_ui_status,L_("Os cookies serão apagados quando o navegador for reaberto","Cookies will be deleted when the browser is reopened"));
  }else if(k==S_CLEARDL){
    vb_dl_clear_list();snprintf(vb_ui_status,sizeof vb_ui_status,L_("Lista de downloads limpa (os arquivos continuam no cartão)","Download list cleared (files stay on the memory card)"));
  }else{
    int n=vb_set_count(k);vb_set[k]=(vb_set[k]+d+n)%n;vb_ui_status[0]=0;vb_set_apply(k);
    if(k==S_IDENTITY)snprintf(vb_ui_status,sizeof vb_ui_status,L_("A identidade muda quando o navegador for reaberto","The identity changes when the browser is reopened"));
  }
  vb_set_dirty=1;vb_ui_dirty=1;
  uilog("UI_SETTING %s=%d (%s)",vb_set_key[k],k>=S_NSAVED?0:vb_set[k],k>=S_NSAVED?"ação":vb_set_value(k));
}
static void vb_ui_activate(void){
  if(vb_ui_zone==0){
    switch(vb_ui_col){
      case TB_BACK:vb_ui_close();vb_go_hist(-1);break;
      case TB_FWD:vb_ui_close();vb_go_hist(1);break;
      case TB_RELOAD:vb_ui_close();vb_ui_reload();vb_toast(L_("Recarregando","Reloading"));break;
      case TB_OMNI:vb_ime_open_text(vb_is_ntp(vb_tabs[vb_cur].url)?"":vb_tabs[vb_cur].url,1);break;
      case TB_STAR:if(!strncmp(vb_tabs[vb_cur].url,"http",4))vb_fav_toggle(vb_tabs[vb_cur].url,vb_tabs[vb_cur].title);break;
      case TB_NEW:vb_ui_new_tab();break;
      case TB_MENU:vb_pop_open=!vb_pop_open;vb_pop_sel=0;uilog("UI_POPUP %d",vb_pop_open);break;
    }
    return;
  }
  if(vb_ui_page!=PG_TABS){vb_pages_activate();return;}
  if(vb_ui_gsel<vb_ntabs){vb_ui_switch(vb_ui_gsel);return;}
  vb_ui_new_tab();
}
/* IME result for the UI (from vb_ime_finish) */
static void vb_ui_ime_result(int entered,const SceWChar16*t,unsigned len){
  int purpose=vb_ime_ui_purpose;vb_ime_ui_purpose=0;
  char u8[1024];vb_u16_to_u8n((const uint16_t*)t,len,u8,sizeof u8,0);
  if(purpose==4){vb_dlg_prompt_result(entered,u8);return;}
  if(!entered||!len){vb_ui_dirty=1;return;}
  if(purpose==3){if(vb_ui_open)vb_ui_close();vb_find_start(u8);return;}
  char url[512];vb_fix_url(u8,url,sizeof url);
  uilog("UI_ADDRESS purpose=%d typed_len=%u url=%s",purpose,(unsigned)strlen(u8),url);
  if(!vb_set[S_DLLINKS]&&vb_is_file_url(url)){vb_dl_add(url);vb_pg_set(PG_DL);return;}
  vb_ui_close();
  vb_state_then(purpose==2?A_NEWTAB:A_LOAD,0,url);
}
static void vb_ui_move(int dx,int dy){
  int nc=vb_ntabs+(vb_ntabs<VB_TABS_MAX?1:0);
  if(vb_ui_zone==0){
    if(dx){vb_ui_col+=dx;if(vb_ui_col<0)vb_ui_col=0;if(vb_ui_col>=TB_N)vb_ui_col=TB_N-1;}
    if(dy>0){vb_ui_zone=1;if(vb_ui_gsel>=nc)vb_ui_gsel=nc-1;if(vb_ui_page==PG_SET)vb_set_focus=0;}
  }else if(vb_ui_page!=PG_TABS){
    vb_pages_move(dx,dy);return;
  }else{
    int g=vb_ui_gsel;
    if(dx){g+=dx;if(g<0)g=0;if(g>=nc)g=nc-1;}
    if(dy<0){if(g<GRID_COLS){vb_ui_zone=0;vb_ui_col=TB_OMNI;}else g-=GRID_COLS;}
    if(dy>0){if(g+GRID_COLS<nc)g+=GRID_COLS;else if(g/GRID_COLS<(nc-1)/GRID_COLS)g=nc-1;}
    /* the frame moves on the GPU: the canvas changes only with the hints */
    int o=vb_ui_gsel;vb_ui_gsel=g;
    if(vb_ui_zone==1&&!vb_ui_status[0]&&(o<vb_ntabs)==(g<vb_ntabs))return;
  }
  vb_ui_dirty=1;
}
/* buttons/touch while the menu is open; returns 1 when the menu closed */
static int vb_ui_pad(uint32_t b,uint32_t prev,const SceTouchData*td){
  static int touching=0;static float tx0,ty0;static int64_t rep=0;
  uint32_t dn=b&~prev;int64_t now=vb_now();
  uint32_t dirs=b&(SCE_CTRL_UP|SCE_CTRL_DOWN|SCE_CTRL_LEFT|SCE_CTRL_RIGHT);
  uint32_t step=dn&dirs;
  if(dirs&&!step&&now>=rep){step=dirs;rep=now+120000;}else if(step)rep=now+400000;
  if(vb_pick_on){vb_pick_pad(dn,step,td);return vb_ui_open?0:1;}
  if(vb_pop_open||vb_qr_on){if(dn&SCE_CTRL_START){vb_pop_open=0;vb_qr_on=0;}else{vb_pop_pad(dn,step);dn=0;step=0;}}
  if(step&SCE_CTRL_UP)vb_ui_move(0,-1);
  if(step&SCE_CTRL_DOWN)vb_ui_move(0,1);
  if(step&SCE_CTRL_LEFT)vb_ui_move(-1,0);
  if(step&SCE_CTRL_RIGHT)vb_ui_move(1,0);
  if(dn&SCE_CTRL_CROSS)vb_ui_activate();
  if(dn&SCE_CTRL_TRIANGLE)vb_ime_open_text(vb_is_ntp(vb_tabs[vb_cur].url)?"":vb_tabs[vb_cur].url,1);
  if((dn&SCE_CTRL_SQUARE)&&vb_ui_page==PG_TABS&&vb_ui_zone==1&&vb_ui_gsel<vb_ntabs)vb_ui_close_tab(vb_ui_gsel);
  if((dn&SCE_CTRL_SQUARE)&&vb_ui_page!=PG_TABS&&vb_ui_zone==1)vb_pages_square();
  if((dn&SCE_CTRL_CIRCLE)&&vb_pages_circle())dn&=~SCE_CTRL_CIRCLE;
  if(dn&SCE_CTRL_LTRIGGER)vb_pg_set(vb_ui_page-1);
  if(dn&SCE_CTRL_RTRIGGER)vb_pg_set(vb_ui_page+1);
  if(dn&(SCE_CTRL_CIRCLE|SCE_CTRL_START)){vb_ui_close();return 1;}
  if(td){
    if(td->reportNum>0){if(!touching){touching=1;tx0=td->report[0].x*0.5f;ty0=td->report[0].y*0.5f;}}
    else if(touching){
      touching=0;
      int x=(int)tx0,y=(int)ty0;
      if(vb_pop_touch(x,y)){
        /* menu or QR code */
      }else if(y<TB_H){
        for(int k=TB_N-1;k>=0;k--){int rx,ry,rw,rh;tb_rect(k,&rx,&ry,&rw,&rh);if(x>=rx-4&&x<rx+rw+4){vb_ui_zone=0;vb_ui_col=k;vb_ui_dirty=1;vb_ui_activate();break;}}
      }else if(vb_pages_touch(x,y)){
        /* strip or section */
      }else{
        int nc=vb_ntabs+(vb_ntabs<VB_TABS_MAX?1:0);
        for(int i=0;i<nc;i++){int cx,cy;card_xy(i,&cx,&cy);
          if(x>=cx&&x<cx+CARD_W&&y>=cy&&y<cy+CARD_H){
            if(i<vb_ntabs&&x>=cx+CARD_W-36&&y<cy+34)vb_ui_close_tab(i);
            else{vb_ui_zone=1;vb_ui_gsel=i;vb_ui_dirty=1;vb_ui_activate();}
            break;}}
      }
    }
  }
  return vb_ui_open?0:1;
}

/* ---------------- page controls (input thread) ---------------- */
volatile int vb_cvis=0;volatile float vb_cx=480,vb_cy=272;
static float vb_stick(int d){ /* -128..127 -> px per 16 ms, with a dead zone and a curve */
  int a=d<0?-d:d;if(a<24)return 0;float t=(a-24)/104.f;if(t>1)t=1;float v=1.5f+16.f*t*t;return d<0?-v:v;
}
static void vb_cursor_hide(void){if(vb_cvis){vb_cvis=0;vb_ui_redraw=1;}}
/* a tap or a cursor click on the address bar (input thread) */
static void vb_bar_tap(float x){
  int k=bar_hit(x);const vb_tab_t*ct=&vb_tabs[vb_cur];
  uilog("UI_BAR tap=%d x=%d",k,(int)x);
  switch(k){
    case BAR_BACK:vb_go_hist(-1);break;
    case BAR_FWD:vb_go_hist(1);break;
    case BAR_RELOAD:vb_ui_reload();vb_toast(L_("Recarregando","Reloading"));break;
    case BAR_OMNI:vb_ime_open_text(vb_is_ntp(ct->url)?"":ct->url,1);break;
    case BAR_TABS:vb_ui_show();break;
    default:break;
  }
}
/* returns 1 when it clicked (the caller watches for a text field) */
static int vb_page_pad(uint32_t b,uint32_t prev,const SceCtrlData*pad,int64_t now){
  static int64_t rep_us=0,move_us=0;static int cross_mouse=0;int clicked=0;
  uint32_t dn=b&~prev,up=prev&~b;
  if(vb_find_on){ /* find bar: L/R previous/next, Circle closes */
    if(dn&SCE_CTRL_CIRCLE){vb_find_stop();dn&=~SCE_CTRL_CIRCLE;}
    if(dn&SCE_CTRL_LTRIGGER){vb_find_next(-1);dn&=~SCE_CTRL_LTRIGGER;}
    if(dn&SCE_CTRL_RTRIGGER){vb_find_next(1);dn&=~SCE_CTRL_RTRIGGER;}
  }
  static const struct{uint32_t btn;int key;}ar[4]={{SCE_CTRL_UP,0x26},{SCE_CTRL_DOWN,0x28},{SCE_CTRL_LEFT,0x25},{SCE_CTRL_RIGHT,0x27}};
  for(int i=0;i<4;i++){uint32_t m=ar[i].btn;
    if(dn&m){vb_input_post(VB_IN_PRESS,VB_DEV_KEYBOARD,ar[i].key,0,0,0,0,0);vb_in_keys++;rep_us=now+400000;vb_cursor_hide();}
    else if(up&m)vb_input_post(VB_IN_UNPRESS,VB_DEV_KEYBOARD,ar[i].key,0,0,0,0,0);
    else if((b&m)&&now>=rep_us){vb_input_post(VB_IN_PRESS,VB_DEV_KEYBOARD,ar[i].key,0,0,0,0,0);rep_us=now+80000;}
  }
  /* Cross: click under the cursor, or Enter on the focused element */
  if(dn&SCE_CTRL_CROSS){
    if(vb_cvis&&vb_cy<VB_BAR_H){cross_mouse=2;vb_bar_tap(vb_cx);}
    else if(vb_cvis){cross_mouse=1;vb_input_post(VB_IN_MOVE,VB_DEV_MOUSE,0,0,vb_cx,vb_cy,0,0);vb_input_post(VB_IN_PRESS,VB_DEV_MOUSE,VB_KEY_MOUSE1,0,vb_cx,vb_cy,0,0);}
    else{cross_mouse=0;vb_input_post(VB_IN_PRESS,VB_DEV_KEYBOARD,0x0D,0,0,0,0,0);}
  }
  if(up&SCE_CTRL_CROSS){
    if(cross_mouse==2){}
    else if(cross_mouse){vb_input_post(VB_IN_UNPRESS,VB_DEV_MOUSE,VB_KEY_MOUSE1,0,vb_cx,vb_cy,0,0);clicked=1;}
    else vb_input_post(VB_IN_UNPRESS,VB_DEV_KEYBOARD,0x0D,0,0,0,0,0);
  }
  if(dn&(SCE_CTRL_CIRCLE|SCE_CTRL_LTRIGGER))vb_go_hist(-1);
  if(dn&SCE_CTRL_RTRIGGER)vb_go_hist(1);
  if(dn&SCE_CTRL_SQUARE){vb_ui_reload();vb_toast(L_("Recarregando","Reloading"));}
  if(dn&SCE_CTRL_SELECT){vb_help_on=!vb_help_on;vb_help_until=0;vb_hud_dirty=1;vb_ui_redraw=1;}
  if(dn&SCE_CTRL_TRIANGLE){if(vb_tis_type)vb_ime_open(vb_tis_type);else vb_ime_open_text(vb_is_ntp(vb_tabs[vb_cur].url)?"":vb_tabs[vb_cur].url,1);}
  /* left stick: cursor; pushing past the top/bottom edge scrolls */
  float cs=vb_speed(S_CURSOR),vx=vb_stick((int)pad->lx-128)*cs,vy=vb_stick((int)pad->ly-128)*cs;
  if(vx||vy){
    if(!vb_cvis)vb_cvis=1;
    else{
      float x=vb_cx+vx,y=vb_cy+vy;
      if(y<0){vb_input_post(VB_IN_WHEEL,VB_DEV_MOUSE,0,0,480,272,0,y/8.f);y=0;}
      if(y>UH-2){vb_input_post(VB_IN_WHEEL,VB_DEV_MOUSE,0,0,480,272,0,(y-(UH-2))/8.f);y=UH-2;}
      if(x<0)x=0;if(x>UW-2)x=UW-2;vb_cx=x;vb_cy=y;
    }
    vb_ui_redraw=1;
    if(now-move_us>33000){move_us=now;vb_input_post(VB_IN_MOVE,VB_DEV_MOUSE,0,0,vb_cx,vb_cy,0,0);}
  }
  /* right stick: wheel scroll */
  int ry=(int)pad->ry-128,rx=(int)pad->rx-128;
  if(ry>40||ry<-40||rx>40||rx<-40){
    float ss=vb_speed(S_SCROLL)/32.0f,sy=(ry>40||ry<-40)?(float)ry*ss:0,sx=(rx>40||rx<-40)?(float)rx*ss:0;
    vb_input_post(VB_IN_WHEEL,VB_DEV_MOUSE,0,0,vb_cvis?vb_cx:480,vb_cvis?vb_cy:272,sx,sy);vb_in_wheels++;
  }
  /* the state script of an action got no answer: go on without it */
  if(vb_act&&now>vb_act_deadline){uilog("UI_STATE timeout act=%d",vb_act);vb_act_fire(0);}
  return clicked;
}
static void stage35_ui_init(void){
  vb_set_load();vb_hg_load();vb_dl_load();vb_fav_load();vb_zoom_load();vb_cookies_clear_pending();
  {extern unsigned vb_adblock_load(void);unsigned n=vb_adblock_load();vb_set_apply(S_ADBLOCK);uilog("UI_ADBLOCK domains=%u on=%d",n,vb_adblock_on);}
  {extern volatile int vb_sb_identity_ps4;vb_sb_identity_ps4=vb_set[S_IDENTITY]==0;}
#ifdef VB_TEST_LITE
  vb_set[S_LITE]=1; /* test builds only */
#endif
#ifdef VB_TEST_JS_OFF
  vb_set[S_JS]=1; /* test builds only */
#endif
  vb_js_off=vb_set[S_JS]!=0;
  uilog("UI_STORE history=%d downloads=%d favorites=%d zoom=%d",vb_hg_n,vb_dl_n,vb_fav_n,vb_zoom_n);
  uilog("UI_SETTINGS loaded identity=%s engine=%s hints=%d cursor=%d scroll=%d startup=%d lite=%d js_off=%d",vb_set[S_IDENTITY]?"vita":"ps4",vb_engines[vb_set[S_ENGINE]].name,vb_set[S_HINTS],vb_set[S_CURSOR],vb_set[S_SCROLL],vb_set[S_STARTUP],vb_set[S_LITE],vb_set[S_JS]);
  vb_ui_load_tabs();
  if(vb_set[S_HINTS]==0)vb_help_on=1; /* "por 12 s ao abrir": after the start animation (stage35_splash.inc) */
  extern int(*volatile vb_gl_idle_hook)(int);
  vb_gl_idle_hook=vb_ui_idle;
}

/* ---------------- scripted UI steps (test builds only) ----------------
 * VB_TEST_UI="40:m/45:d/50:x": at those seconds after the input thread
 * starts. Menu: m open, c close, u/d/L/R move, x Cross, q Square.
 * a<text> address bar text, n<text> new tab text, i real keyboard.
 * Page: b back, f forward, r reload, k<code> key, j<js> script (no '/', '~' = ';'),
 * S<sec> scroll benchmark,
 * p<x>,<y> cursor there, P click under the cursor, h hints on/off. */
#ifndef VB_TEST_UI
#define VB_TEST_UI ""
#endif
/* Memory pressure: Cobalt and the page share one VM arena (probe.c,
 * VB_VM_ARENA_BYTES). When it is 80% mapped, or an mmap has just failed
 * with ENOMEM, Starboard's kSbEventTypeLowMemory (12) is sent so Cobalt
 * runs its memory-pressure path (caches purged, V8 GC) before the renderer
 * stops on a failed allocation. At most one event per 10 s. */
static volatile unsigned vb_lowmem_events=0;
static void vb_lowmem_dispatch(void*ctx){
  (void)ctx;vb_SbEvent ev={12,(int64_t)sceKernelGetProcessTimeWide(),NULL};
  vb_cobalt_event(&ev);vb_lowmem_events++;
}
static void vb_lowmem_check(int64_t elapsed_us){
  extern volatile uint32_t cur_mapped,vb_vm35_enomem,vb_vm35_spills,vb_vm35_spill_bytes;
  static uint32_t seen_enomem=0;static int64_t sent_at=-10000000;
  uint32_t pages=cur_mapped,oom=vb_vm35_enomem+vb_vm35_spills; /* a spill is an arena failure too */
  static uint32_t arena_pages=0;
  if(!arena_pages){vb_vm33_stats vs;vb_vm33_get_stats(&vs);arena_pages=vs.size?vs.size/4096u:VB_VM_ARENA_BYTES/4096u;}
  int high=pages>arena_pages*7u/10u;
  int nav=vb_lowmem_nav;
  if(nav||((high||oom!=seen_enomem)&&elapsed_us-sent_at>=10000000)){
    vb_lowmem_nav=0;sent_at=elapsed_us;seen_enomem=oom;
    if(vb_SbEventSchedule(vb_lowmem_dispatch,NULL,0))
      uilog("UI_LOWMEM mapped=%uKiB enomem=%u spill=%u/%uKiB sent=%u nav=%d",(unsigned)pages*4u,(unsigned)vb_vm35_enomem,(unsigned)vb_vm35_spills,(unsigned)(vb_vm35_spill_bytes>>10),(unsigned)vb_lowmem_events+1,nav);
  }
}
int vb_scroll_req=0;
static void vb_ui_test_step(int64_t elapsed_us){
  vb_lowmem_check(elapsed_us);
  static int64_t saved_at=0,flushed_at=0;
  if(elapsed_us-flushed_at>1000000){flushed_at=elapsed_us;vb_uilog_flush();}
  {static int64_t st=0;if(elapsed_us-st>10000000){st=elapsed_us;extern volatile unsigned vb_audio_sinks_created,vb_audio_blocks,vb_audio_underruns;uilog("UI_STATS swaps=%u ui_frames=%u idle_frames=%u js=%u audio=%u/%u/%u",(unsigned)vb_gfx35_swaps,(unsigned)vb_ui_frames,(unsigned)vb_ui_idle_frames,(unsigned)vb_ui_js,vb_audio_sinks_created,vb_audio_blocks,vb_audio_underruns);}}
  if(vb_set_dirty){vb_set_dirty=0;vb_set_save();}
  {static int64_t hs=0;if(vb_hg_dirty&&elapsed_us-hs>5000000){vb_hg_dirty=0;hs=elapsed_us;vb_hg_save();}}
  if(vb_dl_dirty){vb_dl_dirty=0;vb_dl_save();}
  if(vb_fav_dirty){vb_fav_dirty=0;vb_fav_save();if(vb_ui_open)vb_ui_dirty=1;}
  if(vb_zoom_dirty){vb_zoom_dirty=0;vb_zoom_save();}
  {static int64_t dr=0;if(vb_ui_open&&vb_ui_page==PG_DL&&(vb_dl_changed||vb_dl_running())&&elapsed_us-dr>400000){vb_dl_changed=0;dr=elapsed_us;vb_ui_dirty=1;}}
  if(vb_ui_open&&vb_ui_page==PG_HIST&&vb_hg_dirty)vb_ui_dirty=1;
  if(vb_ui_tabs_dirty&&elapsed_us-saved_at>1000000){vb_ui_tabs_dirty=0;saved_at=elapsed_us;vb_ui_save_tabs();}
  if(vb_act&&vb_now()>vb_act_deadline){uilog("UI_STATE timeout act=%d",vb_act);vb_act_fire(0);}
  /* S<sec>: wheel scroll down for <sec> seconds, then frames per second */
  {static int64_t s_end=0,s_t0=0,s_last=0;static uint32_t s_sw=0,s_fr=0;static int s_dir=1;
   if(s_end){int64_t now=vb_now();
     if(now<s_end){if(now-s_last>=33000){s_last=now;vb_input_post(VB_IN_WHEEL,VB_DEV_MOUSE,0,0,480,272,0,1.5f*s_dir);if(((now-s_t0)/1500000)%2)s_dir=-1;else s_dir=1;}}
     else{float sec=(float)(now-s_t0)/1e6f;uilog("UI_SCROLL_FPS page_fps=%.1f ui_fps=%.1f swaps=%u seconds=%.1f",(float)(vb_gfx35_swaps-s_sw)/sec,(float)(vb_ui_frames-s_fr)/sec,(unsigned)(vb_gfx35_swaps-s_sw),sec);s_end=0;}}
   extern int vb_scroll_req;if(vb_scroll_req){s_t0=s_last=vb_now();s_end=s_t0+(int64_t)vb_scroll_req*1000000;s_sw=vb_gfx35_swaps;s_fr=vb_ui_frames;vb_scroll_req=0;}}
  static const char*p=VB_TEST_UI;
  while(*p){
    int sec=0;const char*q=p;while(*q>='0'&&*q<='9')sec=sec*10+(*q++-'0');
    if(*q!=':'){p="";return;}
    if(elapsed_us<(int64_t)sec*1000000)return;
    q++;char cmd=*q++;static char arg[1024];int n=0;
    while(*q&&*q!='/'&&n<1023)arg[n++]=*q++;arg[n]=0;if(*q=='/')q++;p=q;
    if(cmd=='a'||cmd=='n'||cmd=='D')for(char*c=arg;*c;c++)if(*c=='|')*c='/'; /* '/' separates the steps */
    {extern volatile uint32_t vb_in_at;vb_in_at=0x100+(unsigned char)cmd;}uilog("UI_TEST t=%d cmd=%c arg=%s",sec,cmd,arg);
    switch(cmd){
      case 'm':vb_ui_show();break;
      case 'c':vb_ui_close();break;
      case 'u':vb_ui_move(0,-1);break;
      case 'd':vb_ui_move(0,1);break;
      case 'L':vb_ui_move(-1,0);break;
      case 'R':vb_ui_move(1,0);break;
      case 'x':vb_ui_activate();break;
      case 's':{const char*c=strchr(arg,',');int k=atoi(arg);if(k>=0&&k<S_N)vb_set_change(k,c?atoi(c+1):1);break;}
      case 'q':if(vb_ui_page==0&&vb_ui_zone==1&&vb_ui_gsel<vb_ntabs)vb_ui_close_tab(vb_ui_gsel);else if(vb_ui_page)vb_pages_square();break;
      case 'z':vb_pg_set(atoi(arg));break; /* menu section 0..4 */
      case 'M':if(!arg[0]){vb_pop_open=1;vb_pop_sel=0;vb_ui_dirty=1;}  /* menu; M<item>[,<dx>] picks an item */
        else{const char*c=strchr(arg,',');vb_pop_open=1;vb_pop_sel=atoi(arg);vb_ui_dirty=1;vb_pop_activate(c?atoi(c+1):0);}break;
      case 'F':vb_find_start(arg);break;
      case 'G':vb_find_next(atoi(arg)?atoi(arg):1);break;
      case 'H':vb_find_stop();break;
      case 'T':vb_dl_toggle(vb_dl_n-1);vb_dl_kick();break; /* pause/resume the newest download */
      case 'C':vb_set_cat=atoi(arg);vb_set_focus=0;vb_ui_dirty=1;break; /* settings category */
      case 'Y':if(vb_pick_on){vb_pick_sel=atoi(arg);vb_pick_close(1);}break; /* pick an option of the open dropdown */
      case 'W':if(vb_msg_active){int r=sceMsgDialogClose();uilog("UI_TEST msgdialog close rc=0x%08x",(unsigned)r);}break;
      case 'o':if(!vb_pages_circle())vb_ui_close();break; /* Circle */
      case 'D':vb_dl_add(arg);break;
      case 'k':{int k=atoi(arg);vb_input_post(VB_IN_PRESS,VB_DEV_KEYBOARD,k,0,0,0,0,0);vb_input_post(VB_IN_UNPRESS,VB_DEV_KEYBOARD,k,0,0,0,0,0);break;}
      case 'j':for(char*c=arg;*c;c++)if(*c=='~')*c=';'; /* ';' would split the CMake list */
        vb_js_run(arg);break;
      case 'b':vb_go_hist(-1);break;
      case 'f':vb_go_hist(1);break;
      case 'r':vb_ui_reload();break;
      case 'h':vb_help_on=!vb_help_on;vb_help_until=0;vb_hud_dirty=1;vb_ui_redraw=1;break;
      case 'p':{const char*c=strchr(arg,',');vb_cx=(float)atoi(arg);vb_cy=c?(float)atoi(c+1):272.f;vb_cvis=1;vb_ui_redraw=1;
        vb_input_post(VB_IN_MOVE,VB_DEV_MOUSE,0,0,vb_cx,vb_cy,0,0);break;}
      case 'P':vb_tap(vb_cx,vb_cy);break;
      case 'S':vb_scroll_req=atoi(arg);if(vb_scroll_req<=0)vb_scroll_req=5;break;
      case 'i':vb_ime_open_text(vb_is_ntp(vb_tabs[vb_cur].url)?"":vb_tabs[vb_cur].url,1);break;
      case 'a':case 'n':{SceWChar16 w[256];unsigned k=0;for(;arg[k]&&k<255;k++)w[k]=(unsigned char)arg[k];w[k]=0;
        vb_ime_ui_purpose=cmd=='n'?2:1;vb_ui_ime_result(1,w,k);break;}
    }
  }
}
