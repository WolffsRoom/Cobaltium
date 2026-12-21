/* Stage 26: musl errno ABI for Cobalt 27 on ARMv7 (VitaSDK newlib host). */
#include "musl_errno_abi.h"
#include <errno.h>
#include <pthread.h>
#include <stdlib.h>

static pthread_key_t errno_key;
static pthread_once_t errno_once=PTHREAD_ONCE_INIT;
static int key_ok=0;
static int process_cell=0;
static volatile unsigned fallbacks=0,unmapped=0;

static void make_key(void){key_ok=(pthread_key_create(&errno_key,free)==0);}

int *vb_musl_errno_location(void){
  pthread_once(&errno_once,make_key);
  if(key_ok){
    int *cell=(int*)pthread_getspecific(errno_key);
    if(cell)return cell;
    cell=(int*)calloc(1,sizeof(int));
    if(cell && pthread_setspecific(errno_key,cell)==0)return cell;
    free(cell);
  }
  __sync_fetch_and_add(&fallbacks,1);
  return &process_cell;
}
unsigned vb_musl_errno_fallbacks(void){return fallbacks;}
unsigned vb_musl_errno_unmapped(void){return unmapped;}

/* {newlib symbol, Linux asm-generic value}. Built from symbolic names so
 * the newlib numbers come from the toolchain headers, never hand-copied. */
typedef struct{int newlib,linux_value;}Map;
static const Map newlib_map[]={
  {EPERM,1},{ENOENT,2},{ESRCH,3},{EINTR,4},{EIO,5},{ENXIO,6},{E2BIG,7},
  {ENOEXEC,8},{EBADF,9},{ECHILD,10},{EAGAIN,11},{ENOMEM,12},{EACCES,13},
  {EFAULT,14},{EBUSY,16},{EEXIST,17},{EXDEV,18},{ENODEV,19},{ENOTDIR,20},
  {EISDIR,21},{EINVAL,22},{ENFILE,23},{EMFILE,24},{ENOTTY,25},{ETXTBSY,26},
  {EFBIG,27},{ENOSPC,28},{ESPIPE,29},{EROFS,30},{EMLINK,31},{EPIPE,32},
  {EDOM,33},{ERANGE,34},{EDEADLK,35},{ENAMETOOLONG,36},{ENOLCK,37},
  {ENOSYS,38},{ENOTEMPTY,39},{ELOOP,40},{ENOMSG,42},{EIDRM,43},
  {ENOSTR,60},{ENODATA,61},{ETIME,62},{ENOSR,63},{ENOLINK,67},{EPROTO,71},
  {EMULTIHOP,72},{EBADMSG,74},{EOVERFLOW,75},{EILSEQ,84},{ENOTSOCK,88},
  {EDESTADDRREQ,89},{EMSGSIZE,90},{EPROTOTYPE,91},{ENOPROTOOPT,92},
  {EPROTONOSUPPORT,93},{ESOCKTNOSUPPORT,94},{EOPNOTSUPP,95},{ENOTSUP,95},
  {EPFNOSUPPORT,96},{EAFNOSUPPORT,97},{EADDRINUSE,98},{EADDRNOTAVAIL,99},
  {ENETDOWN,100},{ENETUNREACH,101},{ENETRESET,102},{ECONNABORTED,103},
  {ECONNRESET,104},{ENOBUFS,105},{EISCONN,106},{ENOTCONN,107},
  {ESHUTDOWN,108},{ETOOMANYREFS,109},{ETIMEDOUT,110},{ECONNREFUSED,111},
  {EHOSTDOWN,112},{EHOSTUNREACH,113},{EALREADY,114},{EINPROGRESS,115},
  {ESTALE,116},{EDQUOT,122},{ECANCELED,125},{EOWNERDEAD,130},
  {ENOTRECOVERABLE,131},
};
int vb_errno_newlib_to_linux(int v){
  if(v==0)return 0;
  for(unsigned i=0;i<sizeof(newlib_map)/sizeof(newlib_map[0]);i++)
    if(newlib_map[i].newlib==v)return newlib_map[i].linux_value;
  __sync_fetch_and_add(&unmapped,1);
  return 5; /* EIO: explicit failure, never 0 */
}

/* SceNet kernel errors use 4.4BSD numbering (psp2common/net.h). */
static const Map bsd_map[]={
  {1,EPERM},{2,ENOENT},{4,EINTR},{5,EIO},{9,EBADF},{12,ENOMEM},{13,EACCES},
  {14,EFAULT},{16,EBUSY},{22,EINVAL},{23,ENFILE},{24,EMFILE},{28,ENOSPC},
  {32,EPIPE},{35,EAGAIN},{36,EINPROGRESS},{37,EALREADY},{38,ENOTSOCK},
  {39,EDESTADDRREQ},{40,EMSGSIZE},{41,EPROTOTYPE},{42,ENOPROTOOPT},
  {43,EPROTONOSUPPORT},{44,ESOCKTNOSUPPORT},{45,EOPNOTSUPP},
  {46,EPFNOSUPPORT},{47,EAFNOSUPPORT},{48,EADDRINUSE},{49,EADDRNOTAVAIL},
  {50,ENETDOWN},{51,ENETUNREACH},{52,ENETRESET},{53,ECONNABORTED},
  {54,ECONNRESET},{55,ENOBUFS},{56,EISCONN},{57,ENOTCONN},{58,ESHUTDOWN},
  {59,ETOOMANYREFS},{60,ETIMEDOUT},{61,ECONNREFUSED},{62,ELOOP},
  {63,ENAMETOOLONG},{64,EHOSTDOWN},{65,EHOSTUNREACH},{66,ENOTEMPTY},
  {77,ENOLCK},{78,ENOSYS},{84,EOVERFLOW},{85,EILSEQ},{86,ENOTSUP},
  {87,ECANCELED},{88,EBADMSG},{89,ENODATA},{92,ETIME},
};
int vb_errno_scenet_to_newlib(int v){
  if(v==0)return 0;
  for(unsigned i=0;i<sizeof(bsd_map)/sizeof(bsd_map[0]);i++)
    if(bsd_map[i].newlib==v)return bsd_map[i].linux_value;
  return EIO;
}
void vb_musl_errno_publish(void){
  int v=errno;
  *vb_musl_errno_location()=vb_errno_newlib_to_linux(v);
}
