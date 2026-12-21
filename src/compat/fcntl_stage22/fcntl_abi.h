#ifndef VITABROWSER_FCNTL_ABI_H
#define VITABROWSER_FCNTL_ABI_H
#define VB_MUSL_F_GETFD 1
#define VB_MUSL_F_SETFD 2
#define VB_MUSL_F_GETFL 3
#define VB_MUSL_F_SETFL 4
#define VB_MUSL_FD_CLOEXEC 1
#define VB_MUSL_O_NONBLOCK 04000
#define VB_MUSL_O_APPEND 02000
#define VB_MUSL_O_ACCMODE 3
#define VB_MUSL_O_RDWR 2
int vb_abi_wrap_fcntl(int fd,int cmd,...);
#endif
