/* Stage 34 copy of the stage 32 filesystem layer, plus /dev/shm.
 * /dev/shm is a real writable directory backed by
 * ux0:data/vitabrowser/cobalt27/shm (Chromium's POSIX shared memory creates
 * unlinked temporary files there and maps them MAP_SHARED; the mapping side
 * lives in musl_vm33.c). The directory is emptied at start-up because only
 * this layer ever creates files in it.
 *
 * Stage 32: POSIX filesystem layer for Cobalt 27 over SceIo.
 * See musl_fs_abi.h for the ABI evidence, the namespace and the explicit
 * FAT semantics. Every function either performs the real operation or
 * fails with the errno Linux would give for that situation. */
#include "../compat/posix_fs_stage32/musl_fs_abi.h"
#include "../compat/errno_dns_stage26/musl_errno_abi.h"
#include "../compat/errno_dns_stage26/musl_net26.h"
#include "../compat/socketopts_stage24/musl_net_opts.h"
#include "../compat/fd_stage12/fd_dispatch.h"
#include "../compat/fcntl_stage22/fcntl_abi.h"
#include "../compat/errno_dns_stage26/abi_thunks26.h"
#include "../compat/posix_threads_stage27/musl_alloc_abi.h"
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/io/dirent.h>
#include <psp2/io/devctl.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/kernel/rng.h>
#include <psp2/rtc.h>
#include <pthread.h>
#include <errno.h>
#include <string.h>
#include <stdarg.h>
#include <stdlib.h>
#include <stdbool.h>
#include <stdio.h>

#define PATH_CAP 1024
#define VB_SHM_DEV "ux0:data/vitabrowser/cobalt27/shm"
#define NAME_CAP 255

enum{K_FREE=0,K_FILE,K_DIR,K_URANDOM,K_NULL,K_ZERO,K_SHM};
/* 20/12: /dev/shm files live in RAM. Chromium makes one file per shared-memory
 * region (mkstemp, open again, unlink, ftruncate, fstat twice, dup, close) and
 * on a real Vita each of those steps cost 50-300 ms on the memory card. The
 * mappings already were arena pages (musl_vm33.c); only size and, if someone
 * writes through the descriptor, the bytes are kept here. */
typedef struct ShmFile{struct ShmFile*next;int opens,linked;int64_t size;uint8_t*data;int64_t cap;uint64_t ino;char dev[160];}ShmFile;
static ShmFile*shm_files=NULL; /* fs_lock */
volatile unsigned vb_fs_shm_created=0,vb_fs_shm_live=0;
typedef struct{
  int refs,kind,acc,append,nonblock;
  SceUID uid;          /* SceIo file (K_FILE) */
  int sflags;          /* SceIo open mode without CREAT/TRUNC/EXCL, for reopening */
  int ro;              /* on a read-only device */
  char posix[PATH_CAP];/* normalized Linux-style path */
  char dev[PATH_CAP];  /* SceIo path ("" for virtual objects) */
  int64_t zsize;       /* stage 35: /dev/shm file grown from empty by ftruncate and never
                          written with data: [0,zsize) reads as zeros without SceIo */
  ShmFile*shm;int64_t pos; /* K_SHM */
}Desc;
typedef struct{Desc*d;int cloexec;}Slot;
static Desc descs[VB_FS_FD_MAX];
static Slot slots[VB_FS_FD_MAX];
static pthread_mutex_t fs_lock=PTHREAD_MUTEX_INITIALIZER;
/* Card I/O on descriptors takes io_mu, not fs_lock: a slow card no longer
 * stops urandom reads, dup, fcntl and shared memory. One lock for all files on
 * purpose: Vita3K's SceIo dies (host 0xC0000409) when opens, closes and
 * positional I/O run in parallel. Order: io_mu, then fs_lock. */
static pthread_mutex_t io_mu=PTHREAD_MUTEX_INITIALIZER;
static void io_close(SceUID u){if(u<0)return;pthread_mutex_lock(&io_mu);sceIoClose(u);pthread_mutex_unlock(&io_mu);}
static char cwd[PATH_CAP]="/app0";

struct vb_musl_DIR{
  int fd;SceUID duid;int pos;int eof;
  int virt_n;const char*const*virt; /* virtual directory listing */
  vb_musl_dirent ent;
};

#define FAIL_INT(expr) do{int r_=(expr);if(r_<0)vb_musl_errno_publish();return r_;}while(0)
#define FAIL_SSZ(expr) do{ssize_t r_=(expr);if(r_<0)vb_musl_errno_publish();return r_;}while(0)
#define FAIL_PTR(expr) do{void*p_=(void*)(expr);if(!p_)vb_musl_errno_publish();return p_;}while(0)

/* SceIo error code -> newlib errno (SCE uses newlib numbering in 0x800100xx) */
static int sce_errno(int rc){
  if(((unsigned)rc&0xFFFFFF00u)==0x80010000u)return rc&0xFF;
  return EIO;
}
static int fail(int e){errno=e;return -1;}

static int shm_prepare(void){
  sceIoMkdir("ux0:data/vitabrowser",0777);
  sceIoMkdir("ux0:data/vitabrowser/cobalt27",0777);
  sceIoMkdir(VB_SHM_DEV,0777);
  SceUID d=sceIoDopen(VB_SHM_DEV);
  if(d<0)return d;
  int removed=0;SceIoDirent e;
  char path[PATH_CAP];
  for(;;){
    memset(&e,0,sizeof(e));
    if(sceIoDread(d,&e)<=0)break;
    if(!SCE_S_ISREG(e.d_stat.st_mode))continue; /* never recurse */
    if(snprintf(path,sizeof(path),"%s/%s",VB_SHM_DEV,e.d_name)>=(int)sizeof(path))continue;
    if(sceIoRemove(path)>=0)removed++;
  }
  sceIoDclose(d);
  return removed;
}
int vb_fs_shm_removed_at_init=-1;
int vb_fs_init(void){
  vb_fs_shm_removed_at_init=shm_prepare();
  pthread_mutex_lock(&fs_lock);
  memset(descs,0,sizeof(descs));memset(slots,0,sizeof(slots));
  strcpy(cwd,"/app0");
  pthread_mutex_unlock(&fs_lock);
  return 0;
}
int vb_fs_is_fd(int fd){return fd>=VB_FS_FD_BASE&&fd<VB_FS_FD_BASE+VB_FS_FD_MAX;}
int vb_fs_open_count(void){
  int n=0;pthread_mutex_lock(&fs_lock);
  for(int i=0;i<VB_FS_FD_MAX;i++)if(slots[i].d)n++;
  pthread_mutex_unlock(&fs_lock);return n;
}
/* caller holds fs_lock */
static Desc*get(int fd){
  if(!vb_fs_is_fd(fd))return NULL;
  return slots[fd-VB_FS_FD_BASE].d;
}

/* ---------------- namespace ---------------- */
typedef enum{N_NONE=0,N_DEV,N_ROOT,N_DEVDIR,N_URANDOM,N_NULL,N_ZERO}NodeKind;
static const char*const root_list[]={"app0","dev","ux0"};
static const char*const dev_list[]={"null","random","urandom","zero"};
static const char*const devices[]={"app0","ux0"};

/* Normalizes an absolute Linux path in place (".", "..", "//"). */
static int normalize(const char*in,char*out){
  char tmp[PATH_CAP];size_t o=0;
  const char*p=in;
  tmp[0]=0;
  while(*p){
    while(*p=='/')p++;
    if(!*p)break;
    const char*e=p;while(*e&&*e!='/')e++;
    size_t n=(size_t)(e-p);
    if(n>NAME_CAP){errno=ENAMETOOLONG;return -1;}
    if(n==1&&p[0]=='.'){}
    else if(n==2&&p[0]=='.'&&p[1]=='.'){
      while(o>0&&tmp[o-1]!='/')o--;
      if(o>0)o--;
    }else{
      if(o+1+n>=PATH_CAP){errno=ENAMETOOLONG;return -1;}
      tmp[o++]='/';memcpy(tmp+o,p,n);o+=n;
    }
    p=e;
  }
  if(o==0){out[0]='/';out[1]=0;return 0;}
  tmp[o]=0;memcpy(out,tmp,o+1);return 0;
}
/* Builds the absolute Linux path for (dirfd,path). */
static int absolute(int dirfd,const char*path,char*out){
  if(!path){errno=EFAULT;return -1;}
  if(!path[0]){errno=ENOENT;return -1;}
  size_t n=strlen(path);
  if(n>=PATH_CAP){errno=ENAMETOOLONG;return -1;}
  char tmp[2*PATH_CAP];
  const char*colon=strchr(path,':');
  const char*slash=strchr(path,'/');
  if(path[0]=='/')memcpy(tmp,path,n+1);
  else if(colon&&(!slash||colon<slash)){ /* device form "ux0:x" */
    size_t dn=(size_t)(colon-path);
    tmp[0]='/';memcpy(tmp+1,path,dn);tmp[1+dn]='/';
    memcpy(tmp+2+dn,colon+1,n-dn);
  }else{
    const char*base=cwd;
    if(dirfd!=VB_AT_FDCWD){
      Desc*d=get(dirfd);
      if(!d){errno=EBADF;return -1;}
      if(d->kind!=K_DIR){errno=ENOTDIR;return -1;}
      base=d->posix;
    }
    size_t bn=strlen(base);
    memcpy(tmp,base,bn);tmp[bn]='/';memcpy(tmp+bn+1,path,n+1);
  }
  return normalize(tmp,out);
}
/* Classifies a normalized path and fills the SceIo path for device nodes. */
static NodeKind classify(const char*posix,char*dev,int*ro){
  if(ro)*ro=0;
  if(strcmp(posix,"/")==0)return N_ROOT;
  if(strcmp(posix,"/dev")==0)return N_DEVDIR;
  if(strcmp(posix,"/dev/urandom")==0||strcmp(posix,"/dev/random")==0)return N_URANDOM;
  if(strcmp(posix,"/dev/null")==0)return N_NULL;
  if(strcmp(posix,"/dev/zero")==0)return N_ZERO;
  if(strncmp(posix,"/dev/shm",8)==0&&(posix[8]=='/'||posix[8]==0)){
    if(dev){
      if(strlen(VB_SHM_DEV)+strlen(posix+8)>=PATH_CAP)return N_NONE;
      strcpy(dev,VB_SHM_DEV);strcat(dev,posix+8);
    }
    return N_DEV;
  }
  for(unsigned i=0;i<sizeof(devices)/sizeof(devices[0]);i++){
    size_t dn=strlen(devices[i]);
    if(strncmp(posix+1,devices[i],dn)==0&&(posix[1+dn]=='/'||posix[1+dn]==0)){
      const char*rest=posix+1+dn;if(*rest=='/')rest++;
      if(dev){
        if(dn+1+strlen(rest)>=PATH_CAP)return N_NONE;
        memcpy(dev,devices[i],dn);dev[dn]=':';strcpy(dev+dn+1,rest);
      }
      if(ro)*ro=strcmp(devices[i],"app0")==0;
      return N_DEV;
    }
  }
  return N_NONE;
}
int vb_fs_to_device(const char*posix,char*out,size_t cap){
  char n[PATH_CAP],dev[PATH_CAP];
  if(normalize(posix,n)<0)return -1;
  if(classify(n,dev,NULL)!=N_DEV||strlen(dev)>=cap){errno=ENOENT;return -1;}
  strcpy(out,dev);return 0;
}

/* ---------------- stat helpers ---------------- */
static int64_t days_from_civil(int y,unsigned m,unsigned d){
  y-=m<=2;
  const int era=(y>=0?y:y-399)/400;
  const unsigned yoe=(unsigned)(y-era*400);
  const unsigned doy=(153*(m+(m>2?-3:9))+2)/5+d-1;
  const unsigned doe=yoe*365+yoe/4-yoe/100+doy;
  return (int64_t)era*146097+(int64_t)doe-719468;
}
static void dt_to_ts(const SceDateTime*t,vb_musl_ts64*ts,int32_t*t32){
  int64_t s=0;
  if(t->year>=1970&&t->month>=1&&t->month<=12&&t->day>=1)
    s=days_from_civil(t->year,t->month,t->day)*86400+t->hour*3600+t->minute*60+t->second;
  ts->tv_sec=s;ts->tv_nsec=(int32_t)(t->microsecond%1000000u)*1000;ts->pad=0;
  t32[0]=(int32_t)s;t32[1]=ts->tv_nsec;
}
static void ts_to_dt(int64_t s,int32_t ns,SceDateTime*t){
  int64_t z=s/86400,r=s%86400;if(r<0){r+=86400;z--;}
  z+=719468;
  const int64_t era=(z>=0?z:z-146096)/146097;
  const unsigned doe=(unsigned)(z-era*146097);
  const unsigned yoe=(doe-doe/1460+doe/36524-doe/146096)/365;
  const unsigned doy=doe-(365*yoe+yoe/4-yoe/100);
  const unsigned mp=(5*doy+2)/153;
  const unsigned d=doy-(153*mp+2)/5+1;
  const unsigned m=mp<10?mp+3:mp-9;
  t->year=(unsigned short)(yoe+era*400+(m<=2));t->month=(unsigned short)m;t->day=(unsigned short)d;
  t->hour=(unsigned short)(r/3600);t->minute=(unsigned short)(r%3600/60);t->second=(unsigned short)(r%60);
  t->microsecond=(unsigned)(ns/1000);
}
static uint64_t fnv64(const char*s){
  uint64_t h=1469598103934665603ull;
  while(*s){h^=(unsigned char)*s++;h*=1099511628211ull;}
  return h?h:1;
}
static void fill_common(vb_musl_stat*st,const char*posix){
  memset(st,0,sizeof(*st));
  st->st_ino=fnv64(posix);st->st_ino_trunc=(int32_t)st->st_ino;
  st->st_nlink=1;st->st_blksize=4096;
}
static void fill_from_sce(vb_musl_stat*st,const char*posix,const SceIoStat*s,int ro){
  fill_common(st,posix);
  st->st_dev=strncmp(posix,"/app0",5)==0?0x101:0x102;
  int dir=SCE_S_ISDIR(s->st_mode);
  st->st_mode=(dir?VB_S_IFDIR|0755:VB_S_IFREG|0644)&(ro?~0222u:~0u);
  st->st_nlink=dir?2:1;
  st->st_size=dir?4096:s->st_size;
  st->st_blocks=(st->st_size+511)/512;
  dt_to_ts(&s->st_atime,&st->st_atim,st->atim32);
  dt_to_ts(&s->st_mtime,&st->st_mtim,st->mtim32);
  dt_to_ts(&s->st_ctime,&st->st_ctim,st->ctim32);
}
static void fill_virtual(vb_musl_stat*st,const char*posix,NodeKind k){
  fill_common(st,posix);
  st->st_dev=0x100;
  if(k==N_ROOT||k==N_DEVDIR){st->st_mode=VB_S_IFDIR|0555;st->st_nlink=2;st->st_size=4096;return;}
  st->st_mode=VB_S_IFCHR|0666;
  /* Linux mem device numbers: null 1:3, zero 1:5, random 1:8, urandom 1:9 */
  unsigned minor=k==N_NULL?3:k==N_ZERO?5:strstr(posix,"urandom")?9:8;
  st->st_rdev=(1u<<8)|minor;
}
/* stat by path (no symlinks exist, so lstat == stat) */
static int is_shm_dev(const char*dev);static ShmFile*shm_lookup(const char*dev);static void fill_shm(vb_musl_stat*st,const char*posix,const ShmFile*f);
static int stat_path(const char*posix,vb_musl_stat*st){
  char dev[PATH_CAP];int ro;
  NodeKind k=classify(posix,dev,&ro);
  if(k==N_NONE)return fail(ENOENT);
  if(k!=N_DEV){fill_virtual(st,posix,k);return 0;}
  if(is_shm_dev(dev)){
    pthread_mutex_lock(&fs_lock);
    ShmFile*f=shm_lookup(dev);if(f)fill_shm(st,posix,f);
    pthread_mutex_unlock(&fs_lock);
    return f?0:fail(ENOENT);
  }
  SceIoStat s;memset(&s,0,sizeof(s));
  size_t dl=strlen(dev);
  if(dev[dl-1]==':'){ /* device root, e.g. "ux0:" */
    memset(st,0,sizeof(*st));fill_common(st,posix);
    st->st_dev=ro?0x101:0x102;st->st_mode=VB_S_IFDIR|(ro?0555:0755);st->st_nlink=2;st->st_size=4096;
    return 0;
  }
  int rc=sceIoGetstat(dev,&s);
  if(rc<0)return fail(sce_errno(rc));
  fill_from_sce(st,posix,&s,ro);
  return 0;
}
/* 1 empty, 0 not empty, <0 SceIo error. Checked before every rmdir:
 * Vita3K's sceIoRmdir deletes non-empty directories recursively. */
static int dir_empty(const char*dev){
  SceUID u=sceIoDopen(dev);
  if(u<0)return u;
  SceIoDirent e;int empty=1,rc;
  while(memset(&e,0,sizeof(e)),(rc=sceIoDread(u,&e))>0){
    if(strcmp(e.d_name,".")&&strcmp(e.d_name,"..")){empty=0;break;}
  }
  sceIoDclose(u);
  return rc<0?rc:empty;
}
static int safe_rmdir(const char*dev){
  int e=dir_empty(dev);
  if(e<0)return e;
  if(!e)return (int)0x8001005A; /* ENOTEMPTY (newlib/SCE 90) */
  return sceIoRmdir(dev);
}
static int is_dir_dev(const char*dev){
  size_t dl=strlen(dev);
  if(dl&&dev[dl-1]==':')return 1;
  SceIoStat s;memset(&s,0,sizeof(s));
  if(sceIoGetstat(dev,&s)<0)return -1;
  return SCE_S_ISDIR(s.st_mode)?1:0;
}

/* ---------------- descriptors ---------------- */
/* caller holds fs_lock */
static int alloc_fd(Desc*d,int cloexec){
  for(int i=0;i<VB_FS_FD_MAX;i++)if(!slots[i].d){
    slots[i].d=d;slots[i].cloexec=cloexec;d->refs++;return VB_FS_FD_BASE+i;
  }
  return fail(EMFILE);
}
static Desc*alloc_desc(void){
  for(int i=0;i<VB_FS_FD_MAX;i++)if(descs[i].kind==K_FREE&&descs[i].refs==0){
    memset(&descs[i],0,sizeof(Desc));descs[i].uid=-1;return &descs[i];
  }
  errno=ENFILE;return NULL;
}
static void shm_drop(ShmFile*f){
  if(f->opens>0||f->linked)return;
  for(ShmFile**pp=&shm_files;*pp;pp=&(*pp)->next)if(*pp==f){*pp=f->next;break;}
  free(f->data);free(f);vb_fs_shm_live--;
}
/* caller holds fs_lock. Returns a SceIo handle the caller closes after
   releasing the lock (closing a written file waits for the card), or -1. */
static SceUID release_desc(Desc*d){
  if(--d->refs>0)return -1;
  SceUID u=d->kind==K_FILE?d->uid:-1;
  if(d->kind==K_SHM){d->shm->opens--;shm_drop(d->shm);d->shm=NULL;}
  d->kind=K_FREE;d->uid=-1;
  return u;
}
/* Pins a description for an operation without fs_lock. */
static Desc*pin(int fd){
  pthread_mutex_lock(&fs_lock);
  Desc*d=get(fd);if(d)d->refs++;
  pthread_mutex_unlock(&fs_lock);
  return d;
}
static void unpin(Desc*d){
  int e=errno;
  pthread_mutex_lock(&fs_lock);SceUID u=release_desc(d);pthread_mutex_unlock(&fs_lock);
  io_close(u);
  errno=e;
}
static int is_shm_dev(const char*dev){return strncmp(dev,VB_SHM_DEV "/",sizeof(VB_SHM_DEV))==0;}
/* fs_lock held */
static ShmFile*shm_lookup(const char*dev){
  for(ShmFile*f=shm_files;f;f=f->next)if(f->linked&&strcmp(f->dev,dev)==0)return f;
  return NULL;
}
static int shm_resize(ShmFile*f,int64_t len){
  if(f->data&&len>f->cap){
    uint8_t*n=(uint8_t*)realloc(f->data,(size_t)len);if(!n)return fail(ENOSPC);
    memset(n+f->cap,0,(size_t)(len-f->cap));f->data=n;f->cap=len;
  }
  if(f->data&&len<f->size)memset(f->data+len,0,(size_t)(f->size-len));
  if(!len){free(f->data);f->data=NULL;f->cap=0;}
  f->size=len;return 0;
}
static ssize_t shm_io(ShmFile*f,void*buf,size_t n,int64_t off,int wr){
  if(!wr){
    if(off>=f->size)return 0;
    if((int64_t)n>f->size-off)n=(size_t)(f->size-off);
    if(f->data)memcpy(buf,f->data+off,n);else memset(buf,0,n);
    return (ssize_t)n;
  }
  if(off+(int64_t)n>0x10000000)return fail(ENOSPC);
  if(!f->data){
    const uint8_t*p=(const uint8_t*)buf;size_t k=0;while(k<n&&!p[k])k++;
    if(k==n){if(off+(int64_t)n>f->size)f->size=off+(int64_t)n;return (ssize_t)n;} /* still all zeros */
    int64_t c=off+(int64_t)n>f->size?off+(int64_t)n:f->size;
    if(!(f->data=(uint8_t*)calloc(1,(size_t)c)))return fail(ENOSPC);
    f->cap=c;
  }
  if(off+(int64_t)n>f->size&&shm_resize(f,off+(int64_t)n)<0)return -1;
  memcpy(f->data+off,buf,n);return (ssize_t)n;
}
static void fill_shm(vb_musl_stat*st,const char*posix,const ShmFile*f){
  fill_common(st,posix);
  st->st_ino=f->ino;st->st_ino_trunc=(int32_t)st->st_ino;
  st->st_dev=0x103;st->st_mode=VB_S_IFREG|0600;st->st_nlink=f->linked?1:0;
  st->st_size=f->size;st->st_blocks=(f->size+511)/512;
}
/* fs_lock held; returns a fd */
static int shm_open_locked(const char*posix,const char*dev,int flags){
  int acc=flags&VB_O_ACCMODE;
  ShmFile*f=shm_lookup(dev);
  if(flags&VB_O_DIRECTORY)return fail(f?ENOTDIR:ENOENT);
  if(f&&(flags&(VB_O_CREAT|VB_O_EXCL))==(VB_O_CREAT|VB_O_EXCL))return fail(EEXIST);
  if(!f){
    if(!(flags&VB_O_CREAT))return fail(ENOENT);
    if(strlen(dev)>=sizeof(f->dev))return fail(ENAMETOOLONG);
    if(!(f=(ShmFile*)calloc(1,sizeof(*f))))return fail(ENOMEM);
    static uint64_t serial=0;
    strcpy(f->dev,dev);f->linked=1;f->ino=0x5348000000000000ull+(++serial);f->next=shm_files;shm_files=f;
    vb_fs_shm_created++;vb_fs_shm_live++;
  }
  Desc*d=alloc_desc();
  if(!d)return -1;
  d->kind=K_SHM;d->shm=f;f->opens++;
  if((flags&VB_O_TRUNC)&&acc!=VB_O_RDONLY)shm_resize(f,0);
  d->acc=acc;d->append=(flags&VB_O_APPEND)!=0;d->nonblock=(flags&VB_O_NONBLOCK)!=0;
  strcpy(d->posix,posix);strcpy(d->dev,dev);
  int r=alloc_fd(d,(flags&VB_O_CLOEXEC)!=0);
  if(r<0){d->refs=1;release_desc(d);errno=EMFILE;}
  return r;
}

static int64_t file_size(SceUID u);
volatile unsigned vb_fs_shm_zero_io=0;
volatile unsigned vb_fs_lock_calls=0,vb_fs_lock_refused=0;
#ifndef VB_LOCK_ONLY_LEVELDB
#define VB_LOCK_ONLY_LEVELDB 0 /* diagnostic switch: 2 = refuse every lock (old behaviour), 1 = only LevelDB LOCK, 0 = all (correct for one process) */
#endif
static int truncate_locked(Desc*d,int64_t len);
int vb_fs_open_diag[4];volatile unsigned vb_fs_open_retries;
static int do_openat(int dirfd,const char*path,int flags,unsigned mode){
  if(flags&VB_O_PATH)return fail(EINVAL); /* O_PATH descriptors are not provided */
  if((flags&VB_O_TMPFILE)==VB_O_TMPFILE)return fail(EOPNOTSUPP);
  int acc=flags&VB_O_ACCMODE;
  if(acc==3)return fail(EINVAL);
  char posix[PATH_CAP],dev[PATH_CAP];int ro;
  pthread_mutex_lock(&fs_lock);
  int r=-1;
  if(absolute(dirfd,path,posix)<0)goto out;
  NodeKind k=classify(posix,dev,&ro);
  if(k==N_DEV&&is_shm_dev(dev)){r=shm_open_locked(posix,dev,flags);goto out;}
  if(k==N_NONE){
    /* creating inside "/" or "/dev" is not possible either */
    errno=(flags&VB_O_CREAT)?EACCES:ENOENT;goto out;
  }
  Desc*d=NULL;
  if(k==N_URANDOM||k==N_NULL||k==N_ZERO){
    if(flags&VB_O_DIRECTORY){errno=ENOTDIR;goto out;}
    if((flags&(VB_O_CREAT|VB_O_EXCL))==(VB_O_CREAT|VB_O_EXCL)){errno=EEXIST;goto out;}
    if(!(d=alloc_desc()))goto out;
    d->kind=k==N_URANDOM?K_URANDOM:k==N_NULL?K_NULL:K_ZERO;
  }else if(k==N_ROOT||k==N_DEVDIR){
    if(acc!=VB_O_RDONLY||(flags&(VB_O_CREAT|VB_O_TRUNC))){errno=EISDIR;goto out;}
    if(!(d=alloc_desc()))goto out;
    d->kind=K_DIR;
  }else{
    pthread_mutex_unlock(&fs_lock);
    pthread_mutex_lock(&io_mu);
    int isdir=is_dir_dev(dev);
    pthread_mutex_unlock(&io_mu);
    pthread_mutex_lock(&fs_lock);
    if(isdir==1){
      if(acc!=VB_O_RDONLY||(flags&VB_O_TRUNC)){errno=EISDIR;goto out;}
      if((flags&(VB_O_CREAT|VB_O_EXCL))==(VB_O_CREAT|VB_O_EXCL)){errno=EEXIST;goto out;}
      if(!(d=alloc_desc()))goto out;
      d->kind=K_DIR;
    }else{
      if(isdir<0&&!(flags&VB_O_CREAT)){errno=ENOENT;goto out;}
      /* O_EXCL is checked here as well: Vita3K ignores SCE_O_EXCL. */
      if(isdir==0&&(flags&(VB_O_CREAT|VB_O_EXCL))==(VB_O_CREAT|VB_O_EXCL)){errno=EEXIST;goto out;}
      if(flags&VB_O_DIRECTORY){errno=isdir<0?ENOENT:ENOTDIR;goto out;}
      if(ro&&(acc!=VB_O_RDONLY||(flags&(VB_O_CREAT|VB_O_TRUNC)))){
        errno=EROFS;goto out;
      }
      int sf=acc==VB_O_RDONLY?SCE_O_RDONLY:acc==VB_O_WRONLY?SCE_O_WRONLY:SCE_O_RDWR;
      if(flags&VB_O_CREAT)sf|=SCE_O_CREAT;
      if(flags&VB_O_EXCL)sf|=SCE_O_EXCL;
      if(flags&VB_O_TRUNC)sf|=SCE_O_TRUNC;
      if(flags&VB_O_APPEND)sf|=SCE_O_APPEND;
      if(!(d=alloc_desc()))goto out;
      d->kind=K_FILE;d->refs=1; /* reserved while the card works; no fd names it yet */
      pthread_mutex_unlock(&fs_lock);
      pthread_mutex_lock(&io_mu);
      SceUID u=sceIoOpen(dev,sf,(SceMode)(mode&0777));
      /* real Vita: sceIoOpen returned SCE EINVAL (0x80010016) for a create
       * that Vita3K accepts. Retry with the mode every hardware-proven caller
       * uses (0666; FAT keeps no POSIX modes), then without SCE_O_TRUNC (the
       * O_TRUNC below truncates an existing file itself). */
      if(u==(SceUID)0x80010016){
        vb_fs_open_diag[0]=u;vb_fs_open_diag[3]=sf|((mode&0777)<<16);
        u=sceIoOpen(dev,sf,0666);vb_fs_open_diag[1]=u;
        if(u==(SceUID)0x80010016&&(sf&SCE_O_TRUNC)){u=sceIoOpen(dev,sf&~SCE_O_TRUNC,0666);vb_fs_open_diag[2]=u;}
        vb_fs_open_retries++;
      }
      if(u<0){
        int e=sce_errno(u);
        if((flags&(VB_O_CREAT|VB_O_EXCL))==(VB_O_CREAT|VB_O_EXCL)&&isdir==0)e=EEXIST;
        pthread_mutex_unlock(&io_mu);pthread_mutex_lock(&fs_lock);d->refs=0;d->kind=K_FREE;errno=e;goto out;
      }
      d->kind=K_FILE;d->uid=u;d->sflags=sf&~(SCE_O_CREAT|SCE_O_TRUNC|SCE_O_EXCL);
      strcpy(d->dev,dev);
      /* O_TRUNC on an existing file is verified (Vita3K keeps the old data). */
      if((flags&VB_O_TRUNC)&&isdir==0&&file_size(u)!=0&&truncate_locked(d,0)<0){
        int e=errno;if(d->uid>=0)sceIoClose(d->uid);pthread_mutex_unlock(&io_mu);pthread_mutex_lock(&fs_lock);d->uid=-1;d->refs=0;d->kind=K_FREE;errno=e;goto out;
      }
      pthread_mutex_unlock(&io_mu);
      pthread_mutex_lock(&fs_lock);d->refs=0;
    }
  }
  d->acc=acc;d->append=(flags&VB_O_APPEND)!=0;d->nonblock=(flags&VB_O_NONBLOCK)!=0;d->ro=ro;
  strcpy(d->posix,posix);strcpy(d->dev,k==N_DEV?dev:"");
  r=alloc_fd(d,(flags&VB_O_CLOEXEC)!=0);
  if(r<0){d->refs=1;SceUID cu=release_desc(d);if(cu>=0)sceIoClose(cu);errno=EMFILE;}
out:
  pthread_mutex_unlock(&fs_lock);
  return r;
}

static int random_fill(void*buf,size_t n){
  uint8_t*p=(uint8_t*)buf;
  while(n){
    size_t c=n>64?64:n;
    if(sceKernelGetRandomNumber(p,c)<0)return fail(EIO);
    p+=c;n-=c;
  }
  return 0;
}
ssize_t vb_fs_read(int fd,void*buf,size_t n){
  pthread_mutex_lock(&fs_lock);
  Desc*d=get(fd);
  if(!d){pthread_mutex_unlock(&fs_lock);return fail(EBADF);}
  if(d->acc==VB_O_WRONLY){pthread_mutex_unlock(&fs_lock);return fail(EBADF);}
  if(d->kind==K_SHM){
    ssize_t r=n&&!buf?fail(EFAULT):shm_io(d->shm,(void*)buf,n,d->pos,0);
    if(r>0)d->pos=d->pos+r;
    pthread_mutex_unlock(&fs_lock);return r;
  }
  int kind=d->kind;SceUID u=d->uid;
  pthread_mutex_unlock(&fs_lock);
  if(n&&!buf)return fail(EFAULT);
  switch(kind){
    case K_DIR:return fail(EISDIR);
    case K_NULL:return 0;
    case K_ZERO:memset(buf,0,n);return (ssize_t)n;
    case K_URANDOM:if(n>0x2000000)n=0x2000000;return random_fill(buf,n)<0?-1:(ssize_t)n;
    case K_FILE:{
      if(n>0x7FFFF000u)n=0x7FFFF000u;
      int r=sceIoRead(u,buf,(SceSize)n);
      return r<0?fail(sce_errno(r)):r;
    }
  }
  return fail(EBADF);
}
ssize_t vb_fs_write(int fd,const void*buf,size_t n){
  pthread_mutex_lock(&fs_lock);
  Desc*d=get(fd);
  if(!d){pthread_mutex_unlock(&fs_lock);return fail(EBADF);}
  if(d->acc==VB_O_RDONLY){pthread_mutex_unlock(&fs_lock);return fail(EBADF);}
  if(d->kind==K_SHM){
    ssize_t r=n&&!buf?fail(EFAULT):shm_io(d->shm,(void*)buf,n,d->append?d->shm->size:d->pos,1);
    if(r>0)d->pos=(d->append?d->shm->size-r:d->pos)+r;
    pthread_mutex_unlock(&fs_lock);return r;
  }
  int kind=d->kind;SceUID u=d->uid;
  if(n)d->zsize=0; /* data written sequentially: no longer all zeros */
  pthread_mutex_unlock(&fs_lock);
  if(n&&!buf)return fail(EFAULT);
  switch(kind){
    case K_DIR:return fail(EISDIR);
    case K_NULL:case K_ZERO:case K_URANDOM:return (ssize_t)n; /* Linux accepts and discards (urandom mixes it in) */
    case K_FILE:{
      if(n>0x7FFFF000u)n=0x7FFFF000u;
      int r=sceIoWrite(u,buf,(SceSize)n);
      return r<0?fail(sce_errno(r)):r;
    }
  }
  return fail(EBADF);
}
int vb_fs_close(int fd){
  pthread_mutex_lock(&fs_lock);
  Desc*d=get(fd);
  if(!d){pthread_mutex_unlock(&fs_lock);return fail(EBADF);}
  slots[fd-VB_FS_FD_BASE].d=NULL;slots[fd-VB_FS_FD_BASE].cloexec=0;
  SceUID u=release_desc(d);
  pthread_mutex_unlock(&fs_lock);
  io_close(u);
  return 0;
}
const char*vb_fs_device_path(int fd){
  pthread_mutex_lock(&fs_lock);
  Desc*d=get(fd);const char*p=(d&&(d->kind==K_FILE||d->kind==K_SHM))?d->dev:NULL;
  pthread_mutex_unlock(&fs_lock);
  return p;
}
static int fs_dup(int fd,int cloexec){
  pthread_mutex_lock(&fs_lock);
  Desc*d=get(fd);int r=d?alloc_fd(d,cloexec):fail(EBADF);
  pthread_mutex_unlock(&fs_lock);
  return r;
}
#define F_DUPFD_L 0
#define F_DUPFD_CLOEXEC_L 1030
int vb_fs_fcntl(int fd,int cmd,int arg){
  if(cmd==F_DUPFD_L||cmd==F_DUPFD_CLOEXEC_L)return fs_dup(fd,cmd==F_DUPFD_CLOEXEC_L);
  pthread_mutex_lock(&fs_lock);
  Desc*d=get(fd);int r;
  if(!d)r=fail(EBADF);
  else switch(cmd){
    case VB_MUSL_F_GETFD:r=slots[fd-VB_FS_FD_BASE].cloexec?VB_MUSL_FD_CLOEXEC:0;break;
    case VB_MUSL_F_SETFD:slots[fd-VB_FS_FD_BASE].cloexec=(arg&VB_MUSL_FD_CLOEXEC)!=0;r=0;break;
    case VB_MUSL_F_GETFL:r=d->acc|(d->append?VB_O_APPEND:0)|(d->nonblock?VB_O_NONBLOCK:0)|VB_O_LARGEFILE;break;
    case VB_MUSL_F_SETFL:
      /* Linux changes only O_APPEND/O_NONBLOCK (and O_ASYNC/O_DIRECT/O_NOATIME). */
      if(d->kind==K_FILE&&((arg&VB_O_APPEND)!=0)!=d->append){r=fail(EINVAL);break;} /* SceIo fixes append at open */
      d->nonblock=(arg&VB_O_NONBLOCK)!=0;r=0;break;
    /* Stage 35: POSIX record locks (LevelDB's LOCK file, SQLite). Locks are
     * owned by the process, and there is only one process: setting or
     * re-setting one always succeeds and no other owner can hold a
     * conflicting lock. musl ARM: F_GETLK 5, F_SETLK 6, F_SETLKW 7, OFD 36-38;
     * struct flock {short l_type; short l_whence; off_t l_start, l_len; pid_t}. */
    case 5:case 36:{
      short*fl=(short*)(uintptr_t)(unsigned)arg;
      if(!fl){r=fail(EFAULT);break;}
      if(fl[0]!=0&&fl[0]!=1&&fl[0]!=2){r=fail(EINVAL);break;}
      fl[0]=2; /* F_UNLCK: nothing else holds a lock */
      vb_fs_lock_calls++;r=0;break;
    }
    case 6:case 7:case 37:case 38:{
      const short*fl=(const short*)(uintptr_t)(unsigned)arg;
      if(!fl){r=fail(EFAULT);break;}
      if(fl[0]!=0&&fl[0]!=1&&fl[0]!=2){r=fail(EINVAL);break;} /* F_RDLCK F_WRLCK F_UNLCK */
      if(fl[0]==0&&d->acc==VB_O_WRONLY){r=fail(EBADF);break;}
      if(fl[0]==1&&d->acc==VB_O_RDONLY){r=fail(EBADF);break;}
#if VB_LOCK_ONLY_LEVELDB==2
      vb_fs_lock_refused++;r=fail(EINVAL);break;
#elif VB_LOCK_ONLY_LEVELDB
      {size_t L=strlen(d->posix);if(L<5||strcmp(d->posix+L-5,"/LOCK")){vb_fs_lock_refused++;r=fail(ENOLCK);break;}}
#endif
      vb_fs_lock_calls++;r=0;break;
    }
    default:r=fail(EINVAL);
  }
  pthread_mutex_unlock(&fs_lock);
  return r;
}

/* ---------------- pipe ends ---------------- */
/* Loopback sockets backing pipes; a POSIX pipe end is one-way, so the wrong
 * direction is EBADF ("not open for reading/writing"), as on Linux. */
#define PIPE_MAX 64
static struct{int fd;int dir;}pipe_ends[PIPE_MAX]; /* dir: 1 read end, 2 write end */
static int pipe_dir(int fd){
  if(fd<0)return 0;
  int d=0;pthread_mutex_lock(&fs_lock);
  for(int i=0;i<PIPE_MAX;i++)if(pipe_ends[i].dir&&pipe_ends[i].fd==fd){d=pipe_ends[i].dir;break;}
  pthread_mutex_unlock(&fs_lock);return d;
}
static int pipe_track(int fd,int dir){
  pthread_mutex_lock(&fs_lock);
  for(int i=0;i<PIPE_MAX;i++)if(!pipe_ends[i].dir){pipe_ends[i].fd=fd;pipe_ends[i].dir=dir;pthread_mutex_unlock(&fs_lock);return 0;}
  pthread_mutex_unlock(&fs_lock);return -1;
}
static void pipe_forget(int fd){
  pthread_mutex_lock(&fs_lock);
  for(int i=0;i<PIPE_MAX;i++)if(pipe_ends[i].dir&&pipe_ends[i].fd==fd)pipe_ends[i].dir=0;
  pthread_mutex_unlock(&fs_lock);
}

/* ---------------- dispatcher thunks ---------------- */
ssize_t vb_t32_read(int fd,void*b,size_t n){
  if(vb_fs_is_fd(fd))FAIL_SSZ(vb_fs_read(fd,b,n));
  if(pipe_dir(fd)==2){*vb_musl_errno_location()=VB_LINUX_EBADF;return -1;}
  return vb_t_read(fd,b,n);
}
/* stage 35: keep what the guest writes to stdout/stderr (Chromium FATAL
   messages, musl abort text) in a file of our own, synchronously */
void vb_guest_tty(int fd,const void*b,size_t n){
  if((fd!=1&&fd!=2)||!b||!n)return;
  SceUID f=sceIoOpen("ux0:data/vitabrowser/chromium27_stage35_stderr.log",SCE_O_WRONLY|SCE_O_CREAT|SCE_O_APPEND,0666);
  if(f<0)return;
  char hdr[24];int hn=snprintf(hdr,sizeof(hdr),"[fd%d] ",fd);
  sceIoWrite(f,hdr,hn);sceIoWrite(f,b,n>65536?65536:n);
  sceIoClose(f);
}
ssize_t vb_t32_write(int fd,const void*b,size_t n){
  vb_guest_tty(fd,b,n);
  if(vb_fs_is_fd(fd))FAIL_SSZ(vb_fs_write(fd,b,n));
  if(pipe_dir(fd)==1){*vb_musl_errno_location()=VB_LINUX_EBADF;return -1;}
  return vb_t_write(fd,b,n);
}
int vb_t32_close(int fd){
  if(vb_fs_is_fd(fd))FAIL_INT(vb_fs_close(fd));
  int r=vb_t_close(fd);
  if(r==0)pipe_forget(fd);
  return r;
}
int vb_t32_fcntl(int fd,int cmd,...){
  va_list ap;va_start(ap,cmd);int arg=va_arg(ap,int);va_end(ap);
  if(vb_fs_is_fd(fd))FAIL_INT(vb_fs_fcntl(fd,cmd,arg));
  return vb_t_fcntl(fd,cmd,arg);
}

/* ---------------- file operations ---------------- */
int vb_t_openat(int dirfd,const char*path,int flags,...){
  unsigned mode=0;
  if((flags&VB_O_CREAT)||(flags&VB_O_TMPFILE)==VB_O_TMPFILE){
    va_list ap;va_start(ap,flags);mode=va_arg(ap,unsigned);va_end(ap);
  }
  FAIL_INT(do_openat(dirfd,path,flags,mode));
}
static int64_t fs_lseek(int fd,int64_t off,int whence){
  Desc*d=pin(fd);int64_t r;
  if(!d)return fail(EBADF);
  if(whence<0||whence>2)r=fail(EINVAL);
  else if(d->kind==K_FILE){
    pthread_mutex_lock(&io_mu);
    SceOff o=sceIoLseek(d->uid,off,whence);
    pthread_mutex_unlock(&io_mu);
    r=o<0?fail(sce_errno((int)o)):(int64_t)o;
  }else if(d->kind==K_SHM){
    pthread_mutex_lock(&fs_lock);
    int64_t o=off+(whence==1?d->pos:whence==2?d->shm->size:0);
    if(o<0)r=fail(EINVAL);else r=d->pos=o;
    pthread_mutex_unlock(&fs_lock);
  }else if(d->kind==K_DIR)r=(whence==0&&off==0)?0:fail(EINVAL);
  else r=0; /* character devices: Linux returns 0 */
  unpin(d);
  return r;
}
int64_t vb_t_lseek(int fd,int64_t off,int whence){
  int64_t r=fs_lseek(fd,off,whence);
  if(r<0)vb_musl_errno_publish();
  return r;
}
/* Positional I/O does not move the shared offset. SceIo's pread is used;
 * if the device rejects it, the offset is saved and restored under the lock. */
static ssize_t fs_pio(int fd,void*buf,size_t n,int64_t off,int wr){
  if(off<0)return fail(EINVAL);
  Desc*d=pin(fd);ssize_t r;
  if(!d)return fail(EBADF);
  if(d->kind==K_SHM){
    if(wr?d->acc==VB_O_RDONLY:d->acc==VB_O_WRONLY)r=fail(EBADF);
    else{pthread_mutex_lock(&fs_lock);r=n&&!buf?fail(EFAULT):shm_io(d->shm,buf,n,off,wr);pthread_mutex_unlock(&fs_lock);vb_fs_shm_zero_io++;}
    unpin(d);return r;
  }
  pthread_mutex_lock(&io_mu);
  if(wr?d->acc==VB_O_RDONLY:d->acc==VB_O_WRONLY){r=fail(EBADF);goto out;}
  if(d->kind==K_DIR){r=fail(EISDIR);goto out;}
  if(d->kind!=K_FILE){
    pthread_mutex_unlock(&io_mu);unpin(d);
    return wr?vb_fs_write(fd,buf,n):vb_fs_read(fd,buf,n);
  }
  if(n>0x7FFFF000u)n=0x7FFFF000u;
  /* Stage 35: Chromium commits every page of a new shared-memory file with a
   * 1-byte pread + pwrite of zero per 4 KiB (AllocateFileRegion fallback).
   * Thousands of tiny SceIo calls per region crash or hang Vita3K's IO (host
   * 0xC0000409). While a /dev/shm file is still all zeros those calls are
   * answered here: reads return zeros, zero writes change nothing. Any write
   * of data ends this and goes to SceIo. */
  if(d->zsize>0&&off+(int64_t)n<=d->zsize){
    if(!wr){memset(buf,0,n);vb_fs_shm_zero_io++;r=(ssize_t)n;goto out;}
    size_t k=0;const uint8_t*p=(const uint8_t*)buf;while(k<n&&!p[k])k++;
    if(k==n){vb_fs_shm_zero_io++;r=(ssize_t)n;goto out;}
    d->zsize=0;
  }else if(wr)d->zsize=0;
  {
    int rc=wr?sceIoPwrite(d->uid,buf,(SceSize)n,off):sceIoPread(d->uid,buf,(SceSize)n,off);
    if(rc>=0){r=rc;goto out;}
    SceOff cur=sceIoLseek(d->uid,0,SCE_SEEK_CUR);
    if(cur<0){r=fail(sce_errno(rc));goto out;}
    SceOff s=sceIoLseek(d->uid,off,SCE_SEEK_SET);
    if(s<0){r=fail(sce_errno((int)s));goto out;}
    rc=wr?sceIoWrite(d->uid,buf,(SceSize)n):sceIoRead(d->uid,buf,(SceSize)n);
    sceIoLseek(d->uid,cur,SCE_SEEK_SET);
    r=rc<0?fail(sce_errno(rc)):rc;
  }
out:
  pthread_mutex_unlock(&io_mu);unpin(d);
  return r;
}
ssize_t vb_t_pread(int fd,void*buf,size_t n,int64_t off){FAIL_SSZ(fs_pio(fd,buf,n,off,0));}
ssize_t vb_fs_pread_raw(int fd,void*buf,size_t n,int64_t off){return fs_pio(fd,buf,n,off,0);}
ssize_t vb_t_pwrite(int fd,const void*buf,size_t n,int64_t off){FAIL_SSZ(fs_pio(fd,(void*)buf,n,off,1));}

static int fs_fstat(int fd,vb_musl_stat*st){
  if(!st)return fail(EFAULT);
  Desc*d=pin(fd);int r=0;
  if(!d)return fail(EBADF);
  if(d->kind==K_SHM){pthread_mutex_lock(&fs_lock);fill_shm(st,d->posix,d->shm);pthread_mutex_unlock(&fs_lock);unpin(d);return 0;}
  pthread_mutex_lock(&io_mu);
  if(d->kind==K_FILE){
    SceIoStat s;memset(&s,0,sizeof(s));
    int rc=sceIoGetstatByFd(d->uid,&s);
    if(rc<0){r=fail(sce_errno(rc));goto out;}
    fill_from_sce(st,d->posix,&s,d->ro);
    /* size of an open file from its descriptor (includes unflushed writes) */
    SceOff cur=sceIoLseek(d->uid,0,SCE_SEEK_CUR);
    SceOff end=cur>=0?sceIoLseek(d->uid,0,SCE_SEEK_END):-1;
    if(cur>=0)sceIoLseek(d->uid,cur,SCE_SEEK_SET);
    if(end>=0){st->st_size=end;st->st_blocks=(end+511)/512;}
  }else if(d->kind==K_DIR){
    r=stat_path(d->posix,st);
  }else{
    NodeKind k=d->kind==K_NULL?N_NULL:d->kind==K_ZERO?N_ZERO:N_URANDOM;
    fill_virtual(st,d->posix,k);
  }
out:
  pthread_mutex_unlock(&io_mu);unpin(d);
  return r;
}
int vb_t_fstat(int fd,vb_musl_stat*st){FAIL_INT(fs_fstat(fd,st));}
static int fs_fstatat(int dirfd,const char*path,vb_musl_stat*st,int flags){
  if(flags&~(VB_AT_SYMLINK_NOFOLLOW|VB_AT_EMPTY_PATH|0x800/*AT_NO_AUTOMOUNT*/))return fail(EINVAL);
  if(!st)return fail(EFAULT);
  if(path&&!path[0]&&(flags&VB_AT_EMPTY_PATH))return dirfd==VB_AT_FDCWD?stat_path(cwd,st):fs_fstat(dirfd,st);
  char posix[PATH_CAP];
  pthread_mutex_lock(&fs_lock);
  int r=absolute(dirfd,path,posix);
  pthread_mutex_unlock(&fs_lock);
  if(r<0)return -1;
  return stat_path(posix,st);
}
int vb_t_fstatat(int dirfd,const char*path,vb_musl_stat*st,int flags){FAIL_INT(fs_fstatat(dirfd,path,st,flags));}

/* caller holds fs_lock */
static int64_t file_size(SceUID u){
  SceOff cur=sceIoLseek(u,0,SCE_SEEK_CUR);
  if(cur<0)return cur;
  SceOff end=sceIoLseek(u,0,SCE_SEEK_END);
  sceIoLseek(u,cur,SCE_SEEK_SET);
  return end;
}
static int copy_range(SceUID from,SceUID to,int64_t n,uint8_t*b,size_t cap){
  while(n>0){
    int c=(int)(n>(int64_t)cap?(int64_t)cap:n);
    int r=sceIoRead(from,b,(SceSize)c);
    if(r<0)return r;
    if(r==0)return (int)0x80010005; /* EIO: file shorter than measured */
    int w=sceIoWrite(to,b,(SceSize)r);
    if(w<0)return w;
    if(w!=r)return (int)0x8001001C; /* ENOSPC */
    n-=r;
  }
  return 0;
}
/* SceIoChstatByFd(SCE_CST_SIZE) is tried first. Vita3K accepts it without
 * changing the size, so the result is always measured; if the size did not
 * change, growing writes zeros and shrinking rewrites the prefix through a
 * temporary file in 64 KiB blocks. The descriptor stays valid throughout. */
/* Replaces the SceIo handle of a description by a fresh one on the same
 * file, keeping the offset. Needed because an open handle may keep the size
 * it had before the file was truncated through another handle (Vita3K). */
static int reopen_locked(Desc*d){
  SceOff cur=sceIoLseek(d->uid,0,SCE_SEEK_CUR);
  SceUID nu=sceIoOpen(d->dev,d->sflags,0);
  if(nu<0)return nu;
  if(cur>0)sceIoLseek(nu,cur,SCE_SEEK_SET);
  sceIoClose(d->uid);d->uid=nu;
  return 0;
}
static int64_t path_size(const char*dev){
  SceIoStat s;memset(&s,0,sizeof(s));
  int rc=sceIoGetstat(dev,&s);
  return rc<0?rc:s.st_size;
}
int vb_fs_trunc_diag[4];
static int truncate_locked(Desc*d,int64_t len){
  int64_t size=file_size(d->uid);
  if(size<0)return fail(sce_errno((int)size));
  if(size==len)return 0;
  SceIoStat s;memset(&s,0,sizeof(s));s.st_size=len;
  sceIoChstatByFd(d->uid,&s,SCE_CST_SIZE);
  size=file_size(d->uid);
  if(size==len)return 0;
  if(path_size(d->dev)==len){ /* truncated on disk, stale handle */
    int rr=reopen_locked(d);
    if(rr<0)return fail(sce_errno(rr));
    return file_size(d->uid)==len?0:fail(EIO);
  }
  if(size<0)return fail(sce_errno((int)size));
  uint8_t*b=(uint8_t*)malloc(65536);
  if(!b)return fail(ENOMEM);
  int rc=0;
  if(len>size){
    memset(b,0,65536);
    SceOff cur=sceIoLseek(d->uid,0,SCE_SEEK_CUR);
    SceOff p=sceIoLseek(d->uid,size,SCE_SEEK_SET);
    if(p<0)rc=(int)p;
    for(int64_t left=len-size;rc==0&&left>0;){
      int c=(int)(left>65536?65536:left);
      int w=d->append?sceIoPwrite(d->uid,b,(SceSize)c,len-left):sceIoWrite(d->uid,b,(SceSize)c);
      if(w<0)rc=w;else if(w==0)rc=(int)0x8001001C;else left-=w;
    }
    sceIoLseek(d->uid,cur,SCE_SEEK_SET);
  }else{
    char tmp[PATH_CAP+8];
    snprintf(tmp,sizeof(tmp),"%s.vbtr~",d->dev);
    SceUID src=sceIoOpen(d->dev,SCE_O_RDONLY,0);
    SceUID t=src>=0?sceIoOpen(tmp,SCE_O_RDWR|SCE_O_CREAT|SCE_O_TRUNC,0666):-1;
    vb_fs_trunc_diag[2]=src;vb_fs_trunc_diag[3]=t;
    if(src<0)rc=src;else if(t<0)rc=t;
    else rc=copy_range(src,t,len,b,65536);
    if(src>=0)sceIoClose(src);
    if(rc==0){ /* A: rewrite the prefix through an O_TRUNC handle */
      SceUID dst=sceIoOpen(d->dev,SCE_O_WRONLY|SCE_O_CREAT|SCE_O_TRUNC,0666);
      if(dst<0)rc=dst;
      else{
        sceIoLseek(t,0,SCE_SEEK_SET);
        rc=copy_range(t,dst,len,b,65536);
        sceIoClose(dst);
      }
    }
    if(t>=0)sceIoClose(t);
    if(rc==0&&path_size(d->dev)!=len){
      /* B: the device ignored O_TRUNC on an open file (seen in Vita3K):
       * close our handle, replace the file by the prefix copy, reopen. */
      SceOff cur=sceIoLseek(d->uid,0,SCE_SEEK_CUR);
      sceIoClose(d->uid);d->uid=-1;
      int rm=sceIoRemove(d->dev);
      int rn=rm>=0?sceIoRename(tmp,d->dev):rm;
      SceUID nu=sceIoOpen(d->dev,d->sflags,0);
      if(nu>=0){if(cur>0)sceIoLseek(nu,cur,SCE_SEEK_SET);d->uid=nu;}
      vb_fs_trunc_diag[2]=rm;vb_fs_trunc_diag[3]=rn;
      if(rn<0)rc=rn;else if(nu<0)rc=nu;
      if(nu<0)d->kind=K_FILE; /* descriptor left without handle: reads fail with EIO */
    }
    if(t>=0)sceIoRemove(tmp);
  }
  free(b);
  vb_fs_trunc_diag[0]=rc;
  if(rc<0)return fail(sce_errno(rc));
  if(d->uid<0)return fail(EIO);
  size=file_size(d->uid);
  if(size!=len){int rr=reopen_locked(d);if(rr<0)return fail(sce_errno(rr));size=file_size(d->uid);}
  vb_fs_trunc_diag[1]=(int)size;
  if(size!=len)return fail(EIO);
  return 0;
}
static int fs_ftruncate(int fd,int64_t len){
  if(len<0)return fail(EINVAL);
  Desc*d=pin(fd);int r;
  if(!d)return fail(EBADF);
  if(d->kind==K_SHM&&d->acc!=VB_O_RDONLY){pthread_mutex_lock(&fs_lock);r=shm_resize(d->shm,len);pthread_mutex_unlock(&fs_lock);}
  else if(d->kind!=K_FILE||d->acc==VB_O_RDONLY)r=fail(d->kind==K_DIR?EISDIR:EINVAL);
  else{pthread_mutex_lock(&io_mu);r=truncate_locked(d,len);pthread_mutex_unlock(&io_mu);}
  unpin(d);
  return r;
}
int vb_t_ftruncate(int fd,int64_t len){FAIL_INT(fs_ftruncate(fd,len));}
static int fs_sync(int fd){
  Desc*d=pin(fd);int r=0;
  if(!d)return fail(EBADF);
  if(d->kind==K_FILE){pthread_mutex_lock(&io_mu);int rc=sceIoSyncByFd(d->uid,0);pthread_mutex_unlock(&io_mu);r=rc<0?fail(sce_errno(rc)):0;}
  else if(d->kind!=K_DIR&&d->kind!=K_SHM)r=fail(EINVAL); /* Linux: EINVAL for special files */
  unpin(d);
  return r;
}
int vb_t_fsync(int fd){FAIL_INT(fs_sync(fd));}
int vb_t_fdatasync(int fd){FAIL_INT(fs_sync(fd));}

/* ---------------- path operations ---------------- */
static int resolve(int dirfd,const char*path,char*posix,char*dev,int*ro,NodeKind*k){
  pthread_mutex_lock(&fs_lock);
  int r=absolute(dirfd,path,posix);
  pthread_mutex_unlock(&fs_lock);
  if(r<0)return -1;
  *k=classify(posix,dev,ro);
  return 0;
}
static int fs_access(const char*path,int mode){
  if(mode&~7)return fail(EINVAL);
  char posix[PATH_CAP],dev[PATH_CAP];int ro;NodeKind k;
  if(resolve(VB_AT_FDCWD,path,posix,dev,&ro,&k)<0)return -1;
  vb_musl_stat st;
  if(stat_path(posix,&st)<0)return -1;
  if((mode&2)&&(ro||k==N_ROOT||k==N_DEVDIR))return fail(EROFS);
  if((mode&1)&&(st.st_mode&VB_S_IFMT)!=VB_S_IFDIR)return fail(EACCES); /* no exec bit on FAT */
  return 0;
}
int vb_t_access(const char*path,int mode){FAIL_INT(fs_access(path,mode));}
static int fs_mkdir(const char*path,unsigned mode){
  (void)mode;
  char posix[PATH_CAP],dev[PATH_CAP];int ro;NodeKind k;
  if(resolve(VB_AT_FDCWD,path,posix,dev,&ro,&k)<0)return -1;
  if(k!=N_DEV)return fail(k==N_NONE?EACCES:EEXIST);
  if(dev[strlen(dev)-1]==':')return fail(EEXIST);
  if(ro)return fail(EROFS);
  int rc=sceIoMkdir(dev,0777);
  if(rc<0){
    int e=sce_errno(rc);
    if(e!=EEXIST&&is_dir_dev(dev)>=0)e=EEXIST;
    return fail(e);
  }
  return 0;
}
int vb_t_mkdir(const char*path,unsigned mode){FAIL_INT(fs_mkdir(path,mode));}
static int fs_unlinkat(int dirfd,const char*path,int flags){
  if(flags&~VB_AT_REMOVEDIR)return fail(EINVAL);
  char posix[PATH_CAP],dev[PATH_CAP];int ro;NodeKind k;
  if(resolve(dirfd,path,posix,dev,&ro,&k)<0)return -1;
  if(k==N_NONE)return fail(ENOENT);
  if(k!=N_DEV||dev[strlen(dev)-1]==':')return fail((flags&VB_AT_REMOVEDIR)?EBUSY:EPERM);
  if(is_shm_dev(dev)){
    if(flags&VB_AT_REMOVEDIR)return fail(ENOTDIR);
    pthread_mutex_lock(&fs_lock);
    ShmFile*f=shm_lookup(dev);if(f){f->linked=0;shm_drop(f);}
    pthread_mutex_unlock(&fs_lock);
    return f?0:fail(ENOENT);
  }
  int isdir=is_dir_dev(dev);
  if(isdir<0)return fail(ENOENT);
  if(ro)return fail(EROFS);
  if(flags&VB_AT_REMOVEDIR){
    if(!isdir)return fail(ENOTDIR);
    int rc=safe_rmdir(dev);
    return rc<0?fail(sce_errno(rc)):0;
  }
  if(isdir)return fail(EISDIR);
  int rc=sceIoRemove(dev);
  return rc<0?fail(sce_errno(rc)):0;
}
int vb_t_unlinkat(int dirfd,const char*path,int flags){FAIL_INT(fs_unlinkat(dirfd,path,flags));}
static int fs_rename(const char*from,const char*to){
  char pf[PATH_CAP],df[PATH_CAP],pt[PATH_CAP],dt[PATH_CAP];int rof,rot;NodeKind kf,kt;
  if(resolve(VB_AT_FDCWD,from,pf,df,&rof,&kf)<0)return -1;
  if(resolve(VB_AT_FDCWD,to,pt,dt,&rot,&kt)<0)return -1;
  if(kf==N_NONE)return fail(ENOENT);
  if(kf!=N_DEV||kt!=N_DEV||df[strlen(df)-1]==':'||dt[strlen(dt)-1]==':')return fail(EBUSY);
  if(is_shm_dev(df)||is_shm_dev(dt))return fail(EXDEV);
  if(rof||rot)return fail(EROFS);
  if(strncmp(df,dt,4)!=0)return fail(EXDEV);
  int sd=is_dir_dev(df);
  if(sd<0)return fail(ENOENT);
  if(strcmp(pf,pt)==0)return 0;
  size_t lf=strlen(pf);
  if(sd&&strncmp(pt,pf,lf)==0&&pt[lf]=='/')return fail(EINVAL); /* into itself */
  int td=is_dir_dev(dt);
  if(td>=0){ /* POSIX replaces the target; SceIo does not, so remove it first */
    if(sd&&!td)return fail(ENOTDIR);
    if(!sd&&td)return fail(EISDIR);
    int rc=td?safe_rmdir(dt):sceIoRemove(dt);
    if(rc<0)return fail(sce_errno(rc)); /* e.g. ENOTEMPTY */
  }
  int rc=sceIoRename(df,dt);
  return rc<0?fail(sce_errno(rc)):0;
}
int vb_t_rename(const char*from,const char*to){FAIL_INT(fs_rename(from,to));}
static int fs_chmod(const char*path){
  char posix[PATH_CAP],dev[PATH_CAP];int ro;NodeKind k;
  if(resolve(VB_AT_FDCWD,path,posix,dev,&ro,&k)<0)return -1;
  vb_musl_stat st;
  if(stat_path(posix,&st)<0)return -1;
  if(ro||k!=N_DEV)return fail(k==N_DEV?EROFS:EPERM);
  return 0; /* FAT: no permission bits to store (vfat "quiet" behaviour) */
}
int vb_t_chmod(const char*path,unsigned mode){(void)mode;FAIL_INT(fs_chmod(path));}
static int fd_owner_op(int fd){
  pthread_mutex_lock(&fs_lock);
  Desc*d=get(fd);int r=0;
  if(!d)r=fail(EBADF);
  else if(d->kind!=K_FILE&&d->kind!=K_SHM&&d->kind!=K_DIR)r=fail(EPERM);
  else if(d->ro)r=fail(EROFS);
  pthread_mutex_unlock(&fs_lock);
  return r;
}
int vb_t_fchmod(int fd,unsigned mode){(void)mode;FAIL_INT(fd_owner_op(fd));}
int vb_t_fchown(int fd,unsigned uid,unsigned gid){
  (void)uid;(void)gid;FAIL_INT(fd_owner_op(fd)); /* single user, no owners on FAT */
}
static int now_ts(vb_musl_ts64*t){
  SceDateTime dt;
  /* SceIo stamps files in UTC; use the RTC for "now". */
  if(sceRtcGetCurrentClockUtc(&dt)<0)return -1;
  int32_t t32[2];dt_to_ts(&dt,t,t32);return 0;
}
static int fs_utimensat(int dirfd,const char*path,const vb_musl_ts64 times[2],int flags){
  if(flags&~VB_AT_SYMLINK_NOFOLLOW)return fail(EINVAL);
  vb_musl_ts64 t[2];
  for(int i=0;i<2;i++){
    if(!times||times[i].tv_nsec==VB_UTIME_NOW){if(now_ts(&t[i])<0)return fail(EIO);}
    else if(times[i].tv_nsec==VB_UTIME_OMIT){t[i].tv_nsec=-1;}
    else if(times[i].tv_nsec<0||times[i].tv_nsec>999999999)return fail(EINVAL);
    else t[i]=times[i];
  }
  SceIoStat s;memset(&s,0,sizeof(s));unsigned bits=0;
  if(t[0].tv_nsec>=0){ts_to_dt(t[0].tv_sec,t[0].tv_nsec,&s.st_atime);bits|=SCE_CST_AT;}
  if(t[1].tv_nsec>=0){ts_to_dt(t[1].tv_sec,t[1].tv_nsec,&s.st_mtime);bits|=SCE_CST_MT;}
  if(!path){ /* futimens form */
    pthread_mutex_lock(&fs_lock);
    Desc*d=get(dirfd);int r=0;
    if(!d)r=fail(EBADF);
    else if(d->kind!=K_FILE)r=fail(EPERM);
    else if(bits){int rc=sceIoChstatByFd(d->uid,&s,bits);r=rc<0?fail(sce_errno(rc)):0;}
    pthread_mutex_unlock(&fs_lock);
    return r;
  }
  char posix[PATH_CAP],dev[PATH_CAP];int ro;NodeKind k;
  if(resolve(dirfd,path,posix,dev,&ro,&k)<0)return -1;
  vb_musl_stat st;
  if(stat_path(posix,&st)<0)return -1;
  if(k!=N_DEV||dev[strlen(dev)-1]==':')return fail(EPERM);
  if(ro)return fail(EROFS);
  if(!bits)return 0;
  int rc=sceIoChstat(dev,&s,bits);
  if(rc<0)return fail(sce_errno(rc));
  /* Verified: a device that reports success without storing the time
   * (Vita3K's sceIoChstat) gets an explicit EIO instead of a silent no-op.
   * FAT stores mtime with 2 s granularity, hence the tolerance. */
  vb_musl_stat after;
  if(stat_path(posix,&after)<0)return -1;
  if((bits&SCE_CST_MT)){
    int64_t dlt=after.st_mtim.tv_sec-t[1].tv_sec;
    if(dlt<-2||dlt>2)return fail(EIO);
  }
  return 0;
}
int vb_t_utimensat(int dirfd,const char*path,const vb_musl_ts64 times[2],int flags){FAIL_INT(fs_utimensat(dirfd,path,times,flags));}

static char*fs_getcwd(char*buf,size_t size){
  pthread_mutex_lock(&fs_lock);
  char c[PATH_CAP];strcpy(c,cwd);
  pthread_mutex_unlock(&fs_lock);
  size_t n=strlen(c)+1;
  if(!buf){ /* musl extension: allocate (freed by Cobalt with the bound free) */
    if(size&&size<n){errno=ERANGE;return NULL;}
    char*p=(char*)malloc(n);
    if(!p){errno=ENOMEM;return NULL;}
    memcpy(p,c,n);return p;
  }
  if(size==0){errno=EINVAL;return NULL;}
  if(size<n){errno=ERANGE;return NULL;}
  memcpy(buf,c,n);return buf;
}
char*vb_t_getcwd(char*buf,size_t size){FAIL_PTR(fs_getcwd(buf,size));}
static char*fs_realpath(const char*path,char*resolved){
  if(!path){errno=EINVAL;return NULL;}
  char posix[PATH_CAP],dev[PATH_CAP];int ro;NodeKind k;
  if(resolve(VB_AT_FDCWD,path,posix,dev,&ro,&k)<0)return NULL;
  vb_musl_stat st;
  if(stat_path(posix,&st)<0)return NULL;
  size_t n=strlen(posix)+1;
  if(n>PATH_CAP){errno=ENAMETOOLONG;return NULL;} /* caller buffer is PATH_MAX (4096) */
  if(!resolved){
    char*p=(char*)malloc(n);
    if(!p){errno=ENOMEM;return NULL;}
    resolved=p;
  }
  memcpy(resolved,posix,n);
  return resolved;
}
char*vb_t_realpath(const char*path,char*resolved){FAIL_PTR(fs_realpath(path,resolved));}
static ssize_t fs_readlink(const char*path,char*buf,size_t n){
  if(!n)return fail(EINVAL);
  char posix[PATH_CAP],dev[PATH_CAP];int ro;NodeKind k;
  if(resolve(VB_AT_FDCWD,path,posix,dev,&ro,&k)<0)return -1;
  vb_musl_stat st;
  if(stat_path(posix,&st)<0)return -1; /* /proc/self/exe -> ENOENT: no procfs */
  (void)buf;
  return fail(EINVAL); /* exists but is not a symlink (FAT has none) */
}
ssize_t vb_t_readlink(const char*path,char*buf,size_t n){FAIL_SSZ(fs_readlink(path,buf,n));}
static int fs_symlink(const char*target,const char*linkpath){
  if(!target||!linkpath)return fail(EFAULT);
  char posix[PATH_CAP],dev[PATH_CAP];int ro;NodeKind k;
  if(resolve(VB_AT_FDCWD,linkpath,posix,dev,&ro,&k)<0)return -1;
  vb_musl_stat st;
  if(stat_path(posix,&st)==0)return fail(EEXIST);
  if(ro)return fail(EROFS);
  return fail(EPERM); /* Linux vfat/exfat: symlinks not supported */
}
int vb_t_symlink(const char*target,const char*linkpath){FAIL_INT(fs_symlink(target,linkpath));}
int vb_t_isatty(int fd){
  /* No descriptor of this process is a terminal. */
  int ok;
  if(vb_fs_is_fd(fd)){pthread_mutex_lock(&fs_lock);ok=get(fd)!=NULL;pthread_mutex_unlock(&fs_lock);}
  else ok=vb_t_fcntl(fd,VB_MUSL_F_GETFD,0)>=0||*vb_musl_errno_location()!=VB_LINUX_EBADF;
  *vb_musl_errno_location()=ok?25/*ENOTTY*/:VB_LINUX_EBADF;
  return 0;
}
int vb_t_dup(int fd){
  if(vb_fs_is_fd(fd))FAIL_INT(fs_dup(fd,0));
  /* Sockets, eventfds and stdio cannot be duplicated in this layer: explicit
   * failure (EBADF for negative numbers, EINVAL otherwise), never a fake fd. */
  *vb_musl_errno_location()=fd<0?VB_LINUX_EBADF:VB_LINUX_EINVAL;
  return -1;
}
static int fs_statvfs(const char*path,vb_musl_statvfs*o){
  if(!o)return fail(EFAULT);
  char posix[PATH_CAP],dev[PATH_CAP];int ro;NodeKind k;
  if(resolve(VB_AT_FDCWD,path,posix,dev,&ro,&k)<0)return -1;
  vb_musl_stat st;
  if(stat_path(posix,&st)<0)return -1;
  memset(o,0,sizeof(*o));
  o->f_namemax=NAME_CAP;
  if(k!=N_DEV){o->f_bsize=o->f_frsize=4096;o->f_flag=1/*ST_RDONLY*/;return 0;}
  char d[8];size_t dn=(size_t)(strchr(dev,':')-dev)+1;
  if(dn>=sizeof(d))return fail(EIO);
  memcpy(d,dev,dn);d[dn]=0;
  o->f_fsid=(uint32_t)st.st_dev;
  o->f_bsize=o->f_frsize=4096;
  if(ro){ /* app0 is the read-only package: no free space, no devctl (it
             terminates Vita3K on that device) */
    o->f_flag=1;return 0;
  }
  SceIoDevInfo info;memset(&info,0,sizeof(info));
  int rc=sceIoDevctl(d,0x3001,NULL,0,&info,sizeof(info));
  if(rc<0)return fail(sce_errno(rc));
  uint32_t bs=info.cluster_size?info.cluster_size:4096;
  o->f_bsize=o->f_frsize=bs;
  o->f_blocks=(uint64_t)info.max_size/bs;o->f_bfree=o->f_bavail=(uint64_t)info.free_size/bs;
  o->f_flag=0;
  return 0;
}
int vb_t_statvfs(const char*path,vb_musl_statvfs*out){FAIL_INT(fs_statvfs(path,out));}
static long fs_pathconf(const char*path,int name){
  char posix[PATH_CAP],dev[PATH_CAP];int ro;NodeKind k;
  if(resolve(VB_AT_FDCWD,path,posix,dev,&ro,&k)<0)return -1;
  vb_musl_stat st;
  if(stat_path(posix,&st)<0)return -1;
  switch(name){ /* Linux _PC_* numbering */
    case 0:return 1;            /* LINK_MAX: FAT has no hard links */
    case 3:return NAME_CAP;     /* NAME_MAX */
    case 4:return PATH_CAP;     /* PATH_MAX of SceIo */
    case 5:return 4096;         /* PIPE_BUF */
    case 6:return 1;            /* CHOWN_RESTRICTED */
    case 7:return 1;            /* NO_TRUNC */
    case 1:case 2:case 8:return -1; /* MAX_CANON, MAX_INPUT, VDISABLE: no limit/terminal */
    case 9:case 10:case 11:case 12:case 13:case 14:return -1;
    case 15:case 16:case 17:case 18:case 19:case 20:return -1;
    default:return fail(EINVAL);
  }
}
long vb_t_pathconf(const char*path,int name){
  int *e=vb_musl_errno_location();int saved=*e;
  errno=0;
  long r=fs_pathconf(path,name);
  if(r<0&&errno){vb_musl_errno_publish();return -1;}
  *e=saved; /* "no limit": -1 with errno unchanged */
  return r;
}
static const char tmpl_chars[]="abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";
static int fill_template(char*t){
  size_t n=t?strlen(t):0;
  if(n<6||strcmp(t+n-6,"XXXXXX")!=0)return fail(EINVAL);
  uint8_t r[6];if(random_fill(r,6)<0)return -1;
  for(int i=0;i<6;i++)t[n-6+i]=tmpl_chars[r[i]%62];
  return 0;
}
static int fs_mkstemp(char*t){
  size_t n=t?strlen(t):0;
  if(n<6||strcmp(t+n-6,"XXXXXX")!=0)return fail(EINVAL);
  for(int tries=0;tries<100;tries++){
    memcpy(t+n-6,"XXXXXX",6);
    if(fill_template(t)<0)return -1;
    int fd=do_openat(VB_AT_FDCWD,t,VB_O_RDWR|VB_O_CREAT|VB_O_EXCL,0600);
    if(fd>=0||errno!=EEXIST)return fd;
  }
  memcpy(t+n-6,"XXXXXX",6);
  return fail(EEXIST);
}
int vb_t_mkstemp(char*tmpl){FAIL_INT(fs_mkstemp(tmpl));}
static char*fs_mkdtemp(char*t){
  size_t n=t?strlen(t):0;
  if(n<6||strcmp(t+n-6,"XXXXXX")!=0){errno=EINVAL;return NULL;}
  for(int tries=0;tries<100;tries++){
    memcpy(t+n-6,"XXXXXX",6);
    if(fill_template(t)<0)return NULL;
    if(fs_mkdir(t,0700)==0)return t;
    if(errno!=EEXIST)break;
  }
  memcpy(t+n-6,"XXXXXX",6);
  return NULL;
}
char*vb_t_mkdtemp(char*tmpl){FAIL_PTR(fs_mkdtemp(tmpl));}

/* ---------------- directories ---------------- */
static vb_musl_DIR*fs_fdopendir(int fd){
  pthread_mutex_lock(&fs_lock);
  Desc*d=get(fd);
  char posix[PATH_CAP],dev[PATH_CAP];
  if(!d){pthread_mutex_unlock(&fs_lock);errno=EBADF;return NULL;}
  if(d->kind!=K_DIR){pthread_mutex_unlock(&fs_lock);errno=ENOTDIR;return NULL;}
  strcpy(posix,d->posix);strcpy(dev,d->dev);
  pthread_mutex_unlock(&fs_lock);
  vb_musl_DIR*dir=(vb_musl_DIR*)calloc(1,sizeof(*dir));
  if(!dir){errno=ENOMEM;return NULL;}
  dir->fd=fd;dir->duid=-1;
  if(strcmp(posix,"/")==0){dir->virt=root_list;dir->virt_n=3;}
  else if(strcmp(posix,"/dev")==0){dir->virt=dev_list;dir->virt_n=4;}
  else{
    SceUID u=sceIoDopen(dev);
    if(u<0){free(dir);errno=sce_errno(u);return NULL;}
    dir->duid=u;
  }
  return dir;
}
vb_musl_DIR*vb_t_fdopendir(int fd){FAIL_PTR(fs_fdopendir(fd));}
static vb_musl_DIR*fs_opendir(const char*path){
  int fd=do_openat(VB_AT_FDCWD,path,VB_O_RDONLY|VB_O_DIRECTORY|VB_O_CLOEXEC,0);
  if(fd<0)return NULL;
  vb_musl_DIR*d=fs_fdopendir(fd);
  if(!d){int e=errno;vb_fs_close(fd);errno=e;}
  return d;
}
vb_musl_DIR*vb_t_opendir(const char*path){FAIL_PTR(fs_opendir(path));}
/* Returns 1 with an entry, 0 at the end, -1 on error. "." and ".." come
 * first, as on Linux; SceIo does not list them. */
static int next_entry(vb_musl_DIR*d,vb_musl_dirent*e){
  memset(e,0,sizeof(*e));
  e->d_reclen=sizeof(*e);
  for(;;){
    int pos=d->pos;
    if(pos==0||pos==1){
      strcpy(e->d_name,pos?"..":".");e->d_type=4;
      e->d_ino=fnv64(e->d_name);d->pos++;e->d_off=d->pos;return 1;
    }
    if(d->eof)return 0;
    if(d->virt){
      int i=pos-2;
      if(i>=d->virt_n){d->eof=1;return 0;}
      strcpy(e->d_name,d->virt[i]);
      e->d_type=(d->virt==root_list)?4:2/*DT_CHR*/;
      e->d_ino=fnv64(e->d_name);d->pos++;e->d_off=d->pos;return 1;
    }
    SceIoDirent s;memset(&s,0,sizeof(s));
    int rc=sceIoDread(d->duid,&s);
    if(rc<0){errno=sce_errno(rc);return -1;}
    if(rc==0){d->eof=1;return 0;}
    if(!strcmp(s.d_name,".")||!strcmp(s.d_name,".."))continue;
    size_t n=strnlen(s.d_name,sizeof(s.d_name));
    if(n>NAME_CAP)n=NAME_CAP;
    memcpy(e->d_name,s.d_name,n);e->d_name[n]=0;
    e->d_type=SCE_S_ISDIR(s.d_stat.st_mode)?4:8;
    e->d_ino=fnv64(e->d_name)^(uint64_t)d->duid;
    d->pos++;e->d_off=d->pos;
    return 1;
  }
}
vb_musl_dirent*vb_t_readdir(vb_musl_DIR*d){
  if(!d){*vb_musl_errno_location()=VB_LINUX_EBADF;return NULL;}
  int r=next_entry(d,&d->ent);
  if(r<0){vb_musl_errno_publish();return NULL;}
  return r?&d->ent:NULL; /* end: NULL with errno unchanged */
}
int vb_t_readdir_r(vb_musl_DIR*d,vb_musl_dirent*entry,vb_musl_dirent**result){
  if(!d||!entry||!result)return VB_LINUX_EINVAL;
  int r=next_entry(d,entry);
  if(r<0){*result=NULL;return vb_errno_newlib_to_linux(errno);} /* error number, errno untouched */
  *result=r?entry:NULL;
  return 0;
}
int vb_t_closedir(vb_musl_DIR*d){
  if(!d){*vb_musl_errno_location()=VB_LINUX_EBADF;return -1;}
  if(d->duid>=0)sceIoDclose(d->duid);
  int r=vb_fs_close(d->fd);
  free(d);
  if(r<0)vb_musl_errno_publish();
  return r;
}

/* ---------------- pipes ---------------- */
/* A pipe is a connected loopback stream pair (the same mechanism as the
 * stage 26 socketpair) with the unused direction shut down, so it is
 * one-way like a POSIX pipe: writes on fds[0] and reads on fds[1] fail. */
static int fs_pipe2(int fds[2],int flags){
  if(!fds)return fail(EFAULT);
  if(flags&~(VB_O_NONBLOCK|VB_O_CLOEXEC|VB_O_DIRECT))return fail(EINVAL);
  if(flags&VB_O_DIRECT)return fail(EINVAL); /* packet mode not provided */
  int sv[2];
  if(vb_net_socketpair(1/*AF_UNIX*/,1/*SOCK_STREAM*/,0,sv)<0)return -1;
  if(vb_net_shutdown(sv[0],1/*SHUT_WR*/)<0||vb_net_shutdown(sv[1],0/*SHUT_RD*/)<0){
    int e=errno;vb_fd_close(sv[0]);vb_fd_close(sv[1]);errno=e;return -1;
  }
  if(flags&VB_O_NONBLOCK){
    if(vb_net_set_nonblocking(sv[0],1)<0||vb_net_set_nonblocking(sv[1],1)<0){
      int e=errno;vb_fd_close(sv[0]);vb_fd_close(sv[1]);errno=e;return -1;
    }
  }
  if(pipe_track(sv[0],1)<0||pipe_track(sv[1],2)<0){
    pipe_forget(sv[0]);vb_fd_close(sv[0]);vb_fd_close(sv[1]);return fail(EMFILE);
  }
  fds[0]=sv[0];fds[1]=sv[1];
  return 0;
}
int vb_t_pipe(int fds[2]){FAIL_INT(fs_pipe2(fds,0));}
int vb_t_pipe2(int fds[2],int flags){FAIL_INT(fs_pipe2(fds,flags));}
