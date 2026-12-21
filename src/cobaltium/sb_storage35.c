/* Stage 35: SbStorage (Starboard 18 storage.h) for Cobalt 27.
 *
 * libcobalt imports Open/Close/GetRecordSize/Read/Delete only (no Write):
 * Cobalt 27 reads records left by an older Cobalt (cookies, local storage)
 * to migrate them, then deletes them.
 *
 * A record is the file ux0:data/vitabrowser/cobalt27/storage/<name>.record
 * (a directory of this port; the VitaBrowser app's own
 * ux0:data/vitabrowser/storage .dat files are never touched).
 * A NULL name is the default record "default". Names must be
 * filesystem-safe: 1..200 chars, no '/', '\\' or ':' and not "." or "..";
 * any other name gives kSbStorageInvalidRecord. A record that does not
 * exist opens as an empty record (size 0), as storage.h requires. */
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define VB_STORAGE_DIR "ux0:data/vitabrowser/cobalt27/storage"
#define VB_REC_MAGIC 0x56425352u /* "VBSR" */
typedef struct{uint32_t magic;char path[256];}vb_record;
volatile uint32_t vb_storage_opens=0,vb_storage_reads=0,vb_storage_deletes=0;

static int name_ok(const char*n){
  size_t l=strlen(n);
  if(l<1||l>200||!strcmp(n,".")||!strcmp(n,".."))return 0;
  for(size_t i=0;i<l;i++)if(n[i]=='/'||n[i]=='\\'||n[i]==':'||(unsigned char)n[i]<0x20)return 0;
  return 1;
}
static int record_path(const char*name,char*out,size_t cap){
  if(!name)name="default";
  if(!name_ok(name))return 0;
  return snprintf(out,cap,"%s/%s.record",VB_STORAGE_DIR,name)<(int)cap;
}
static int64_t file_size(const char*path){
  SceIoStat st;memset(&st,0,sizeof(st));
  if(sceIoGetstat(path,&st)<0)return -1;
  if(SCE_S_ISDIR(st.st_mode))return -2;
  return (int64_t)st.st_size;
}
static int rec_ok(const vb_record*r){return r&&r->magic==VB_REC_MAGIC;}

void*vb_SbStorageOpenRecord(const char*name){
  char p[256];
  if(!record_path(name,p,sizeof(p)))return NULL;
  sceIoMkdir("ux0:data/vitabrowser",0777);sceIoMkdir("ux0:data/vitabrowser/cobalt27",0777);sceIoMkdir(VB_STORAGE_DIR,0777);
  if(file_size(p)==-2)return NULL; /* a directory with that name: not a record */
  vb_record*r=malloc(sizeof(*r));
  if(!r)return NULL;
  r->magic=VB_REC_MAGIC;strcpy(r->path,p);
  vb_storage_opens++;
  return r;
}
bool vb_SbStorageCloseRecord(void*rec){
  vb_record*r=rec;
  if(!rec_ok(r))return false;
  r->magic=0;free(r);
  return true; /* nothing is buffered: no write entry point exists */
}
int64_t vb_SbStorageGetRecordSize(void*rec){
  vb_record*r=rec;
  if(!rec_ok(r))return -1;
  int64_t s=file_size(r->path);
  if(s==-1)return 0; /* not created yet: empty record */
  return s<0?-1:s;
}
int64_t vb_SbStorageReadRecord(void*rec,char*out,int64_t size){
  vb_record*r=rec;
  if(!rec_ok(r)||size<0||(size>0&&!out))return -1;
  vb_storage_reads++;
  int64_t have=file_size(r->path);
  if(have==-1)return 0;
  if(have<0)return -1;
  int64_t want=size<have?size:have,done=0;
  if(!want)return 0;
  SceUID fd=sceIoOpen(r->path,SCE_O_RDONLY,0);
  if(fd<0)return -1;
  while(done<want){
    int chunk=(want-done)>0x100000?0x100000:(int)(want-done);
    int n=sceIoRead(fd,out+done,chunk);
    if(n<0){sceIoClose(fd);return -1;}
    if(n==0)break;
    done+=n;
  }
  sceIoClose(fd);
  return done;
}
bool vb_SbStorageDeleteRecord(const char*name){
  char p[256];
  if(!record_path(name,p,sizeof(p)))return false;
  if(file_size(p)<0)return false; /* did not exist (or is a directory) */
  vb_storage_deletes++;
  return sceIoRemove(p)>=0;
}
