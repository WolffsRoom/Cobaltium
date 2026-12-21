/* Stage 34: readv, writev and poll for Cobalt 27 (musl ARM ABI).
 *
 * struct iovec is {void*, size_t} (8 bytes) and struct pollfd is
 * {int fd; short events; short revents} (8 bytes) on ARM.
 *
 * readv/writev: one read()/write() on a bounce buffer, so a datagram is
 * received or sent whole and a stream sees one call, as with the kernel.
 * The import thunks for read/write already publish Linux errno.
 *
 * poll: built on the epoll thunks of stage 26 (sockets, eventfds, pipes,
 * which are socket pairs). Filesystem descriptors are always ready, as for
 * regular files on Linux. Negative fds are ignored; unknown fds report
 * POLLNVAL. Repeated fds share one epoll registration. */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <psp2/kernel/threadmgr.h>
#include "../compat/errno_dns_stage26/abi_thunks26.h"
#include "../compat/errno_dns_stage26/musl_errno_abi.h"
#include "../compat/posix_fs_stage32/musl_fs_abi.h"

typedef struct{void*base;size_t len;}vb_musl_iovec;
_Static_assert(sizeof(vb_musl_iovec)==8,"ARM iovec");
typedef struct{int fd;short events;short revents;}vb_musl_pollfd;
_Static_assert(sizeof(vb_musl_pollfd)==8,"ARM pollfd");

#define VB_IOV_MAX 1024
#define VB_BOUNCE_MAX (4u*1024u*1024u)
#define VB_POLLIN 0x001
#define VB_POLLPRI 0x002
#define VB_POLLOUT 0x004
#define VB_POLLERR 0x008
#define VB_POLLHUP 0x010
#define VB_POLLNVAL 0x020

static int set_err(int e){*vb_musl_errno_location()=e;return -1;}

static int iov_total(const vb_musl_iovec*iov,int cnt,size_t*total){
  if(cnt<0||cnt>VB_IOV_MAX)return set_err(VB_LINUX_EINVAL);
  if(cnt&&!iov)return set_err(VB_LINUX_EFAULT);
  size_t t=0;
  for(int i=0;i<cnt;i++){
    if(iov[i].len>(size_t)0x7FFFFFFF-t)return set_err(VB_LINUX_EINVAL);
    if(iov[i].len&&!iov[i].base)return set_err(VB_LINUX_EFAULT);
    t+=iov[i].len;
  }
  *total=t;return 0;
}

ssize_t vb_t34_readv(int fd,const vb_musl_iovec*iov,int cnt){
  size_t total;
  if(iov_total(iov,cnt,&total)<0)return -1;
  if(total==0)return vb_t32_read(fd,NULL,0);
  if(cnt==1)return vb_t32_read(fd,iov[0].base,iov[0].len);
  if(total>VB_BOUNCE_MAX){
    /* very large: sequential reads, stopping at a short read (stream and
     * file semantics; datagrams are never this large) */
    ssize_t done=0;
    for(int i=0;i<cnt;i++){
      if(!iov[i].len)continue;
      ssize_t r=vb_t32_read(fd,iov[i].base,iov[i].len);
      if(r<0)return done?done:-1;
      done+=r;
      if((size_t)r<iov[i].len)break;
    }
    return done;
  }
  uint8_t*b=(uint8_t*)malloc(total);
  if(!b)return set_err(VB_LINUX_ENOMEM);
  ssize_t r=vb_t32_read(fd,b,total);
  if(r>0){
    size_t left=(size_t)r,o=0;
    for(int i=0;i<cnt&&left;i++){
      size_t n=iov[i].len<left?iov[i].len:left;
      memcpy(iov[i].base,b+o,n);o+=n;left-=n;
    }
  }
  int e=*vb_musl_errno_location();
  free(b);
  *vb_musl_errno_location()=e;
  return r;
}

ssize_t vb_t34_writev(int fd,const vb_musl_iovec*iov,int cnt){
  size_t total;
  if(iov_total(iov,cnt,&total)<0)return -1;
  if(total==0)return vb_t32_write(fd,"",0);
  if(cnt==1)return vb_t32_write(fd,iov[0].base,iov[0].len);
  if(total>VB_BOUNCE_MAX){
    ssize_t done=0;
    for(int i=0;i<cnt;i++){
      if(!iov[i].len)continue;
      ssize_t r=vb_t32_write(fd,iov[i].base,iov[i].len);
      if(r<0)return done?done:-1;
      done+=r;
      if((size_t)r<iov[i].len)break;
    }
    return done;
  }
  uint8_t*b=(uint8_t*)malloc(total);
  if(!b)return set_err(VB_LINUX_ENOMEM);
  size_t o=0;
  for(int i=0;i<cnt;i++){memcpy(b+o,iov[i].base,iov[i].len);o+=iov[i].len;}
  ssize_t r=vb_t32_write(fd,b,total);
  int e=*vb_musl_errno_location();
  free(b);
  *vb_musl_errno_location()=e;
  return r;
}

int vb_t34_poll(vb_musl_pollfd*fds,unsigned long nfds,int timeout_ms){
  if(nfds>VB_IOV_MAX*64UL)return set_err(VB_LINUX_EINVAL);
  if(nfds&&!fds)return set_err(VB_LINUX_EFAULT);
  int ready=0;
  int*owner=nfds?(int*)malloc(nfds*sizeof(int)):NULL; /* index of first entry with the same fd */
  if(nfds&&!owner)return set_err(VB_LINUX_ENOMEM);
  int ep=vb_t_epoll_create1(0);
  if(ep<0){int e=*vb_musl_errno_location();free(owner);return set_err(e);}
  int registered=0;
  for(unsigned long i=0;i<nfds;i++){
    fds[i].revents=0;owner[i]=-1;
    int fd=fds[i].fd;
    if(fd<0)continue;
    if(vb_fs_is_fd(fd)){
      int fl=vb_fs_fcntl(fd,1/*F_GETFD*/,0);
      if(fl<0){fds[i].revents=VB_POLLNVAL;ready++;continue;}
      short ev=(short)(fds[i].events&(VB_POLLIN|VB_POLLOUT));
      fds[i].revents=ev;if(ev)ready++;
      continue;
    }
    for(unsigned long j=0;j<i;j++)if(fds[j].fd==fd&&owner[j]>=0){owner[i]=owner[j];break;}
    if(owner[i]>=0)continue;
    vb_musl_epoll_event e;memset(&e,0,sizeof(e));
    e.events=(uint32_t)(fds[i].events&(VB_POLLIN|VB_POLLPRI|VB_POLLOUT));
    e.data=(uint64_t)i;
    if(vb_t_epoll_ctl(ep,VB_EPOLL_CTL_ADD,fd,&e)<0){
      int er=*vb_musl_errno_location();
      if(er==VB_LINUX_EBADF){fds[i].revents=VB_POLLNVAL;ready++;}
      else{fds[i].revents=(short)(fds[i].events&(VB_POLLIN|VB_POLLOUT));if(fds[i].revents)ready++;} /* EPERM: always ready */
      continue;
    }
    owner[i]=(int)i;registered++;
  }
  int rc=0;
  if(registered){
    vb_musl_epoll_event evs[64];
    int wait_ms=ready?0:timeout_ms;
    int n=vb_t_epoll_wait(ep,evs,64,wait_ms);
    if(n<0){
      int e=*vb_musl_errno_location();
      vb_t32_close(ep);free(owner);return set_err(e);
    }
    for(int k=0;k<n;k++){
      unsigned long i=(unsigned long)evs[k].data;
      if(i>=nfds)continue;
      short m=(short)(evs[k].events&(VB_POLLIN|VB_POLLPRI|VB_POLLOUT|VB_POLLERR|VB_POLLHUP));
      for(unsigned long j=i;j<nfds;j++)if(owner[j]==(int)i){
        short r=(short)(m&(fds[j].events|VB_POLLERR|VB_POLLHUP));
        if(r&&!fds[j].revents)ready++;
        fds[j].revents|=r;
      }
    }
  }else if(!ready&&timeout_ms!=0){
    /* nothing to wait on: sleep for the timeout (Linux poll(NULL,0,t)) */
    if(timeout_ms<0){
      vb_t32_close(ep);free(owner);
      for(;;)sceKernelDelayThread(1000000); /* poll(NULL,0,-1) blocks forever */
    }
    vb_musl_epoll_event dummy;
    vb_t_epoll_wait(ep,&dummy,1,timeout_ms);
  }
  rc=ready;
  vb_t32_close(ep);
  free(owner);
  return rc;
}

/* ---------------- epoll with the musl ARM layout ----------------
 * musl packs struct epoll_event only on x86_64; on ARM it is
 * {uint32_t events; uint32_t pad; uint64_t data} = 16 bytes. Confirmed in
 * libcobalt: the epoll message pump passes a 256-byte array with
 * maxevents=16, walks it with a 16-byte stride and reads data at +8
 * (img+0x01fd7ee0..0x01fd7f28). The stage 22 adapters use the 12-byte
 * packed form, so these thunks convert at the boundary. */
typedef struct{uint32_t events;uint32_t pad;uint64_t data;}vb_musl_epoll_event16;
_Static_assert(sizeof(vb_musl_epoll_event16)==16,"musl ARM epoll_event");
int vb_t34_epoll_ctl(int ep,int op,int fd,const vb_musl_epoll_event16*ev){
  vb_musl_epoll_event e;memset(&e,0,sizeof(e));
  if(ev){e.events=ev->events;e.data=ev->data;}
  return vb_t_epoll_ctl(ep,op,fd,ev?&e:NULL);
}
int vb_t34_epoll_wait(int ep,vb_musl_epoll_event16*ev,int n,int ms){
  if(n<=0||!ev)return vb_t_epoll_wait(ep,(vb_musl_epoll_event*)ev,n,ms); /* same EINVAL/EFAULT path */
  enum{CHUNK=64};
  vb_musl_epoll_event tmp[CHUNK];
  int want=n<CHUNK?n:CHUNK; /* level-triggered: the rest is reported on the next call */
  int r=vb_t_epoll_wait(ep,tmp,want,ms);
  for(int i=0;i<r;i++){ev[i].events=tmp[i].events;ev[i].pad=0;ev[i].data=tmp[i].data;}
  return r;
}

/* ---------------- getifaddrs / freeifaddrs ----------------
 * musl struct ifaddrs (ARM, 28 bytes): next, name, flags, addr, netmask,
 * broadaddr/dstaddr, data. The Vita has one Wi-Fi interface; its IPv4
 * address and netmask come from SceNetCtl. Loopback is always listed.
 * Everything lives in one malloc block so freeifaddrs is a single free. */
#include <psp2/net/netctl.h>
#include <psp2/net/net.h>
typedef struct vb_musl_ifaddrs{
  struct vb_musl_ifaddrs*next;char*name;unsigned flags;
  void*addr;void*netmask;void*broad;void*data;
}vb_musl_ifaddrs;
_Static_assert(sizeof(vb_musl_ifaddrs)==28,"musl ifaddrs");
typedef struct{uint16_t family;uint16_t port;uint32_t addr;uint8_t zero[8];}vb_sin34;
typedef struct{vb_musl_ifaddrs ifa;vb_sin34 addr,mask,broad;char name[8];}vb_ifent34;
#define VB_IFF_UP 0x1
#define VB_IFF_BROADCAST 0x2
#define VB_IFF_LOOPBACK 0x8
#define VB_IFF_RUNNING 0x40
#define VB_IFF_MULTICAST 0x1000
static int parse_ipv4(const char*s,uint32_t*out){
  unsigned v[4];int n=0;const char*p=s;
  for(n=0;n<4;n++){
    unsigned x=0;int d=0;
    while(*p>='0'&&*p<='9'){x=x*10+(unsigned)(*p-'0');p++;d++;if(x>255)return 0;}
    if(!d)return 0;
    v[n]=x;
    if(n<3){if(*p!='.')return 0;p++;}
  }
  if(*p)return 0;
  *out=(uint32_t)(v[0]|(v[1]<<8)|(v[2]<<16)|(v[3]<<24)); /* network order in memory */
  return 1;
}
static void fill_ent(vb_ifent34*e,const char*name,uint32_t ip,uint32_t mask,unsigned flags){
  memset(e,0,sizeof(*e));
  strcpy(e->name,name);
  e->addr.family=2;e->addr.addr=ip;
  e->mask.family=2;e->mask.addr=mask;
  e->ifa.name=e->name;e->ifa.flags=flags;e->ifa.addr=&e->addr;e->ifa.netmask=&e->mask;
  if(flags&VB_IFF_BROADCAST){e->broad.family=2;e->broad.addr=ip|~mask;e->ifa.broad=&e->broad;}
}
int vb_t34_getifaddrs(vb_musl_ifaddrs**out){
  if(!out)return set_err(VB_LINUX_EFAULT);
  vb_ifent34*e=(vb_ifent34*)calloc(2,sizeof(vb_ifent34));
  if(!e)return set_err(VB_LINUX_ENOMEM);
  fill_ent(&e[0],"lo",0x0100007Fu,0x000000FFu,VB_IFF_UP|VB_IFF_LOOPBACK|VB_IFF_RUNNING);
  SceNetCtlInfo ip,mask;uint32_t a=0,m=0;
  int st=-1;
  if(sceNetCtlInetGetState(&st)>=0&&st==SCE_NETCTL_STATE_CONNECTED&&
     sceNetCtlInetGetInfo(SCE_NETCTL_INFO_GET_IP_ADDRESS,&ip)>=0&&parse_ipv4(ip.ip_address,&a)&&
     sceNetCtlInetGetInfo(SCE_NETCTL_INFO_GET_NETMASK,&mask)>=0&&parse_ipv4(mask.netmask,&m)&&a){
    fill_ent(&e[1],"wlan0",a,m,VB_IFF_UP|VB_IFF_BROADCAST|VB_IFF_RUNNING|VB_IFF_MULTICAST);
    e[0].ifa.next=&e[1].ifa;
  }
  *out=&e[0].ifa; /* e[0] is the start of the block */
  return 0;
}
void vb_t34_freeifaddrs(vb_musl_ifaddrs*ifa){free(ifa);}
