#ifndef VITABROWSER_MUSL_ERRNO_ABI_H
#define VITABROWSER_MUSL_ERRNO_ABI_H
/* Stage 26: errno boundary between VitaSDK/newlib adapters and Cobalt 27.
 *
 * Cobalt 27 (musl, ARMv7) imports __errno_location and expects Linux
 * asm-generic numbering (EINPROGRESS=115, ENOTSUP=95, ...). The VitaSDK
 * adapters are compiled against newlib, whose numbering differs
 * (EINPROGRESS=119, ENOTSUP=134, ...). SceNet reports BSD numbering
 * (EINPROGRESS=36). One canonical internal space is used (newlib names);
 * the conversion to Linux numbers happens only at the import boundary.
 */
#ifdef __cplusplus
extern "C" {
#endif
/* Linux/musl ARM values used by tests and adapters. */
#define VB_LINUX_EPERM 1
#define VB_LINUX_ENOENT 2
#define VB_LINUX_EINTR 4
#define VB_LINUX_EIO 5
#define VB_LINUX_EBADF 9
#define VB_LINUX_EAGAIN 11
#define VB_LINUX_ENOMEM 12
#define VB_LINUX_EFAULT 14
#define VB_LINUX_EBUSY 16
#define VB_LINUX_EINVAL 22
#define VB_LINUX_EMFILE 24
#define VB_LINUX_EPIPE 32
#define VB_LINUX_ENOSYS 38
#define VB_LINUX_ENOTSOCK 88
#define VB_LINUX_EPROTONOSUPPORT 93
#define VB_LINUX_EOPNOTSUPP 95
#define VB_LINUX_ENOTSUP 95
#define VB_LINUX_EAFNOSUPPORT 97
#define VB_LINUX_EADDRINUSE 98
#define VB_LINUX_ECONNRESET 104
#define VB_LINUX_EISCONN 106
#define VB_LINUX_ENOTCONN 107
#define VB_LINUX_ETIMEDOUT 110
#define VB_LINUX_ECONNREFUSED 111
#define VB_LINUX_EALREADY 114
#define VB_LINUX_EINPROGRESS 115

/* Per-thread errno cell exported to Cobalt as __errno_location.
 * Never returns NULL (falls back to a process cell if TLS allocation fails;
 * the fallback is counted and reported by vb_musl_errno_fallbacks()). */
int *vb_musl_errno_location(void);
unsigned vb_musl_errno_fallbacks(void);
/* newlib errno (as seen by the adapters) -> Linux number. Unknown values
 * map to EIO (5) and increment vb_musl_errno_unmapped(). */
int vb_errno_newlib_to_linux(int newlib_value);
unsigned vb_musl_errno_unmapped(void);
/* SceNet BSD errno (sceNetErrnoLoc / low byte of 0x804101xx) -> newlib. */
int vb_errno_scenet_to_newlib(int bsd_value);
/* Copies the current newlib errno, translated, into the musl cell. */
void vb_musl_errno_publish(void);
#ifdef __cplusplus
}
#endif
#endif
