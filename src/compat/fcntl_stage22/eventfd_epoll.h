#ifndef VITABROWSER_EVENTFD_EPOLL_H
#define VITABROWSER_EVENTFD_EPOLL_H
#include <stdint.h>
#include <sys/types.h>
#ifdef __cplusplus
extern "C" {
#endif
/* Official Cobalt 27 ARMv7/musl flag values. */
#define VB_EFD_SEMAPHORE 1
#define VB_EFD_NONBLOCK 04000
#define VB_EFD_CLOEXEC 02000000
#define VB_EPOLL_CLOEXEC 02000000
#define VB_EPOLLIN 0x001u
#define VB_EPOLLOUT 0x004u
#define VB_EPOLLERR 0x008u
#define VB_EPOLLHUP 0x010u
#define VB_EPOLL_CTL_ADD 1
#define VB_EPOLL_CTL_DEL 2
#define VB_EPOLL_CTL_MOD 3

/* ARM Linux UAPI epoll_event packed layout (uint32_t events, uint64_t data). */
typedef struct __attribute__((packed)) {
  uint32_t events;
  uint64_t data;
} vb_musl_epoll_event;
_Static_assert(sizeof(vb_musl_epoll_event)==12,"unexpected ARM musl epoll_event");
int vb_posix_eventfd(unsigned int initval,int flags);
ssize_t vb_posix_eventfd_read(int fd,void*buf,size_t len);
ssize_t vb_posix_eventfd_write(int fd,const void*buf,size_t len);
int vb_posix_eventfd_close(int fd);
int vb_eventfd_get_status(int fd);
int vb_eventfd_set_nonblocking(int fd,int enabled);
int vb_eventfd_get_cloexec(int fd);
int vb_eventfd_set_cloexec(int fd,int enabled);
int vb_posix_epoll_create1(int flags);
int vb_posix_epoll_close(int fd);
int vb_posix_epoll_ctl(int epfd,int op,int fd,const vb_musl_epoll_event*ev);
int vb_posix_epoll_wait(int epfd,vb_musl_epoll_event*events,int maxevents,int timeout_ms);
#ifdef __cplusplus
}
#endif
#endif
