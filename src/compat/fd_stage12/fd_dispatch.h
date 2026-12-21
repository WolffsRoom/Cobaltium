#ifndef VITABROWSER_FD_DISPATCH_H
#define VITABROWSER_FD_DISPATCH_H
#include <stddef.h>
#include <sys/types.h>
#ifdef __cplusplus
extern "C"{
#endif
/* Experiment only: supports VitaSDK POSIX file descriptors and the isolated
 * eventfd/epoll namespace. SceNet socket descriptors require a separate FD
 * registry; no Cobalt runtime boot with this dispatch yet. */
ssize_t vb_fd_read(int fd,void*buf,size_t len);
ssize_t vb_fd_write(int fd,const void*buf,size_t len);
int vb_fd_close(int fd);
#ifdef __cplusplus
}
#endif
#endif
