#ifndef VITABROWSER_MUSL_VM_H
#define VITABROWSER_MUSL_VM_H
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
#define VB_PROT_NONE 0
#define VB_PROT_READ 1
#define VB_PROT_WRITE 2
#define VB_PROT_EXEC 4
#define VB_MAP_PRIVATE 2
#define VB_MAP_FIXED 0x10
#define VB_MAP_ANONYMOUS 0x20
#define VB_MAP_FAILED ((void*)(intptr_t)-1)
/* Cobalt 27's ARM musl off_t is signed 64-bit. */
void* vb_abi_wrap_mmap(void* hint,size_t len,int prot,int flags,int fd,int64_t off);
int vb_posix_mprotect(void*ptr,size_t len,int prot);
int vb_posix_munmap(void*ptr,size_t len);
#ifdef __cplusplus
}
#endif
#endif
