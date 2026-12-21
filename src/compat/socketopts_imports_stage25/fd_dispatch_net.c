#include "../fd_stage12/fd_dispatch.h"
#include "../fcntl_stage22/eventfd_epoll.h"
#include "../socketopts_stage24/musl_net_opts.h"
#include <unistd.h>
#include <errno.h>
/* Virtual ranges used by the companion eventfd subsystem. */
#define FD_EVENT_MIN 0x400000
#define FD_EPOLL_MIN 0x500000
#define FD_RESERVED_MAX 0x600000
ssize_t vb_fd_read(int fd,void*buf,size_t len) {
 if(fd>=FD_EVENT_MIN && fd<FD_EPOLL_MIN)
   return vb_posix_eventfd_read(fd,buf,len);
 if(fd>=0x100000 && fd<0x200000)return vb_net_recv(fd,buf,len,0);
 if(fd<0 || fd>=FD_EPOLL_MIN){errno=EBADF;return -1;}
 return read(fd,buf,len);
}
ssize_t vb_fd_write(int fd,const void*buf,size_t len) {
 if(fd>=FD_EVENT_MIN && fd<FD_EPOLL_MIN)
   return vb_posix_eventfd_write(fd,buf,len);
 if(fd>=0x100000 && fd<0x200000)return vb_net_send(fd,buf,len,0);
 if(fd<0 || fd>=FD_EPOLL_MIN){errno=EBADF;return -1;}
 return write(fd,buf,len);
}
int vb_fd_close(int fd){
 if(fd>=0x100000 && fd<0x200000)return vb_net_close(fd);
 if(fd>=FD_EVENT_MIN && fd<FD_EPOLL_MIN)return vb_posix_eventfd_close(fd);
 if(fd>=FD_EPOLL_MIN && fd<FD_RESERVED_MAX)return vb_posix_epoll_close(fd);
 if(fd<0 || fd>=FD_RESERVED_MAX){errno=EBADF;return -1;}
 return close(fd);
}
