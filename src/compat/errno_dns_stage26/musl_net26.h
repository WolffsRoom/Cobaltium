#ifndef VITABROWSER_MUSL_NET26_H
#define VITABROWSER_MUSL_NET26_H
/* Stage 26 network ABI: stage24 API plus real SceNet error translation,
 * SO_ERROR, SOCK_NONBLOCK/SOCK_CLOEXEC, connected UDP and socketpair. */
#include "../socketopts_stage24/musl_net_opts.h"
#ifdef __cplusplus
extern "C"{
#endif
#define VB_AF_UNIX 1
#define VB_AF_INET6 10
#define VB_SOCK_NONBLOCK 04000
#define VB_SOCK_CLOEXEC 02000000
/* AF_UNIX/SOCK_STREAM pair emulated with a verified IPv4 loopback TCP pair.
 * SOCK_DGRAM/SEQPACKET pairs fail with EOPNOTSUPP (not emulated). */
int vb_net_socketpair(int domain,int type,int protocol,int sv[2]);
/* Number of open virtual sockets (leak checks in tests). */
int vb_net_open_count(void);
#ifdef __cplusplus
}
#endif
#endif
