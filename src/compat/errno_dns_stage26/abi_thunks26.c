/* Stage 26: errno-translating entry points patched into Cobalt import slots.
 * Each thunk keeps the exact musl ARM prototype, calls the tested adapter
 * and, only when the adapter reports failure, publishes the newlib errno
 * converted to Linux numbering into the cell returned by __errno_location.
 * Successful calls leave errno untouched (POSIX semantics). */
#include "abi_thunks26.h"
#include "musl_errno_abi.h"
#include "musl_net26.h"
#include "musl_dns.h"
#include "../posix_stage3/musl_time_abi.h"
#include "../posix_stage3/musl_thread_abi.h"
#include "../vm_stage7/musl_vm_abi.h"
#include "../fcntl_stage22/eventfd_epoll.h"
#include "../fcntl_stage22/fcntl_abi.h"
#include "../fd_stage12/fd_dispatch.h"
#include <stdarg.h>

#define FAIL_INT(expr) do{int r_=(expr);if(r_<0)vb_musl_errno_publish();return r_;}while(0)
#define FAIL_SSZ(expr) do{ssize_t r_=(expr);if(r_<0)vb_musl_errno_publish();return r_;}while(0)

int vb_t_clock_gettime(int id,vb_musl_timespec*ts){FAIL_INT(vb_abi_wrap_clock_gettime(id,ts));}
int vb_t_gettid(void){return vb_abi_wrap_gettid();}
void*vb_t_mmap(void*h,size_t n,int prot,int flags,int fd,int64_t off){
  void*p=vb_abi_wrap_mmap(h,n,prot,flags,fd,off);
  if(p==VB_MAP_FAILED)vb_musl_errno_publish();
  return p;
}
int vb_t_mprotect(void*p,size_t n,int prot){FAIL_INT(vb_posix_mprotect(p,n,prot));}
int vb_t_munmap(void*p,size_t n){FAIL_INT(vb_posix_munmap(p,n));}
int vb_t_eventfd(unsigned v,int f){FAIL_INT(vb_posix_eventfd(v,f));}
int vb_t_epoll_create1(int f){FAIL_INT(vb_posix_epoll_create1(f));}
int vb_t_epoll_ctl(int e,int op,int fd,const vb_musl_epoll_event*ev){FAIL_INT(vb_posix_epoll_ctl(e,op,fd,ev));}
int vb_t_epoll_wait(int e,vb_musl_epoll_event*ev,int n,int ms){FAIL_INT(vb_posix_epoll_wait(e,ev,n,ms));}
ssize_t vb_t_read(int fd,void*b,size_t n){FAIL_SSZ(vb_fd_read(fd,b,n));}
ssize_t vb_t_write(int fd,const void*b,size_t n){FAIL_SSZ(vb_fd_write(fd,b,n));}
int vb_t_close(int fd){FAIL_INT(vb_fd_close(fd));}
int vb_t_socket(int a,int t,int p){FAIL_INT(vb_net_socket(a,t,p));}
int vb_t_bind(int fd,const vb_musl_sockaddr_in*a,unsigned l){FAIL_INT(vb_net_bind(fd,a,l));}
int vb_t_sendto(int fd,const void*d,size_t n,int f,const vb_musl_sockaddr_in*a,unsigned l){FAIL_INT(vb_net_sendto(fd,d,n,f,a,l));}
int vb_t_getsockname(int fd,vb_musl_sockaddr_in*a,unsigned*l){FAIL_INT(vb_net_getsockname(fd,a,l));}
int vb_t_listen(int fd,int b){FAIL_INT(vb_net_listen(fd,b));}
int vb_t_connect(int fd,const vb_musl_sockaddr_in*a,unsigned l){FAIL_INT(vb_net_connect(fd,a,l));}
int vb_t_accept(int fd,vb_musl_sockaddr_in*a,unsigned*l){FAIL_INT(vb_net_accept(fd,a,l));}
int vb_t_recv(int fd,void*d,size_t n,int f){FAIL_INT(vb_net_recv(fd,d,n,f));}
int vb_t_getpeername(int fd,vb_musl_sockaddr_in*a,unsigned*l){FAIL_INT(vb_net_getpeername(fd,a,l));}
int vb_t_setsockopt(int fd,int lv,int op,const void*v,unsigned l){FAIL_INT(vb_net_setsockopt(fd,lv,op,v,l));}
int vb_t_getsockopt(int fd,int lv,int op,void*v,unsigned*l){FAIL_INT(vb_net_getsockopt(fd,lv,op,v,l));}
int vb_t_shutdown(int fd,int h){FAIL_INT(vb_net_shutdown(fd,h));}
int vb_t_send(int fd,const void*d,size_t n,int f){FAIL_INT(vb_net_send(fd,d,n,f));}
int vb_t_socketpair(int d,int t,int p,int sv[2]){FAIL_INT(vb_net_socketpair(d,t,p,sv));}
/* Every supported fcntl command takes no argument or one int; reading the
 * third AAPCS register when absent is harmless and the value is ignored. */
int vb_t_fcntl(int fd,int cmd,...){
  va_list ap;va_start(ap,cmd);int arg=va_arg(ap,int);va_end(ap);
  int r=(cmd==VB_MUSL_F_SETFL||cmd==VB_MUSL_F_SETFD)?vb_abi_wrap_fcntl(fd,cmd,arg):vb_abi_wrap_fcntl(fd,cmd);
  if(r<0)vb_musl_errno_publish();
  return r;
}
int vb_t_getaddrinfo(const char*n,const char*s,const vb_musl_addrinfo*h,vb_musl_addrinfo**r){
  int rc=vb_musl_getaddrinfo(n,s,h,r);
  if(rc==VB_EAI_SYSTEM)vb_musl_errno_publish();
  return rc;
}
