#ifndef VITABROWSER_ABI_THUNKS26_H
#define VITABROWSER_ABI_THUNKS26_H
#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>
#include "../posix_stage3/musl_time_abi.h"
#include "../fcntl_stage22/eventfd_epoll.h"
#include "musl_net26.h"
#include "musl_dns.h"
int vb_t_clock_gettime(int id,vb_musl_timespec*ts);
int vb_t_gettid(void);
void*vb_t_mmap(void*h,size_t n,int prot,int flags,int fd,int64_t off);
int vb_t_mprotect(void*p,size_t n,int prot);
int vb_t_munmap(void*p,size_t n);
int vb_t_eventfd(unsigned v,int f);
int vb_t_epoll_create1(int f);
int vb_t_epoll_ctl(int e,int op,int fd,const vb_musl_epoll_event*ev);
int vb_t_epoll_wait(int e,vb_musl_epoll_event*ev,int n,int ms);
ssize_t vb_t_read(int fd,void*b,size_t n);
ssize_t vb_t_write(int fd,const void*b,size_t n);
int vb_t_close(int fd);
int vb_t_socket(int a,int t,int p);
int vb_t_bind(int fd,const vb_musl_sockaddr_in*a,unsigned l);
int vb_t_sendto(int fd,const void*d,size_t n,int f,const vb_musl_sockaddr_in*a,unsigned l);
int vb_t_getsockname(int fd,vb_musl_sockaddr_in*a,unsigned*l);
int vb_t_listen(int fd,int b);
int vb_t_connect(int fd,const vb_musl_sockaddr_in*a,unsigned l);
int vb_t_accept(int fd,vb_musl_sockaddr_in*a,unsigned*l);
int vb_t_recv(int fd,void*d,size_t n,int f);
int vb_t_getpeername(int fd,vb_musl_sockaddr_in*a,unsigned*l);
int vb_t_setsockopt(int fd,int lv,int op,const void*v,unsigned l);
int vb_t_getsockopt(int fd,int lv,int op,void*v,unsigned*l);
int vb_t_shutdown(int fd,int h);
int vb_t_send(int fd,const void*d,size_t n,int f);
int vb_t_socketpair(int d,int t,int p,int sv[2]);
int vb_t_fcntl(int fd,int cmd,...);
int vb_t_getaddrinfo(const char*n,const char*s,const vb_musl_addrinfo*h,vb_musl_addrinfo**r);
#endif
