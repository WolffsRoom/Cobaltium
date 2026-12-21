/* VitaBrowser Chromium 27 stage 28: process info, getrandom, clock_nanosleep, VM advice (on top of 26/27).
 * Executes isolated Cobalt ARM functions and import slots only; no constructors. */
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/kernel/threadmgr.h>
#include <elf.h>
#include <kubridge.h>
#include <psp2/power.h>
#include <psp2/kernel/processmgr.h>
#include "../compat/posix_stage3/musl_time_abi.h"
#include "../compat/posix_stage3/musl_thread_abi.h"
#include "../compat/vm_stage7/musl_vm_abi.h"
#include "../compat/fcntl_stage22/eventfd_epoll.h"
#include "../compat/fcntl_stage22/fcntl_abi.h"
#include "../compat/fd_stage12/fd_dispatch.h"
#include "../compat/errno_dns_stage26/musl_net26.h"
#include "../compat/errno_dns_stage26/musl_dns.h"
#include "../compat/errno_dns_stage26/musl_errno_abi.h"
#include "../compat/errno_dns_stage26/abi_thunks26.h"
#include "../compat/posix_threads_stage27/musl_pthread_abi.h"
#include "../compat/posix_threads_stage27/musl_alloc_abi.h"
#include "../compat/proc_vm_stage28/musl_proc_abi.h"
#include "../compat/signals_sched_stage29/musl_signal_abi.h"
#include "../compat/signals_sched_stage29/musl_sched_abi.h"
#include "../compat/starboard_core_stage30/starboard_core.h"
#include <malloc.h>
#ifndef VB_HW_BALLAST
#define VB_HW_BALLAST 0
#endif
#ifndef VB_VM_RESERVE_AFTER
#define VB_VM_RESERVE_AFTER (116u<<20) /* 16/12: kept at 116 MiB. 108 (GitHub Vita) left 2 MiB of user RAM in the VitaBrowser hw sim with JS on (Vita3K host crash); 116 + 512 KiB stacks leaves ~16 MiB. Before: user RAM left free after the arena. A real Vita needs ~67 MiB of it for libcobalt/heap, ~23 MiB for vglInit and ~22 MiB for thread stacks (capped to 768 KiB, musl_pthread34.c); Vita3K counts none of the stacks */
#endif
#ifndef VB_VM_ARENA_MIN
#define VB_VM_ARENA_MIN (64u<<20)
#endif
#ifndef VB_VM_ARENA_BYTES
#define VB_VM_ARENA_BYTES (136u<<20) /* stage 35: newlib heap only grows to ~11 MiB (dog heap_arena), so 40 MiB moved from it to the arena; +32 MiB for GPU raster (50 MiB user RAM sat idle after vglInit) */
#endif
#include "../compat/posix_fs_stage32/musl_fs_abi.h"
#include "musl_vm33.h"
#include "stage33_bind.h"
#include <psp2/net/net.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <stdarg.h>
#define CAP (64u*1024u*1024u)
/* Stage 35: Chromium's malloc is newlib's. 24 MiB ran V8 out of memory on the
 * first JavaScript-heavy page (Wikipedia: "V8 javascript/process OOM" crash in
 * the renderer, img+0x2e764c0); 176 MiB of user memory is free at start. */
#ifndef VB_NEWLIB_HEAP_MB
#define VB_NEWLIB_HEAP_MB 24u
#endif
unsigned int _newlib_heap_size_user=VB_NEWLIB_HEAP_MB*1024u*1024u;
static int fd=-1;
static Elf32_Phdr ph[32];
static int np=0;
static uint8_t* img;
/* Lines are collected and written at most every 300 ms (and by the dog every
 * 2 s): on a real Vita each open+append+close of the card costs tens of ms. */
static char log_buf[32768];static int log_n=0;static int64_t log_at=0;
static pthread_mutex_t log_mu=PTHREAD_MUTEX_INITIALIZER;
static void logflush_locked(void){
 static int made=0;
 if(!log_n)return;
 if(!made){made=1;sceIoMkdir("ux0:data/vitabrowser",0777);}
 int f=sceIoOpen("ux0:data/vitabrowser/chromium27_stage35.log",SCE_O_WRONLY|SCE_O_CREAT|SCE_O_APPEND,0666);
 if(f>=0){sceIoWrite(f,log_buf,log_n);sceIoClose(f);}
 log_n=0;log_at=(int64_t)sceKernelGetProcessTimeWide();
}
static void logflush(void){pthread_mutex_lock(&log_mu);logflush_locked();pthread_mutex_unlock(&log_mu);}
static void logmsg(const char*format,...){
 char msg[240],line[340];va_list v;va_start(v,format);vsnprintf(msg,sizeof(msg),format,v);va_end(v);
 int64_t now=(int64_t)sceKernelGetProcessTimeWide();
 int n=snprintf(line,sizeof(line),"YTV_LIFECYCLE_CHROMIUM27_STAGE35 %s\n",msg);
 if(!strncmp(msg,"PASS",4)||!strncmp(msg,"START_EVENT",11))n=snprintf(line,sizeof(line),"YTV_LIFECYCLE_CHROMIUM27_STAGE35 %s t_ms=%u\n",msg,(unsigned)(now/1000));
 int now_flush=now-log_at>300000||!strncmp(msg,"DONE",4)||strstr(msg,"FAIL")||strstr(msg,"EXC")||strstr(msg,"TRAP")||strstr(msg,"STUCK");
 pthread_mutex_lock(&log_mu);
 if(log_n+n>(int)sizeof(log_buf))logflush_locked();
 memcpy(log_buf+log_n,line,n);log_n+=n;
 if(now_flush)logflush_locked();
 pthread_mutex_unlock(&log_mu);
}
static int readat(unsigned at,void*buf,unsigned count){
 if(sceIoLseek(fd,at,SCE_SEEK_SET)<0)return 0;
 unsigned char *p=(unsigned char*)buf;
 while(count){unsigned m=count<65536?count:65536;int got=sceIoRead(fd,p,m);
  if(got<=0||(unsigned)got>m)return 0;
  p+=got;
  count-=got;
 }
 return 1;
}
static int has(unsigned at,unsigned len,int writable){
 if((uint64_t)at+len>CAP)return 0;
 for(int i=0;i<np;i++){
  Elf32_Phdr*p=&ph[i];
  if(p->p_type==PT_LOAD && at>=p->p_vaddr &&
    (uint64_t)at+len<=(uint64_t)p->p_vaddr+p->p_memsz &&
    (!writable||(p->p_flags&PF_W)))return 1;
 }return 0;
}
typedef struct{unsigned n,relative,abs32,glob,jump,bad;}Counts;
static int scan(unsigned addr,unsigned bytes,unsigned symbols,Counts*c){
 if(!has(addr,bytes,0)||bytes%sizeof(Elf32_Rel))return 0;
 Elf32_Rel*tbl=(Elf32_Rel*)(img+addr);
 for(unsigned i=0;i<bytes/sizeof(Elf32_Rel);i++){
  unsigned t=ELF32_R_TYPE(tbl[i].r_info),s=ELF32_R_SYM(tbl[i].r_info);
  if(!has(tbl[i].r_offset,4,1)||(tbl[i].r_offset&3)){c->bad++;return 0;}
  if(t==23&&s==0)c->relative++;
  else if(t==2&&s<symbols)c->abs32++;
  else if(t==21&&s<symbols)c->glob++;
  else if(t==22&&s<symbols)c->jump++;
  else {c->bad++;return 0;}
  c->n++;
 }return 1;
}

/* Stage2: address calculations only, no external symbol is bound.
   All entries are validated before first write. Internal relocations
   are applied only inside the allocated NON-executable RW memory. */
typedef struct {
  unsigned int applied_relative,applied_abs32,applied_glob,applied_jump;
  unsigned int deferred_abs32,deferred_glob,deferred_jump;
  unsigned int unique_external,bad,checked;
  uint32_t computed_hash,stored_hash,deferred_hash;
} Stage2Stats;
static int stage2_process(uint32_t address,uint32_t bytes,uint32_t syma,
     uint32_t strtab,uint32_t strsz,uint32_t nsyms,int apply,Stage2Stats *st,
     uint32_t *external_name_offsets,unsigned *n_external_offsets) {
  if(!has(address,bytes,0)||bytes%sizeof(Elf32_Rel))return 0;
  const Elf32_Rel *table=(const Elf32_Rel*)(img+address);
  for(unsigned i=0;i<bytes/sizeof(Elf32_Rel);i++){
    const uint32_t offset=table[i].r_offset;
    const unsigned type=ELF32_R_TYPE(table[i].r_info);
    const unsigned index=ELF32_R_SYM(table[i].r_info);
    if(!has(offset,4,1)||(offset&3)) {st->bad++;return 0;}
    uint32_t *target=(uint32_t*)(img+offset);
    uint32_t addend=*target;
    uint32_t result=0;
    int deferred=0;
    Elf32_Sym symbol={0};
    if(type!=23){
      if(index>=nsyms || !has(syma+index*sizeof(Elf32_Sym),sizeof(Elf32_Sym),0)){
        st->bad++;return 0;
      }
      memcpy(&symbol,img+syma+index*sizeof(Elf32_Sym),sizeof(symbol));
      if(symbol.st_shndx==SHN_UNDEF){
        deferred=1;
        if(symbol.st_name>=strsz ||
           !has(strtab+symbol.st_name,1,0) ||
           !memchr(img+strtab+symbol.st_name,0,strsz-symbol.st_name)){
          st->bad++;return 0;
        }
        unsigned idx=0;
        while(idx<*n_external_offsets && external_name_offsets[idx]!=symbol.st_name)idx++;
        if(idx==*n_external_offsets){
          if(*n_external_offsets>=512){st->bad++;return 0;}
          external_name_offsets[(*n_external_offsets)++]=symbol.st_name;
        }
        if(type==2)st->deferred_abs32++;
        else if(type==21)st->deferred_glob++;
        else if(type==22)st->deferred_jump++;
        else{st->bad++;return 0;}
      } else {
        if(symbol.st_shndx!=SHN_ABS && !has(symbol.st_value,1,0)){
          st->bad++;return 0;
        }
        uintptr_t symbol_address=(symbol.st_shndx==SHN_ABS)?0:(uintptr_t)img;
        if(type==2){result=(uint32_t)(symbol_address+symbol.st_value+addend);st->applied_abs32++;}
        else if(type==21){result=(uint32_t)(symbol_address+symbol.st_value);st->applied_glob++;}
        else if(type==22){result=(uint32_t)(symbol_address+symbol.st_value);st->applied_jump++;}
        else{st->bad++;return 0;}
      }
    } else {
      if(index){st->bad++;return 0;}
      result=(uint32_t)((uintptr_t)img+addend);st->applied_relative++;
    }
    if(deferred){
      /* Unmodified external slot digest, independently checked before and after.
         External imports are never assigned even a placeholder address. */
      st->deferred_hash=(st->deferred_hash*33u)^(offset*17u)^addend;
    }
    if(!deferred){
      /* Stable hash on RVA+addend for the same image, verification is done
         separately by recomputing the full relocation formula before write. */
      st->computed_hash=(st->computed_hash*33u)^
         (result-(uint32_t)(uintptr_t)img)^(offset*17u);
      if(apply){
        *target=result;
        if(*target!=result){st->bad++;return 0;}
        st->stored_hash=(st->stored_hash*33u)^
          (*target-(uint32_t)(uintptr_t)img)^(offset*17u);
      }
    }
    st->checked++;
  }
  st->unique_external=*n_external_offsets;
  return 1;
}
static int stage2_link_internal(uint32_t rel,uint32_t relsz,uint32_t jmp,
    uint32_t jsz,uint32_t syma,uint32_t strtab,uint32_t strsz,unsigned symbols) {
  uint32_t extnames[512]={0};
  unsigned n_ext=0;
  Stage2Stats checked={0};
  int ok=stage2_process(rel,relsz,syma,strtab,strsz,symbols,0,&checked,extnames,&n_ext) &&
     stage2_process(jmp,jsz,syma,strtab,strsz,symbols,0,&checked,extnames,&n_ext);
  unsigned internal=checked.applied_relative+checked.applied_abs32+
     checked.applied_glob+checked.applied_jump;
  unsigned external=checked.deferred_abs32+checked.deferred_glob+checked.deferred_jump;
  logmsg("STAGE2_CHECK total=%u internal=%u external=%u unique=%u bad=%u",
      checked.checked,internal,external,checked.unique_external,checked.bad);
  logmsg("STAGE2_KINDS relative=%u abs_internal=%u glob_internal=%u jump_internal=%u abs_deferred=%u glob_deferred=%u jump_deferred=%u",
      checked.applied_relative,checked.applied_abs32,checked.applied_glob,
      checked.applied_jump,checked.deferred_abs32,checked.deferred_glob,checked.deferred_jump);
  if(!ok||checked.bad||checked.checked!=139262||internal!=138991||
      external!=271||checked.unique_external!=246 ||
      checked.applied_relative!=138596||checked.applied_glob!=2||
      checked.applied_jump!=393||checked.applied_abs32!=0||
      checked.deferred_abs32!=20||checked.deferred_glob!=12||checked.deferred_jump!=239){
    logmsg("FAIL stage2 dry-run bounds/types");
    return 0;
  }
  /* Apply only defined-symbol and R_RELATIVE relocations. External slots
     are deliberately not modified or treated as successfully resolved. */
  Stage2Stats applied={0};
  n_ext=0;
  memset(extnames,0,sizeof(extnames));
  ok=stage2_process(rel,relsz,syma,strtab,strsz,symbols,1,&applied,extnames,&n_ext) &&
     stage2_process(jmp,jsz,syma,strtab,strsz,symbols,1,&applied,extnames,&n_ext);
  logmsg("STAGE2_APPLIED internal=%u deferred=%u bad=%u hash_match=%u external_slots_intact=%u",
    applied.applied_relative+applied.applied_abs32+applied.applied_glob+applied.applied_jump,
    applied.deferred_abs32+applied.deferred_glob+applied.deferred_jump,
    applied.bad,applied.computed_hash==applied.stored_hash,
    checked.deferred_hash==applied.deferred_hash);
  if(!ok||applied.bad||applied.computed_hash!=applied.stored_hash ||
     checked.deferred_hash!=applied.deferred_hash ||
     applied.applied_relative!=checked.applied_relative ||
     applied.applied_glob!=checked.applied_glob ||
     applied.applied_jump!=checked.applied_jump ||
     applied.deferred_abs32!=checked.deferred_abs32 ||
     applied.deferred_glob!=checked.deferred_glob ||
     applied.deferred_jump!=checked.deferred_jump){
      logmsg("FAIL stage2 apply");
      return 0;
  }
  logmsg("PASS INTERNAL_RELOCS_138991 external_slots_271_UNRESOLVED executable=0 constructors=0");
  return 1;
}


static int stage4_rx_gate(void){
  /* Only a trusted two-instruction ARM function is executed. The
   * Cobalt image's constructors and entry points are NEVER called here.
   * Protection is applied only after the stage2 internal relocations. */
  uint32_t rx_start=0,rx_end=0,rx_count=0;
  for(int i=0;i<np;i++){
    Elf32_Phdr*p=&ph[i];
    if(p->p_type==PT_LOAD && (p->p_flags & PF_X)){
      ++rx_count;
      rx_start=p->p_vaddr & ~4095u;
      rx_end=(uint32_t)(((uint64_t)p->p_vaddr + p->p_memsz + 4095u)&~4095ull);
    }
  }
  logmsg("STAGE4_RX_LAYOUT rx_start=0x%08x rx_end=0x%08x bytes=%u segments=%u",
          rx_start,rx_end,rx_end-rx_start,rx_count);
  if(rx_count!=1||rx_start!=0x0073e000u||rx_end!=0x03d9c000u||
      rx_end>CAP||rx_start>=rx_end){
    logmsg("STAGE4_FAIL unexpected_text_layout");
    return 0;
  }
  /* Check the executable segment and a safe page completely outside all
   * segments. No patches are made inside the official Cobalt code. */
  const uint32_t stub_offset=0x0073c000u;
  if(has(stub_offset,4096,0) || has(stub_offset,4096,1)){
    logmsg("STAGE4_FAIL trusted_stub_overlaps_image");
    return 0;
  }
  const uint32_t instructions[2]={0xe3a0002au,0xe12fff1eu};/* mov r0,#42; bx lr */
  memcpy(img+stub_offset,instructions,sizeof(instructions));
  logmsg("STAGE4_RX_BEGIN chunks_1MiB");
  const uint32_t chunk=1024u*1024u;
  uint32_t done=0;
  while(done<rx_end-rx_start){
    uint32_t n=rx_end-rx_start-done;
    if(n>chunk)n=chunk;
    int rc=kuKernelMemProtect(img+rx_start+done,n,
                      KU_KERNEL_PROT_READ|KU_KERNEL_PROT_EXEC);
    if(rc<0){
      logmsg("STAGE4_RX_CHUNK_FAILED offset=0x%08x bytes=%u rc=0x%08x",
             rx_start+done,n,(unsigned)rc);
      return 0;
    }
    done+=n;
    if(done==n || (done%(8u*1024u*1024u))==0 || done==rx_end-rx_start)
      logmsg("STAGE4_RX_PROGRESS done=%u total=%u",done,rx_end-rx_start);
  }
  logmsg("STAGE4_RX_PROTECTED bytes=%u",done);
  for(uint32_t offset=0;offset<done;offset+=chunk){
    uint32_t n=done-offset;
    if(n>chunk)n=chunk;
    kuKernelFlushCaches(img+rx_start+offset,n);
  }
  logmsg("STAGE4_RX_FLUSHED");
  int pr=kuKernelMemProtect(img+stub_offset,4096,
              KU_KERNEL_PROT_READ|KU_KERNEL_PROT_EXEC);
  logmsg("STAGE4_TRUSTED_STUB_RX status=0x%08x",(unsigned)pr);
  if(pr<0)return 0;
  kuKernelFlushCaches(img+stub_offset,sizeof(instructions));
  int(*const known_arm)(void)=(int(*)(void))(uintptr_t)(img+stub_offset);
  logmsg("STAGE4_TRUSTED_ARM_CALL_BEGIN");
  int got=known_arm();
  logmsg("STAGE4_TRUSTED_ARM_RETURN value=%d",got);
  if(got!=42)return 0;
  /* Relocated writable BSS/data must remain writable.
   * Use first RW PT_LOAD only after RX is protected. */
  for(int i=0;i<np;i++){
    Elf32_Phdr*p=&ph[i];
    if(p->p_type!=PT_LOAD || !(p->p_flags & PF_W))continue;
    uint32_t at=(p->p_vaddr+3u)&~3u;
    if(!has(at,4,1))return 0;
    uint32_t *value=(uint32_t*)(img+at);
    uint32_t before=*value;
    *value=0x50414345u;
    int writable=(*value==0x50414345u);
    *value=before;
    logmsg("STAGE4_RW_SEGMENT intact=%d offset=0x%08x",writable,at);
    if(!writable)return 0;
    break;
  }
  vb_vm33_register_image(img,CAP,rx_start,rx_end);
  logmsg("STAGE35_IMAGE_MPROTECT_REGISTERED base=%p size=%u rx=0x%08x-0x%08x",img,CAP,rx_start,rx_end);
  logmsg("PASS STAGE4_RX_PROTECTION_AND_TRUSTED_ARM_EXEC no_Cobalt_code_executed=1");
  return 1;
}


static int stage5_cobalt_code_probe(void){
  /* Exported __aeabi_memcmp is a Cobalt 27 ARM symbol from dynsym:
   * st_value=0x03d28898, STT_FUNC, defined in .text.
   * It is a pure, three-argument compare; not a constructor.
   * No external imports are bound and the Chromium app is not started. */
  const uint32_t func_addr=0x03d28898u;
  if(!has(func_addr,4,0)){
    logmsg("STAGE5_FAIL symbol_not_in_PT_LOAD");
    return 0;
  }
  int (*cobalt_cmp)(const void*,const void*,unsigned) =
    (int(*)(const void*,const void*,unsigned))(uintptr_t)(img+func_addr);
  unsigned char left[16]={0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15};
  unsigned char right[16]={0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15};
  logmsg("STAGE5_COBALT_MEMCMP_ENTER symbol=0x%08x",func_addr);
  int equal=cobalt_cmp(left,right,sizeof(left));
  logmsg("STAGE5_COBALT_MEMCMP_EQUAL return=%d",equal);
  if(equal!=0){logmsg("STAGE5_FAIL identical compare");return 0;}
  right[7]^=0x3f;
  int changed=cobalt_cmp(left,right,sizeof(left));
  logmsg("STAGE5_COBALT_MEMCMP_DIFFERENT return=%d",changed);
  if(changed==0){logmsg("STAGE5_FAIL differing compare");return 0;}
  logmsg("PASS STAGE5_REAL_COBALT_ARM_CODE no_blink_no_ctors=1");
  return 1;
}


#include "../compat/errno_dns_stage26/stage26_tests.inc"
#include "../compat/posix_threads_stage27/stage27_tests.inc"
#include "../compat/proc_vm_stage28/stage28_tests.inc"
#include "../compat/signals_sched_stage29/stage29_tests.inc"
#include "../compat/starboard_core_stage30/stage30_tests.inc"
#include "../compat/posix_fs_stage32/stage32_tests.inc"
#include "stage33_tests.inc"
#include "stage34_tests.inc"
#include "stage32_ctors.inc"
#include "stage35_cmdline.inc"
#include "stage34_start.inc"
#include "stage35_gfx.inc"
extern const char*vb_pt_name_for_uid(SceUID);
#include "stage35_dog.inc"
#include "stage35_neon.inc"
#include "stage35_neon64_patch.inc"
#include "stage35_mirror.inc"
#include "stage35_shm_tracker_patch.inc"
#include "stage35_input.inc"
#include "stage35_ui.inc"
#include "stage35_jit.inc"

static int stage31_ctor_observe(void){
  /* This test links THIRTY-TWO import slots (twenty-six symbol names) with compiled Vita
   * adapters already tested in the isolated POSIX stage3.
   * All remaining imports are untouched and therefore not boot-ready. */
  uint32_t rel=0,relsz=0,jmp=0,jsz=0,syma=0,syment=0,strtab=0,strsz=0,ia=0,iasz=0;
  for(int i=0;i<np;i++){
    Elf32_Phdr *p=&ph[i];
    if(p->p_type!=PT_DYNAMIC)continue;
    if(!has(p->p_vaddr,p->p_filesz,0))return 0;
    Elf32_Dyn*d=(Elf32_Dyn*)(img+p->p_vaddr);
    for(unsigned j=0;j<p->p_filesz/sizeof(Elf32_Dyn);j++){
      unsigned v=d[j].d_un.d_val;
      switch(d[j].d_tag){
        case DT_REL:rel=v;break;case DT_RELSZ:relsz=v;break;
        case DT_JMPREL:jmp=v;break;case DT_PLTRELSZ:jsz=v;break;
        case DT_SYMTAB:syma=v;break;case DT_SYMENT:syment=v;break;
        case DT_STRTAB:strtab=v;break;case DT_STRSZ:strsz=v;break;
        case DT_INIT_ARRAY:ia=v;break;case DT_INIT_ARRAYSZ:iasz=v;break;
        default:break;
      }
      if(d[j].d_tag==DT_NULL)break;
    }
  }
  if(!rel||!relsz||!jmp||!jsz||!syma||!strtab||!strsz||
      syment!=sizeof(Elf32_Sym)||!has(strtab,strsz,0))return 0;
  unsigned linked=0,unresolved=0,weak=0,trapped=0;
  uint32_t fcntl_abs_slot=0,fcntl_abs_addend=0;
  const uint32_t starts[2]={rel,jmp};
  const uint32_t sizes[2]={relsz,jsz};
  memset(bind_slots,0,sizeof(bind_slots));
  for(unsigned t=0;t<2;t++){
    if(!has(starts[t],sizes[t],0))return 0;
    const Elf32_Rel*table=(const Elf32_Rel*)(img+starts[t]);
    for(unsigned k=0;k<sizes[t]/sizeof(Elf32_Rel);k++){
      unsigned symidx=ELF32_R_SYM(table[k].r_info);
      unsigned type=ELF32_R_TYPE(table[k].r_info);
      if(type!=R_ARM_ABS32 && type!=R_ARM_GLOB_DAT && type!=R_ARM_JUMP_SLOT)continue;
      if(symidx>=1385 || !has(syma+symidx*sizeof(Elf32_Sym),sizeof(Elf32_Sym),0))return 0;
      const Elf32_Sym*sym=(const Elf32_Sym*)(img+syma+symidx*sizeof(Elf32_Sym));
      if(sym->st_shndx!=SHN_UNDEF)continue;
      if(sym->st_name>=strsz || !has(strtab+sym->st_name,1,0))return 0;
      const char* name=(const char*)(img+strtab+sym->st_name);
      if(!memchr(name,0,strsz-sym->st_name))return 0;
      int bi=bind_index(name);
      if(bi<0){
        unresolved++;
        if(ELF32_ST_BIND(sym->st_info)==STB_WEAK)weak++;
        /* stage 31: named trap, never a silent success */
        int ti=vb_trap_index(name);
        if(ti<0||!has(table[k].r_offset,4,1))return 0;
        uint32_t*tslot=(uint32_t*)(img+table[k].r_offset);
        uint32_t tv=(uint32_t)(uintptr_t)vb_trap_fns[ti];
        if(type==R_ARM_ABS32)tv+=*tslot;
        *tslot=tv;trapped++;
        continue;
      }
      if(!has(table[k].r_offset,4,1))return 0;
      uint32_t*slot=(uint32_t*)(img+table[k].r_offset);
      const uint32_t original=*slot;
      uint32_t value=(uint32_t)bind_table[bi].native;
      /* names also bound by GLOB_DAT (seen earlier, in .rel.dyn) keep the plain
         address so both slots stay the same function */
      if(type==R_ARM_JUMP_SLOT&&strncmp(name,"kSb",3)!=0&&!bind_slots[bi].glob){
        /* stage 32: route the call through the tracer stub of this import */
        int ti=vb_trace_slot(bind_table[bi].name,value);
        if(ti<0)return 0;
        value=(uint32_t)(uintptr_t)vb_trace_fns[ti];
      }
      if(type==R_ARM_ABS32){
        value+=original;
        if(strcmp(name,"fcntl")==0){fcntl_abs_slot=table[k].r_offset;fcntl_abs_addend=original;}
        /* stage 32: fchown is referenced only by address (ABS32, addend 0);
           such a slot holds the plain function pointer and can be called.
           A later JUMP_SLOT of the same name takes precedence. */
        if(original==0&&!bind_slots[bi].jump)bind_slots[bi].jump=table[k].r_offset;
      }
      if(type==R_ARM_JUMP_SLOT)bind_slots[bi].jump=table[k].r_offset;
      if(type==R_ARM_GLOB_DAT)bind_slots[bi].glob=table[k].r_offset;
      *slot=value;
      if(*slot!=value)return 0;
      bind_slots[bi].count++;
      linked++;
    }
  }
  unsigned symbols_bound=0,missing_jump=0;
  for(unsigned i=0;i<BIND_COUNT;i++){
    if(bind_slots[i].count)symbols_bound++;
    if(strncmp(bind_table[i].name,"kSb",3)==0){if(!bind_slots[i].glob)missing_jump++;}
    else if(!bind_slots[i].jump)missing_jump++;
  }
  logmsg("STAGE31_BINDS bound=%u symbols=%u pending=%u weak_pending=%u missing_jump=%u trapped_slots=%u trap_names=%d",
         linked,symbols_bound,unresolved,weak,missing_jump,trapped,vb_trap_count);
  if(trapped!=17||vb_trap_count!=17) /* 42 - 5 audio sink - 5 microphone - 15 player */{logmsg("STAGE32_FAIL traps");return 0;}
  if(linked!=254 || symbols_bound!=229 || unresolved!=17 || weak!=0 || missing_jump ||
     !fcntl_abs_slot || !bind_slots[bind_index("__clock_gettime64")].glob){
    logmsg("STAGE32_FAIL count expected_254_slots_229_symbols");
    return 0;
  }
  const uint32_t clock_slot=SLOT("clock_gettime"),tid_slot=SLOT("gettid");
  const uint32_t mmap_slot=SLOT("mmap"),mprotect_slot=SLOT("mprotect"),munmap_slot=SLOT("munmap");
  const uint32_t eventfd_slot=SLOT("eventfd"),epoll_create_slot=SLOT("epoll_create1");
  const uint32_t epoll_ctl_slot=SLOT("epoll_ctl"),epoll_wait_slot=SLOT("epoll_wait");
  const uint32_t read_slot=SLOT("read"),write_slot=SLOT("write"),close_slot=SLOT("close");
  const uint32_t socket_slot=SLOT("socket"),bind_slot=SLOT("bind"),sendto_slot=SLOT("sendto");
  const uint32_t getsockname_slot=SLOT("getsockname"),listen_slot=SLOT("listen");
  const uint32_t connect_slot=SLOT("connect"),accept_slot=SLOT("accept"),recv_slot=SLOT("recv");
  const uint32_t peer_slot=SLOT("getpeername"),fcntl_slot=SLOT("fcntl");
  const uint32_t setsockopt_slot=SLOT("setsockopt"),getsockopt_slot=SLOT("getsockopt");
  const uint32_t shutdown_slot=SLOT("shutdown"),send_slot=SLOT("send");
  /* Invoke through the actual Cobalt REL_PLT slot, proving the mapped
   * function is ABI-callable. This still does not invoke Cobalt constructors. */
  typedef int(*Clock)(int,vb_musl_timespec*);
  typedef int(*Tid)(void);
  Clock call_clock=(Clock)(uintptr_t)*(uint32_t*)(img+clock_slot);
  Tid call_tid=(Tid)(uintptr_t)*(uint32_t*)(img+tid_slot);
  vb_musl_timespec ts={0};
  int rc=call_clock(VB_MUSL_CLOCK_MONOTONIC,&ts);
  int id=call_tid();
  logmsg("STAGE6_DISPATCH clock_rc=%d clock_nsec=%d tid=%d",rc,ts.tv_nsec,id);
  if(rc!=0 || ts.tv_nsec<0 || ts.tv_nsec>=1000000000 || id<=0)return 0;
  typedef void*(*VmMap)(void*,size_t,int,int,int,int64_t);
  typedef int(*VmProtect)(void*,size_t,int);
  typedef int(*VmUnmap)(void*,size_t);
  VmMap call_map=(VmMap)(uintptr_t)*(uint32_t*)(img+mmap_slot);
  VmProtect call_protect=(VmProtect)(uintptr_t)*(uint32_t*)(img+mprotect_slot);
  VmUnmap call_unmap=(VmUnmap)(uintptr_t)*(uint32_t*)(img+munmap_slot);
  void *area=call_map(NULL,65536,VB_PROT_READ|VB_PROT_WRITE,VB_MAP_PRIVATE|VB_MAP_ANONYMOUS,-1,0);
  logmsg("STAGE8_MMAP area=%p",area);
  if(area==VB_MAP_FAILED)return 0;
  unsigned char *bytes=(unsigned char*)area;
  bytes[0]=0x4au;
  int observed=(int)bytes[0];
  int protect=call_protect(area,4096,VB_PROT_READ|VB_PROT_WRITE);
  int unmap=call_unmap(area,65536);
  logmsg("STAGE8_VM_DISPATCH first=0x%02x protect=%d unmap=%d",observed,protect,unmap);
  if(observed!=0x4a || protect!=0 || unmap!=0)return 0;
  typedef int(*Eventfd)(unsigned int,int);
  typedef int(*EpollCreate)(int);
  typedef int(*EpollCtl)(int,int,int,const vb_musl_epoll_event*);
  typedef int(*EpollWait)(int,vb_musl_epoll_event*,int,int);
  Eventfd create_eventfd=(Eventfd)(uintptr_t)*(uint32_t*)(img+eventfd_slot);
  EpollCreate create_epoll=(EpollCreate)(uintptr_t)*(uint32_t*)(img+epoll_create_slot);
  EpollCtl control_epoll=(EpollCtl)(uintptr_t)*(uint32_t*)(img+epoll_ctl_slot);
  EpollWait wait_epoll=(EpollWait)(uintptr_t)*(uint32_t*)(img+epoll_wait_slot);
  int fd=create_eventfd(0,VB_EFD_NONBLOCK|VB_EFD_CLOEXEC);
  if(fd<0){logmsg("STAGE11_FAIL eventfd_create");return 0;}
  int ep=create_epoll(VB_EPOLL_CLOEXEC);
  if(ep<0){vb_posix_eventfd_close(fd);logmsg("STAGE11_FAIL epoll_create");return 0;}
  vb_musl_epoll_event interest={0},events={0};
  interest.events=VB_EPOLLIN;
  uint64_t marker=0xAABBCCDD12345678ull;
  memcpy((unsigned char*)&interest+4,&marker,8);
  int ctl=control_epoll(ep,VB_EPOLL_CTL_ADD,fd,&interest);
  uint64_t quantity=17,received=0;
  int wr=vb_posix_eventfd_write(fd,&quantity,8);
  int ready=wait_epoll(ep,&events,1,50);
  uint64_t seen=0;memcpy(&seen,(unsigned char*)&events+4,8);
  int rd=vb_posix_eventfd_read(fd,&received,8);
  int cleared=wait_epoll(ep,&events,1,0);
  logmsg("STAGE11_EVENT_DISPATCH fd=%d epfd=%d ctl=%d wr=%d ready=%d rd=%d count=%llu cleared=%d data_ok=%d",
         fd,ep,ctl,wr,ready,rd,(unsigned long long)received,cleared,seen==marker);
  int closed_poll=vb_posix_epoll_close(ep);
  int closed_fd=vb_posix_eventfd_close(fd);
  if(ctl!=0 || wr!=8 || ready!=1 || rd!=8 || received!=17 || seen!=marker ||
     cleared!=0 || closed_poll!=0 || closed_fd!=0)return 0;
  typedef ssize_t(*FdRead)(int,void*,size_t);
  typedef ssize_t(*FdWrite)(int,const void*,size_t);
  typedef int(*FdClose)(int);
  FdRead read_fd=(FdRead)(uintptr_t)*(uint32_t*)(img+read_slot);
  FdWrite write_fd=(FdWrite)(uintptr_t)*(uint32_t*)(img+write_slot);
  FdClose close_fd=(FdClose)(uintptr_t)*(uint32_t*)(img+close_slot);
  int ev=create_eventfd(0,VB_EFD_NONBLOCK);
  uint64_t amount=31,readback=0;
  ssize_t event_write=-1,event_read=-1;
  int event_close=-1;
  if(ev>=0){
    event_write=write_fd(ev,&amount,sizeof(amount));
    event_read=read_fd(ev,&readback,sizeof(readback));
    event_close=close_fd(ev);
  }
  int appfile=open("app0:fd-fixture.txt",O_RDONLY);
  char contents[80]={0};
  ssize_t file_read=-1;int file_close=-1;
  if(appfile>=0){
    file_read=read_fd(appfile,contents,sizeof(contents)-1);
    file_close=close_fd(appfile);
  }
  logmsg("STAGE13_FD_DISPATCH efd_write=%d efd_read=%d value=%llu efd_close=%d file_read=%d file_close=%d",
      (int)event_write,(int)event_read,(unsigned long long)readback,event_close,(int)file_read,file_close);
  const char*expected="VitaBrowser FD test fixture stage12\\n";
  if(event_write!=8 || event_read!=8 || readback!=31 || event_close!=0 ||
     file_read!=(ssize_t)strlen(expected) ||
     memcmp(contents,expected,(size_t)file_read)!=0 || file_close!=0)return 0;
  typedef int(*NetSocket)(int,int,int);
  typedef int(*NetBind)(int,const vb_musl_sockaddr_in*,unsigned);
  typedef int(*NetSendto)(int,const void*,size_t,int,const vb_musl_sockaddr_in*,unsigned);
  typedef int(*NetGetsockname)(int,vb_musl_sockaddr_in*,unsigned*);
  NetSocket make_socket=(NetSocket)(uintptr_t)*(uint32_t*)(img+socket_slot);
  NetBind bind_socket=(NetBind)(uintptr_t)*(uint32_t*)(img+bind_slot);
  NetSendto send_socket=(NetSendto)(uintptr_t)*(uint32_t*)(img+sendto_slot);
  NetGetsockname name_socket=(NetGetsockname)(uintptr_t)*(uint32_t*)(img+getsockname_slot);
  int server=make_socket(VB_AF_INET,VB_SOCK_DGRAM,VB_UDP);
  int client=make_socket(VB_AF_INET,VB_SOCK_DGRAM,VB_UDP);
  if(server<0 || client<0){
    logmsg("STAGE16_FAIL socket_create server=%d client=%d",server,client);
    return 0;
  }
  vb_musl_sockaddr_in addr={0};
  addr.family=VB_AF_INET;
  addr.port_be=sceNetHtons(0);
  sceNetInetPton(SCE_NET_AF_INET,"127.0.0.1",&addr.address_be);
  int bound=bind_socket(server,&addr,sizeof(addr));
  unsigned len=sizeof(addr);
  int named=name_socket(server,&addr,&len);
  const char payload[]="VitaBrowser ARM27 UDP bridge";
  int sent=(bound==0 && named==0 && addr.port_be) ?
      send_socket(client,payload,sizeof(payload),0,&addr,sizeof(addr)):-1;
  char result[64]={0};
  int sock_received=sent==(int)sizeof(payload)?
    vb_net_recvfrom(server,result,sizeof(result),0,NULL,NULL):-1;
  /* One native socket and one virtual eventfd, observed through the
   * same four POSIX imports patched into the Cobalt library image. */
  int mix_ep=create_epoll(0);
  int mix_efd=create_eventfd(0,VB_EFD_NONBLOCK);
  if(mix_ep<0||mix_efd<0){logmsg("STAGE18_FAIL mixed creation");return 0;}
  vb_musl_epoll_event event_interest={0},socket_interest={0},wake[4]={{0}};
  const uint64_t event_tag=0xFE12345600ABC001ULL;
  const uint64_t socket_tag=0xFE12345600ABC002ULL;
  event_interest.events=VB_EPOLLIN;
  socket_interest.events=VB_EPOLLIN;
  memcpy((unsigned char*)&event_interest+4,&event_tag,8);
  memcpy((unsigned char*)&socket_interest+4,&socket_tag,8);
  int adde=control_epoll(mix_ep,VB_EPOLL_CTL_ADD,mix_efd,&event_interest);
  int adds=control_epoll(mix_ep,VB_EPOLL_CTL_ADD,server,&socket_interest);
  uint64_t signal=23,drained_signal=0;
  int signed_evt=vb_posix_eventfd_write(mix_efd,&signal,8);
  int sendagain=send_socket(client,payload,sizeof(payload),0,&addr,sizeof(addr));
  int mixed_count=wait_epoll(mix_ep,wake,4,1200);
  int matched_event=0,matched_socket=0;
  for(int k=0;k<mixed_count;k++){
    uint64_t tag=0;memcpy(&tag,(unsigned char*)&wake[k]+4,8);
    if(tag==event_tag && (wake[k].events&VB_EPOLLIN))matched_event++;
    if(tag==socket_tag && (wake[k].events&VB_EPOLLIN))matched_socket++;
  }
  int drained_efd=vb_posix_eventfd_read(mix_efd,&drained_signal,8);
  char second_packet[64]={0};
  int drained_packet=vb_net_recvfrom(server,second_packet,sizeof(second_packet),0,NULL,NULL);
  int closed_epoll=vb_posix_epoll_close(mix_ep);
  int closed_event=vb_posix_eventfd_close(mix_efd);
  int closed_client=close_fd(client),closed_server=close_fd(server);
  int terminated=vb_net_finish();
  logmsg("STAGE18_MIXED_DISPATCH n=%d event=%d socket=%d counter=%llu recv=%d close=%d/%d epoll=%d eventfd=%d term=%d",
    mixed_count,matched_event,matched_socket,(unsigned long long)drained_signal,
    drained_packet,closed_client,closed_server,closed_epoll,closed_event,terminated);
  if(bound!=0 || named!=0 || sent!=(int)sizeof(payload) ||
     sock_received!=(int)sizeof(payload) || memcmp(result,payload,sizeof(payload))!=0 ||
     adde!=0 || adds!=0 || signed_evt!=8 || sendagain!=(int)sizeof(payload) ||
     mixed_count!=2 || matched_event!=1 || matched_socket!=1 ||
     drained_efd!=8 || drained_signal!=23 || drained_packet!=(int)sizeof(payload) ||
     memcmp(second_packet,payload,sizeof(payload))!=0 ||
     closed_epoll!=0 || closed_event!=0 || closed_client!=0 ||
     closed_server!=0 || terminated!=0)return 0;
  logmsg("PASS STAGE18_MIXED_EPOLL_21_SLOTS continuing_to_tcp");
  /* TCP, via patched symbols in the Cobalt image. This test uses no
     external endpoint. All sockets are loopback IPv4. */
  typedef int(*NetListen)(int,int);
  typedef int(*NetConnect)(int,const vb_musl_sockaddr_in*,unsigned);
  typedef int(*NetAccept)(int,vb_musl_sockaddr_in*,unsigned*);
  typedef int(*NetRecv)(int,void*,size_t,int);
  typedef int(*NetGetpeer)(int,vb_musl_sockaddr_in*,unsigned*);
  NetListen listen_tcp=(NetListen)(uintptr_t)*(uint32_t*)(img+listen_slot);
  NetConnect connect_tcp=(NetConnect)(uintptr_t)*(uint32_t*)(img+connect_slot);
  NetAccept accept_tcp=(NetAccept)(uintptr_t)*(uint32_t*)(img+accept_slot);
  NetRecv recv_tcp=(NetRecv)(uintptr_t)*(uint32_t*)(img+recv_slot);
  NetGetpeer getpeer_tcp=(NetGetpeer)(uintptr_t)*(uint32_t*)(img+peer_slot);
  int tcp_server=make_socket(VB_AF_INET,VB_SOCK_STREAM,VB_TCP);
  int tcp_client=make_socket(VB_AF_INET,VB_SOCK_STREAM,VB_TCP);
  if(tcp_server<0 || tcp_client<0){
    logmsg("STAGE20_FAIL socket_TCP %d %d",tcp_server,tcp_client);
    return 0;
  }
  vb_musl_sockaddr_in tcp_addr={0};tcp_addr.family=VB_AF_INET;
  sceNetInetPton(SCE_NET_AF_INET,"127.0.0.1",&tcp_addr.address_be);
  int tcp_bind=bind_socket(tcp_server,&tcp_addr,sizeof(tcp_addr));
  unsigned addrsize=sizeof(tcp_addr);
  int tcp_name=name_socket(tcp_server,&tcp_addr,&addrsize);
  int tcp_listen=listen_tcp(tcp_server,2);
  int tcp_ep=create_epoll(0);
  int tcp_efd=create_eventfd(0,VB_EFD_NONBLOCK);
  vb_musl_epoll_event watch_server={0},watch_event={0},tcp_ready[4]={{0}};
  watch_server.events=VB_EPOLLIN;watch_event.events=VB_EPOLLIN;
  uint64_t server_tag=0xFA10102030405060ull;
  uint64_t counter_tag=0xFB10102030405060ull;
  memcpy((unsigned char*)&watch_server+4,&server_tag,8);
  memcpy((unsigned char*)&watch_event+4,&counter_tag,8);
  int reg_tcp=control_epoll(tcp_ep,VB_EPOLL_CTL_ADD,tcp_server,&watch_server);
  int reg_counter=control_epoll(tcp_ep,VB_EPOLL_CTL_ADD,tcp_efd,&watch_event);
  uint64_t signal_tcp=37,read_tcp_signal=0;
  int write_counter=write_fd(tcp_efd,&signal_tcp,8);
  int tcp_connected=connect_tcp(tcp_client,&tcp_addr,sizeof(tcp_addr));
  int tcp_count=wait_epoll(tcp_ep,tcp_ready,4,1000);
  int seen_server=0,seen_counter=0;
  for(int j=0;j<tcp_count;j++){
    uint64_t tag=0;memcpy(&tag,(unsigned char*)&tcp_ready[j]+4,8);
    if(tag==server_tag && (tcp_ready[j].events&VB_EPOLLIN))seen_server++;
    if(tag==counter_tag && (tcp_ready[j].events&VB_EPOLLIN))seen_counter++;
  }
  vb_musl_sockaddr_in remote={0};unsigned remotesize=sizeof(remote);
  int accepted=(tcp_connected==0 && seen_server>0) ?
    accept_tcp(tcp_server,&remote,&remotesize):-1;
  const char request[]="VitaBrowser TCP stage20";
  const char response[]="TCP response from Vita";
  char packet[96]={0},answer[96]={0};
  int tcp_written=(accepted>=0)?write_fd(tcp_client,request,sizeof(request)):-1;
  int tcp_received=(tcp_written==(int)sizeof(request))?
    recv_tcp(accepted,packet,sizeof(packet),0):-1;
  int tcp_reply=(accepted>=0)?write_fd(accepted,response,sizeof(response)):-1;
  int tcp_read=(tcp_reply==(int)sizeof(response))?
    read_fd(tcp_client,answer,sizeof(answer)):-1;
  vb_musl_sockaddr_in peer={0};unsigned peerlen=sizeof(peer);
  int peer_result=getpeer_tcp(tcp_client,&peer,&peerlen);
  int eventdrain=read_fd(tcp_efd,&read_tcp_signal,8);
  int tcp_ep_closed=close_fd(tcp_ep);
  int tcp_efd_closed=close_fd(tcp_efd);
  int accepted_closed=accepted>=0?close_fd(accepted):-1;
  int client_closed=close_fd(tcp_client);
  int server_closed=close_fd(tcp_server);
  int tcp_terminated=vb_net_finish();
  logmsg("STAGE20_TCP_DISPATCH bind=%d name=%d listen=%d reg=%d/%d connect=%d n=%d server=%d eventfd=%d accept=%d write=%d recv=%d reply=%d read=%d peer=%d signal=%llu closes=%d/%d/%d/%d/%d term=%d",
    tcp_bind,tcp_name,tcp_listen,reg_tcp,reg_counter,tcp_connected,tcp_count,
    seen_server,seen_counter,accepted,tcp_written,tcp_received,tcp_reply,tcp_read,
    peer_result,(unsigned long long)read_tcp_signal,
    tcp_ep_closed,tcp_efd_closed,accepted_closed,client_closed,server_closed,tcp_terminated);
  if(tcp_bind!=0 || tcp_name!=0 || tcp_listen!=0 || reg_tcp!=0 || reg_counter!=0 ||
     write_counter!=8 || tcp_connected!=0 || tcp_count!=2 ||
     seen_server!=1 || seen_counter!=1 || accepted<0 ||
     tcp_written!=(int)sizeof(request) || tcp_received!=(int)sizeof(request) ||
     memcmp(packet,request,sizeof(request))!=0 ||
     tcp_reply!=(int)sizeof(response) || tcp_read!=(int)sizeof(response) ||
     memcmp(answer,response,sizeof(response))!=0 ||
     peer_result!=0 || peer.family!=VB_AF_INET ||
     peer.port_be!=tcp_addr.port_be || eventdrain!=8 || read_tcp_signal!=37 ||
     tcp_ep_closed!=0 || tcp_efd_closed!=0 || accepted_closed!=0 ||
     client_closed!=0 || server_closed!=0 || tcp_terminated!=0)return 0;
  logmsg("PASS STAGE20_TCP_SMOKE continuing_to_fcntl");
  {
  typedef int(*MuslFcntl)(int,int,...);
  MuslFcntl via_import=(MuslFcntl)(uintptr_t)*(uint32_t*)(img+fcntl_slot);
  uint32_t fcntl_abs_value=*(uint32_t*)(img+fcntl_abs_slot);
  logmsg("STAGE23_FCNTL_RELOCS jump=0x%08x abs=0x%08x addend=0x%08x",
    (uint32_t)(uintptr_t)via_import,fcntl_abs_value,fcntl_abs_addend);
  if(fcntl_abs_value!=(uint32_t)(uintptr_t)&vb_t32_fcntl+fcntl_abs_addend) {
    logmsg("STAGE23_FAIL fcntl_abs_relocation_mismatch");return 0;
  }
  int f_socket=make_socket(VB_AF_INET,VB_SOCK_DGRAM,VB_UDP);
  int f_event=create_eventfd(0,VB_EFD_NONBLOCK|VB_EFD_CLOEXEC);
  if(f_socket<0||f_event<0){logmsg("STAGE23_FAIL create_handles %d %d",f_socket,f_event);return 0;}
  int initial=via_import(f_socket,VB_MUSL_F_GETFL);
  int set=via_import(f_socket,VB_MUSL_F_SETFL,VB_MUSL_O_RDWR|VB_MUSL_O_NONBLOCK);
  int changed=via_import(f_socket,VB_MUSL_F_GETFL);
  int clear=via_import(f_socket,VB_MUSL_F_SETFL,VB_MUSL_O_RDWR);
  int cleared=via_import(f_socket,VB_MUSL_F_GETFL);
  int eflags=via_import(f_event,VB_MUSL_F_GETFL);
  int eclo=via_import(f_event,VB_MUSL_F_GETFD);
  int change_clo=via_import(f_event,VB_MUSL_F_SETFD,0);
  int changed_clo=via_import(f_event,VB_MUSL_F_GETFD);
  int closed_event=close_fd(f_event);
  int closed_sock=close_fd(f_socket);
  int terminated=vb_net_finish();
  logmsg("STAGE23_FCNTL_DISPATCH sock_initial=%d set=%d changed=%d clear=%d cleared=%d eflags=%d eclo=%d setfd=%d clo=%d closes=%d/%d net_term=%d",
   initial,set,changed,clear,cleared,eflags,eclo,change_clo,changed_clo,
   closed_event,closed_sock,terminated);
  if(initial!=VB_MUSL_O_RDWR || set!=0 ||
     (changed&VB_MUSL_O_NONBLOCK)==0 || clear!=0 || cleared!=VB_MUSL_O_RDWR ||
     (eflags&VB_MUSL_O_NONBLOCK)==0 || eclo!=VB_MUSL_FD_CLOEXEC ||
     change_clo!=0 || changed_clo!=0 || closed_event!=0 || closed_sock!=0 ||
     terminated!=0)return 0;
  logmsg("PASS STAGE23_FCNTL_SMOKE continuing_to_sockopt");
  typedef int(*SockSet)(int,int,int,const void*,unsigned);
  typedef int(*SockGet)(int,int,int,void*,unsigned*);
  typedef int(*SockShutdown)(int,int);
  typedef int(*SockSend)(int,const void*,size_t,int);
  SockSet call_set=(SockSet)(uintptr_t)*(uint32_t*)(img+setsockopt_slot);
  SockGet call_get=(SockGet)(uintptr_t)*(uint32_t*)(img+getsockopt_slot);
  SockShutdown call_shutdown=(SockShutdown)(uintptr_t)*(uint32_t*)(img+shutdown_slot);
  SockSend call_send=(SockSend)(uintptr_t)*(uint32_t*)(img+send_slot);
  int srv2=make_socket(VB_AF_INET,VB_SOCK_STREAM,VB_TCP);
  int cli2=make_socket(VB_AF_INET,VB_SOCK_STREAM,VB_TCP);
  if(srv2<0||cli2<0){logmsg("STAGE25_FAIL socket_creat");return 0;}
  int enable=1,found=0;unsigned optlen=sizeof(found);
  int reuse_set=call_set(srv2,VB_SOL_SOCKET,VB_SO_REUSEADDR,&enable,sizeof(enable));
  int reuse_get=call_get(srv2,VB_SOL_SOCKET,VB_SO_REUSEADDR,&found,&optlen);
  vb_musl_sockaddr_in local2={0};local2.family=VB_AF_INET;
  sceNetInetPton(SCE_NET_AF_INET,"127.0.0.1",&local2.address_be);
  int bind2=bind_socket(srv2,&local2,sizeof(local2));
  unsigned loclen=sizeof(local2);
  int named2=name_socket(srv2,&local2,&loclen);
  int listen2=listen_tcp(srv2,2);
  int connected2=connect_tcp(cli2,&local2,sizeof(local2));
  vb_musl_sockaddr_in from2={0};unsigned fromlen=sizeof(from2);
  int accepted2=connected2==0?accept_tcp(srv2,&from2,&fromlen):-1;
  int delay_set=call_set(cli2,VB_TCP,VB_TCP_NODELAY,&enable,sizeof(enable));
  int delay_value=0;unsigned delay_len=sizeof(delay_value);
  int delay_get=call_get(cli2,VB_TCP,VB_TCP_NODELAY,&delay_value,&delay_len);
  const char hello[]="VitaBrowser stage25 socket bridge";
  int written2=accepted2>=0?call_send(cli2,hello,sizeof(hello),0):-1;
  char readback2[80]={0};
  int read2=written2==(int)sizeof(hello)?
     recv_tcp(accepted2,readback2,sizeof(readback2),0):-1;
  int shutdown2=call_shutdown(cli2,1);
  int socktype=0;unsigned typelen=sizeof(socktype);
  int type_get=call_get(srv2,VB_SOL_SOCKET,VB_SO_TYPE,&socktype,&typelen);
  int closed2=accepted2>=0?close_fd(accepted2):-1;
  int closedcli=close_fd(cli2),closedsrv=close_fd(srv2);
  int term2=vb_net_finish();
  logmsg("STAGE25_SOCKETOPTS_DISPATCH reuse=%d/%d(%d) bind=%d name=%d listen=%d connect=%d accept=%d nodelay=%d/%d(%d) write=%d recv=%d shutdown=%d type=%d(%d) close=%d/%d/%d term=%d",
   reuse_set,reuse_get,found,bind2,named2,listen2,connected2,accepted2,
   delay_set,delay_get,delay_value,written2,read2,shutdown2,type_get,socktype,
   closed2,closedcli,closedsrv,term2);
  if(reuse_set!=0||reuse_get!=0||found!=1||bind2!=0||named2!=0||
     listen2!=0||connected2!=0||accepted2<0||
     delay_set!=0||delay_get!=0||delay_value!=1||delay_len!=sizeof(int)||
     written2!=(int)sizeof(hello)||read2!=(int)sizeof(hello)||
     memcmp(readback2,hello,sizeof(hello))!=0||shutdown2!=0||
     type_get!=0||socktype!=VB_SOCK_STREAM||
     closed2!=0||closedcli!=0||closedsrv!=0||term2!=0){logmsg("STAGE25_FAIL sockopt_regression delay_len=%u",delay_len);return 0;}
  logmsg("PASS STAGE25_REGRESSION_THROUGH_THUNKS");
  }
  /* 20/12: the runtime regression suites proved themselves on hardware; running
     them at every start costs seconds (DNS timeouts, thousands of card
     operations). -DVB_SELFTESTS=1 runs them again. */
#ifndef VB_SELFTESTS
#define VB_SELFTESTS 0
#endif
  if(VB_SELFTESTS){
  if(!stage26_tests())return 0;
  logmsg("PASS STAGE26_REGRESSION");
  if(!stage27_tests())return 0;
  logmsg("PASS STAGE27_REGRESSION");
  if(!stage28_tests())return 0;
  logmsg("PASS STAGE28_REGRESSION");
  if(!stage29_tests())return 0;
  logmsg("PASS STAGE29_REGRESSION");
  }
  {
    const Elf32_Phdr*ex=NULL;
    for(int i=0;i<np;i++)if(ph[i].p_type==0x70000001)ex=&ph[i]; /* PT_ARM_EXIDX */
    if(!ex||!has(ex->p_vaddr,ex->p_memsz,0)){logmsg("STAGE30_FAIL no_exidx");return 0;}
    vb_sb_register_module(img,CAP,img+ex->p_vaddr,(int)(ex->p_memsz/8),img+syma,1385,(const char*)(img+strtab),strsz);
    logmsg("STAGE30_MODULE exidx=0x%x entries=%u dynsym=0x%x",ex->p_vaddr,ex->p_memsz/8,syma);
  }
  if(VB_SELFTESTS){
  if(!stage30_tests())return 0;
  logmsg("PASS STAGE30_REGRESSION traps_installed=52");
  if(!stage32_tests())return 0;
  logmsg("PASS STAGE32_FILESYSTEM 43_slots_34_symbols");
  if(!stage33_tests())return 0;
  logmsg("PASS STAGE33_VM_ARENA");
  if(!stage34_tests())return 0;
  logmsg("PASS STAGE34_SHM");
  }else{vb_sb_set_posix_paths(1);logmsg("PASS SELFTESTS_SKIPPED");} /* stage32_tests sets the paths too */
  if(!stage34_abi_fixups())return 0;
  logmsg("PASS STAGE34_IO_EPOLL16");
  int outcome=-1;
  int ctors=stage31_constructors(ia,iasz,&outcome);
  logmsg("STAGE31_CTORS completed=%d of=%u outcome=%s trap_hits=%d",ctors,iasz/4,
    outcome==0?"all_completed":outcome==1?"trapped":"table_error",vb_trap_hits);
  if(outcome==2)return 0;
  if(outcome!=0)return 1;
  if(!stage35_storage_selftest())return 0;
  logmsg("PASS STAGE35_STORAGE");
  vb_gl_missing_hook=stage35_gl_missing;
  if(!stage35_gfx_selftest())return 0;
  logmsg("PASS STAGE35_GPU_SELFTEST");
  stage35_gl_snapshot();vb_trace_dump_extra=stage35_gl_dump;stage35_start_gl_monitor();stage35_start_dog();
  int started=stage34_start_engine(syma,strtab,strsz,1385);
  stage35_gl_dump();
  logmsg("STAGE35_ENGINE_START %s egl_queries=%u gles_queries=%u windows_created=%d",started?"start_event_returned":"not_returned",(unsigned)vb_gfx35_egl_queries,(unsigned)vb_gfx35_gles_queries,vb_gfx35_windows_created);
  return 1;
}

static int probe(void){
 fd=sceIoOpen("app0:libcobalt.so",SCE_O_RDONLY,0);
 if(fd<0){logmsg("FAIL no_libcobalt=0x%x",(unsigned)fd);return 2;}
 int success=0;
 int64_t len=sceIoLseek(fd,0,SCE_SEEK_END);
 Elf32_Ehdr h={0};
 if(len!=65767540||!readat(0,&h,sizeof(h)) ||
    memcmp(h.e_ident,ELFMAG,4)!=0||h.e_ident[EI_CLASS]!=ELFCLASS32||
    h.e_machine!=EM_ARM||h.e_type!=ET_DYN||
    h.e_phentsize!=sizeof(Elf32_Phdr)||!h.e_phnum||h.e_phnum>32){
  logmsg("FAIL header bytes=%lld",(long long)len);goto cleanup;
 }
 np=h.e_phnum;
 if(!readat(h.e_phoff,ph,np*sizeof(Elf32_Phdr))){logmsg("FAIL phdr");goto cleanup;}
 unsigned loads=0,rx=0,end=0;
 for(int i=0;i<np;i++){
  Elf32_Phdr*p=&ph[i];if(p->p_type!=PT_LOAD)continue;
  if(p->p_filesz>p->p_memsz||(uint64_t)p->p_offset+p->p_filesz>(uint64_t)len ||
     (uint64_t)p->p_vaddr+p->p_memsz>CAP){logmsg("FAIL PT_LOAD");goto cleanup;}
  loads++;if(p->p_flags&PF_X)rx++;
  if(p->p_vaddr+p->p_memsz>end)end=p->p_vaddr+p->p_memsz;
 }
 if(loads!=4||rx!=1||h.e_shentsize!=sizeof(Elf32_Shdr)){
  logmsg("FAIL layout loads=%u rx=%u",loads,rx);goto cleanup;
 }
 unsigned syms=0;
 for(int i=0;i<h.e_shnum;i++){
  Elf32_Shdr sh;
  if(!readat(h.e_shoff+i*sizeof(sh),&sh,sizeof(sh)))break;
  if(sh.sh_type==SHT_DYNSYM&&sh.sh_entsize==sizeof(Elf32_Sym))syms=sh.sh_size/sizeof(Elf32_Sym);
 }
 logmsg("ELF_OK bytes=%lld span=%u symbols=%u",(long long)len,end,syms);
 if(!syms)goto cleanup;
 SceKernelFreeMemorySizeInfo fi={0};fi.size=sizeof(fi);
 if(sceKernelGetFreeMemorySize(&fi)>=0)logmsg("FREE_BEFORE user=%u cdram=%u",
  (unsigned)fi.size_user,(unsigned)fi.size_cdram);
 SceUID mem=sceKernelAllocMemBlock("VitaBrowser27Preflight",SCE_KERNEL_MEMBLOCK_TYPE_USER_RW,CAP,NULL);
 if(mem<0){logmsg("FAIL ALLOC_64MiB error=0x%08x",(unsigned)mem);goto cleanup;}
 void* ptr=0;
 if(sceKernelGetMemBlockBase(mem,&ptr)<0||!ptr){logmsg("FAIL base");goto release;}
 img=(uint8_t*)ptr;
 logmsg("ALLOC_64MiB_OK bytes=%u",CAP);
 for(int i=0;i<np;i++){
  Elf32_Phdr*p=&ph[i];if(p->p_type!=PT_LOAD)continue;
  if(!readat(p->p_offset,img+p->p_vaddr,p->p_filesz)){
   logmsg("FAIL read_seg %d",i);goto release;
  }
  if(p->p_filesz<p->p_memsz)memset(img+p->p_vaddr+p->p_filesz,0,p->p_memsz-p->p_filesz);
 }
 logmsg("SEGMENTS_LOADED count=4 executable=0");
 unsigned rel=0,relsz=0,jmp=0,jsz=0,syma=0,syment=0,strtab=0,strsz=0;
 for(int i=0;i<np;i++){
  Elf32_Phdr*p=&ph[i];if(p->p_type!=PT_DYNAMIC)continue;
  if(!has(p->p_vaddr,p->p_filesz,0))goto release;
  Elf32_Dyn *d=(Elf32_Dyn*)(img+p->p_vaddr);
  for(unsigned j=0;j<p->p_filesz/sizeof(*d);j++){
   unsigned v=d[j].d_un.d_val;
   switch(d[j].d_tag){
    case DT_REL:rel=v;break;case DT_RELSZ:relsz=v;break;
    case DT_JMPREL:jmp=v;break;case DT_PLTRELSZ:jsz=v;break;
    case DT_SYMTAB:syma=v;break;case DT_SYMENT:syment=v;break;
    case DT_STRTAB:strtab=v;break;case DT_STRSZ:strsz=v;break;
    default:break;
   }
   if(d[j].d_tag==DT_NULL)break;
  }
 }
 if(!rel||!relsz||!jmp||!jsz||!syma||syment!=sizeof(Elf32_Sym)||
  !strtab||!strsz||!has(strtab,strsz,0)||!has(syma,syms*sizeof(Elf32_Sym),0)){
  logmsg("FAIL dynamic");goto release;
 }
 Counts c={0};
 int ok=scan(rel,relsz,syms,&c)&&scan(jmp,jsz,syms,&c);
 logmsg("RELOCS total=%u relative=%u abs=%u glob=%u jump=%u bad=%u",
  c.n,c.relative,c.abs32,c.glob,c.jump,c.bad);
 if(ok&&c.n==139262&&c.relative==138596&&c.abs32==20&&c.glob==14&&c.jump==632){
  if(stage2_link_internal(rel,relsz,jmp,jsz,syma,strtab,strsz,syms)) {
    stage35_mirror_selftest();stage35_shm_tracker_patch(img);stage35_gldebug_patch(img);stage35_popup_patch(img);stage35_popupw_patch(img);stage35_ui_init();stage35_start_url_patch(img);
    if(!stage35_neon64_patch(img,0x0073ef80u,0x03d98b78u,end,CAP))logmsg("NEON64_PATCH_INCOMPLETE");
    if(!stage35_vraddhn_patch(img,0x0073ef80u,0x03d98b78u))logmsg("VRADDHN_PATCH_INCOMPLETE");
    stage35_textinput_hook(img);
    stage35_v8_flush_patch(img);
    stage35_ui_hooks(img);
    if(stage4_rx_gate()){
      logmsg("PASS STAGE4 all_checkpoints_ok=1");
      if(stage5_cobalt_code_probe()){
        logmsg("PASS STAGE5 all_checkpoints_ok=1");
        if(stage31_ctor_observe()){
          success=1;
          logmsg("PASS STAGE34 harness_completed=1");
        }
      }
    }
  }
 }else logmsg("FAIL audit");
release:
 if(vb_ctor_ran){
  /* Cobalt code ran: its statics/threads may reference the image. Keep it
     mapped; process exit reclaims it. */
  logmsg("IMAGE_KEPT constructors_ran=1");
  sceIoClose(fd);fd=-1;return success?0:1;
 }
 vb_sb_unregister_module();
 img=0;
 int free_result=sceKernelFreeMemBlock(mem);
 logmsg("MEMBLOCK_FREE rc=0x%08x",(unsigned)free_result);
 sceKernelDelayThread(100000);
 if(sceKernelGetFreeMemorySize(&fi)>=0)logmsg("FREE_AFTER user=%u",(unsigned)fi.size_user);
cleanup:
 sceIoClose(fd);fd=-1;return success?0:1;
}
int main(void){
 logmsg("START v35 254 slots + 17 named traps; constructors, GPU self-test, then SbEventHandle(Start)");
 /* 20/12: the app never asked for the fast clocks; a homebrew starts lower */
 {int a0=scePowerGetArmClockFrequency(),b0=scePowerGetBusClockFrequency(),g0=scePowerGetGpuClockFrequency();
  int r1=scePowerSetArmClockFrequency(444),r2=scePowerSetBusClockFrequency(222),r3=scePowerSetGpuClockFrequency(222),r4=scePowerSetGpuXbarClockFrequency(166);
  logmsg("CLOCKS before=%d/%d/%d after=%d/%d/%d rc=%x,%x,%x,%x",a0,b0,g0,scePowerGetArmClockFrequency(),scePowerGetBusClockFrequency(),scePowerGetGpuClockFrequency(),r1,r2,r3,r4);}
 logmsg("PROC_INIT rc=%d",vb_proc_init());
 logmsg("SCHED_INIT rc=%d rt_low=%d",vb_sched_init(),vb_sched_rt_low());
 logmsg("SB_INIT rc=%d",vb_sb_init());
 logmsg("FS_INIT rc=%d",vb_fs_init());
 /* The arena size was tuned in Vita3K, where 96 MiB of user RAM stay free
  * after it. A real Vita has ~18 MiB less user RAM, and with the full arena
  * Cobalt could not create its IO thread (FATAL Failed to start
  * BrowserThread:IO). Shrink the arena so the same 96 MiB stay free. */
 /* Test only (VB_HW_BALLAST=1): Vita3K has ~18 MiB more user RAM before
  * the arena and its vglInit takes ~6 MiB less than a real Vita (hardware
  * logs 2026-11-26). Hold that RAM so emulator runs see hardware budgets. */
#if VB_HW_BALLAST
 {SceUID b=sceKernelAllocMemBlock("VB_HwBallast1",SCE_KERNEL_MEMBLOCK_TYPE_USER_RW,18u<<20,NULL);
  logmsg("HW_BALLAST stage=pre_arena bytes=%u uid=0x%x",18u<<20,(unsigned)b);}
#endif
 uint32_t arena_bytes=VB_VM_ARENA_BYTES;
 {SceKernelFreeMemorySizeInfo f0={0};f0.size=sizeof(f0);sceKernelGetFreeMemorySize(&f0);
  uint32_t fr=(uint32_t)f0.size_user;
  if(fr<VB_VM_RESERVE_AFTER+VB_VM_ARENA_MIN)arena_bytes=VB_VM_ARENA_MIN;
  else if(fr-VB_VM_RESERVE_AFTER<arena_bytes)arena_bytes=(fr-VB_VM_RESERVE_AFTER)&~0x1FFFFFu;
  logmsg("VM_SIZE free_user_before=%u arena=%u default=%u",fr,arena_bytes,(unsigned)VB_VM_ARENA_BYTES);}
 {int vr=vb_vm33_init(arena_bytes);vb_vm33_stats vs;vb_vm33_get_stats(&vs);
  SceKernelFreeMemorySizeInfo vf={0};vf.size=sizeof(vf);sceKernelGetFreeMemorySize(&vf);
  logmsg("VM_INIT rc=%d base=0x%08x size=%u aligned_alloc=%d free_user_after=%u",vr,vs.base,vs.size,vs.aligned_alloc,(unsigned)vf.size_user);}
 int r=probe();logmsg("DONE rc=%d",r);
 sceKernelDelayThread(2000000);return r;
}
