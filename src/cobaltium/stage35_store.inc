/* Stage 35 browser data on the memory card (included by stage35_ui.inc):
 *  - history: every page the main frame commits (http/https), with its title
 *    and local time, ux0:data/vitabrowser/history35.txt ("when\turl\ttitle",
 *    oldest first, at most VB_HG_MAX lines; "when" is YYYYMMDDHHMM);
 *  - downloads: files fetched with sceHttp/sceHttps on a worker thread into
 *    ux0:data/vitabrowser/downloads (".part" while running, renamed when
 *    complete); finished entries listed in downloads35.txt.
 * Links to files reach vb_dl_add from a click listener the UI puts on each
 * page (VB_JS_DLHOOK, title channel "VBD<url>") and from the address bar. */
#include <psp2/net/http.h>
#include <curl/curl.h>
#include <openssl/ssl.h>
#include <openssl/x509v3.h>
#include <openssl/pem.h>
#include <openssl/err.h>
#include <strings.h>
#include <pthread.h>
#include <psp2/libssl.h>
#include <psp2/rtc.h>
#include <psp2/sysmodule.h>
static void vb_toast(const char*s);

static volatile int vb_store_lock_v=0;
static void st_lock(void){while(__atomic_exchange_n(&vb_store_lock_v,1,__ATOMIC_ACQUIRE))sceKernelDelayThread(50);}
static void st_unlock(void){__atomic_store_n(&vb_store_lock_v,0,__ATOMIC_RELEASE);}
static void vb_when_now(char*w){
  SceDateTime t;memset(&t,0,sizeof t);sceRtcGetCurrentClockLocalTime(&t);
  snprintf(w,13,"%04u%02u%02u%02u%02u",(unsigned)t.year%10000u,(unsigned)t.month%100u,(unsigned)t.day%100u,(unsigned)t.hour%100u,(unsigned)t.minute%100u);
}

/* ---------------- history ---------------- */
#define VB_HG_FILE "ux0:data/vitabrowser/history35.txt"
#define VB_HG_MAX 200
typedef struct{char url[300];char title[96];char when[13];}vb_hg_t;
static vb_hg_t vb_hg[VB_HG_MAX];
static volatile int vb_hg_n=0,vb_hg_dirty=0;
static void vb_hg_add(const char*url){
  if(vb_set[S_HISTSAVE]||strlen(url)>=sizeof vb_hg[0].url)return;
  st_lock();
  int n=vb_hg_n;
  if(n&&!strcmp(vb_hg[n-1].url,url))vb_when_now(vb_hg[n-1].when);
  else{
    if(n==VB_HG_MAX){memmove(&vb_hg[0],&vb_hg[1],sizeof(vb_hg_t)*(VB_HG_MAX-1));n--;}
    vb_scpy(vb_hg[n].url,url,sizeof vb_hg[n].url);vb_hg[n].title[0]=0;vb_when_now(vb_hg[n].when);n++;
  }
  vb_hg_n=n;st_unlock();vb_hg_dirty=1;
}
static void vb_hg_title(const char*url,const char*title){
  st_lock();
  for(int i=vb_hg_n-1;i>=0&&i>=vb_hg_n-3;i--)if(!strcmp(vb_hg[i].url,url)){
    if(strcmp(vb_hg[i].title,title)){vb_scpy(vb_hg[i].title,title,sizeof vb_hg[i].title);vb_hg_dirty=1;}break;}
  st_unlock();
}
static void vb_hg_del(int i){
  st_lock();
  if(i>=0&&i<vb_hg_n){memmove(&vb_hg[i],&vb_hg[i+1],sizeof(vb_hg_t)*(vb_hg_n-i-1));vb_hg_n--;vb_hg_dirty=1;}
  st_unlock();
}
static void vb_hg_clear(void){st_lock();vb_hg_n=0;st_unlock();vb_hg_dirty=1;}
static void vb_hg_save(void){
  static char b[VB_HG_MAX*420];int n=0;
  st_lock();
  for(int i=0;i<vb_hg_n&&n<(int)sizeof b-420;i++)n+=snprintf(b+n,sizeof b-n,"%s\t%s\t%s\n",vb_hg[i].when,vb_hg[i].url,vb_hg[i].title);
  st_unlock();
  vb_write_file(VB_HG_FILE,b,n);
}
static void vb_hg_load(void){
  static char b[VB_HG_MAX*420+1];
  SceUID f=sceIoOpen(VB_HG_FILE,SCE_O_RDONLY,0);if(f<0)return;
  int n=sceIoRead(f,b,sizeof b-1);sceIoClose(f);if(n<=0)return;b[n]=0;
  int k=0;
  for(char*p=b;*p&&k<VB_HG_MAX;){
    char*e=strchr(p,'\n');if(e)*e=0;
    char*u=strchr(p,'\t');char*t=u?strchr(u+1,'\t'):NULL;
    if(u&&t){*u++=0;*t++=0;
      if(strlen(p)==12&&!strncmp(u,"http",4)){vb_scpy(vb_hg[k].when,p,13);vb_scpy(vb_hg[k].url,u,sizeof vb_hg[k].url);vb_scpy(vb_hg[k].title,t,sizeof vb_hg[k].title);k++;}}
    if(!e)break;p=e+1;
  }
  vb_hg_n=k;
}

/* ---------------- downloads ---------------- */
#define VB_DL_DIR "ux0:data/vitabrowser/downloads"
#define VB_DL_FILE "ux0:data/vitabrowser/downloads35.txt"
#define VB_DL_MAX 24
enum{DL_WAIT,DL_RUN,DL_DONE,DL_FAIL,DL_CANCEL,DL_PAUSE};
/* got/path stay set on pause and on a failure after some bytes: the .part
   file next to path is resumed with an HTTP Range request */
typedef struct{char url[512];char name[96];char path[160];char when[13];volatile int st,cancel,pause;volatile long long got,total,speed;int code,id;}vb_dl_t;
static vb_dl_t vb_dls[VB_DL_MAX];
static volatile int vb_dl_n=0,vb_dl_dirty=0,vb_dl_changed=0;
static int vb_is_file_url(const char*u){
  static const char*const ext[]={"vpk","zip","7z","rar","pdf","mp3","mp4","m4a","ogg","wav","flac","apk","exe","msi","dmg","deb",
    "bin","iso","cso","tar","gz","tgz","xz","bz2","epub","cbz","cbr","mkv","avi","webm","psv","suprx","skprx",NULL};
  if(strncmp(u,"http://",7)&&strncmp(u,"https://",8))return 0;
  const char*h=strstr(u,"://")+3;const char*s=strchr(h,'/');if(!s)return 0;
  int end=(int)strcspn(s,"?#");int dot=-1,sl=0;
  for(int i=0;i<end;i++){if(s[i]=='/'){sl=i;dot=-1;}else if(s[i]=='.')dot=i;}
  (void)sl;if(dot<0)return 0;
  char e[8];int n=end-dot-1;if(n<=0||n>=(int)sizeof e)return 0;
  for(int i=0;i<n;i++){char c=s[dot+1+i];e[i]=(char)(c>='A'&&c<='Z'?c+32:c);}e[n]=0;
  for(int i=0;ext[i];i++)if(!strcmp(e,ext[i]))return 1;
  return 0;
}
static int vb_unhex(int c){return c>='0'&&c<='9'?c-'0':c>='a'&&c<='f'?c-'a'+10:c>='A'&&c<='F'?c-'A'+10:-1;}
/* file name: percent-decoded, without characters the memory card refuses */
static void vb_dl_clean(const char*in,int len,char*out,int cap){
  int k=0;
  for(int i=0;i<len&&k<cap-1;i++){
    int c=(unsigned char)in[i];
    if(c=='%'&&i+2<len&&vb_unhex(in[i+1])>=0&&vb_unhex(in[i+2])>=0){c=vb_unhex(in[i+1])*16+vb_unhex(in[i+2]);i+=2;}
    if(c<32||c=='/'||c=='\\'||c==':'||c=='*'||c=='?'||c=='"'||c=='<'||c=='>'||c=='|')c='_';
    out[k++]=(char)c;
  }
  while(k&&(out[k-1]==' '||out[k-1]=='.'))k--;
  out[k]=0;if(!k)vb_scpy(out,"download",cap);
}
static void vb_dl_name_from_url(const char*u,char*out,int cap){
  const char*h=strstr(u,"://");h=h?h+3:u;const char*s=strchr(h,'/');
  if(!s){vb_scpy(out,"download",cap);return;}
  int end=(int)strcspn(s,"?#");int b=0;for(int i=0;i<end;i++)if(s[i]=='/')b=i+1;
  vb_dl_clean(s+b,end-b,out,cap);
}
static void vb_dl_save(void){
  static char b[VB_DL_MAX*800];int n=0;
  st_lock();
  for(int i=0;i<vb_dl_n;i++){const vb_dl_t*d=&vb_dls[i];if(d->st!=DL_DONE&&d->st!=DL_FAIL&&d->st!=DL_PAUSE)continue;
    n+=snprintf(b+n,sizeof b-n,"%d\t%lld\t%lld\t%d\t%s\t%s\t%s\t%s\n",d->st,d->got,d->total,d->code,d->when,d->name,d->path,d->url);}
  st_unlock();
  vb_write_file(VB_DL_FILE,b,n);
}
static void vb_dl_load(void){
  static char b[VB_DL_MAX*800+1];
  SceUID f=sceIoOpen(VB_DL_FILE,SCE_O_RDONLY,0);if(f<0)return;
  int n=sceIoRead(f,b,sizeof b-1);sceIoClose(f);if(n<=0)return;b[n]=0;
  int k=0;
  for(char*p=b;*p&&k<VB_DL_MAX;){
    char*e=strchr(p,'\n');if(e)*e=0;
    char*c[8];int nc=0;c[nc++]=p;for(char*q=p;*q&&nc<8;q++)if(*q=='\t'){*q=0;c[nc++]=q+1;}
    if(nc==8&&!strncmp(c[7],"http",4)){
      vb_dl_t*d=&vb_dls[k];memset(d,0,sizeof *d);
      {int s0=atoi(c[0]);d->st=s0==DL_DONE||s0==DL_PAUSE?s0:DL_FAIL;}d->got=atoll(c[1]);d->total=atoll(c[2]);d->code=atoi(c[3]);
      vb_scpy(d->when,c[4],sizeof d->when);vb_scpy(d->name,c[5],sizeof d->name);vb_scpy(d->path,c[6],sizeof d->path);vb_scpy(d->url,c[7],sizeof d->url);k++;}
    if(!e)break;p=e+1;
  }
  vb_dl_n=k;
}
static int vb_dl_running(void){int r=0;for(int i=0;i<vb_dl_n;i++)if(vb_dls[i].st==DL_WAIT||vb_dls[i].st==DL_RUN)r++;return r;}
static void vb_dl_clear_list(void){
  st_lock();int k=0;
  for(int i=0;i<vb_dl_n;i++)if(vb_dls[i].st==DL_WAIT||vb_dls[i].st==DL_RUN){if(k!=i)vb_dls[k]=vb_dls[i];k++;}
  vb_dl_n=k;st_unlock();vb_dl_dirty=1;vb_dl_changed=1;
}
static volatile int vb_dl_req,vb_dl_abort; /* defined with vb_dl_run */
static void vb_dl_remove(int i){
  st_lock();
  if(i>=0&&i<vb_dl_n){
    if(vb_dls[i].st==DL_RUN||vb_dls[i].st==DL_WAIT){vb_dls[i].cancel=1;if(vb_dls[i].st==DL_RUN)__atomic_store_n(&vb_dl_abort,1,__ATOMIC_RELEASE);} /* the worker drops it */
    else{if(vb_dls[i].st!=DL_DONE&&vb_dls[i].path[0]){char part[176];snprintf(part,sizeof part,"%s.part",vb_dls[i].path);sceIoRemove(part);}
      memmove(&vb_dls[i],&vb_dls[i+1],sizeof(vb_dl_t)*(vb_dl_n-i-1));vb_dl_n--;vb_dl_dirty=1;}
  }
  st_unlock();vb_dl_changed=1;
}

/* worker thread */
static int vb_http_ready=0;
static int vb_http_init(void){
  if(vb_http_ready)return vb_http_ready>0;
  sceSysmoduleLoadModule(SCE_SYSMODULE_NET);sceSysmoduleLoadModule(SCE_SYSMODULE_HTTP);
  sceSysmoduleLoadModule(SCE_SYSMODULE_SSL);sceSysmoduleLoadModule(SCE_SYSMODULE_HTTPS);
  int s=sceSslInit(300*1024);int h=sceHttpInit(512*1024);
  uilog("UI_DL http_init ssl=0x%08x http=0x%08x",(unsigned)s,(unsigned)h);
  vb_http_ready=(h>=0||(unsigned)h==0x80431007u/*already*/)?1:-1;
  return vb_http_ready>0;
}
/* Content-Disposition: attachment; filename="a.zip" / filename*=UTF-8''a.zip */
static int vb_dl_disposition_name(int req,char*out,int cap){
  char*hd=NULL;unsigned hl=0;
  if(sceHttpGetAllResponseHeaders(req,&hd,&hl)<0||!hd)return 0;
  const char*v=NULL;unsigned vl=0;
  if(sceHttpParseResponseHeader(hd,hl,"Content-Disposition",&v,&vl)<0||!v)return 0;
  char tmp[300];if(vl>=sizeof tmp)vl=sizeof tmp-1;memcpy(tmp,v,vl);tmp[vl]=0;
  char*p=strstr(tmp,"filename*=");
  if(p){p+=10;char*q=strstr(p,"''");if(q)p=q+2;int n=(int)strcspn(p,";");vb_dl_clean(p,n,out,cap);return 1;}
  p=strstr(tmp,"filename=");
  if(p){p+=9;if(*p=='"'){p++;int n=(int)strcspn(p,"\"");vb_dl_clean(p,n,out,cap);}else{int n=(int)strcspn(p,"; ");vb_dl_clean(p,n,out,cap);}return 1;}
  return 0;
}
static void vb_dl_unique_path(vb_dl_t*d){
  char base[96],ext[24]="";vb_scpy(base,d->name,sizeof base);
  char*dot=strrchr(base,'.');if(dot&&dot!=base&&strlen(dot)<sizeof ext){vb_scpy(ext,dot,sizeof ext);*dot=0;}
  for(int i=1;i<100;i++){
    if(i==1)snprintf(d->path,sizeof d->path,VB_DL_DIR "/%s%s",base,ext);
    else snprintf(d->path,sizeof d->path,VB_DL_DIR "/%s (%d)%s",base,i,ext);
    SceIoStat stt;if(sceIoGetstat(d->path,&stt)<0)break;
  }
  const char*s=strrchr(d->path,'/');vb_scpy(d->name,s?s+1:d->path,sizeof d->name);
}
/* the worker runs on its own copy (the list may be compacted meanwhile) and
   copies the progress into the list entry with the same id */
static void vb_dl_sync(vb_dl_t*w){
  int found=0;
  st_lock();
  for(int i=0;i<vb_dl_n;i++)if(vb_dls[i].id==w->id){vb_dl_t*e=&vb_dls[i];found=1;
    e->st=w->st;e->got=w->got;e->total=w->total;e->code=w->code;e->speed=w->speed;
    vb_scpy(e->name,w->name,sizeof e->name);vb_scpy(e->path,w->path,sizeof e->path);
    if(e->cancel)w->cancel=1;if(e->pause)w->pause=1;break;}
  st_unlock();
  if(!found)w->cancel=1;
  vb_dl_changed=1;
}
static volatile int vb_dl_req=-1; /* 1 while a transfer runs */
static volatile int vb_dl_abort=0;  /* set by pause/cancel: the progress callback stops the transfer at once */
/* Downloads use libcurl + OpenSSL (VitaSDK) over the Vita sockets instead of
   sceHttp: the system HTTPS stack fails the TLS handshake (0x80431075) with
   hosts that only offer modern ciphers/ECDSA certificates (github.com release
   assets, proof.ovh.net). CA store = the Mozilla bundle hashed in app0:content/ssl/certs. */
typedef struct{vb_dl_t*d;void*h;char host[128];int redirect;SceUID f;char part[176];long long from;int opened,status;int64_t synced,s_t;long long s_b;char cd[160];}vb_dlc;
/* The VitaSDK libcurl (8.17, OpenSSL 1.0.2) takes every host name for an IPv4
   address: it sends no SNI and rejects every certificate ("no alternative
   certificate subject name matches target ipv4 address"). So curl's own host
   check is off and OpenSSL does it (X509_VERIFY_PARAM_set1_host, the chain is
   still verified against the CA store), and SNI is set at handshake start.
   Redirects are followed here, so the host of each connection is known. */
static vb_dlc*vb_dl_cur;
static void vb_dl_ssl_info(const SSL*ssl,int where,int ret){
  (void)ret;if(!(where&SSL_CB_HANDSHAKE_START)||!vb_dl_cur)return;
  if(!SSL_get_servername(ssl,TLSEXT_NAMETYPE_host_name))SSL_set_tlsext_host_name((SSL*)ssl,vb_dl_cur->host);
}
/* CA store: OpenSSL's hashed-directory lookup splits its path at ':' (a
   path list), so "app0:content/ssl/certs" can never be opened by it. The
   Mozilla roots in that folder are read here into each new SSL_CTX. */
static int vb_dl_load_cas(X509_STORE*st){
  int n=0;SceUID d=sceIoDopen("app0:content/ssl/certs");if(d<0)return -1;
  SceIoDirent e;memset(&e,0,sizeof e);
  while(sceIoDread(d,&e)>0){
    char p[96];snprintf(p,sizeof p,"app0:content/ssl/certs/%s",e.d_name);
    BIO*b=BIO_new_file(p,"r");if(b){X509*x;while((x=PEM_read_bio_X509(b,NULL,NULL,NULL))){if(X509_STORE_add_cert(st,x))n++;X509_free(x);}BIO_free(b);}
    ERR_clear_error();memset(&e,0,sizeof e);
  }
  sceIoDclose(d);return n;
}
static CURLcode vb_dl_ssl_ctx(CURL*h,void*ctx,void*u){
  (void)h;vb_dlc*c=(vb_dlc*)u;
  {int n=vb_dl_load_cas(SSL_CTX_get_cert_store((SSL_CTX*)ctx));static int logged;if(!logged++)uilog("UI_DL ca_roots=%d",n);if(n<=0)return CURLE_SSL_CACERT_BADFILE;}
  X509_VERIFY_PARAM*p=SSL_CTX_get0_param((SSL_CTX*)ctx);
  X509_VERIFY_PARAM_set_hostflags(p,X509_CHECK_FLAG_NO_PARTIAL_WILDCARDS);
  if(!X509_VERIFY_PARAM_set1_host(p,c->host,0))return CURLE_SSL_CERTPROBLEM;
  SSL_CTX_set_info_callback((SSL_CTX*)ctx,vb_dl_ssl_info);
  return CURLE_OK;
}
static void vb_dl_set_host(vb_dlc*c,const char*url){
  const char*h=strstr(url,"://");h=h?h+3:url;const char*at=strpbrk(h,"@/?#");if(at&&*at=='@')h=at+1;
  int n=(int)strcspn(h,":/?#");if(n>=(int)sizeof c->host)n=sizeof c->host-1;memcpy(c->host,h,(size_t)n);c->host[n]=0;
}
static size_t vb_dl_hdr(char*b,size_t sz,size_t n,void*u){
  vb_dlc*c=(vb_dlc*)u;size_t len=sz*n;
  if(len>9&&!strncasecmp(b,"HTTP/",5)){c->cd[0]=0;} /* a new response (redirects): forget older headers */
  if(len>20&&!strncasecmp(b,"Content-Disposition:",20)){size_t k=len-20;if(k>=sizeof c->cd)k=sizeof c->cd-1;memcpy(c->cd,b+20,k);c->cd[k]=0;
    char*e=strpbrk(c->cd,"\r\n");if(e)*e=0;}
  return len;
}
static int vb_dl_cd_name(const char*v,char*out,int cap){
  const char*p=strstr(v,"filename*=");
  if(p){p+=10;const char*q=strstr(p,"''");if(q)p=q+2;int n=(int)strcspn(p,";");vb_dl_clean(p,n,out,cap);return 1;}
  p=strstr(v,"filename=");
  if(p){p+=9;if(*p=='"'){p++;int n=(int)strcspn(p,"\"");vb_dl_clean(p,n,out,cap);}else{int n=(int)strcspn(p,"; ");vb_dl_clean(p,n,out,cap);}return 1;}
  return 0;
}
static int vb_dl_open_file(vb_dlc*c,CURL*h){
  vb_dl_t*d=c->d;long st=0;curl_easy_getinfo(h,CURLINFO_RESPONSE_CODE,&st);c->status=(int)st;
  if(st<200||st>299){d->code=(int)st;return 0;}
  if(c->from&&st!=206){uilog("UI_DL no_resume status=%ld: from the start",st);c->from=0;d->got=0;}
  curl_off_t len=-1;curl_easy_getinfo(h,CURLINFO_CONTENT_LENGTH_DOWNLOAD_T,&len);
  if(len>=0)d->total=(long long)len+c->from;else if(!c->from)d->total=-1;
  sceIoMkdir("ux0:data/vitabrowser",0777);sceIoMkdir(VB_DL_DIR,0777);
  if(!d->path[0]||!c->from){char nm[96];
    if(c->cd[0]&&vb_dl_cd_name(c->cd,nm,sizeof nm))vb_scpy(d->name,nm,sizeof d->name);
    else{char*eff=NULL;curl_easy_getinfo(h,CURLINFO_EFFECTIVE_URL,&eff);(void)eff;}
    if(!d->path[0])vb_dl_unique_path(d);}
  snprintf(c->part,sizeof c->part,"%s.part",d->path);
  if(!c->from)sceIoRemove(c->part); /* Vita3K ignores O_TRUNC */
  c->f=sceIoOpen(c->part,SCE_O_WRONLY|SCE_O_CREAT|(c->from?SCE_O_APPEND:SCE_O_TRUNC),0666);
  if(c->f<0){d->code=c->f;return 0;}
  if(c->from)sceIoLseek(c->f,0,SCE_SEEK_END);
  uilog("UI_DL receiving status=%d from=%lld total=%lld path=%s",c->status,c->from,d->total,d->path);
  c->opened=1;vb_dl_sync(d);return 1;
}
static size_t vb_dl_body(char*b,size_t sz,size_t n,void*u){
  vb_dlc*c=(vb_dlc*)u;vb_dl_t*d=c->d;size_t len=sz*n;
  if(!c->opened){long st=0;curl_easy_getinfo((CURL*)c->h,CURLINFO_RESPONSE_CODE,&st);
    if(st>=300&&st<400){c->redirect=1;return len;} /* body of a redirect: dropped */
    if(!vb_dl_open_file(c,(CURL*)c->h))return 0;}
  if(sceIoWrite(c->f,b,(SceSize)len)!=(int)len){d->code=-2;return 0;}
  d->got+=(long long)len;
  int64_t now=vb_now();
  if(now-c->s_t>=1000000){long long sp=(d->got-c->s_b)*1000000/(now-c->s_t);d->speed=d->speed?(d->speed*2+sp)/3:sp;c->s_t=now;c->s_b=d->got;}
  if(now-c->synced>250000){c->synced=now;vb_dl_sync(d);}
  return len;
}
static int vb_dl_progress(void*u,curl_off_t dt,curl_off_t dn,curl_off_t ut,curl_off_t un){
  (void)dt;(void)dn;(void)ut;(void)un;vb_dlc*c=(vb_dlc*)u;vb_dl_t*d=c->d;
  if(__atomic_load_n(&vb_dl_abort,__ATOMIC_ACQUIRE)){vb_dl_sync(d);return 1;}
  int64_t now=vb_now();if(now-c->synced>500000){c->synced=now;vb_dl_sync(d);} /* also pulls pause/cancel */
  return d->pause||d->cancel;
}
static void vb_dl_run(vb_dl_t*d){
  static int curl_ok=0;
  static vb_dlc c;memset(&c,0,sizeof c);c.d=d;c.f=-1;
  /* resume: a .part from a pause or a failure */
  if(d->got>0&&d->path[0]){char part[176];snprintf(part,sizeof part,"%s.part",d->path);SceIoStat ps;
    if(sceIoGetstat(part,&ps)>=0&&ps.st_size>0)c.from=(long long)ps.st_size;}
  d->st=DL_RUN;d->got=c.from;if(!c.from)d->total=-1;d->code=0;d->speed=0;d->pause=0;vb_dl_sync(d);
  __atomic_store_n(&vb_dl_abort,0,__ATOMIC_RELEASE);__atomic_store_n(&vb_dl_req,1,__ATOMIC_RELEASE);
  uilog("UI_DL start from=%lld url=%.200s",c.from,d->url);
  if(!curl_ok){CURLcode g=curl_global_init(CURL_GLOBAL_ALL);curl_ok=g==CURLE_OK?1:-1;
    uilog("UI_DL curl_init rc=%d %s",(int)g,curl_version());}
  CURL*h=curl_ok>0?curl_easy_init():NULL;c.h=h;
  if(!h){d->code=-1;goto fail;}
  static char err[CURL_ERROR_SIZE];err[0]=0;
  curl_easy_setopt(h,CURLOPT_URL,d->url);
  curl_easy_setopt(h,CURLOPT_FOLLOWLOCATION,0L); /* followed below */
  curl_easy_setopt(h,CURLOPT_USERAGENT,"Mozilla/5.0 (PlayStation Vita 3.74) AppleWebKit/537.73 (KHTML, like Gecko) VitaBrowser/35");
  curl_easy_setopt(h,CURLOPT_CAPATH,NULL);curl_easy_setopt(h,CURLOPT_CAINFO,NULL); /* roots: vb_dl_ssl_ctx */
  curl_easy_setopt(h,CURLOPT_SSL_VERIFYPEER,1L);curl_easy_setopt(h,CURLOPT_SSL_VERIFYHOST,0L); /* host: vb_dl_ssl_ctx */
  curl_easy_setopt(h,CURLOPT_SSL_CTX_FUNCTION,vb_dl_ssl_ctx);curl_easy_setopt(h,CURLOPT_SSL_CTX_DATA,&c);
  curl_easy_setopt(h,CURLOPT_FORBID_REUSE,1L); /* one TLS context per connection, for the right host */
  curl_easy_setopt(h,CURLOPT_CONNECTTIMEOUT,20L);
  curl_easy_setopt(h,CURLOPT_LOW_SPEED_LIMIT,1L);curl_easy_setopt(h,CURLOPT_LOW_SPEED_TIME,60L); /* 60 s with no data = failure */
  curl_easy_setopt(h,CURLOPT_BUFFERSIZE,64L*1024);
  curl_easy_setopt(h,CURLOPT_ERRORBUFFER,err);
  curl_easy_setopt(h,CURLOPT_HEADERFUNCTION,vb_dl_hdr);curl_easy_setopt(h,CURLOPT_HEADERDATA,&c);
  curl_easy_setopt(h,CURLOPT_WRITEFUNCTION,vb_dl_body);curl_easy_setopt(h,CURLOPT_WRITEDATA,&c);
  curl_easy_setopt(h,CURLOPT_NOPROGRESS,0L);curl_easy_setopt(h,CURLOPT_XFERINFOFUNCTION,vb_dl_progress);curl_easy_setopt(h,CURLOPT_XFERINFODATA,&c);
  curl_easy_setopt(h,CURLOPT_ACCEPT_ENCODING,""); /* gzip/deflate if the server wants (file bytes are decoded) */
  /* resume with a plain Range header: CURLOPT_RESUME_FROM makes curl fail the
     redirect hop (a 302 has no Content-Range, rc=33); a server that answers
     200 instead of 206 restarts the file in vb_dl_open_file */
  if(c.from){char rg[32];snprintf(rg,sizeof rg,"%lld-",c.from);curl_easy_setopt(h,CURLOPT_RANGE,rg);curl_easy_setopt(h,CURLOPT_ACCEPT_ENCODING,NULL);}
  c.s_t=vb_now();c.s_b=d->got;
  static char url[1024];vb_scpy(url,d->url,sizeof url);
  CURLcode rc=CURLE_OK;vb_dl_cur=&c;
  for(int hop=0;;hop++){
    vb_dl_set_host(&c,url);c.redirect=0;c.cd[0]=0;
    curl_easy_setopt(h,CURLOPT_URL,url);
    rc=curl_easy_perform(h);
    {long st=0;curl_easy_getinfo(h,CURLINFO_RESPONSE_CODE,&st);if(rc!=CURLE_OK||st<300||st>=400||c.opened)break;}
    char*loc=NULL;curl_easy_getinfo(h,CURLINFO_REDIRECT_URL,&loc);
    if(!loc||hop>=10){if(!d->code)d->code=310;break;}
    vb_scpy(url,loc,sizeof url);uilog("UI_DL redirect %d -> %.160s",hop+1,url);
  }
  vb_dl_cur=NULL;
  if(rc==CURLE_OK&&!c.opened&&!vb_dl_open_file(&c,h))goto fail; /* empty body */
  if(rc!=CURLE_OK){if(!d->code)d->code=(int)rc;uilog("UI_DL curl rc=%d status=%d err=%s",(int)rc,c.status,err[0]?err:curl_easy_strerror(rc));goto fail;}
  sceIoClose(c.f);c.f=-1;
  if(d->total>=0&&d->got!=d->total){d->code=-3;goto fail;}
  sceIoRemove(d->path);
  if(sceIoRename(c.part,d->path)<0){d->code=-4;goto fail;}
  d->st=DL_DONE;if(d->total<0)d->total=d->got;
  uilog("UI_DL done bytes=%lld path=%s",d->got,d->path);
  {char t[96];snprintf(t,sizeof t,L_("Download concluído: %s","Download complete: %s"),d->name);vb_toast(t);}
  goto out;
fail:
  vb_dl_sync(d); /* a pause or cancel that stopped the transfer is not a failure */
  if(d->cancel){d->st=DL_CANCEL;goto out;}
  if(d->pause){d->st=DL_PAUSE;d->speed=0;uilog("UI_DL paused got=%lld path=%s",d->got,d->path);goto out;}
  d->st=DL_FAIL;
  uilog("UI_DL fail code=0x%08x got=%lld url=%.160s",(unsigned)d->code,d->got,d->url);
  {char t[96];snprintf(t,sizeof t,L_("Falha no download: %s","Download failed: %s"),d->name);vb_toast(t);}
out:
  __atomic_store_n(&vb_dl_req,-1,__ATOMIC_RELEASE);
  if(c.f>=0)sceIoClose(c.f);
  if(h)curl_easy_cleanup(h);c.h=NULL;
  /* a pause, or a failure with bytes already on the card, keeps the .part to resume */
  if(c.part[0]&&d->st!=DL_DONE&&d->st!=DL_PAUSE&&!(d->st==DL_FAIL&&d->got>0))sceIoRemove(c.part);
  if(d->st==DL_FAIL&&d->got<=0)d->path[0]=0;
  vb_dl_sync(d);
  if(d->st==DL_CANCEL){st_lock();for(int i=0;i<vb_dl_n;i++)if(vb_dls[i].id==d->id){memmove(&vb_dls[i],&vb_dls[i+1],sizeof(vb_dl_t)*(vb_dl_n-i-1));vb_dl_n--;break;}st_unlock();
    uilog("UI_DL canceled name=%s",d->name);}
  vb_dl_dirty=1;vb_dl_changed=1;
}
static int vb_dl_thread(SceSize a,void*p){
  (void)a;(void)p;static vb_dl_t w;
  for(;;){
    int got=0;
    st_lock();
    for(int i=0;i<vb_dl_n;i++){
      if(vb_dls[i].st==DL_WAIT&&vb_dls[i].cancel){memmove(&vb_dls[i],&vb_dls[i+1],sizeof(vb_dl_t)*(vb_dl_n-i-1));vb_dl_n--;i--;vb_dl_changed=1;continue;}
      if(vb_dls[i].st==DL_WAIT){vb_dls[i].st=DL_RUN;w=vb_dls[i];got=1;break;}
    }
    st_unlock();
    if(!got){sceKernelDelayThread(200000);continue;}
    vb_dl_run(&w);
  }
  return 0;
}
static void*vb_dl_pthread(void*p){sceKernelChangeThreadPriority(0,0x10000100+20);vb_dl_thread(0,p);return NULL;}
/* Cross on a download: pause a running one, resume a paused or failed one */
static void vb_dl_toggle(int i){
  st_lock();
  if(i>=0&&i<vb_dl_n){vb_dl_t*d=&vb_dls[i];
    if(d->st==DL_RUN||d->st==DL_WAIT){if(d->st==DL_WAIT)d->st=DL_PAUSE;else{d->pause=1;__atomic_store_n(&vb_dl_abort,1,__ATOMIC_RELEASE);}uilog("UI_DL pause id=%d",d->id);}
    else if(d->st==DL_PAUSE||d->st==DL_FAIL){d->st=DL_WAIT;d->pause=0;d->cancel=0;d->code=0;uilog("UI_DL resume id=%d got=%lld",d->id,d->got);}}
  st_unlock();vb_dl_changed=1;vb_dl_dirty=1;
}
static void vb_dl_kick(void);
static void vb_dl_add(const char*url){
  static int started=0;
  if(strncmp(url,"http://",7)&&strncmp(url,"https://",8))return;
  st_lock();
  if(vb_dl_n==VB_DL_MAX){ /* drop the oldest finished entry */
    for(int i=0;i<vb_dl_n;i++)if(vb_dls[i].st==DL_DONE||vb_dls[i].st==DL_FAIL){memmove(&vb_dls[i],&vb_dls[i+1],sizeof(vb_dl_t)*(vb_dl_n-i-1));vb_dl_n--;break;}
  }
  if(vb_dl_n==VB_DL_MAX){st_unlock();vb_toast(L_("Lista de downloads cheia","Download list is full"));return;}
  vb_dl_t*d=&vb_dls[vb_dl_n];memset(d,0,sizeof *d);
  vb_scpy(d->url,url,sizeof d->url);vb_dl_name_from_url(url,d->name,sizeof d->name);vb_when_now(d->when);
  static int next_id=1;
  d->st=DL_WAIT;d->total=-1;d->id=next_id++;vb_dl_n++;
  char nm[96];vb_scpy(nm,d->name,sizeof nm);
  st_unlock();
  vb_dl_changed=1;
  {char t[120];snprintf(t,sizeof t,L_("Baixando: %s","Downloading: %s"),nm);vb_toast(t);}
  uilog("UI_DL queued name=%s url=%.200s",nm,url);
  (void)started;vb_dl_kick();
}
static void vb_dl_kick(void){
  static int started=0;
  if(!started){started=1;
    /* a newlib pthread: OpenSSL/libcurl take pthread locks, which are only safe on pthread-created threads */
    pthread_t th;pthread_attr_t at;pthread_attr_init(&at);pthread_attr_setstacksize(&at,256*1024);
    int r=pthread_create(&th,&at,vb_dl_pthread,NULL);pthread_attr_destroy(&at);
    if(r)uilog("UI_DL thread rc=%d",r);else pthread_detach(th);}
}
/* injected after each page load: links to files are downloaded instead of opened */
static const char VB_JS_DLHOOK[]=
  "if(window.__vbdl)return;window.__vbdl=1;"
  "var R=/\\.(vpk|zip|7z|rar|pdf|mp3|mp4|m4a|ogg|wav|flac|apk|exe|msi|dmg|deb|bin|iso|cso|tar|gz|tgz|xz|bz2|epub|cbz|cbr|mkv|avi|webm|psv|suprx|skprx)$/i;"
  "document.addEventListener('click',function(e){var a=e.target;while(a&&a.tagName!='A')a=a.parentElement;"
  "if(!a||!a.href||a.href.indexOf('http')!=0)return;"
  "if(!a.hasAttribute('download')&&!R.test(a.pathname||''))return;"
  "e.preventDefault();e.stopPropagation();var t=document.title;"
  "document.title=String.fromCharCode(57344)+'VBD'+a.href;document.title=t;},true);";
