/* VitaBrowser stage 26: restricted musl/Linux IPv4 socket ABI on SceNet.
 * Derived from socketopts_stage24/musl_net_opts.c. Changes:
 *  - every SceNet failure is translated from its BSD errno (return code
 *    0x804101xx or sceNetErrnoLoc) instead of a generic EIO;
 *  - SO_ERROR is exposed, translated BSD -> Linux numbering;
 *  - socket() honours SOCK_NONBLOCK and SOCK_CLOEXEC (no exec on Vita);
 *  - connect/send/recv/getpeername accept connected UDP sockets;
 *  - socketpair(AF_UNIX, SOCK_STREAM) through a verified loopback pair.
 * Errors are reported in newlib numbering; the import thunks convert to
 * Linux numbering at the Cobalt boundary (see musl_errno_abi.c).
 */
#include "musl_net26.h"
#include "musl_errno_abi.h"
#include <psp2/net/net.h>
#include <psp2/sysmodule.h>
#include <pthread.h>
#include <errno.h>
#include <malloc.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#define VB_NET_SLOTS 32
#define VB_NET_FD_FIRST 0x100000
#define VB_NET_FD_LIMIT 0x200000
typedef struct{int fd,native,type;}NetSlot;
static NetSlot slots[VB_NET_SLOTS];
static int next_fd=VB_NET_FD_FIRST;
static void*netmem=NULL;
static int initialized=0;
static pthread_mutex_t mu=PTHREAD_MUTEX_INITIALIZER;

static int net_fail(int rc){
  int bsd=0;
  if(((unsigned)rc&0xFFFFFF00u)==0x80410100u)bsd=(int)((unsigned)rc&0xFFu);
  else{int*ne=sceNetErrnoLoc();if(ne)bsd=*ne;}
  errno=bsd?vb_errno_scenet_to_newlib(bsd):EIO;
  return -1;
}
static int lookup(int fd){
  for(int i=0;i<VB_NET_SLOTS;i++)if(slots[i].fd!=0&&slots[i].fd==fd)return i;
  return -1;
}
static void from_posix(SceNetSockaddrIn*out,const vb_musl_sockaddr_in*in){
  memset(out,0,sizeof(*out));
  out->sin_len=sizeof(*out);out->sin_family=SCE_NET_AF_INET;
  out->sin_port=in->port_be;out->sin_addr.s_addr=in->address_be;
}
static void to_posix(vb_musl_sockaddr_in*out,const SceNetSockaddrIn*in){
  memset(out,0,sizeof(*out));
  out->family=VB_AF_INET;out->port_be=in->sin_port;out->address_be=in->sin_addr.s_addr;
}
int vb_net_init(void){
  pthread_mutex_lock(&mu);
  if(initialized){pthread_mutex_unlock(&mu);return 0;}
  sceSysmoduleLoadModule(SCE_SYSMODULE_NET);
  netmem=memalign(4096,1024u*1024u);
  if(!netmem){pthread_mutex_unlock(&mu);errno=ENOMEM;return -1;}
  memset(netmem,0,1024u*1024u);
  SceNetInitParam param={netmem,1024u*1024u,0};
  int rc=sceNetInit(&param);
  if(rc<0&&(unsigned)rc!=(unsigned)SCE_NET_ERROR_EBUSY){
    free(netmem);netmem=NULL;pthread_mutex_unlock(&mu);return net_fail(rc);
  }
  initialized=1;
  pthread_mutex_unlock(&mu);
  return 0;
}
int vb_net_finish(void){
  pthread_mutex_lock(&mu);
  if(!initialized){pthread_mutex_unlock(&mu);errno=EINVAL;return -1;}
  for(int i=0;i<VB_NET_SLOTS;i++)if(slots[i].fd){pthread_mutex_unlock(&mu);errno=EBUSY;return -1;}
  int rc=sceNetTerm();
  if(rc>=0){free(netmem);netmem=NULL;initialized=0;}
  pthread_mutex_unlock(&mu);
  return rc<0?net_fail(rc):0;
}
int vb_net_open_count(void){
  int n=0;pthread_mutex_lock(&mu);
  for(int i=0;i<VB_NET_SLOTS;i++)if(slots[i].fd)n++;
  pthread_mutex_unlock(&mu);return n;
}
static int register_native(int native,int type){
  pthread_mutex_lock(&mu);
  int index=-1;
  for(int i=0;i<VB_NET_SLOTS;i++)if(!slots[i].fd){index=i;break;}
  if(index<0||next_fd>=VB_NET_FD_LIMIT){
    pthread_mutex_unlock(&mu);sceNetSocketClose(native);errno=EMFILE;return -1;
  }
  slots[index]=(NetSlot){next_fd++,native,type};
  int fd=slots[index].fd;
  pthread_mutex_unlock(&mu);
  return fd;
}
int vb_net_set_nonblocking(int fd,int enabled);
int vb_net_socket(int family,int type,int protocol){
  const int flags=type&(VB_SOCK_NONBLOCK|VB_SOCK_CLOEXEC);
  const int base=type&~(VB_SOCK_NONBLOCK|VB_SOCK_CLOEXEC);
  if(family!=VB_AF_INET){errno=EAFNOSUPPORT;return -1;}
  int udp=(base==VB_SOCK_DGRAM&&(protocol==0||protocol==VB_UDP));
  int tcp=(base==VB_SOCK_STREAM&&(protocol==0||protocol==VB_TCP));
  if(!udp&&!tcp){
    errno=(base==VB_SOCK_DGRAM||base==VB_SOCK_STREAM)?EPROTONOSUPPORT:ESOCKTNOSUPPORT;
    return -1;
  }
  if(vb_net_init()<0)return -1;
  int native=sceNetSocket(tcp?"VB_PosixTCP":"VB_PosixUDP",SCE_NET_AF_INET,
      tcp?SCE_NET_SOCK_STREAM:SCE_NET_SOCK_DGRAM,
      tcp?SCE_NET_IPPROTO_TCP:SCE_NET_IPPROTO_UDP);
  if(native<0)return net_fail(native);
  int fd=register_native(native,base);
  if(fd<0)return -1;
  /* SOCK_CLOEXEC: the Vita has no exec, so the flag has no observable
   * effect beyond acceptance (same policy as fcntl FD_CLOEXEC). */
  if((flags&VB_SOCK_NONBLOCK)&&vb_net_set_nonblocking(fd,1)<0){
    int saved=errno;vb_net_close(fd);errno=saved;return -1;
  }
  return fd;
}
int vb_net_native_handle(int fd){
  pthread_mutex_lock(&mu);
  int i=lookup(fd),native=i<0?-1:slots[i].native;
  pthread_mutex_unlock(&mu);
  if(native<0)errno=EBADF;
  return native;
}
static int native_of_type(int fd,int want_type){
  pthread_mutex_lock(&mu);
  int i=lookup(fd),native=-1;
  if(i>=0&&(want_type==0||slots[i].type==want_type))native=slots[i].native;
  pthread_mutex_unlock(&mu);
  if(native<0)errno=i<0?EBADF:EOPNOTSUPP;
  return native;
}
int vb_net_bind(int fd,const vb_musl_sockaddr_in*addr,unsigned addrlen){
  if(!addr){errno=EFAULT;return -1;}
  if(addrlen<sizeof(*addr)){errno=EINVAL;return -1;}
  if(addr->family!=VB_AF_INET){errno=EAFNOSUPPORT;return -1;}
  int native=vb_net_native_handle(fd);if(native<0)return -1;
  SceNetSockaddrIn m;from_posix(&m,addr);
  int rc=sceNetBind(native,(SceNetSockaddr*)&m,sizeof(m));
  return rc<0?net_fail(rc):0;
}
int vb_net_getsockname(int fd,vb_musl_sockaddr_in*addr,unsigned*addrlen){
  if(!addr||!addrlen){errno=EFAULT;return -1;}
  if(*addrlen<sizeof(*addr)){errno=EINVAL;return -1;}
  int native=vb_net_native_handle(fd);if(native<0)return -1;
  SceNetSockaddrIn m={0};unsigned n=sizeof(m);
  int rc=sceNetGetsockname(native,(SceNetSockaddr*)&m,&n);
  if(rc<0)return net_fail(rc);
  to_posix(addr,&m);*addrlen=sizeof(*addr);return 0;
}
/* Stage 35: musl ARM message flags -> SceNet. Chromium sends with
 * MSG_NOSIGNAL (and may peek or not wait). The Vita raises no SIGPIPE, so
 * MSG_NOSIGNAL needs no action; PEEK/DONTWAIT/WAITALL map to SceNet flags;
 * anything else (MSG_OOB, ...) stays EOPNOTSUPP. */
#define VB_MSG_PEEK 0x2
#define VB_MSG_DONTWAIT 0x40
#define VB_MSG_WAITALL 0x100
#define VB_MSG_NOSIGNAL 0x4000
static int sce_msg_flags(int flags){
  if(flags&~(VB_MSG_PEEK|VB_MSG_DONTWAIT|VB_MSG_WAITALL|VB_MSG_NOSIGNAL))return -1;
  int f=0;
  if(flags&VB_MSG_PEEK)f|=0x2;      /* SCE_NET_MSG_PEEK */
  if(flags&VB_MSG_DONTWAIT)f|=0x80; /* SCE_NET_MSG_DONTWAIT */
  if(flags&VB_MSG_WAITALL)f|=0x40;  /* SCE_NET_MSG_WAITALL */
  return f;
}

int vb_net_sendto(int fd,const void*data,size_t len,int flags,
                  const vb_musl_sockaddr_in*to,unsigned tolen){
  if(!data){errno=EFAULT;return -1;}
  int sf=sce_msg_flags(flags);
  if(sf<0||len>0x7fffffffu){errno=EOPNOTSUPP;return -1;}
  int native=vb_net_native_handle(fd);if(native<0)return -1;
  int rc;
  if(to){
    if(tolen<sizeof(*to)){errno=EINVAL;return -1;}
    if(to->family!=VB_AF_INET){errno=EAFNOSUPPORT;return -1;}
    SceNetSockaddrIn m;from_posix(&m,to);
    rc=sceNetSendto(native,data,(unsigned)len,sf,(const SceNetSockaddr*)&m,sizeof(m));
  }else rc=sceNetSend(native,data,(unsigned)len,sf);
  return rc<0?net_fail(rc):rc;
}
int vb_net_recvfrom(int fd,void*data,size_t len,int flags,
                    vb_musl_sockaddr_in*from,unsigned*fromlen){
  if(!data){errno=EFAULT;return -1;}
  if(len>0x7fffffffu){errno=EINVAL;return -1;}
  int sf=sce_msg_flags(flags);if(sf<0){errno=EOPNOTSUPP;return -1;}
  if(from&&(!fromlen||*fromlen<sizeof(*from))){errno=EINVAL;return -1;}
  int native=vb_net_native_handle(fd);if(native<0)return -1;
  SceNetSockaddrIn m={0};unsigned n=sizeof(m);
  int rc=sceNetRecvfrom(native,data,(unsigned)len,sf,from?(SceNetSockaddr*)&m:NULL,from?&n:NULL);
  if(rc<0)return net_fail(rc);
  if(from){to_posix(from,&m);*fromlen=sizeof(*from);}
  return rc;
}
int vb_net_close(int fd){
  pthread_mutex_lock(&mu);
  int i=lookup(fd);
  if(i<0){pthread_mutex_unlock(&mu);errno=EBADF;return -1;}
  int rc=sceNetSocketClose(slots[i].native);
  /* POSIX: the descriptor is released even when close reports an error. */
  slots[i]=(NetSlot){0,0,0};
  pthread_mutex_unlock(&mu);
  return rc<0?net_fail(rc):0;
}
int vb_net_listen(int fd,int backlog){
  if(backlog<0)backlog=0;
  if(backlog>32)backlog=32; /* Linux clamps to somaxconn; never an error */
  int native=native_of_type(fd,VB_SOCK_STREAM);if(native<0)return -1;
  int rc=sceNetListen(native,backlog);
  return rc<0?net_fail(rc):0;
}
int vb_net_connect(int fd,const vb_musl_sockaddr_in*addr,unsigned addrlen){
  if(!addr){errno=EFAULT;return -1;}
  if(addrlen<sizeof(*addr)){errno=EINVAL;return -1;}
  if(addr->family!=VB_AF_INET){errno=EAFNOSUPPORT;return -1;}
  int native=vb_net_native_handle(fd);if(native<0)return -1;
  SceNetSockaddrIn m;from_posix(&m,addr);
  int rc=sceNetConnect(native,(const SceNetSockaddr*)&m,sizeof(m));
  if(rc<0){
    net_fail(rc);
    /* A non-blocking TCP connect that cannot finish immediately is
       EINPROGRESS on Linux/BSD. Vita3K forwards the host WSAEWOULDBLOCK
       as SCE_NET_EWOULDBLOCK; only that case is rewritten, and only for
       stream sockets in NBIO mode, so a real EAGAIN elsewhere is kept. */
    if(errno==EAGAIN){
      int saved=errno;
      int nb=native_of_type(fd,VB_SOCK_STREAM)>=0?vb_net_get_nonblocking(fd):0;
      errno=(nb==1)?EINPROGRESS:saved;
    }
    return -1;
  }
  return 0;
}
int vb_net_accept(int fd,vb_musl_sockaddr_in*addr,unsigned*addrlen){
  if(addr&&(!addrlen||*addrlen<sizeof(*addr))){errno=EINVAL;return -1;}
  int native=native_of_type(fd,VB_SOCK_STREAM);if(native<0)return -1;
  SceNetSockaddrIn peer={0};unsigned plen=sizeof(peer);
  int accepted=sceNetAccept(native,(SceNetSockaddr*)&peer,&plen);
  if(accepted<0)return net_fail(accepted);
  int handle=register_native(accepted,VB_SOCK_STREAM);
  if(handle<0)return -1;
  if(addr){to_posix(addr,&peer);*addrlen=sizeof(*addr);}
  return handle;
}
/* stage 35 traffic counters (dumped by stage35_gfx.inc) */
volatile unsigned vb_net35_tx_calls,vb_net35_tx_bytes,vb_net35_rx_calls,vb_net35_rx_bytes,vb_net35_rx_again,vb_net35_rx_eof,vb_net35_err,vb_net35_last_err;
static int net35_count(int tx,int rc){
  if(tx)vb_net35_tx_calls++;else vb_net35_rx_calls++;
  if(rc>0){if(tx)vb_net35_tx_bytes+=rc;else vb_net35_rx_bytes+=rc;}
  else if(rc==0&&!tx)vb_net35_rx_eof++;
  else if(rc<0){if(errno==EAGAIN)vb_net35_rx_again+=!tx;else{vb_net35_err++;vb_net35_last_err=errno;}}
  return rc;
}
int vb_net_send(int fd,const void*data,size_t len,int flags){
  if(!data){errno=EFAULT;return -1;}
  if(len>INT32_MAX){errno=EINVAL;return -1;}
  int sf=sce_msg_flags(flags);if(sf<0){errno=EOPNOTSUPP;return -1;}
  int native=vb_net_native_handle(fd);if(native<0)return -1;
  int rc=sceNetSend(native,data,(unsigned)len,sf);
  return net35_count(1,rc<0?net_fail(rc):rc);
}
int vb_net_recv(int fd,void*data,size_t len,int flags){
  if(!data){errno=EFAULT;return -1;}
  if(len>INT32_MAX){errno=EINVAL;return -1;}
  int sf=sce_msg_flags(flags);if(sf<0){errno=EOPNOTSUPP;return -1;}
  int native=vb_net_native_handle(fd);if(native<0)return -1;
  int rc=sceNetRecv(native,data,(unsigned)len,sf);
  return (sf&0x2)?(rc<0?net_fail(rc):rc):net35_count(0,rc<0?net_fail(rc):rc);
}
int vb_net_getpeername(int fd,vb_musl_sockaddr_in*addr,unsigned*addrlen){
  if(!addr||!addrlen){errno=EFAULT;return -1;}
  if(*addrlen<sizeof(*addr)){errno=EINVAL;return -1;}
  int native=vb_net_native_handle(fd);if(native<0)return -1;
  SceNetSockaddrIn peer={0};unsigned len=sizeof(peer);
  int rc=sceNetGetpeername(native,(SceNetSockaddr*)&peer,&len);
  if(rc<0)return net_fail(rc);
  to_posix(addr,&peer);*addrlen=sizeof(*addr);return 0;
}
int vb_net_set_nonblocking(int fd,int enabled){
  if(enabled!=0&&enabled!=1){errno=EINVAL;return -1;}
  int native=vb_net_native_handle(fd);if(native<0)return -1;
  int option=enabled;
  int rc=sceNetSetsockopt(native,SCE_NET_SOL_SOCKET,SCE_NET_SO_NBIO,&option,sizeof(option));
  return rc<0?net_fail(rc):0;
}
int vb_net_get_nonblocking(int fd){
  int native=vb_net_native_handle(fd);if(native<0)return -1;
  int option=-1;unsigned bytes=sizeof(option);
  int rc=sceNetGetsockopt(native,SCE_NET_SOL_SOCKET,SCE_NET_SO_NBIO,&option,&bytes);
  if(rc<0)return net_fail(rc);
  if(bytes!=sizeof(option)){errno=EIO;return -1;}
  return !!option;
}
static int socket_option(int level,int opt,int writing,int*lv,int*op){
  if(level==VB_SOL_SOCKET){
    *lv=SCE_NET_SOL_SOCKET;
    switch(opt){
      case VB_SO_REUSEADDR:*op=SCE_NET_SO_REUSEADDR;return 0;
      case VB_SO_BROADCAST:*op=SCE_NET_SO_BROADCAST;return 0;
      case VB_SO_SNDBUF:*op=SCE_NET_SO_SNDBUF;return 0;
      case VB_SO_RCVBUF:*op=SCE_NET_SO_RCVBUF;return 0;
      case VB_SO_KEEPALIVE:*op=SCE_NET_SO_KEEPALIVE;return 0;
      case VB_SO_TYPE:if(!writing){*op=SCE_NET_SO_TYPE;return 0;}break;
      case VB_SO_ERROR:if(!writing){*op=SCE_NET_SO_ERROR;return 0;}break;
      default:break;
    }
  }else if(level==VB_TCP&&opt==VB_TCP_NODELAY){
    *lv=SCE_NET_IPPROTO_TCP;*op=SCE_NET_TCP_NODELAY;return 0;
  }
  errno=ENOPROTOOPT;return -1;
}
int vb_net_setsockopt(int fd,int level,int opt,const void*value,unsigned len){
  if(!value){errno=EFAULT;return -1;}
  if(len<sizeof(int)){errno=EINVAL;return -1;}
  int lv=0,op=0;
  if(socket_option(level,opt,1,&lv,&op)<0)return -1;
  int native=vb_net_native_handle(fd);if(native<0)return -1;
  int param=0;memcpy(&param,value,sizeof(param));
  int rc=sceNetSetsockopt(native,lv,op,&param,sizeof(param));
  return rc<0?net_fail(rc):0;
}
int vb_net_getsockopt(int fd,int level,int opt,void*value,unsigned*len){
  if(!value||!len){errno=EFAULT;return -1;}
  if(*len<sizeof(int)){errno=EINVAL;return -1;}
  int lv=0,op=0;
  if(socket_option(level,opt,0,&lv,&op)<0)return -1;
  int native=vb_net_native_handle(fd);if(native<0)return -1;
  int param=0;unsigned nlen=sizeof(param);
  int rc=sceNetGetsockopt(native,lv,op,&param,&nlen);
  if(rc<0)return net_fail(rc);
  if(level==VB_TCP&&opt==VB_TCP_NODELAY&&nlen==1){
    param=(int)(*(const unsigned char*)&param); /* SceNet: 1 byte */
  }else if(nlen!=sizeof(int)){errno=EIO;return -1;}
  /* Boolean options: the Vita's BSD stack answers with the flag bit
     (real PS Vita: SO_REUSEADDR and TCP_NODELAY both read back 4; Vita3K
     answers 1). Linux/musl callers expect 0 or 1. */
  if((level==VB_SOL_SOCKET&&(opt==VB_SO_REUSEADDR||opt==VB_SO_BROADCAST||opt==VB_SO_KEEPALIVE))||
     (level==VB_TCP&&opt==VB_TCP_NODELAY))param=param!=0;
  if(level==VB_SOL_SOCKET&&opt==VB_SO_ERROR){
    /* Pending socket error is a BSD errno *value*: BSD -> Linux number. */
    param=param?vb_errno_newlib_to_linux(vb_errno_scenet_to_newlib(param)):0;
  }
  memcpy(value,&param,sizeof(param));*len=sizeof(param);
  return 0;
}
int vb_net_shutdown(int fd,int how){
  if(how<0||how>2){errno=EINVAL;return -1;}
  int native=vb_net_native_handle(fd);if(native<0)return -1;
  int rc=sceNetShutdown(native,how); /* SHUT_RD/WR/RDWR 0/1/2 both ABIs */
  return rc<0?net_fail(rc):0;
}
int vb_net_socketpair(int domain,int type,int protocol,int sv[2]){
  if(!sv){errno=EFAULT;return -1;}
  const int flags=type&(VB_SOCK_NONBLOCK|VB_SOCK_CLOEXEC);
  const int base=type&~(VB_SOCK_NONBLOCK|VB_SOCK_CLOEXEC);
  if(domain!=VB_AF_UNIX){errno=(domain==VB_AF_INET)?EOPNOTSUPP:EAFNOSUPPORT;return -1;}
  if(protocol!=0){errno=EPROTONOSUPPORT;return -1;}
  if(base!=VB_SOCK_STREAM){errno=EOPNOTSUPP;return -1;}
  int listener=-1,a=-1,b=-1,saved=0;
  vb_musl_sockaddr_in addr={0},local={0},peer={0};
  unsigned alen=sizeof(addr),llen=sizeof(local),plen=sizeof(peer);
  addr.family=VB_AF_INET;addr.address_be=sceNetHtonl(0x7f000001u);
  if((listener=vb_net_socket(VB_AF_INET,VB_SOCK_STREAM,VB_TCP))<0)goto fail;
  if(vb_net_bind(listener,&addr,sizeof(addr))<0)goto fail;
  if(vb_net_getsockname(listener,&addr,&alen)<0)goto fail;
  if(vb_net_listen(listener,1)<0)goto fail;
  if((a=vb_net_socket(VB_AF_INET,VB_SOCK_STREAM,VB_TCP))<0)goto fail;
  if(vb_net_connect(a,&addr,sizeof(addr))<0)goto fail;
  if((b=vb_net_accept(listener,&peer,&plen))<0)goto fail;
  /* Only accept the pair if the accepted peer is exactly our client. */
  if(vb_net_getsockname(a,&local,&llen)<0)goto fail;
  if(peer.port_be!=local.port_be||peer.address_be!=local.address_be){errno=ECONNABORTED;goto fail;}
  vb_net_close(listener);listener=-1;
  { int one=1;
    vb_net_setsockopt(a,VB_TCP,VB_TCP_NODELAY,&one,sizeof(one));
    vb_net_setsockopt(b,VB_TCP,VB_TCP_NODELAY,&one,sizeof(one)); }
  if(flags&VB_SOCK_NONBLOCK){
    if(vb_net_set_nonblocking(a,1)<0||vb_net_set_nonblocking(b,1)<0)goto fail;
  }
  sv[0]=a;sv[1]=b;
  return 0;
fail:
  saved=errno?errno:EIO;
  if(b>=0)vb_net_close(b);
  if(a>=0)vb_net_close(a);
  if(listener>=0)vb_net_close(listener);
  errno=saved;return -1;
}


/* ---------------- ad blocker: host names that never resolve ----------------
 * Chromium asks for every host through getaddrinfo, so a host on the list
 * (or under a listed domain) gets "name does not resolve" and the ad or
 * tracker request fails before any connection. Built-in list plus an
 * optional hosts-style file ux0:data/vitabrowser/adblock.txt ("0.0.0.0 x.com"
 * or "x.com" per line, # comments). Switched by the browser setting. */
#include <psp2/io/fcntl.h>
volatile int vb_adblock_on=1;volatile unsigned vb_adblock_blocked=0,vb_adblock_n=0;
static const char*const vb_adblock_builtin[]={
  "doubleclick.net","googlesyndication.com","googleadservices.com","google-analytics.com","googletagmanager.com",
  "googletagservices.com","adservice.google.com","pagead2.googlesyndication.com","imasdk.googleapis.com","2mdn.net",
  "adnxs.com","adsrvr.org","amazon-adsystem.com","criteo.com","criteo.net","taboola.com","outbrain.com",
  "scorecardresearch.com","quantserve.com","quantcount.com","pubmatic.com","rubiconproject.com","openx.net","casalemedia.com",
  "moatads.com","adform.net","smartadserver.com","yieldmo.com","sharethrough.com","teads.tv","33across.com",
  "indexww.com","bidswitch.net","media.net","adcolony.com","applovin.com","ads.yahoo.com","advertising.com",
  "hotjar.com","mixpanel.com","segment.io","nr-data.net","chartbeat.com","chartbeat.net","zedo.com","popads.net",
  "propellerads.com","exoclick.com","adsterra.com","mgid.com","revcontent.com","analytics.tiktok.com","bat.bing.com",
  "ads.linkedin.com","static.ads-twitter.com","ads-api.twitter.com","adsafeprotected.com","doubleverify.com","serving-sys.com",
  "adition.com","lijit.com","sovrn.com","contextweb.com","spotxchange.com","springserve.com","tremorhub.com",
  "yieldlab.net","onetag-sys.com","3lift.com","triplelift.com","gumgum.com","undertone.com","zemanta.com",
  "adroll.com","perfectaudience.com","bluekai.com","krxd.net","demdex.net","omtrdc.net","everesttech.net",
  "agkn.com","rlcdn.com","adsymptotic.com","mathtag.com","turn.com","eyeota.net","tapad.com","crwdcntrl.net",
  "ad.doubleclick.net","stats.g.doubleclick.net","clarity.ms","pixel.facebook.com","an.facebook.com","ads.pinterest.com",
  "ads.reddit.com","adtago.s3.amazonaws.com","analytics.yahoo.com","app-measurement.com","adcash.com","hilltopads.net",
  "juicyads.com","trafficjunky.net","trafficstars.com","ero-advertising.com","yandexadexchange.net","an.yandex.ru",
  "mc.yandex.ru","adfox.ru","ad.mail.ru","top-fwz1.mail.ru",
  "connect.facebook.net","facebook.net","graph.instagram.com","adsystem.com","adsafeprotected.com","adhigh.net","adhese.com","adkernel.com","admixer.net","adnxs-simple.com","adpushup.com","adsco.re","adserver.com","adspirit.de","adtech.de","adthrive.com","adtelligent.com","advertserve.com","amplitude.com","api.amplitude.com","appsflyer.com","branch.io","braze.com","bugsnag.com","cdn.segment.com","cdn.taboola.com","clicktale.net","comscore.com","conviva.com","cxense.com","dotomi.com","dpm.demdex.net","ezoic.net","ezojs.com","fullstory.com","heapanalytics.com","imrworldwide.com","inmobi.com","intercom.io","ipredictive.com","kargo.com","liadm.com","lotame.com","mediavine.com","mopub.com","mouseflow.com","newrelic.com","onesignal.com","optimizely.com","parsely.com","permutive.com","pippio.com","pubnative.net","quantcast.com","rfihub.com","rlcdn.com","sentry.io","simpli.fi","sitescout.com","smaato.net","snapads.com","sc-static.net","stickyadstv.com","tealiumiq.com","tiqcdn.com","trackcmp.net","tribalfusion.com","unrulymedia.com","vungle.com","w55c.net","yieldify.com","yieldlove.com","zeotap.com","ad.atdmt.com","atdmt.com","bounceexchange.com","bidr.io","cdn.adsafeprotected.com","adlightning.com","confiant-integrations.net","googleads.g.doubleclick.net","securepubads.g.doubleclick.net","fundingchoicesmessages.google.com","widgets.outbrain.com","s.amazon-adsystem.com","c.amazon-adsystem.com","aax.amazon-adsystem.com","cookielaw.org","cdn.cookielaw.org","consensu.org","quantcast.mgr.consensu.org","trustarc.com","consent.trustarc.com","privacy-mgmt.com","sp-prod.net","usercentrics.eu","didomi.io",NULL};
static char**vb_ab=NULL;static unsigned vb_ab_cap=0;
static int vb_ab_cmp(const void*a,const void*b){return strcmp(*(char*const*)a,*(char*const*)b);}
static void vb_ab_push(const char*s,size_t n){
  while(n&&(s[n-1]=='.'||s[n-1]==' '||s[n-1]=='\r'||s[n-1]=='\t'))n--;
  if(!n||n>120)return;
  if(vb_adblock_n==vb_ab_cap){unsigned c=vb_ab_cap?vb_ab_cap*2:256;char**t=(char**)realloc(vb_ab,c*sizeof*t);if(!t)return;vb_ab=t;vb_ab_cap=c;}
  char*d=(char*)malloc(n+1);if(!d)return;
  for(size_t i=0;i<n;i++){char c=s[i];d[i]=(char)(c>='A'&&c<='Z'?c+32:c);}d[n]=0;
  vb_ab[vb_adblock_n++]=d;
}
/* returns the number of host names on the list */
unsigned vb_adblock_load(void){
  for(int i=0;vb_adblock_builtin[i];i++)vb_ab_push(vb_adblock_builtin[i],strlen(vb_adblock_builtin[i]));
  SceUID f=sceIoOpen("ux0:data/vitabrowser/adblock.txt",SCE_O_RDONLY,0);
  if(f>=0){
    size_t cap=2u*1024u*1024u;char*b=(char*)malloc(cap+1);
    if(b){int n=sceIoRead(f,b,cap);if(n>0){b[n]=0;
      for(char*p=b;*p;){char*e=strchr(p,'\n');if(e)*e=0;
        while(*p==' '||*p=='\t')p++;
        if(*p&&*p!='#'&&*p!='!'){
          char*h=p;
          if(!strncmp(h,"0.0.0.0",7)||!strncmp(h,"127.0.0.1",9)){h=strpbrk(h," \t");if(h)while(*h==' '||*h=='\t')h++;}
          if(h&&*h){size_t k=strcspn(h," \t#\r");if(!(k==9&&!strncmp(h,"localhost",9)))vb_ab_push(h,k);}
        }
        if(!e)break;p=e+1;}}
      free(b);}
    sceIoClose(f);
  }
  if(vb_adblock_n)qsort(vb_ab,vb_adblock_n,sizeof*vb_ab,vb_ab_cmp);
  return vb_adblock_n;
}
/* the host or one of its parent domains is on the list */
int vb_adblock_hit(const char*host){
  if(!vb_adblock_on||!vb_adblock_n)return 0;
  char h[256];size_t n=0;for(;host[n]&&n<255;n++){char c=host[n];h[n]=(char)(c>='A'&&c<='Z'?c+32:c);}h[n]=0;
  for(const char*p=h;p&&*p;){
    const char*key=p;
    if(bsearch(&key,vb_ab,vb_adblock_n,sizeof*vb_ab,vb_ab_cmp))return 1;
    p=strchr(p,'.');if(p)p++;
    if(p&&!strchr(p,'.'))break; /* never a bare top-level domain */
  }
  return 0;
}

/* Records the host names Cobalt resolves (ring of 8) for the NET35 dump. */
extern int vb_t_getaddrinfo(const char*,const char*,const void*,void**);
char vb_net35_hosts[8][64]; volatile unsigned vb_net35_host_n;
int vb35_getaddrinfo(const char*n,const char*s,const void*h,void**r){
  if(n){unsigned k=__atomic_fetch_add(&vb_net35_host_n,1,__ATOMIC_RELAXED)&7;
    size_t i=0;for(;i<63&&n[i];i++)vb_net35_hosts[k][i]=n[i];vb_net35_hosts[k][i]=0;}
  if(n&&vb_adblock_hit(n)){__atomic_fetch_add(&vb_adblock_blocked,1,__ATOMIC_RELAXED);return -2; /* musl EAI_NONAME */}
  return vb_t_getaddrinfo(n,s,h,r);
}
