#ifndef VITABROWSER_MUSL_NET_H
#define VITABROWSER_MUSL_NET_H
#include <stdint.h>
#include <stddef.h>
#ifdef __cplusplus
extern "C"{
#endif
typedef struct {
 uint16_t family;
 uint16_t port_be;
 uint32_t address_be;
 uint8_t zero[8];
} vb_musl_sockaddr_in;
_Static_assert(sizeof(vb_musl_sockaddr_in)==16,"Linux/musl ARM sockaddr_in is 16 bytes");
#define VB_AF_INET 2
#define VB_SOCK_DGRAM 2
#define VB_SOCK_STREAM 1
#define VB_UDP 17
#define VB_TCP 6
int vb_net_init(void);
int vb_net_finish(void);
int vb_net_socket(int family,int type,int protocol);
int vb_net_bind(int fd,const vb_musl_sockaddr_in*addr,unsigned addrlen);
int vb_net_getsockname(int fd,vb_musl_sockaddr_in*addr,unsigned*addrlen);
int vb_net_sendto(int fd,const void*data,size_t len,int flags,
                  const vb_musl_sockaddr_in*to,unsigned tolen);
int vb_net_recvfrom(int fd,void*data,size_t len,int flags,
                    vb_musl_sockaddr_in*from,unsigned*fromlen);
int vb_net_listen(int fd,int backlog);
int vb_net_connect(int fd,const vb_musl_sockaddr_in*addr,unsigned addrlen);
int vb_net_accept(int fd,vb_musl_sockaddr_in*addr,unsigned*addrlen);
int vb_net_send(int fd,const void*data,size_t len,int flags);
int vb_net_recv(int fd,void*data,size_t len,int flags);
int vb_net_getpeername(int fd,vb_musl_sockaddr_in*addr,unsigned*addrlen);
int vb_net_close(int fd);
int vb_net_native_handle(int fd);
int vb_net_set_nonblocking(int fd,int enabled);
int vb_net_get_nonblocking(int fd);
/* Linux/musl ARM SOL_SOCKET=1; SceNet uses 0xFFFF.
   Only selected integer options are supported. */
#define VB_SOL_SOCKET 1
#define VB_SO_REUSEADDR 2
#define VB_SO_TYPE 3
#define VB_SO_ERROR 4
#define VB_SO_BROADCAST 6
#define VB_SO_SNDBUF 7
#define VB_SO_RCVBUF 8
#define VB_SO_KEEPALIVE 9
#define VB_TCP_NODELAY 1
int vb_net_setsockopt(int fd,int level,int option,const void*val,unsigned len);
int vb_net_getsockopt(int fd,int level,int option,void*val,unsigned*len);
int vb_net_shutdown(int fd,int how);

#ifdef __cplusplus
}
#endif
#endif
