/* Cobalt27 POSIX fcntl wrapper. Real operations; unsupported commands
 * fail explicitly. Vita socket NBIO via sceNetSetsockopt is tested.
 * EFD descriptor flags are local metadata; process exec is unsupported.
 */
#include "fcntl_abi.h"
#include "eventfd_epoll.h"
#include "musl_net_nb.h"
#include <fcntl.h>
#include <errno.h>
#include <stdarg.h>
#define SOCK_BEGIN 0x100000
#define SOCK_END   0x200000
#define EFD_BEGIN  0x400000
#define EFD_END    0x500000
#define EPO_BEGIN  0x500000
#define EPO_END    0x600000

int vb_abi_wrap_fcntl(int fd,int cmd,...){
 int arg=0;
 if(cmd==VB_MUSL_F_SETFL || cmd==VB_MUSL_F_SETFD){
   va_list ap;va_start(ap,cmd);arg=va_arg(ap,int);va_end(ap);
 }
 if(fd<0){errno=EBADF;return -1;}
 if(fd>=SOCK_BEGIN && fd<SOCK_END){
   if(cmd==VB_MUSL_F_GETFL){
     int nb=vb_net_get_nonblocking(fd);
     return nb<0?-1:(VB_MUSL_O_RDWR|(nb?VB_MUSL_O_NONBLOCK:0));
   }
   if(cmd==VB_MUSL_F_SETFL){
     if(arg & ~(VB_MUSL_O_ACCMODE|VB_MUSL_O_NONBLOCK)){
       errno=ENOTSUP;return -1;
     }
     return vb_net_set_nonblocking(fd,(arg&VB_MUSL_O_NONBLOCK)!=0);
   }
   errno=ENOTSUP;return -1;
 }
 if(fd>=EFD_BEGIN && fd<EFD_END){
   if(cmd==VB_MUSL_F_GETFL){
     int nb=vb_eventfd_get_status(fd);
     return nb<0?-1:(VB_MUSL_O_RDWR|(nb?VB_MUSL_O_NONBLOCK:0));
   }
   if(cmd==VB_MUSL_F_SETFL){
     if(arg & ~(VB_MUSL_O_ACCMODE|VB_MUSL_O_NONBLOCK)){
       errno=ENOTSUP;return -1;
     }
     return vb_eventfd_set_nonblocking(fd,(arg&VB_MUSL_O_NONBLOCK)!=0);
   }
   if(cmd==VB_MUSL_F_GETFD)return vb_eventfd_get_cloexec(fd);
   if(cmd==VB_MUSL_F_SETFD){
     if(arg&~VB_MUSL_FD_CLOEXEC){errno=EINVAL;return -1;}
     return vb_eventfd_set_cloexec(fd,(arg&VB_MUSL_FD_CLOEXEC)!=0);
   }
   errno=ENOTSUP;return -1;
 }
 if((fd>=SOCK_END&&fd<EFD_BEGIN)||(fd>=EPO_BEGIN&&fd<EPO_END)){
   errno=ENOTSUP;return -1;
 }
 if(fd>=EPO_END){errno=EBADF;return -1;}
 if(cmd==VB_MUSL_F_GETFL){
   int flags=fcntl(fd,F_GETFL);
   if(flags<0)return -1;
   int out=flags&O_ACCMODE;
   if(flags&O_NONBLOCK)out|=VB_MUSL_O_NONBLOCK;
   if(flags&O_APPEND)out|=VB_MUSL_O_APPEND;
   return out;
 }
 if(cmd==VB_MUSL_F_SETFL){
   if(arg&~(VB_MUSL_O_ACCMODE|VB_MUSL_O_NONBLOCK|VB_MUSL_O_APPEND)){
     errno=ENOTSUP;return -1;
   }
   int flags=fcntl(fd,F_GETFL);
   if(flags<0)return -1;
   flags &= ~(O_NONBLOCK|O_APPEND);
   if(arg&VB_MUSL_O_NONBLOCK)flags|=O_NONBLOCK;
   if(arg&VB_MUSL_O_APPEND)flags|=O_APPEND;
   return fcntl(fd,F_SETFL,flags);
 }
 if(cmd==VB_MUSL_F_GETFD)return fcntl(fd,F_GETFD);
 if(cmd==VB_MUSL_F_SETFD){
   if(arg&~VB_MUSL_FD_CLOEXEC){errno=EINVAL;return -1;}
   return fcntl(fd,F_SETFD,(arg&VB_MUSL_FD_CLOEXEC)?FD_CLOEXEC:0);
 }
 errno=ENOTSUP;return -1;
}
