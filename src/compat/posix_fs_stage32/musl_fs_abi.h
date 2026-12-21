#ifndef VITABROWSER_MUSL_FS_ABI_H
#define VITABROWSER_MUSL_FS_ABI_H
/* Stage 32: POSIX filesystem imports of Cobalt 27 (musl 1.2, ARMv7, time64).
 *
 * Layouts confirmed in libcobalt's own ARM code (stage 32 report):
 *  - struct stat is 152 bytes (memset(&st,0,152) before fstat), st_mode at
 *    +16 and st_size (int64) at +48; this is musl's time64 layout, with the
 *    32-bit compatibility times at +72 and the 64-bit timespecs at +104.
 *  - off_t is 64-bit: pread passes it on the stack (strd), lseek in r2:r3.
 *  - O_DIRECTORY is 0x4000 and O_TMPFILE 0x404000 (ARM values), checked in
 *    the open() wrapper that calls openat(AT_FDCWD, path, flags, mode).
 *
 * Namespace: Cobalt sees Linux-style absolute paths. "/ux0/x" is SceIo
 * "ux0:x" and "/app0/x" is "app0:x" (read-only, EROFS on writes). "/dev"
 * holds urandom, random, null and zero. Everything else is ENOENT; there is
 * no procfs. Device-form paths ("ux0:x") are accepted as input as well.
 *
 * Descriptors live in their own range [VB_FS_FD_BASE, VB_FS_FD_BASE+256),
 * between the socket and eventfd ranges. dup() shares the open file
 * description (offset and status flags), as POSIX requires.
 *
 * Errors are set in newlib numbering in errno; the import thunks below
 * translate them to Linux numbers at the boundary. The FAT/exFAT semantics
 * of the Vita filesystem are kept explicit: no symlinks (symlink -> EPERM,
 * readlink -> EINVAL), no owners or permission bits (chmod/fchown accept
 * and store nothing, like vfat), rename replaces an existing target in two
 * steps (not atomic). */
#include <stdint.h>
#include <stddef.h>
#include <sys/types.h>
#ifdef __cplusplus
extern "C" {
#endif
#define VB_FS_FD_BASE 0x200000
#define VB_FS_FD_MAX 256
#define VB_AT_FDCWD (-100)
/* Linux ARM open flags */
#define VB_O_ACCMODE 03
#define VB_O_RDONLY 0
#define VB_O_WRONLY 1
#define VB_O_RDWR 2
#define VB_O_CREAT 0100
#define VB_O_EXCL 0200
#define VB_O_NOCTTY 0400
#define VB_O_TRUNC 01000
#define VB_O_APPEND 02000
#define VB_O_NONBLOCK 04000
#define VB_O_DSYNC 010000
#define VB_O_DIRECTORY 040000
#define VB_O_NOFOLLOW 0100000
#define VB_O_DIRECT 0200000
#define VB_O_LARGEFILE 0400000
#define VB_O_CLOEXEC 02000000
#define VB_O_SYNC 04010000
#define VB_O_PATH 010000000
#define VB_O_TMPFILE 020040000
#define VB_AT_SYMLINK_NOFOLLOW 0x100
#define VB_AT_REMOVEDIR 0x200
#define VB_AT_EMPTY_PATH 0x1000
#define VB_S_IFMT 0170000
#define VB_S_IFDIR 0040000
#define VB_S_IFCHR 0020000
#define VB_S_IFREG 0100000
#define VB_UTIME_NOW ((1l<<30)-1l)
#define VB_UTIME_OMIT ((1l<<30)-2l)

typedef struct{int64_t tv_sec;int32_t tv_nsec;int32_t pad;}vb_musl_ts64;
typedef struct{
  uint64_t st_dev;int32_t pad0;int32_t st_ino_trunc;
  uint32_t st_mode,st_nlink,st_uid,st_gid;
  uint64_t st_rdev;int32_t pad1;int32_t pad1b; /* off_t is 8-aligned */
  int64_t st_size;int32_t st_blksize;int32_t pad2;int64_t st_blocks;
  int32_t atim32[2],mtim32[2],ctim32[2];
  uint64_t st_ino;
  vb_musl_ts64 st_atim,st_mtim,st_ctim;
}vb_musl_stat;
_Static_assert(sizeof(vb_musl_stat)==152,"musl ARM time64 struct stat");
_Static_assert(offsetof(vb_musl_stat,st_mode)==16,"st_mode");
_Static_assert(offsetof(vb_musl_stat,st_size)==48,"st_size");
_Static_assert(offsetof(vb_musl_stat,st_blocks)==64,"st_blocks");
_Static_assert(offsetof(vb_musl_stat,st_ino)==96,"st_ino");
_Static_assert(offsetof(vb_musl_stat,st_mtim)==120,"st_mtim");

typedef struct{
  uint64_t d_ino;int64_t d_off;uint16_t d_reclen;uint8_t d_type;char d_name[256];
}vb_musl_dirent;
_Static_assert(sizeof(vb_musl_dirent)==280,"musl dirent");
_Static_assert(offsetof(vb_musl_dirent,d_name)==19,"d_name");
typedef struct vb_musl_DIR vb_musl_DIR; /* opaque for Cobalt */

typedef struct{
  uint32_t f_bsize,f_frsize;
  uint64_t f_blocks,f_bfree,f_bavail,f_files,f_ffree,f_favail;
  uint32_t f_fsid,pad,f_flag,f_namemax;int32_t reserved[6];
}vb_musl_statvfs;
_Static_assert(sizeof(vb_musl_statvfs)==96,"musl statvfs");

int vb_fs_init(void);
int vb_fs_is_fd(int fd);
int vb_fs_open_count(void);
/* For the dispatcher (newlib errno on failure). */
ssize_t vb_fs_read(int fd,void*buf,size_t n);
ssize_t vb_fs_write(int fd,const void*buf,size_t n);
int vb_fs_close(int fd);
int vb_fs_fcntl(int fd,int cmd,int arg);
/* Device path of an open regular file (for file-backed mmap); NULL if none. */
const char*vb_fs_device_path(int fd);
/* pread without errno publication (newlib errno), for file mappings. */
ssize_t vb_fs_pread_raw(int fd,void*buf,size_t n,int64_t off);

/* Import thunks: exact musl prototypes, Linux errno published on failure. */
int vb_t_openat(int dirfd,const char*path,int flags,...);
int64_t vb_t_lseek(int fd,int64_t off,int whence);
ssize_t vb_t_pread(int fd,void*buf,size_t n,int64_t off);
ssize_t vb_t_pwrite(int fd,const void*buf,size_t n,int64_t off);
int vb_t_fstat(int fd,vb_musl_stat*st);
int vb_t_fstatat(int dirfd,const char*path,vb_musl_stat*st,int flags);
int vb_t_ftruncate(int fd,int64_t len);
int vb_t_fsync(int fd);
int vb_t_fdatasync(int fd);
int vb_t_access(const char*path,int mode);
int vb_t_mkdir(const char*path,unsigned mode);
int vb_t_unlinkat(int dirfd,const char*path,int flags);
int vb_t_rename(const char*from,const char*to);
int vb_t_chmod(const char*path,unsigned mode);
int vb_t_fchmod(int fd,unsigned mode);
int vb_t_fchown(int fd,unsigned uid,unsigned gid);
int vb_t_utimensat(int dirfd,const char*path,const vb_musl_ts64 times[2],int flags);
char*vb_t_getcwd(char*buf,size_t size);
char*vb_t_realpath(const char*path,char*resolved);
ssize_t vb_t_readlink(const char*path,char*buf,size_t n);
int vb_t_symlink(const char*target,const char*linkpath);
int vb_t_isatty(int fd);
int vb_t_dup(int fd);
int vb_t_statvfs(const char*path,vb_musl_statvfs*out);
long vb_t_pathconf(const char*path,int name);
int vb_t_mkstemp(char*tmpl);
char*vb_t_mkdtemp(char*tmpl);
vb_musl_DIR*vb_t_opendir(const char*path);
vb_musl_DIR*vb_t_fdopendir(int fd);
vb_musl_dirent*vb_t_readdir(vb_musl_DIR*d);
int vb_t_readdir_r(vb_musl_DIR*d,vb_musl_dirent*entry,vb_musl_dirent**result);
int vb_t_closedir(vb_musl_DIR*d);
int vb_t_pipe(int fds[2]);
int vb_t_pipe2(int fds[2],int flags);
/* read/write/close/fcntl replacing the stage 26 thunks: same behaviour for
 * other ranges, plus the filesystem range. */
ssize_t vb_t32_read(int fd,void*b,size_t n);
ssize_t vb_t32_write(int fd,const void*b,size_t n);
int vb_t32_close(int fd);
int vb_t32_fcntl(int fd,int cmd,...);
/* For the SbSystemGetPath posix form. */
int vb_fs_to_device(const char*posix,char*out,size_t cap);
#ifdef __cplusplus
}
#endif
#endif
