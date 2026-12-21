#ifndef VITABROWSER_MUSL_DNS_H
#define VITABROWSER_MUSL_DNS_H
/* Stage 26: getaddrinfo/freeaddrinfo/gai_strerror with the musl ARM ABI
 * (layout from starboard_layer_posix_socket_abi_wrappers.h, Cobalt 27).
 * IPv4 only: SceNet has no IPv6, so AF_INET6 requests fail with
 * EAI_FAMILY instead of returning fabricated addresses. */
#include <stdint.h>
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
#define VB_AI_PASSIVE 0x01
#define VB_AI_CANONNAME 0x02
#define VB_AI_NUMERICHOST 0x04
#define VB_AI_V4MAPPED 0x08
#define VB_AI_ALL 0x10
#define VB_AI_ADDRCONFIG 0x20
#define VB_AI_NUMERICSERV 0x400
#define VB_EAI_BADFLAGS -1
#define VB_EAI_NONAME -2
#define VB_EAI_AGAIN -3
#define VB_EAI_FAIL -4
#define VB_EAI_NODATA -5
#define VB_EAI_FAMILY -6
#define VB_EAI_SOCKTYPE -7
#define VB_EAI_SERVICE -8
#define VB_EAI_MEMORY -10
#define VB_EAI_SYSTEM -11
#define VB_EAI_OVERFLOW -12
typedef struct vb_musl_addrinfo {
  int32_t ai_flags;
  int32_t ai_family;
  int32_t ai_socktype;
  int32_t ai_protocol;
  uint32_t ai_addrlen;
  void *ai_addr;
  char *ai_canonname;
  struct vb_musl_addrinfo *ai_next;
} vb_musl_addrinfo;
_Static_assert(sizeof(vb_musl_addrinfo)==32,"musl ARM addrinfo is 32 bytes");
_Static_assert(offsetof(vb_musl_addrinfo,ai_addr)==20,"ai_addr offset");
_Static_assert(offsetof(vb_musl_addrinfo,ai_next)==28,"ai_next offset");
int vb_musl_getaddrinfo(const char*node,const char*service,
                        const vb_musl_addrinfo*hints,vb_musl_addrinfo**res);
void vb_musl_freeaddrinfo(vb_musl_addrinfo*ai);
const char*vb_musl_gai_strerror(int code);
/* Diagnostics: SceNet resolver code of the last DNS lookup (0 if none). */
int vb_musl_dns_last_native(void);
#ifdef __cplusplus
}
#endif
#endif
