#ifndef VITABROWSER_MUSL_VM33_H
#define VITABROWSER_MUSL_VM33_H
/* Stage 35: anonymous private RWX pages in the arena for V8's JIT (see musl_vm33.c) */
#ifndef VB_JIT_RWX
#define VB_JIT_RWX 1
#endif
/* Stage 33: virtual memory for Cobalt 27 inside a fixed arena.
 *
 * The Vita has no overcommit and no user-mode "reserve without commit", so
 * address space and RAM are the same thing here. One memblock (the arena) is
 * allocated at start-up; mmap/mprotect/munmap manage it per 4 KiB page:
 *  - PROT_NONE reservations (what PartitionAlloc asks for), later committed
 *    with mprotect(RW) and decommitted with mprotect(NONE)/madvise(DONTNEED);
 *  - the address hint is honoured when that range is free, and otherwise its
 *    alignment (up to 2 MiB) is kept, so aligned super pages come back aligned;
 *  - MAP_FIXED and MAP_FIXED_NOREPLACE inside the arena;
 *  - munmap of any page range (partial unmaps, trimming of the ends);
 *  - private mappings of files from the stage 32 filesystem (copy-in);
 *  - W^X: write+exec is refused, read+exec flushes the caches.
 * Page protection is applied with kuKernelMemProtect, so PROT_NONE and
 * unmapped pages fault on access. Every mapping is zero-filled (anonymous)
 * or filled from the file. Requests beyond the arena fail with ENOMEM. */
#include <stddef.h>
#include <stdint.h>
#include "../vm_stage7/musl_vm_abi.h"
#ifdef __cplusplus
extern "C" {
#endif
#define VB_MAP_SHARED 1
#define VB_MAP_NORESERVE 0x4000
#define VB_MAP_FIXED_NOREPLACE 0x100000
#define VB_MADV_FREE 8
typedef struct{
  uint32_t base,size,pages;
  uint32_t mapped_pages,none_pages,exec_pages;
  uint32_t largest_free_pages;
  uint32_t peak_mapped_pages;
  int aligned_alloc; /* 1 if the 2 MiB alignment request was honoured by SceSysmem */
}vb_vm33_stats;
int vb_vm33_init(uint32_t bytes);   /* allocate the arena (once) */
void vb_vm33_get_stats(vb_vm33_stats*s);
int vb_vm33_contains(const void*p,size_t len);
int vb_vm_owned(const void*p,size_t len); /* arena or v0.14 spill block */
void vb_vm33_register_image(void*base,uint32_t size,uint32_t rx_start,uint32_t rx_end);
/* Same entry points as stage 7/28 (replace musl_vm28.c in the build). */
void*vb_abi_wrap_mmap(void*hint,size_t len,int prot,int flags,int fd,int64_t off);
int vb_posix_mprotect(void*ptr,size_t len,int prot);
int vb_posix_munmap(void*ptr,size_t len);
int vb_vm_range_mapped(void*addr,size_t len);
/* Zero-fills mapped pages (madvise DONTNEED/FREE); pages keep their protection. */
int vb_vm33_zero(void*addr,size_t len);
/* madvise import thunk (Linux errno in the musl cell). */
int vb_t33_madvise(void*addr,size_t len,int advice);
/* Stage 34: /dev/shm shared regions (live objects, first maps, reused views). */
void vb_vm34_shm_stats(uint32_t*live,uint32_t*maps,uint32_t*reuses);
#ifdef __cplusplus
}
#endif
#endif
