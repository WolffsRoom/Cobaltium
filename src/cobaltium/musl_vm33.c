#include <psp2/kernel/clib.h>
/* Stage 33: page-level virtual memory inside one arena memblock.
 * See musl_vm33.h for the model and its limits. Errors use newlib errno
 * (translated to Linux numbers by the import thunks). */
#include "musl_vm33.h"
#include "../compat/posix_fs_stage32/musl_fs_abi.h"
#include <psp2/kernel/sysmem.h>
#include <kubridge.h>
#include <errno.h>
#include <pthread.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>

#define PG 4096u
#define ST_FREE 0
#define ST_MAPPED 0x80 /* | prot bits (R=1 W=2 X=4) */

/* Stage 35: V8's JIT (no --jitless) maps its code pages READ|WRITE|EXEC
 * (anonymous, private). With VB_JIT_RWX=1 such pages are allowed inside the
 * arena only (the libcobalt image keeps W^X, see image_mprotect); the page
 * protection goes through kuKernelMemProtect and EXEC flushes the caches. */
volatile uint32_t vb_vm35_rwx_maps=0,vb_vm35_rwx_protects=0;
static uint8_t*arena=NULL;
static uint32_t arena_size=0,npages=0;
static uint8_t*pst=NULL;          /* page states */
static SceUID arena_uid=-1;
static int arena_aligned=0;
volatile uint32_t peak_mapped=0,cur_mapped=0; /* read lock-free by the stage 35 dog */
volatile uint32_t vb_vm35_enomem=0,vb_vm35_enomem_len=0;
static pthread_mutex_t vm_lock=PTHREAD_MUTEX_INITIALIZER;
#ifndef VB_VM_SMALL_TOP
#define VB_VM_SMALL_TOP 1
#endif
static uint8_t pst_storage[(192u<<20)/PG]; /* up to 192 MiB of arena */

/* Stage 34: shared writable mappings of /dev/shm files (Chromium's POSIX
 * shared memory). There is no second virtual view of the same pages on the
 * Vita, so every MAP_SHARED mapping of the same file and offset returns the
 * same pages (reference counted). All views of one region are therefore
 * coherent inside the process, which is the only process here. Limits,
 * kept explicit: the file itself is not written back (no msync to the
 * file; Chromium unlinks it and only uses the mapping), a later read-only
 * view of a writable region keeps the writable protection, and only files
 * under the /dev/shm directory are accepted for shared writing. */
#define VB_SHM_PREFIX "ux0:data/vitabrowser/cobalt27/shm/"
#define SHM_MAX 128
typedef struct{char dev[160];int64_t off;uint32_t first,count;int refs,prot;}ShmObj;
static ShmObj shm_objs[SHM_MAX];
static uint32_t shm_maps=0,shm_reuses=0;
static int is_shm_path(const char*dev){return dev&&strncmp(dev,VB_SHM_PREFIX,sizeof(VB_SHM_PREFIX)-1)==0;}
/* caller holds vm_lock */
static ShmObj*shm_find(const char*dev,int64_t off){
  for(int i=0;i<SHM_MAX;i++)if(shm_objs[i].refs>0&&shm_objs[i].off==off&&strcmp(shm_objs[i].dev,dev)==0)return &shm_objs[i];
  return NULL;
}
static ShmObj*shm_at(uint32_t first){
  for(int i=0;i<SHM_MAX;i++)if(shm_objs[i].refs>0&&first>=shm_objs[i].first&&first<shm_objs[i].first+shm_objs[i].count)return &shm_objs[i];
  return NULL;
}
/* stage 35: lock-free (racy) totals for the dog */
uint32_t vb_vm35_shm_pages(uint32_t*live){
  uint32_t n=0,p=0;for(int i=0;i<SHM_MAX;i++)if(shm_objs[i].refs>0){n++;p+=shm_objs[i].count;}
  if(live)*live=n;return p;
}
void vb_vm34_shm_stats(uint32_t*live,uint32_t*maps,uint32_t*reuses){
  pthread_mutex_lock(&vm_lock);
  uint32_t n=0;for(int i=0;i<SHM_MAX;i++)if(shm_objs[i].refs>0)n++;
  *live=n;*maps=shm_maps;*reuses=shm_reuses;
  pthread_mutex_unlock(&vm_lock);
}

static unsigned ku_prot(int prot){
  unsigned k=KU_KERNEL_PROT_NONE;
  if(prot&VB_PROT_READ)k|=KU_KERNEL_PROT_READ;
  if(prot&VB_PROT_WRITE)k|=KU_KERNEL_PROT_WRITE|KU_KERNEL_PROT_READ;
  if(prot&VB_PROT_EXEC)k|=KU_KERNEL_PROT_EXEC|KU_KERNEL_PROT_READ;
  return k;
}
static int protect_pages(uint32_t first,uint32_t count,int prot){
  if(!count)return 0;
  void*a=arena+(size_t)first*PG;size_t n=(size_t)count*PG;
  int rc=kuKernelMemProtect(a,n,ku_prot(prot));
  if(rc>=0&&(prot&VB_PROT_EXEC))kuKernelFlushCaches(a,n);
  return rc;
}

int vb_vm33_init(uint32_t bytes){
  pthread_mutex_lock(&vm_lock);
  if(arena){pthread_mutex_unlock(&vm_lock);return 0;}
  bytes=(bytes+0x1FFFFFu)&~0x1FFFFFu;
  if(!bytes||bytes>sizeof(pst_storage)*PG){pthread_mutex_unlock(&vm_lock);errno=EINVAL;return -1;}
  SceKernelAllocMemBlockOpt opt;memset(&opt,0,sizeof(opt));
  opt.size=sizeof(opt);opt.attr=SCE_KERNEL_ALLOC_MEMBLOCK_ATTR_HAS_ALIGNMENT;opt.alignment=0x200000;
  SceUID u=sceKernelAllocMemBlock("VB_VmArena",SCE_KERNEL_MEMBLOCK_TYPE_USER_RW,bytes,&opt);
  void*base=NULL;
  if(u>=0&&sceKernelGetMemBlockBase(u,&base)>=0&&base&&!((uintptr_t)base&0x1FFFFFu)){
    arena_aligned=1;
  }else{
    /* alignment not honoured: over-allocate and use the aligned window */
    if(u>=0)sceKernelFreeMemBlock(u);
    u=sceKernelAllocMemBlock("VB_VmArena",SCE_KERNEL_MEMBLOCK_TYPE_USER_RW,bytes+0x200000u,NULL);
    if(u<0){pthread_mutex_unlock(&vm_lock);errno=ENOMEM;return -1;}
    if(sceKernelGetMemBlockBase(u,&base)<0||!base){sceKernelFreeMemBlock(u);pthread_mutex_unlock(&vm_lock);errno=ENOMEM;return -1;}
    base=(void*)(((uintptr_t)base+0x1FFFFFu)&~(uintptr_t)0x1FFFFFu);
    arena_aligned=0;
  }
  arena_uid=u;arena=(uint8_t*)base;arena_size=bytes;npages=bytes/PG;pst=pst_storage;
  memset(pst,ST_FREE,npages);
  /* everything starts unmapped: no access */
  int rc=kuKernelMemProtect(arena,arena_size,KU_KERNEL_PROT_NONE);
  pthread_mutex_unlock(&vm_lock);
  if(rc<0){errno=EIO;return -1;}
  return 0;
}
void vb_vm33_get_stats(vb_vm33_stats*s){
  memset(s,0,sizeof(*s));
  pthread_mutex_lock(&vm_lock);
  s->base=(uint32_t)(uintptr_t)arena;s->size=arena_size;s->pages=npages;
  uint32_t run=0;
  for(uint32_t i=0;i<npages;i++){
    if(pst[i]==ST_FREE){run++;if(run>s->largest_free_pages)s->largest_free_pages=run;continue;}
    run=0;s->mapped_pages++;
    if((pst[i]&7)==0)s->none_pages++;
    if(pst[i]&VB_PROT_EXEC)s->exec_pages++;
  }
  s->peak_mapped_pages=peak_mapped;s->aligned_alloc=arena_aligned;
  pthread_mutex_unlock(&vm_lock);
}
int vb_vm33_contains(const void*p,size_t len){
  uintptr_t a=(uintptr_t)p,b=(uintptr_t)arena;
  return arena&&a>=b&&len<=arena_size&&a-b<=arena_size-len;
}
/* caller holds vm_lock */
static int range_pages(const void*p,size_t len,uint32_t*first,uint32_t*count){
  if(((uintptr_t)p&(PG-1))||!len)return 0;
  size_t n=(len+PG-1)&~(size_t)(PG-1);
  if(n<len||!vb_vm33_contains(p,n))return 0;
  *first=(uint32_t)(((uintptr_t)p-(uintptr_t)arena)/PG);*count=(uint32_t)(n/PG);
  return 1;
}
static int all_state(uint32_t first,uint32_t count,int mapped){
  for(uint32_t i=first;i<first+count;i++)if((pst[i]!=ST_FREE)!=mapped)return 0;
  return 1;
}
/* stage 35: who holds the arena. Each page remembers the size class of the
 * mmap that took it; the dog prints the live pages per class. */
static uint8_t ptag[sizeof(pst_storage)];
static int cur_tag=0;
volatile uint32_t vb_vm35_tag_pages[8];
static int size_tag(size_t n,int hinted){
  if(hinted)return n<=0x40000u?0:(n==0x200000u?5:7); /* 0: hinted <=256K (V8 pages), 5 also gets hinted 2 MiB */
  if(n<0x10000u)return 1;
  if(n<0x40000u)return 2;
  if(n==0x40000u)return 3;
  if(n<0x200000u)return 4;
  if(n==0x200000u)return 5;
  return 6;
}
/* lock-free scan: pages mapped PROT_NONE (reserved, not committed) */
uint32_t vb_vm35_none_pages(void){
  uint32_t k=0;for(uint32_t i=0;i<npages;i++){uint8_t st=pst[i];if(st!=ST_FREE&&!(st&7))k++;}
  return k;
}
static void set_state(uint32_t first,uint32_t count,int st){
  for(uint32_t i=first;i<first+count;i++){
    int was=pst[i]!=ST_FREE,is=st!=ST_FREE;
    if(was&&!is){cur_mapped--;vb_vm35_tag_pages[ptag[i]&7]--;}
    if(!was&&is){cur_mapped++;ptag[i]=(uint8_t)cur_tag;vb_vm35_tag_pages[cur_tag&7]++;}
    pst[i]=(uint8_t)st;
  }
  if(cur_mapped>peak_mapped)peak_mapped=cur_mapped;
}
/* First free run of count pages whose address is a multiple of align bytes,
 * starting the search at page 'from' and wrapping once. */
/* Stage 35: small mappings (< 2 MiB, no hint) are taken from the TOP of the
 * arena, searching downwards, so they do not split the 2 MiB-aligned slots
 * PartitionAlloc super pages and V8 pages need at the bottom (with GPU raster
 * on reddit.com the arena failed 2 MiB requests with ~26 MiB free). */
static int64_t find_free_top(uint32_t count,uint32_t align){
  if(!count||count>npages)return -1;
  uint32_t step=align/PG?align/PG:1;
  uint32_t base_pg=(uint32_t)((uintptr_t)arena/PG);
  int64_t i=(int64_t)npages-count;
  while(i>=0){
    i-=(int64_t)((base_pg+(uint32_t)i)%step);
    if(i<0)break;
    int64_t j=(int64_t)count-1;
    while(j>=0&&pst[i+j]==ST_FREE)j--;
    if(j<0)return i;
    i=i+j-(int64_t)count;
  }
  return -1;
}
static int64_t find_free(uint32_t count,uint32_t align,uint32_t from){
  if(count>npages)return -1;
  uint32_t step=align/PG?align/PG:1;
  uint32_t base_pg=(uint32_t)((uintptr_t)arena/PG);
  uint32_t last=npages-count; /* highest valid first page */
  for(int pass=0;pass<2;pass++){
    uint32_t i=pass?0:from,stop=pass?(from<last?from:last):last;
    for(;;){
      uint32_t mis=(base_pg+i)%step;
      if(mis)i+=step-mis;
      if(i>stop)break;
      uint32_t j=0;
      while(j<count&&pst[i+j]==ST_FREE)j++;
      if(j==count)return i;
      i+=j+1;
    }
  }
  return -1;
}

/* v0.14: spill blocks. The arena is one physical memblock, and PartitionAlloc
 * keeps its reserved (decommitted) super pages in it, so after a heavy page
 * a 1.6-2 MiB request can find no free run although user RAM is still free
 * outside the arena (hardware 2026-12-21: OnNoMemory for 0x188000/0x200000
 * with ~12 MiB of user RAM free). Such an anonymous, non-exec request now
 * gets its own USER_RW memblock while at least VB_SPILL_KEEP bytes of user
 * RAM stay free. Spill pages are never made PROT_NONE (no fault semantics,
 * like the arena's unmapped pages) and never EXEC; munmap frees the memblock
 * once all of its pages are unmapped. */
#ifndef VB_SPILL_KEEP
#define VB_SPILL_KEEP (5u<<20)
#endif
#ifndef VB_SPILL_MAX_BYTES
#define VB_SPILL_MAX_BYTES (24u<<20)
#endif
#define SPILL_MAX 16
typedef struct{uint8_t*base;uint32_t pages,live;SceUID uid;uint8_t*st;}Spill;
static Spill spills[SPILL_MAX];
volatile uint32_t vb_vm35_spills=0,vb_vm35_spill_bytes=0,vb_vm35_spill_fail=0;
/* caller holds vm_lock */
static Spill*spill_at(const void*p,size_t len){
  uintptr_t a=(uintptr_t)p;
  for(int i=0;i<SPILL_MAX;i++){Spill*s=&spills[i];
    if(s->base&&a>=(uintptr_t)s->base&&len<=(size_t)s->pages*PG&&a-(uintptr_t)s->base<=(size_t)s->pages*PG-len)return s;}
  return NULL;
}
static void*spill_map(uint32_t count,uint32_t align,int prot){
  size_t n=(size_t)count*PG;
  if(prot&VB_PROT_EXEC)return NULL;
  if(vb_vm35_spill_bytes+n>VB_SPILL_MAX_BYTES){vb_vm35_spill_fail++;return NULL;}
  SceKernelFreeMemorySizeInfo fi;memset(&fi,0,sizeof(fi));fi.size=sizeof(fi);
  if(sceKernelGetFreeMemorySize(&fi)<0||(uint32_t)fi.size_user<n+VB_SPILL_KEEP+align){vb_vm35_spill_fail++;return NULL;}
  Spill*s=NULL;for(int i=0;i<SPILL_MAX;i++)if(!spills[i].base){s=&spills[i];break;}
  if(!s){vb_vm35_spill_fail++;return NULL;}
  uint8_t*st=(uint8_t*)malloc(count);
  if(!st){vb_vm35_spill_fail++;return NULL;}
  SceUID u=-1;void*base=NULL;
  if(align>=0x10000u){
    SceKernelAllocMemBlockOpt opt;memset(&opt,0,sizeof(opt));
    opt.size=sizeof(opt);opt.attr=SCE_KERNEL_ALLOC_MEMBLOCK_ATTR_HAS_ALIGNMENT;opt.alignment=align;
    u=sceKernelAllocMemBlock("VB_VmSpill",SCE_KERNEL_MEMBLOCK_TYPE_USER_RW,n,&opt);
  }else u=sceKernelAllocMemBlock("VB_VmSpill",SCE_KERNEL_MEMBLOCK_TYPE_USER_RW,n,NULL);
  if(u<0||sceKernelGetMemBlockBase(u,&base)<0||!base||((uintptr_t)base&(align-1))){
    if(u>=0)sceKernelFreeMemBlock(u);free(st);vb_vm35_spill_fail++;return NULL;
  }
  memset(base,0,n);
  for(uint32_t i=0;i<count;i++)st[i]=(uint8_t)(ST_MAPPED|prot);
  s->base=(uint8_t*)base;s->pages=count;s->live=count;s->uid=u;s->st=st;
  vb_vm35_spills++;vb_vm35_spill_bytes+=n;
  sceClibPrintf("VBSPILL map %p len=%x align=%x total=%x\n",base,(unsigned)n,(unsigned)align,(unsigned)vb_vm35_spill_bytes);
  return base;
}
static void spill_unmap(Spill*s,uint32_t f,uint32_t c){
  for(uint32_t i=f;i<f+c;i++)if(s->st[i]!=ST_FREE){s->st[i]=ST_FREE;s->live--;}
  if(!s->live){
    sceKernelFreeMemBlock(s->uid);free(s->st);
    vb_vm35_spill_bytes-=s->pages*PG;
    sceClibPrintf("VBSPILL free %p len=%x total=%x\n",s->base,(unsigned)(s->pages*PG),(unsigned)vb_vm35_spill_bytes);
    memset(s,0,sizeof(*s));s->uid=-1;
  }
}
/* lock-free (racy) check used by the UI before reading Chromium strings */
int vb_vm_owned(const void*p,size_t len){
  if(vb_vm33_contains(p,len))return 1;
  uintptr_t a=(uintptr_t)p;
  for(int i=0;i<SPILL_MAX;i++){uint8_t*b=spills[i].base;uint32_t pg=spills[i].pages;
    if(b&&a>=(uintptr_t)b&&len<=(size_t)pg*PG&&a-(uintptr_t)b<=(size_t)pg*PG-len)return 1;}
  return 0;
}
/* first real failure: one character per 64 KiB, one line per 2 MiB slot.
   '.' free, digit = size tag, lower case letter = reserved only (PROT_NONE) */
static void vm_map_dump(size_t n){
  static int done=0;if(done||n>0x1000000u)return;
  done=1;
  uint32_t base=(uint32_t)((uintptr_t)arena/PG);
  for(uint32_t i=0;i<npages;){
    char l[40];int k=0;uint32_t s0=i;
    do{
      uint32_t used=0,none=0,tag=0;
      for(uint32_t j=0;j<16&&i<npages;j++,i++)if(pst[i]!=ST_FREE){used++;tag=ptag[i]&7;if(!(pst[i]&7))none++;}
      l[k++]=!used?'.':none==used?(char)('a'+tag):(char)('0'+tag);
    }while(i<npages&&((base+i)%512)&&k<36);
    l[k]=0;sceClibPrintf("VMMAP %05x %s\n",(unsigned)s0,l);
  }
#ifdef VB_VM_PEEK
  for(uint32_t i=0;i<npages;i+=64)if((ptag[i]&7)==7&&pst[i]!=ST_FREE&&(pst[i]&1)){
    const uint32_t*w=(const uint32_t*)(arena+(size_t)i*PG);char t[33];
    for(int q=0;q<32;q++){char c=((const char*)w)[q];t[q]=c>=32&&c<127?c:'.';}t[32]=0;
    sceClibPrintf("VMPEEK %05x %08x %08x %08x %08x %s\n",(unsigned)i,(unsigned)w[0],(unsigned)w[1],(unsigned)w[2],(unsigned)w[3],t);
  }
#endif
}
void*vb_abi_wrap_mmap(void*hint,size_t len,int prot,int flags,int fd,int64_t off){
  const int known=VB_MAP_SHARED|VB_MAP_PRIVATE|VB_MAP_FIXED|VB_MAP_ANONYMOUS|VB_MAP_NORESERVE|VB_MAP_FIXED_NOREPLACE;
  if(!len||(flags&~known)){errno=EINVAL;return VB_MAP_FAILED;}
  int type=flags&(VB_MAP_SHARED|VB_MAP_PRIVATE);
  if(type!=VB_MAP_SHARED&&type!=VB_MAP_PRIVATE){errno=EINVAL;return VB_MAP_FAILED;}
  if(prot&~(VB_PROT_READ|VB_PROT_WRITE|VB_PROT_EXEC)){errno=EINVAL;return VB_MAP_FAILED;}
  if((prot&(VB_PROT_WRITE|VB_PROT_EXEC))==(VB_PROT_WRITE|VB_PROT_EXEC)){
    if(!VB_JIT_RWX||!(flags&VB_MAP_ANONYMOUS)||(flags&VB_MAP_SHARED)){errno=EACCES;return VB_MAP_FAILED;} /* W^X */
    vb_vm35_rwx_maps++;
  }
  int anon=(flags&VB_MAP_ANONYMOUS)!=0;
  int shm=0;char shm_dev[160];
  #ifdef VB_VM_PEEK
  if(len>=0x100000u&&(!hint||len!=0x200000u)){
#else
  if(len>=0x100000u&&!hint){
#endif
   /* stage 35: who takes big unhinted blocks */
    const char*dp=(flags&VB_MAP_ANONYMOUS)?"anon":vb_fs_device_path(fd);
    sceClibPrintf("VBMMAP_BIG hint=%p len=%x prot=%d flags=%x src=%s lr=%p\n",hint,(unsigned)len,prot,flags,dp?dp:"?",__builtin_return_address(0));
#ifdef VB_VM_PEEK
    if(hint){ /* code addresses on the stack, as offsets into libcobalt */
      extern unsigned vb_img_off_dbg(unsigned);char b[420];int k=0;uint32_t*sp=(uint32_t*)__builtin_frame_address(0);
      
      for(int q=0;q<420&&k<400;q++){uint32_t v=vb_img_off_dbg(sp[q]);if((v&1)&&v>0x73ef80u&&v<0x3d98b78u)k+=snprintf(b+k,sizeof b-k,"%x ",(unsigned)v);}
      b[k]=0;sceClibPrintf("VBSTK %x %s\n",(unsigned)len,b);
    }
#endif
  }
  if(!anon){
    if(off<0||(off&(PG-1))){errno=EINVAL;return VB_MAP_FAILED;}
    const char*dp=vb_fs_device_path(fd);
    if(!dp){errno=vb_fs_is_fd(fd)?ENODEV:EBADF;return VB_MAP_FAILED;}
    if(type==VB_MAP_SHARED&&is_shm_path(dp)){
      shm=1;
      if(strlen(dp)>=sizeof(shm_objs[0].dev)){errno=ENAMETOOLONG;return VB_MAP_FAILED;}
      strcpy(shm_dev,dp);
    }else if(prot==VB_PROT_READ&&strncmp(dp,"app0:",5)==0&&strlen(dp)<sizeof(shm_objs[0].dev)){
      /* stage 35: read-only views of the (immutable) app0: files share one
       * copy: Cobalt maps icudtl.dat (6.9 MB) three times and
       * cobalt_shell.pak twice. A later mprotect to writable of one view is
       * refused below (shared_ro pages). */
      shm=1;strcpy(shm_dev,dp);
    }else if(type==VB_MAP_SHARED&&(prot&VB_PROT_WRITE)){
      /* any other shared writable file mapping would need write-back coherence */
      errno=ENOTSUP;return VB_MAP_FAILED;
    }
  }else if(type==VB_MAP_SHARED){
    errno=ENOTSUP;return VB_MAP_FAILED; /* shared anonymous memory needs a second view */
  }
  size_t n=(len+PG-1)&~(size_t)(PG-1);
  if(n<len||n>0x7FFFF000u){errno=ENOMEM;return VB_MAP_FAILED;}
  uint32_t count=(uint32_t)(n/PG);
  pthread_mutex_lock(&vm_lock);
  if(!arena){pthread_mutex_unlock(&vm_lock);errno=ENOMEM;return VB_MAP_FAILED;}
  if(shm&&!(flags&(VB_MAP_FIXED|VB_MAP_FIXED_NOREPLACE))){
    ShmObj*o=shm_find(shm_dev,off);
    if(o&&count<=o->count){
      if((prot&~o->prot)&&protect_pages(o->first,o->count,prot|o->prot)>=0){
        o->prot|=prot;set_state(o->first,o->count,ST_MAPPED|o->prot);
      }
      o->refs++;shm_reuses++;
      uint8_t*a=arena+(size_t)o->first*PG;
      pthread_mutex_unlock(&vm_lock);
      return a;
    }
  }
  int64_t first=-1;
  if(flags&(VB_MAP_FIXED|VB_MAP_FIXED_NOREPLACE)){
    uint32_t f,c;
    if(((uintptr_t)hint&(PG-1))){pthread_mutex_unlock(&vm_lock);errno=EINVAL;return VB_MAP_FAILED;}
    if(!range_pages(hint,n,&f,&c)){pthread_mutex_unlock(&vm_lock);errno=ENOMEM;return VB_MAP_FAILED;}
    if((flags&VB_MAP_FIXED_NOREPLACE)&&!(flags&VB_MAP_FIXED)&&!all_state(f,c,0)){
      pthread_mutex_unlock(&vm_lock);errno=EEXIST;return VB_MAP_FAILED;
    }
    first=f;
  }else{
    uint32_t f,c;
    /* a free in-arena hint is honoured (Linux semantics); otherwise small
     * requests go top-down: V8's random hints used to set a large alignment
     * and place its 256 KiB pages bottom-up, splitting the 2 MiB slots
     * PartitionAlloc needs */
    int small_top=n<0x200000u&&VB_VM_SMALL_TOP;
    if(hint&&!((uintptr_t)hint&(PG-1))&&range_pages(hint,n,&f,&c)&&all_state(f,c,0))first=f;
    else{
      uint32_t align=PG;
      uintptr_t h=(uintptr_t)hint;
      if(h){align=(uint32_t)(h&(~h+1));if(align>0x200000u)align=0x200000u;if(align<PG)align=PG;}
      else if(n>=0x200000u)align=0x200000u;
      else if(n>=0x10000u)align=0x10000u;
      uint32_t from=0;
      if(h&&vb_vm33_contains(hint,1))from=(uint32_t)((h-(uintptr_t)arena)/PG);
      if(small_top)first=find_free_top(count,align);
      if(first<0)first=find_free(count,align,from);
      if(first<0&&align>PG)first=find_free(count,PG,0);
    }
  }
  if(first<0&&anon&&!(flags&(VB_MAP_FIXED|VB_MAP_FIXED_NOREPLACE))){
    uintptr_t h=(uintptr_t)hint;uint32_t sa=0x10000u;
    if(n>=0x200000u)sa=0x200000u;
    else if(h){uint32_t lb=(uint32_t)(h&(~h+1));if(lb>sa)sa=lb>0x200000u?0x200000u:lb;}
    void*sp=spill_map(count,sa,prot);
    if(sp){pthread_mutex_unlock(&vm_lock);return sp;}
  }
  if(first<0){vb_vm35_enomem++;vb_vm35_enomem_len=(uint32_t)n;vm_map_dump(n);pthread_mutex_unlock(&vm_lock);errno=ENOMEM;return VB_MAP_FAILED;}
  uint8_t*addr=arena+(size_t)first*PG;
  /* fill with the protection lifted, then apply the requested one */
  int rc=protect_pages((uint32_t)first,count,VB_PROT_READ|VB_PROT_WRITE);
  if(rc<0){pthread_mutex_unlock(&vm_lock);errno=EIO;return VB_MAP_FAILED;}
  memset(addr,0,n);
  if(!anon){
    size_t done=0;
    while(done<len){
      ssize_t r=vb_fs_pread_raw(fd,addr+done,len-done,off+(int64_t)done);
      if(r<0){int e=errno;protect_pages((uint32_t)first,count,VB_PROT_NONE);pthread_mutex_unlock(&vm_lock);errno=e;return VB_MAP_FAILED;}
      if(r==0)break; /* beyond EOF: zero-filled, as Linux does inside the last page */
      done+=(size_t)r;
    }
  }
  rc=protect_pages((uint32_t)first,count,prot);
  if(rc<0){protect_pages((uint32_t)first,count,VB_PROT_NONE);pthread_mutex_unlock(&vm_lock);errno=EIO;return VB_MAP_FAILED;}
  cur_tag=size_tag(n,hint!=NULL||(flags&(VB_MAP_FIXED|VB_MAP_FIXED_NOREPLACE)));
  set_state((uint32_t)first,count,ST_MAPPED|prot);
  cur_tag=0;
  if(shm&&!shm_find(shm_dev,off)){
    for(int i=0;i<SHM_MAX;i++)if(shm_objs[i].refs<=0){
      ShmObj*o=&shm_objs[i];strcpy(o->dev,shm_dev);o->off=off;
      o->first=(uint32_t)first;o->count=count;o->refs=1;o->prot=prot;shm_maps++;break;
    }
  }
  pthread_mutex_unlock(&vm_lock);
  return addr;
}
/* Stage 35: pages of the loaded libcobalt image itself (outside the arena).
 * V8 freezes its flag block read-only after start-up (mprotect(PROT_READ) on
 * a page of the image's RW segment). Data pages may become NONE/R/RW;
 * EXEC is only accepted inside the text segment and never with WRITE (W^X). */
static uintptr_t img_base,img_size,img_rx0,img_rx1;
volatile uint32_t vb_vm35_image_protects=0,vb_vm35_image_last=0,vb_vm35_image_last_prot=0;
void vb_vm33_register_image(void*base,uint32_t size,uint32_t rx_start,uint32_t rx_end){
  img_base=(uintptr_t)base;img_size=size;img_rx0=img_base+rx_start;img_rx1=img_base+rx_end;
}
static int image_mprotect(void*ptr,size_t len,int prot){
  uintptr_t a=(uintptr_t)ptr;
  if(!img_base||a<img_base||len>img_size||a-img_base>img_size-len)return 1; /* not ours */
  size_t n=(len+PG-1)&~(size_t)(PG-1);
  if(a-img_base+n>img_size)n=img_size-(a-img_base);
  int in_text=a>=img_rx0&&a+n<=img_rx1;
  int touches_text=a<img_rx1&&a+n>img_rx0;
  if((prot&VB_PROT_EXEC)&&!in_text){errno=EACCES;return -1;}
  if((prot&VB_PROT_WRITE)&&touches_text){errno=EACCES;return -1;}
  int rc=kuKernelMemProtect((void*)a,n,ku_prot(prot));
  if(rc<0){errno=EACCES;return -1;}
  if(prot&VB_PROT_EXEC)kuKernelFlushCaches((void*)a,n);
  vb_vm35_image_protects++;vb_vm35_image_last=(uint32_t)a;vb_vm35_image_last_prot=(uint32_t)prot;
  return 0;
}
/* stage 35: the last refused mprotect, read lock-free by the dog */
volatile uint32_t vb_vm35_mprot_fail=0,vb_vm35_mprot_fail_addr=0,vb_vm35_mprot_fail_len=0,vb_vm35_mprot_fail_prot=0,vb_vm35_mprot_fail_why=0;
static int vb_posix_mprotect_impl(void*ptr,size_t len,int prot);
int vb_posix_mprotect(void*ptr,size_t len,int prot){
  int r=vb_posix_mprotect_impl(ptr,len,prot);
  if(r<0){vb_vm35_mprot_fail++;vb_vm35_mprot_fail_addr=(uint32_t)(uintptr_t)ptr;vb_vm35_mprot_fail_len=(uint32_t)len;
    vb_vm35_mprot_fail_prot=(uint32_t)prot;vb_vm35_mprot_fail_why=(uint32_t)errno;}
  return r;
}
static int vb_posix_mprotect_impl(void*ptr,size_t len,int prot){
  if(((uintptr_t)ptr&(PG-1))){errno=EINVAL;return -1;}
  if(prot&~(VB_PROT_READ|VB_PROT_WRITE|VB_PROT_EXEC)){errno=EINVAL;return -1;}
  if((prot&(VB_PROT_WRITE|VB_PROT_EXEC))==(VB_PROT_WRITE|VB_PROT_EXEC)){
    if(!VB_JIT_RWX){errno=EACCES;return -1;} /* W^X */
    vb_vm35_rwx_protects++;
  }
  if(!len)return 0;
  pthread_mutex_lock(&vm_lock);
  uint32_t f,c;
  {Spill*sp=spill_at(ptr,(len+PG-1)&~(size_t)(PG-1));
   if(sp){uint32_t sf=(uint32_t)(((uintptr_t)ptr-(uintptr_t)sp->base)/PG),sc=(uint32_t)((len+PG-1)/PG);
     int bad=(prot&VB_PROT_EXEC)!=0;for(uint32_t i=sf;i<sf+sc&&!bad;i++)if(sp->st[i]==ST_FREE)bad=2;
     if(bad){pthread_mutex_unlock(&vm_lock);errno=bad==2?ENOMEM:EACCES;return -1;}
     for(uint32_t i=sf;i<sf+sc;i++)sp->st[i]=(uint8_t)(ST_MAPPED|prot);
     pthread_mutex_unlock(&vm_lock);return 0;}}
  if(!range_pages(ptr,len,&f,&c)){pthread_mutex_unlock(&vm_lock);
    int ir=image_mprotect(ptr,len,prot);if(ir<=0)return ir;errno=ENOMEM;return -1;}
  if(!all_state(f,c,1)){pthread_mutex_unlock(&vm_lock);errno=ENOMEM;return -1;}
  if(prot&VB_PROT_WRITE){ShmObj*o=shm_at(f);if(o&&strncmp(o->dev,"app0:",5)==0){pthread_mutex_unlock(&vm_lock);errno=EACCES;return -1;}}
  int rc=protect_pages(f,c,prot);
  if(rc<0){pthread_mutex_unlock(&vm_lock);errno=EACCES;return -1;}
  set_state(f,c,ST_MAPPED|prot);
  pthread_mutex_unlock(&vm_lock);
  return 0;
}
/* Stage 35: unmapped arena pages stay READ|WRITE (no EXEC) instead of
 * PROT_NONE. In Vita3K a HOST access to a guest page we made PROT_NONE (an
 * SceIo buffer, a GL upload of a /dev/shm view that another thread just
 * unmapped) does not fault into the guest: the emulator hangs inside SceIo or
 * dies with 0xC0000409. The page state still records them as free, so they
 * are reused normally; only stray guest accesses lose their fault. */
#ifndef VB_UNMAP_PROT
#define VB_UNMAP_PROT (VB_PROT_READ|VB_PROT_WRITE)
#endif
int vb_posix_munmap(void*ptr,size_t len){
  if(((uintptr_t)ptr&(PG-1))||!len){errno=EINVAL;return -1;}
  pthread_mutex_lock(&vm_lock);
  uint32_t f,c;
  {Spill*sp=spill_at(ptr,(len+PG-1)&~(size_t)(PG-1));
   if(sp){spill_unmap(sp,(uint32_t)(((uintptr_t)ptr-(uintptr_t)sp->base)/PG),(uint32_t)((len+PG-1)/PG));
     pthread_mutex_unlock(&vm_lock);return 0;}}
  if(!range_pages(ptr,len,&f,&c)){
    pthread_mutex_unlock(&vm_lock);
    /* outside the arena nothing was ever mapped by us: Linux returns 0 for
     * unmapped ranges, but a range that wraps or leaves user space is EINVAL */
    if((uintptr_t)ptr+len<(uintptr_t)ptr){errno=EINVAL;return -1;}
    return 0;
  }
  ShmObj*o=shm_at(f);
  if(o){
    /* a view of a shared region: the pages go away with the last view */
    if(--o->refs>0){pthread_mutex_unlock(&vm_lock);return 0;}
    uint32_t of=o->first,oc=o->count;o->refs=0;o->dev[0]=0;
    protect_pages(of,oc,VB_UNMAP_PROT);set_state(of,oc,ST_FREE);
    if(f+c>of+oc){protect_pages(of+oc,f+c-(of+oc),VB_UNMAP_PROT);set_state(of+oc,f+c-(of+oc),ST_FREE);}
    pthread_mutex_unlock(&vm_lock);
    return 0;
  }
  protect_pages(f,c,VB_UNMAP_PROT);
  set_state(f,c,ST_FREE);
  pthread_mutex_unlock(&vm_lock);
  return 0;
}
int vb_vm_range_mapped(void*addr,size_t len){
  pthread_mutex_lock(&vm_lock);
  uint32_t f,c;
  int ok=range_pages(addr,len,&f,&c)&&all_state(f,c,1);
  if(!ok&&len&&!((uintptr_t)addr&(PG-1))){Spill*sp=spill_at(addr,(len+PG-1)&~(size_t)(PG-1));
    if(sp){uint32_t sf=(uint32_t)(((uintptr_t)addr-(uintptr_t)sp->base)/PG),sc=(uint32_t)((len+PG-1)/PG);
      ok=1;for(uint32_t i=sf;i<sf+sc;i++)if(sp->st[i]==ST_FREE){ok=0;break;}}}
  pthread_mutex_unlock(&vm_lock);
  return ok;
}
int vb_vm33_zero(void*addr,size_t len){
  pthread_mutex_lock(&vm_lock);
  uint32_t f,c;
  if(!range_pages(addr,len,&f,&c)||!all_state(f,c,1)){
    Spill*sp=((uintptr_t)addr&(PG-1))?NULL:spill_at(addr,(len+PG-1)&~(size_t)(PG-1));
    if(sp){memset(addr,0,(len+PG-1)&~(size_t)(PG-1));pthread_mutex_unlock(&vm_lock);return 0;}
    pthread_mutex_unlock(&vm_lock);errno=ENOMEM;return -1;}
  /* zero page runs, lifting PROT_NONE/RO temporarily */
  uint32_t i=f;
  while(i<f+c){
    uint32_t j=i;int st=pst[i];
    while(j<f+c&&pst[j]==st)j++;
    int prot=st&7;
    if(!(prot&VB_PROT_WRITE))protect_pages(i,j-i,VB_PROT_READ|VB_PROT_WRITE);
    memset(arena+(size_t)i*PG,0,(size_t)(j-i)*PG);
    if(!(prot&VB_PROT_WRITE))protect_pages(i,j-i,prot);
    i=j;
  }
  pthread_mutex_unlock(&vm_lock);
  return 0;
}

/* ---------------- madvise over the arena ---------------- */
#include "../compat/errno_dns_stage26/musl_errno_abi.h"
/* Same validation as stage 28; DONTNEED and FREE now zero the pages even
 * when they are PROT_NONE (PartitionAlloc decommits with mprotect(NONE)
 * followed by madvise(DONTNEED)). */
int vb_t33_madvise(void*addr,size_t len,int advice){
  int*e=vb_musl_errno_location();
  if((uintptr_t)addr&(PG-1)){*e=VB_LINUX_EINVAL;return -1;}
  switch(advice){
    case 0:case 1:case 2:case 3:case 4:case VB_MADV_FREE:case 10:case 11:case 16:case 17:break;
    default:*e=VB_LINUX_EINVAL;return -1;
  }
  if(!len)return 0;
  if(!vb_vm_range_mapped(addr,len)){*e=VB_LINUX_ENOMEM;return -1;}
  if(advice==4||advice==VB_MADV_FREE){
    if(vb_vm33_zero(addr,len)<0){*e=VB_LINUX_ENOMEM;return -1;}
  }
  return 0; /* the other values are advisory */
}
