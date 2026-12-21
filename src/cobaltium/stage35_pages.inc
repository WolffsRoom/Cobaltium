/* Stage 35 START menu sections (included by stage35_ui.inc before
 * vb_ui_render): a strip under the toolbar switches between Abas (the tab
 * grid, drawn by vb_ui_render), Histórico, Downloads and Configurações
 * (L/R or touch). This file draws the last three and handles their input. */
enum{PG_TABS,PG_FAV,PG_HIST,PG_DL,PG_SET,PG_N};
#define CH_Y (TB_H+6)
#define CH_H 28
#define LIST_Y (TB_H+44)
#define LIST_B (HELP_Y-6)
static volatile int vb_pg_sel[PG_N],vb_pg_top[PG_N];
static volatile int vb_set_cat=0,vb_set_focus=0,vb_set_row=0;
static short vb_chip_x[PG_N],vb_chip_w[PG_N];
static void vb_set_change(int k,int d);
static void vb_ui_close(void);
#define VB_NCAT 6
static const char*vb_catn(int i){const char*const a[VB_NCAT]={L_("Navegação","Browsing"),L_("Controles","Controls"),L_("Aparência","Appearance"),"Downloads",L_("Privacidade","Privacy"),L_("Anúncios","Ads")};return a[i];}
static const char*vb_cats(int i){const char*const a[VB_NCAT]={L_("Buscador, página inicial, identidade, modo leve e JavaScript","Search engine, start page, identity, lite mode and JavaScript"),L_("Botões, cursor e rolagem","Buttons, cursor and scrolling"),L_("Idioma, tema e cores","Language, theme and colors"),
  L_("Arquivos baixados de links","Files downloaded from links"),L_("Histórico, cookies e dados salvos","History, cookies and saved data"),L_("Bloqueio por lista de domínios","Blocking by domain list")};return a[i];}
static const signed char vb_cat_items[VB_NCAT][6]={{S_ENGINE,S_STARTUP,S_IDENTITY,S_LITE,S_JS,-1},{S_HINTS,S_CURSOR,S_SCROLL,-1},{S_LANG,S_THEME,-1},
  {S_DLLINKS,-1},{S_HISTSAVE,S_CLEARHIST,S_CLEARCOOKIES,S_CLEARDL,S_RESET,-1},{S_ADBLOCK,-1}};
static int vb_cat_count(int c){int n=0;while(n<6&&vb_cat_items[c][n]>=0)n++;return n;}

static void vb_pg_set(int p){
  vb_pg_dir=p<vb_ui_page?-1:1; /* before the wrap: L goes left, R goes right */
  if(p<0)p=PG_N-1;if(p>=PG_N)p=0;
  vb_ui_page=p;vb_ui_zone=1;vb_ui_status[0]=0;vb_set_focus=0;vb_ui_dirty=1;
  uilog("UI_PAGE %d",p);
}
static void vb_fmt_size(long long b,char*o,int cap){
  if(b<1024)snprintf(o,cap,"%lld B",b);
  else if(b<1024*1024){long long t=b*10/1024;snprintf(o,cap,"%lld,%lld KB",t/10,t%10);}
  else{long long t=b*10/(1024*1024);snprintf(o,cap,"%lld,%lld MB",t/10,t%10);}
}
/* "Hoje", "Ontem" or dd/mm/aaaa for a YYYYMMDD prefix */
static void vb_day_label(const char*w,char*o,int cap){
  char today[13],yest[13];vb_when_now(today);
  SceRtcTick t,y;SceDateTime d;memset(&d,0,sizeof d);sceRtcGetCurrentClockLocalTime(&d);sceRtcGetTick(&d,&t);
  sceRtcTickAddDays(&y,&t,-1);memset(&d,0,sizeof d);sceRtcSetTick(&d,&y);
  snprintf(yest,sizeof yest,"%04u%02u%02u",(unsigned)d.year%10000u,(unsigned)d.month%100u,(unsigned)d.day%100u);
  if(!strncmp(w,today,8))vb_scpy(o,L_("Hoje","Today"),cap);
  else if(!strncmp(w,yest,8))vb_scpy(o,L_("Ontem","Yesterday"),cap);
  else if(vb_set[S_LANG])snprintf(o,cap,"%.2s/%.2s/%.4s",w+4,w+6,w); /* MM/DD/YYYY */
  else snprintf(o,cap,"%.2s/%.2s/%.4s",w+6,w+4,w);
}
/* section strip: L [Abas] [Histórico] [Downloads] [Configurações] R */
static void ui_chip_strip(void){
  int x=GRID_X;uint32_t hc=RGB(189,193,198);
  ui_img(&G_L,x,CH_Y+(CH_H-G_L.h)/2);x+=G_L.w+10;
  for(int p=0;p<PG_N;p++){
    char t[48];
    if(p==PG_TABS)snprintf(t,sizeof t,L_("Abas (%d)","Tabs (%d)"),vb_ntabs);
    else if(p==PG_DL&&vb_dl_running())snprintf(t,sizeof t,"Downloads (%d)",vb_dl_running());
    else vb_scpy(t,p==PG_FAV?L_("Favoritos","Favorites"):p==PG_HIST?L_("Histórico","History"):p==PG_DL?"Downloads":L_("Configurações","Settings"),sizeof t);
    static const vb_icon*const pic[PG_N]={&I_TAB,&I_BOOKMARKS20,&I_HISTORY,&I_DOWNLOAD,&I_TUNE};
    int w=ui_text_w(&F_M,t)+50,on=vb_ui_page==p;
    /* chip shapes and the gliding marker: GPU (stage35_menuanim.inc) */
    ui_icon(pic[p],x+11,CH_Y+(CH_H-20)/2,on?RGB(32,33,36):RGB(189,193,198));
    ui_text(&F_M,x+36,CH_Y+2,t,on?RGB(32,33,36):RGB(232,234,237),w);
    vb_chip_x[p]=(short)x;vb_chip_w[p]=(short)w;x+=w+8;
  }
  x+=2;ui_img(&G_R,x,CH_Y+(CH_H-G_R.h)/2);(void)hc;
}
static void ui_hint_bar(void){
  ui_fill(0,HELP_Y,UW,UH-HELP_Y,RGB(32,33,36),255);
  ui_fill(0,HELP_Y,UW,1,RGB(60,64,67),255);
}
static void ui_status_pill(void){
  if(!vb_ui_status[0])return;
  int w=ui_text_w(&F_M,vb_ui_status)+40;if(w>UW-40)w=UW-40;
  ui_rrect((UW-w)/2,HELP_Y-44,w,36,18,RGB(60,64,67),255);ui_text(&F_M,(UW-w)/2+20,HELP_Y-38,vb_ui_status,RGB(232,234,237),w-40);
}
/* keeps the selected row inside the list area; rows: y offsets/heights */
static int vb_scroll_to(int page,int sy,int sh){
  int top=vb_pg_top[page],vis=LIST_B-LIST_Y;
  if(sy<top)top=sy;if(sy+sh>top+vis)top=sy+sh-vis;if(top<0)top=0;
  vb_pg_top[page]=top;return top;
}
static void ui_empty(const vb_icon*ic,const char*a,const char*b){
  ui_icon(ic,UW/2-ic->w/2,LIST_Y+50,RGB(95,99,104));
  ui_text(&F_B,UW/2-ui_text_w(&F_B,a)/2,LIST_Y+110,a,RGB(232,234,237),UW);
  ui_text(&F_S,UW/2-ui_text_w(&F_S,b)/2,LIST_Y+144,b,RGB(154,160,166),UW);
}
/* rows on screen, for touch */
#define VB_VIS 40
static short vis_y[VB_VIS],vis_h[VB_VIS],vis_e[VB_VIS];static int nvis=0;

static void vb_hist_render(int zone){
  static struct{short hdr,i;}it[VB_HG_MAX*2];int ni=0;
  st_lock();
  int n=vb_hg_n;char last[9]="";
  for(int i=n-1;i>=0;i--){
    if(strncmp(vb_hg[i].when,last,8)){memcpy(last,vb_hg[i].when,8);last[8]=0;it[ni].hdr=1;it[ni].i=(short)i;ni++;}
    it[ni].hdr=0;it[ni].i=(short)i;ni++;
  }
  int sel=vb_pg_sel[PG_HIST];if(sel>=n)sel=n-1;if(sel<0)sel=0;vb_pg_sel[PG_HIST]=sel;
  /* layout */
  int y=0,sy=0,sh=48;
  for(int k=0;k<ni;k++){int h=it[k].hdr?30:48;if(!it[k].hdr&&n-1-it[k].i==sel){sy=y;sh=h;if(k>0&&it[k-1].hdr){sy-=30;sh+=30;}}y+=h;}
  int top=vb_scroll_to(PG_HIST,sy,sh);
  nvis=0;y=0;
  for(int k=0;k<ni;k++){
    int h=it[k].hdr?30:48,ry=LIST_Y+y-top;y+=h;
    if(ry<LIST_Y||ry+h>LIST_B)continue;
    const vb_hg_t*e=&vb_hg[it[k].i];
    if(it[k].hdr){char d[24];vb_day_label(e->when,d,sizeof d);ui_text(&F_B,GRID_X+6,ry+4,d,RGB(138,180,248),400);continue;}
    int s=zone==1&&n-1-it[k].i==sel,x=GRID_X,w=UW-2*GRID_X;
    if(s){ui_rrect(x-2,ry,w+4,h-2,12,RGB(138,180,248),255);ui_rrect(x,ry+2,w,h-6,10,RGB(41,59,92),255);}
    char host[96];vb_host_of(e->url,host,sizeof host);
    ui_disc(x+24,ry+20,13,vb_host_color(host),255);
    char ini[2]={host[0]?(char)(host[0]>='a'&&host[0]<='z'?host[0]-32:host[0]):'?',0};
    ui_text(&F_S,x+24-ui_text_w(&F_S,ini)/2,ry+11,ini,RGB(255,255,255),20);
    ui_text(&F_M,x+48,ry+1,e->title[0]?e->title:host,RGB(232,234,237),w-150);
    const char*u=e->url;if(!strncmp(u,"https://",8))u+=8;else if(!strncmp(u,"http://",7))u+=7;
    ui_text(&F_S,x+48,ry+23,u,RGB(154,160,166),w-150);
    char tm[8];snprintf(tm,sizeof tm,"%.2s:%.2s",e->when+8,e->when+10);
    ui_text(&F_S,x+w-16-ui_text_w(&F_S,tm),ry+12,tm,RGB(154,160,166),80);
    if(nvis<VB_VIS){vis_y[nvis]=(short)ry;vis_h[nvis]=(short)h;vis_e[nvis]=(short)(n-1-it[k].i);nvis++;}
  }
  st_unlock();
  if(!n)ui_empty(&I_HISTORY_BIG,vb_set[S_HISTSAVE]?L_("O histórico está desligado","History is turned off"):L_("Nenhuma página no histórico","No pages in history"),
                 vb_set[S_HISTSAVE]?L_("Ligue em Configurações > Privacidade.","Turn it on in Settings > Privacy."):L_("As páginas que você abrir aparecem aqui, por dia.","Pages you open show up here, by day."));
  ui_status_pill();ui_hint_bar();
  int x=16,yy=HELP_Y+7;uint32_t hc=RGB(189,193,198);
  if(n){x+=ui_hint(x,yy,&G_CROSS,NULL,L_("Abrir","Open"),hc);x+=ui_hint(x,yy,&G_SQUARE,NULL,L_("Apagar","Delete"),hc);}
  x+=ui_hint(x,yy,&G_L,&G_R,L_("Seções","Sections"),hc);x+=ui_hint(x,yy,&G_CIRCLE,NULL,L_("Abas","Tabs"),hc);x+=ui_hint(x,yy,&G_START,NULL,L_("Fechar","Close"),hc);
}
static void vb_fav_render(int zone){
  st_lock();
  int n=vb_fav_n,sel=vb_pg_sel[PG_FAV];if(sel>=n)sel=n-1;if(sel<0)sel=0;vb_pg_sel[PG_FAV]=sel;
  const int H=52;int top=vb_scroll_to(PG_FAV,sel*H,H);nvis=0;
  for(int k=0;k<n;k++){
    int ry=LIST_Y+k*H-top;if(ry<LIST_Y||ry+H>LIST_B)continue;
    const vb_fav_t*e=&vb_favs[n-1-k];int s=zone==1&&k==sel,x=GRID_X,w=UW-2*GRID_X;
    if(s){ui_rrect(x-2,ry,w+4,H-2,12,RGB(138,180,248),255);ui_rrect(x,ry+2,w,H-6,10,RGB(41,59,92),255);}
    char host[96];vb_host_of(e->url,host,sizeof host);
    ui_disc(x+24,ry+22,13,vb_host_color(host),255);
    char ini[2]={host[0]?(char)(host[0]>='a'&&host[0]<='z'?host[0]-32:host[0]):'?',0};
    ui_text(&F_S,x+24-ui_text_w(&F_S,ini)/2,ry+13,ini,RGB(255,255,255),20);
    ui_text(&F_M,x+48,ry+2,e->title[0]?e->title:host,RGB(232,234,237),w-110);
    const char*u=e->url;if(!strncmp(u,"https://",8))u+=8;else if(!strncmp(u,"http://",7))u+=7;
    ui_text(&F_S,x+48,ry+25,u,RGB(154,160,166),w-110);
    ui_icon(&I_STAR_ON,x+w-36,ry+14,RGB(138,180,248));
    if(nvis<VB_VIS){vis_y[nvis]=(short)ry;vis_h[nvis]=(short)H;vis_e[nvis]=(short)k;nvis++;}
  }
  st_unlock();
  if(!n)ui_empty(&I_BOOKMARKS_BIG,L_("Nenhum favorito","No favorites"),L_("Toque na estrela da barra de endereço para guardar a página.","Tap the star in the address bar to save the page."));
  ui_status_pill();ui_hint_bar();
  int x=16,yy=HELP_Y+7;uint32_t hc=RGB(189,193,198);
  if(n){x+=ui_hint(x,yy,&G_CROSS,NULL,L_("Abrir","Open"),hc);x+=ui_hint(x,yy,&G_SQUARE,NULL,L_("Remover","Remove"),hc);}
  x+=ui_hint(x,yy,&G_L,&G_R,L_("Seções","Sections"),hc);x+=ui_hint(x,yy,&G_CIRCLE,NULL,L_("Abas","Tabs"),hc);x+=ui_hint(x,yy,&G_START,NULL,L_("Fechar","Close"),hc);
}
static uint32_t vb_ext_color(const char*ext){
  if(!strcmp(ext,"VPK")||!strcmp(ext,"SUPRX")||!strcmp(ext,"SKPRX"))return RGB(0,112,204);
  if(!strcmp(ext,"ZIP")||!strcmp(ext,"7Z")||!strcmp(ext,"RAR")||!strcmp(ext,"GZ")||!strcmp(ext,"TAR"))return RGB(244,160,0);
  if(!strcmp(ext,"PDF")||!strcmp(ext,"EPUB"))return RGB(219,68,55);
  if(!strcmp(ext,"MP3")||!strcmp(ext,"OGG")||!strcmp(ext,"WAV")||!strcmp(ext,"FLAC")||!strcmp(ext,"M4A"))return RGB(171,71,188);
  if(!strcmp(ext,"MP4")||!strcmp(ext,"MKV")||!strcmp(ext,"WEBM")||!strcmp(ext,"AVI"))return RGB(15,157,88);
  return RGB(95,99,104);
}
static void vb_dl_render(int zone){
  st_lock();
  int n=vb_dl_n,sel=vb_pg_sel[PG_DL];if(sel>=n)sel=n-1;if(sel<0)sel=0;vb_pg_sel[PG_DL]=sel;
  const int H=88; /* card 80 + gap 8: name, status, then the progress bar or the site */
  int top=vb_scroll_to(PG_DL,sel*H,H);nvis=0;
  for(int k=0;k<n;k++){
    int ry=LIST_Y+k*H-top;if(ry<LIST_Y||ry+H>LIST_B)continue;
    const vb_dl_t*d=&vb_dls[n-1-k];int s=zone==1&&k==sel,x=GRID_X,w=UW-2*GRID_X;
    const int CH=H-8,DTX=x+80,DTW=w-80-76; /* card height, text column */
    if(s){ui_rrect(x-2,ry,w+4,CH+4,14,RGB(138,180,248),255);ui_rrect(x,ry+2,w,CH,12,RGB(41,59,92),255);}
    else ui_rrect(x,ry+2,w,CH,12,RGB(40,41,44),255);
    char ext[8]="";const char*dot=strrchr(d->name,'.');
    if(dot&&strlen(dot+1)<sizeof ext){int i=0;for(;dot[1+i];i++){char c=dot[1+i];ext[i]=(char)(c>='a'&&c<='z'?c-32:c);}ext[i]=0;}
    if(!ext[0])vb_scpy(ext,"ARQ",sizeof ext);
    ui_rrect(x+16,ry+2+(CH-48)/2,48,48,12,vb_ext_color(ext),255);
    {const vb_icon*fi=&I_F_FILE;uint32_t ec=vb_ext_color(ext);
     if(ec==RGB(0,112,204))fi=&I_F_GAME;else if(ec==RGB(244,160,0))fi=&I_F_ZIP;else if(ec==RGB(219,68,55))fi=&I_F_PDF;
     else if(ec==RGB(171,71,188))fi=&I_F_AUDIO;else if(ec==RGB(15,157,88))fi=&I_F_VIDEO;
     ui_icon(fi,x+28,ry+2+(CH-48)/2+12,RGB(255,255,255));}
    ui_text(&F_M,DTX,ry+10,d->name,RGB(232,234,237),DTW);
    char st[160],a[24],b[24];
    vb_fmt_size(d->got,a,sizeof a);vb_fmt_size(d->total,b,sizeof b);
    uint32_t sc=RGB(154,160,166);
    switch(d->st){
      case DL_WAIT:vb_scpy(st,L_("Na fila","Queued"),sizeof st);break;
      case DL_RUN:
        {char sp[24]="",eta[40]="";
         if(d->speed>0){vb_fmt_size(d->speed,sp,sizeof sp);strcat(sp,"/s");
           if(d->total>0){long long s=(d->total-d->got)/d->speed;
             if(s<60)snprintf(eta,sizeof eta,L_("  ·  %lld s restantes","  ·  %lld s left"),s);
             else if(s<3600)snprintf(eta,sizeof eta,L_("  ·  %lld min restantes","  ·  %lld min left"),(s+59)/60);
             else snprintf(eta,sizeof eta,L_("  ·  %lld h %lld min restantes","  ·  %lld h %lld min left"),s/3600,(s%3600)/60);}}
         if(d->total>0)snprintf(st,sizeof st,L_("%s de %s  ·  %d%%  ·  %s%s","%s of %s  ·  %d%%  ·  %s%s"),a,b,(int)(d->got*100/d->total),sp[0]?sp:"...",eta);
         else snprintf(st,sizeof st,L_("Baixando  ·  %s  ·  %s","Downloading  ·  %s  ·  %s"),a,sp[0]?sp:"...");}
        sc=RGB(174,203,250);break;
      case DL_PAUSE:
        if(d->total>0)snprintf(st,sizeof st,L_("Pausado  ·  %s de %s  ·  %d%%","Paused  ·  %s of %s  ·  %d%%"),a,b,(int)(d->got*100/d->total));
        else snprintf(st,sizeof st,L_("Pausado  ·  %s","Paused  ·  %s"),a);
        sc=RGB(253,214,99);break;
      case DL_DONE:snprintf(st,sizeof st,L_("Concluído  ·  %s  ·  %.2s/%.2s %.2s:%.2s","Done  ·  %s  ·  %.2s/%.2s %.2s:%.2s"),a,d->when+(vb_set[S_LANG]?4:6),d->when+(vb_set[S_LANG]?6:4),d->when+8,d->when+10);sc=RGB(129,201,149);break;
      case DL_CANCEL:vb_scpy(st,L_("Cancelando","Canceling"),sizeof st);break;
      default:
        if(d->code>=300&&d->code<600)snprintf(st,sizeof st,L_("Falhou  ·  o site respondeu HTTP %d","Failed  ·  the site answered HTTP %d"),d->code);
        else{const char*why=NULL;unsigned c=(unsigned)d->code;
          if(c==0x80431068u)why=L_("o site não respondeu (tempo esgotado)","the site did not answer (timed out)");
          else if(c==0x80431075u||(c>>8)==0x804350u)why=L_("o Vita não aceitou a conexão segura do site","the Vita rejected the site's secure connection");
          else if(c==0x80431063u)why=L_("sem conexão com a internet","no internet connection");
          else if(c==0x80431064u)why=L_("resposta inválida do site","invalid answer from the site");
          else if(c==(unsigned)-2||c==(unsigned)-4)why=L_("não foi possível gravar no cartão","could not write to the memory card");
          else if(c==(unsigned)-3)why=L_("o download foi interrompido","the download was interrupted");
          if(why)snprintf(st,sizeof st,L_("Falhou  ·  %s","Failed  ·  %s"),why);
          else snprintf(st,sizeof st,L_("Falhou  ·  erro 0x%08x","Failed  ·  error 0x%08x"),c);}
        sc=RGB(242,139,130);
    }
    if(d->cancel&&d->st==DL_RUN)vb_scpy(st,L_("Cancelando","Canceling"),sizeof st);
    if(d->st==DL_DONE||d->st==DL_FAIL){ui_icon(d->st==DL_DONE?&I_DONE:&I_ERROR,DTX,ry+40,sc);ui_text(&F_S,DTX+22,ry+38,st,sc,DTW-22);}
    else ui_text(&F_S,DTX,ry+38,st,sc,DTW);
    if(d->st==DL_RUN||(d->st==DL_PAUSE&&d->total>0)){int bw=DTW;ui_rrect(DTX,ry+64,bw,6,3,RGB(60,64,67),255);
      int f=d->total>0?(int)(bw*(d->got>d->total?d->total:d->got)/d->total):(int)((vb_now()/8000)%bw);
      if(f>3)ui_rrect(DTX,ry+64,f,6,3,d->st==DL_PAUSE?RGB(253,214,99):RGB(138,180,248),255);}
    else{char host[96];vb_host_of(d->url,host,sizeof host);ui_text(&F_S,DTX,ry+58,host,RGB(128,134,139),DTW);} /* where it came from */
    if(d->st==DL_RUN||d->st==DL_PAUSE){int cx=x+w-40,cy=ry+2+CH/2; /* round pause/resume button */
      ui_disc(cx,cy,22,s?RGB(60,78,112):RGB(60,64,67),255);ui_icon(d->st==DL_RUN?&I_PAUSE:&I_PLAY,cx-10,cy-10,RGB(232,234,237));}
    if(nvis<VB_VIS){vis_y[nvis]=(short)ry;vis_h[nvis]=(short)H;vis_e[nvis]=(short)k;nvis++;}
  }
  int run=0,cur_done=0;if(n){const vb_dl_t*d=&vb_dls[n-1-sel];run=d->st==DL_RUN||d->st==DL_WAIT;cur_done=d->st;}
  st_unlock();
  if(!n)ui_empty(&I_DOWNLOAD_BIG,L_("Nenhum download","No downloads"),L_("Links para .vpk, .zip, .pdf, .mp3 e outros arquivos são baixados para o cartão.","Links to .vpk, .zip, .pdf, .mp3 and other files are downloaded to the memory card."));
  ui_text(&F_S,UW-GRID_X-ui_text_w(&F_S,"ux0:data/vitabrowser/downloads"),HELP_Y-22,"ux0:data/vitabrowser/downloads",RGB(110,114,118),400);
  ui_status_pill();ui_hint_bar();
  int x=16,yy=HELP_Y+7;uint32_t hc=RGB(189,193,198);
  if(n){
    if(cur_done==DL_FAIL)x+=ui_hint(x,yy,&G_CROSS,NULL,L_("Tentar de novo","Try again"),hc);
    else if(cur_done==DL_RUN||cur_done==DL_WAIT)x+=ui_hint(x,yy,&G_CROSS,NULL,L_("Pausar","Pause"),hc);
    else if(cur_done==DL_PAUSE)x+=ui_hint(x,yy,&G_CROSS,NULL,L_("Continuar","Resume"),hc);
    else if(cur_done==DL_DONE)x+=ui_hint(x,yy,&G_CROSS,NULL,L_("Onde está","Where is it"),hc);
    x+=ui_hint(x,yy,&G_SQUARE,NULL,run?L_("Cancelar","Cancel"):L_("Tirar da lista","Remove from list"),hc);
  }
  x+=ui_hint(x,yy,&G_L,&G_R,L_("Seções","Sections"),hc);x+=ui_hint(x,yy,&G_CIRCLE,NULL,L_("Abas","Tabs"),hc);x+=ui_hint(x,yy,&G_START,NULL,L_("Fechar","Close"),hc);
}
#define CAT_W 210
#define SET_X (GRID_X+CAT_W+16)
#define SET_W (UW-GRID_X-SET_X)
#define SROW_H 54
static void vb_set_render(int zone){
  int c=vb_set_cat;nvis=0;
  /* categories */
  for(int i=0;i<VB_NCAT;i++){
    int y=LIST_Y+i*50,x=GRID_X,on=i==c,s=zone==1&&!vb_set_focus&&on;
    if(s)ui_rrect(x-2,y-2,CAT_W+4,46,14,RGB(138,180,248),255);
    ui_rrect(x,y,CAT_W,42,12,on?RGB(41,59,92):RGB(40,41,44),255);
    if(on)ui_rrect(x,y+9,4,24,2,RGB(138,180,248),255);
    {static const vb_icon*const cic[VB_NCAT]={&I_EXPLORE,&I_GAMEPAD,&I_PALETTE,&I_DOWNLOAD20,&I_SHIELD,&I_BLOCK};
     ui_icon(cic[i],x+13,y+10,on?RGB(138,180,248):RGB(154,160,166));}
    ui_text(&F_M,x+44,y+9,vb_catn(i),on?RGB(232,234,237):RGB(189,193,198),CAT_W-54);
  }
  ui_fill(SET_X-9,LIST_Y,1,LIST_B-LIST_Y,RGB(60,64,67),255);
  /* the category's options */
  ui_text(&F_B,SET_X,LIST_Y-2,vb_catn(c),RGB(232,234,237),SET_W);
  ui_text(&F_S,SET_X,LIST_Y+24,vb_cats(c),RGB(154,160,166),SET_W);
  int nr=vb_cat_count(c);if(vb_set_row>=nr)vb_set_row=nr-1;
  for(int r=0;r<nr;r++){
    int k=vb_cat_items[c][r],x=SET_X,y=LIST_Y+52+r*(SROW_H+6),w=SET_W;int s=zone==1&&vb_set_focus&&vb_set_row==r;
    if(s)ui_rrect(x-3,y-3,w+6,SROW_H+6,14,RGB(138,180,248),255);
    ui_rrect(x,y,w,SROW_H,12,s?RGB(41,59,92):RGB(48,49,52),255);
    if(k>=S_NSAVED){
      ui_text(&F_M,x+18,y+4,vb_set_label(k),k==S_RESET?RGB(138,180,248):RGB(242,139,130),w-40);
      ui_text(&F_S,x+18,y+29,vb_set_desc(k),RGB(154,160,166),w-40);
    }else{
      const char*v=vb_set_value(k);int vw=ui_text_w(&F_M,v);int vx=x+w-34-vw;
      ui_text(&F_M,x+18,y+4,vb_set_label(k),RGB(232,234,237),vx-x-50);
      ui_text(&F_S,x+18,y+29,vb_set_desc(k),RGB(154,160,166),vx-x-50);
      uint32_t vc=s?RGB(174,203,250):RGB(138,180,248);
      ui_text(&F_M,vx,y+15,v,vc,300);
      ui_chev(vx-16,y+SROW_H/2,-1,vc);ui_chev(x+w-20,y+SROW_H/2,1,vc);
    }
    if(nvis<VB_VIS){vis_y[nvis]=(short)y;vis_h[nvis]=(short)SROW_H;vis_e[nvis]=(short)r;nvis++;}
  }
  if(c==3)ui_text(&F_S,SET_X+4,LIST_Y+52+nr*(SROW_H+6)+6,L_("Os arquivos ficam em ux0:data/vitabrowser/downloads.","Files are saved to ux0:data/vitabrowser/downloads."),RGB(154,160,166),SET_W);
  ui_status_pill();ui_hint_bar();
  int x=16,yy=HELP_Y+7;uint32_t hc=RGB(189,193,198);
  if(!vb_set_focus){x+=ui_hint(x,yy,&G_CROSS,NULL,L_("Entrar","Enter"),hc);x+=ui_hint(x,yy,&G_UP,&G_DOWN,L_("Categoria","Category"),hc);
    x+=ui_hint(x,yy,&G_L,&G_R,L_("Seções","Sections"),hc);x+=ui_hint(x,yy,&G_CIRCLE,NULL,L_("Abas","Tabs"),hc);}
  else{int k=vb_cat_items[c][vb_set_row];
    x+=ui_hint(x,yy,&G_CROSS,NULL,k>=S_NSAVED?L_("Confirmar","Confirm"):L_("Mudar","Change"),hc);
    if(k<S_NSAVED)x+=ui_hint(x,yy,&G_LEFT,&G_RIGHT,L_("Escolher","Choose"),hc);
    x+=ui_hint(x,yy,&G_CIRCLE,NULL,L_("Categorias","Categories"),hc);}
  x+=ui_hint(x,yy,&G_START,NULL,L_("Fechar","Close"),hc);
}
static void vb_pages_render(int zone){
  ui_fill(0,100,UW,HELP_Y-100,RGB(24,25,27),240); /* the strip above: an_chips */
  ui_chip_strip();
  if(vb_ui_page==PG_FAV)vb_fav_render(zone);
  else if(vb_ui_page==PG_HIST)vb_hist_render(zone);
  else if(vb_ui_page==PG_DL)vb_dl_render(zone);
  else vb_set_render(zone);
}

/* ---------------- input ---------------- */
static void vb_pages_move(int dx,int dy){
  int p=vb_ui_page;
  if(p==PG_HIST||p==PG_DL||p==PG_FAV){
    int n=p==PG_HIST?vb_hg_n:p==PG_FAV?vb_fav_n:vb_dl_n,s=vb_pg_sel[p]+dy;
    if(s<0){vb_ui_zone=0;vb_ui_col=TB_OMNI;s=0;}
    if(s>=n)s=n-1;if(s<0)s=0;vb_pg_sel[p]=s;(void)dx;
  }else{
    if(!vb_set_focus){
      if(dy<0){if(vb_set_cat==0){vb_ui_zone=0;vb_ui_col=TB_MENU;}else vb_set_cat--;}
      if(dy>0&&vb_set_cat<VB_NCAT-1)vb_set_cat++;
      if(dx>0){vb_set_focus=1;vb_set_row=0;}
    }else{
      int nr=vb_cat_count(vb_set_cat),k=vb_cat_items[vb_set_cat][vb_set_row];
      if(dy<0&&vb_set_row>0)vb_set_row--;
      if(dy>0&&vb_set_row<nr-1)vb_set_row++;
      if(dx&&!dy){if(k<S_NSAVED)vb_set_change(k,dx);else if(dx<0)vb_set_focus=0;}
    }
  }
  vb_ui_dirty=1;
}
static void vb_pages_activate(void){
  int p=vb_ui_page;
  if(p==PG_FAV){
    char u[300];int ok=0;
    st_lock();int i=vb_fav_n-1-vb_pg_sel[PG_FAV];if(i>=0&&i<vb_fav_n){vb_scpy(u,vb_favs[i].url,sizeof u);ok=1;}st_unlock();
    if(ok){uilog("UI_FAV open %s",u);vb_ui_close();vb_state_then(A_LOAD,0,u);}
  }else if(p==PG_HIST){
    char u[300];int ok=0;
    st_lock();int i=vb_hg_n-1-vb_pg_sel[PG_HIST];if(i>=0&&i<vb_hg_n){vb_scpy(u,vb_hg[i].url,sizeof u);ok=1;}st_unlock();
    if(ok){uilog("UI_HIST open %s",u);vb_ui_close();vb_state_then(A_LOAD,0,u);}
  }else if(p==PG_DL){
    char u[512];int st=-1,i;char path[160];
    st_lock();i=vb_dl_n-1-vb_pg_sel[PG_DL];if(i>=0&&i<vb_dl_n){st=vb_dls[i].st;vb_scpy(u,vb_dls[i].url,sizeof u);vb_scpy(path,vb_dls[i].path,sizeof path);}st_unlock();
    (void)u;if(st==DL_FAIL||st==DL_PAUSE||st==DL_RUN||st==DL_WAIT){vb_dl_toggle(i);vb_dl_kick();}
    else if(st==DL_DONE){snprintf(vb_ui_status,sizeof vb_ui_status,L_("Salvo em %s","Saved to %s"),path);}
  }else{
    if(!vb_set_focus){vb_set_focus=1;vb_set_row=0;}
    else vb_set_change(vb_cat_items[vb_set_cat][vb_set_row],1);
  }
  vb_ui_dirty=1;
}
static void vb_pages_square(void){
  if(vb_ui_page==PG_FAV){int i=vb_fav_n-1-vb_pg_sel[PG_FAV];vb_fav_del(i);uilog("UI_FAV delete %d",i);}
  else if(vb_ui_page==PG_HIST){int i=vb_hg_n-1-vb_pg_sel[PG_HIST];vb_hg_del(i);uilog("UI_HIST delete %d",i);}
  else if(vb_ui_page==PG_DL){int i=vb_dl_n-1-vb_pg_sel[PG_DL];vb_dl_remove(i);uilog("UI_DL remove %d",i);}
  vb_ui_dirty=1;
}
static int vb_pages_circle(void){
  if(vb_ui_page==PG_SET&&vb_set_focus){vb_set_focus=0;vb_ui_status[0]=0;vb_ui_dirty=1;return 1;}
  if(vb_ui_page!=PG_TABS){vb_pg_set(PG_TABS);return 1;}
  return 0;
}
/* 1 when the touch was on the strip or on a section */
static int vb_pages_touch(int x,int y){
  if(y>=CH_Y-4&&y<CH_Y+CH_H+4){
    for(int p=0;p<PG_N;p++)if(x>=vb_chip_x[p]&&x<vb_chip_x[p]+vb_chip_w[p]){vb_pg_set(p);return 1;}
    return 1;
  }
  if(vb_ui_page==PG_TABS)return 0;
  if(vb_ui_page==PG_SET&&x<GRID_X+CAT_W+8){
    for(int i=0;i<VB_NCAT;i++){int ry=LIST_Y+i*50;if(y>=ry&&y<ry+42){vb_set_cat=i;vb_set_focus=0;vb_ui_zone=1;vb_ui_dirty=1;}}
    return 1;
  }
  for(int v=0;v<nvis;v++)if(y>=vis_y[v]&&y<vis_y[v]+vis_h[v]){
    vb_ui_zone=1;
    if(vb_ui_page==PG_SET){vb_set_focus=1;vb_set_row=vis_e[v];vb_pages_activate();}
    else{int same=vb_pg_sel[vb_ui_page]==vis_e[v];vb_pg_sel[vb_ui_page]=vis_e[v];if(same||vb_ui_page==PG_HIST||vb_ui_page==PG_FAV)vb_pages_activate();}
    vb_ui_dirty=1;break;
  }
  return 1;
}
