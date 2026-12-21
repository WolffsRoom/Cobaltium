/* Stage 26 copy of fcntl_stage22/eventfd_epoll.c (EPOLLERR/EPOLLHUP accepted in interest mask). */
/*
 * VitaBrowser Starboard 18 POSIX eventfd/epoll experimental backend.
 * Implements real counter + blocking read/write + condition variable wakeups.
 * Stage 17: eventfd counters and virtual SceNet UDP sockets in one epoll.
 * Regular files and unsupported fd kinds return ENOTSUP.
 * No upstream Chromium source files modified. No login/storage data accessed.
 */
#include "../compat/fcntl_stage22/eventfd_epoll.h"
#include "../compat/fcntl_stage22/musl_net_nb.h"
#include <psp2/net/net.h>
#include <pthread.h>
#include <errno.h>
#include <time.h>
#include <stdint.h>
#include <string.h>
#include <limits.h>
extern void*vb_inflight_begin(const char*,uint32_t);extern void vb_inflight_end(void*);

#define EVENTS_MAX 48
#define EPOLLS_MAX 16
#define WATCH_MAX 48
#define EFD_FIRST 0x400000
#define EPOLL_FIRST 0x500000
typedef struct { int fd;uint64_t count;int flags;uint32_t t_us;} Efd;
/* write -> read latency of eventfd wakeups, in kobj.log: a lost wakeup shows here */
volatile unsigned vb_ev_wakes=0,vb_ev_slow=0,vb_ev_max_ms=0;
extern unsigned sceKernelGetProcessTimeLow(void);
typedef struct {int fd;int target;uint32_t interest;uint64_t data;} Watch;
typedef struct {int fd;int native_epfd;Watch watch[WATCH_MAX];pthread_cond_t cv;} Poll;
static Efd efds[EVENTS_MAX]={0};
static Poll polls[EPOLLS_MAX]={0};
static int next_ev=EFD_FIRST,next_ep=EPOLL_FIRST;
static pthread_mutex_t lock=PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t changed=PTHREAD_COND_INITIALIZER;

static Efd* getefd(int fd){
 for(int i=0;i<EVENTS_MAX;i++)if(efds[i].fd!=0 && efds[i].fd==fd)return &efds[i];
 return NULL;
}
static Poll* getpoll(int fd){
 for(int i=0;i<EPOLLS_MAX;i++)if(polls[i].fd!=0 && polls[i].fd==fd)return &polls[i];
 return NULL;
}
/* lock held. Every poller used to wake for every eventfd read and write in
   the process; now only those watching this fd, plus blocked read/write. */
static void notify_fd(int fd,uint32_t ev){
 for(int i=0;i<EPOLLS_MAX;i++)if(polls[i].fd)
  for(int j=0;j<WATCH_MAX;j++)if(polls[i].watch[j].target==fd){
   if(polls[i].watch[j].interest&ev)pthread_cond_broadcast(&polls[i].cv);
   break;
  }
 pthread_cond_broadcast(&changed);
}
static int add_ms(struct timespec*ts,int timeout){
 if(clock_gettime(CLOCK_REALTIME,ts)!=0)return -1;
 ts->tv_sec += timeout/1000;
 long ns=ts->tv_nsec+(long)(timeout%1000)*1000000L;
 if(ns>=1000000000L){ts->tv_sec++;ns-=1000000000L;}
 ts->tv_nsec=ns;
 return 0;
}
int vb_posix_eventfd(unsigned int initval,int flags){
 if(flags & ~(VB_EFD_SEMAPHORE|VB_EFD_NONBLOCK|VB_EFD_CLOEXEC)){
   errno=EINVAL;return -1;
 }
 pthread_mutex_lock(&lock);
 int result=-1;
 for(int i=0;i<EVENTS_MAX;i++){
  if(efds[i].fd==0){
   if(next_ev==INT_MAX){errno=EMFILE;break;}
   efds[i]=(Efd){next_ev++,(uint64_t)initval,flags};
   result=efds[i].fd;
   pthread_cond_broadcast(&changed);
   break;
  }
 }
 if(result<0 && errno!=EMFILE)errno=EMFILE;
 pthread_mutex_unlock(&lock);
 return result;
}
ssize_t vb_posix_eventfd_read(int fd,void*buf,size_t len){
 if(!buf){errno=EFAULT;return -1;}
 if(len<8){errno=EINVAL;return -1;}
 pthread_mutex_lock(&lock);
 Efd*e=getefd(fd);
 if(!e){pthread_mutex_unlock(&lock);errno=EBADF;return -1;}
 while(e->count==0){
  if(e->flags&VB_EFD_NONBLOCK){pthread_mutex_unlock(&lock);errno=EAGAIN;return -1;}
  pthread_cond_wait(&changed,&lock);
  e=getefd(fd);
  if(!e){pthread_mutex_unlock(&lock);errno=EBADF;return -1;}
 }
 {unsigned ms=(sceKernelGetProcessTimeLow()-e->t_us)/1000;vb_ev_wakes++;if(ms>200)vb_ev_slow++;if(ms>vb_ev_max_ms)vb_ev_max_ms=ms;}
 uint64_t value;
 if(e->flags&VB_EFD_SEMAPHORE){value=1;e->count--;}
 else{value=e->count;e->count=0;}
 memcpy(buf,&value,8);
 notify_fd(fd,VB_EPOLLOUT);
 pthread_mutex_unlock(&lock);
 return 8;
}
ssize_t vb_posix_eventfd_write(int fd,const void*buf,size_t len){
 if(!buf){errno=EFAULT;return -1;}
 if(len<8){errno=EINVAL;return -1;}
 uint64_t amount;memcpy(&amount,buf,8);
 if(amount==UINT64_MAX){errno=EINVAL;return -1;}
 pthread_mutex_lock(&lock);
 Efd*e=getefd(fd);
 if(!e){pthread_mutex_unlock(&lock);errno=EBADF;return -1;}
 while(amount>UINT64_MAX-1-e->count){
  if(e->flags&VB_EFD_NONBLOCK){pthread_mutex_unlock(&lock);errno=EAGAIN;return -1;}
  pthread_cond_wait(&changed,&lock);
  e=getefd(fd);
  if(!e){pthread_mutex_unlock(&lock);errno=EBADF;return -1;}
 }
 if(!e->count)e->t_us=sceKernelGetProcessTimeLow();
 e->count+=amount;
 notify_fd(fd,VB_EPOLLIN);
 pthread_mutex_unlock(&lock);
 return 8;
}
int vb_posix_eventfd_close(int fd){
 pthread_mutex_lock(&lock);
 Efd*e=getefd(fd);
 if(!e){pthread_mutex_unlock(&lock);errno=EBADF;return -1;}
 memset(e,0,sizeof(*e));
 for(int i=0;i<EPOLLS_MAX;i++)if(polls[i].fd)
  for(int j=0;j<WATCH_MAX;j++)if(polls[i].watch[j].target==fd)
   memset(&polls[i].watch[j],0,sizeof(polls[i].watch[j]));
 pthread_cond_broadcast(&changed);
 pthread_mutex_unlock(&lock);
 return 0;
}
int vb_posix_epoll_create1(int flags){
 if(flags!=0 && flags!=VB_EPOLL_CLOEXEC){errno=EINVAL;return -1;}
 pthread_mutex_lock(&lock);
 int result=-1;
 for(int i=0;i<EPOLLS_MAX;i++)if(!polls[i].fd){
  if(next_ep==INT_MAX){errno=EMFILE;break;}
  memset(&polls[i],0,sizeof(polls[i]));
  polls[i].fd=next_ep++;
  polls[i].native_epfd=-1;
  result=polls[i].fd;break;
 }
 if(result<0)errno=EMFILE;
 pthread_mutex_unlock(&lock);
 return result;
}
int vb_posix_epoll_ctl(int epfd,int op,int fd,const vb_musl_epoll_event*event){
 pthread_mutex_lock(&lock);
 Poll*p=getpoll(epfd);
 if(!p){pthread_mutex_unlock(&lock);errno=EBADF;return -1;}
 int is_eventfd=getefd(fd)!=NULL;
 int native_socket=-1;
 if(!is_eventfd && fd>=0x100000 && fd<0x200000)
   native_socket=vb_net_native_handle(fd);
 if(!is_eventfd && native_socket<0) {
  pthread_mutex_unlock(&lock);
  errno=(fd>=EFD_FIRST&&fd<next_ev) ? EBADF :
        ((fd>=0x100000&&fd<0x200000)?EBADF:ENOTSUP);
  return -1;
 }
 if(op!=VB_EPOLL_CTL_ADD&&op!=VB_EPOLL_CTL_MOD&&op!=VB_EPOLL_CTL_DEL){
  pthread_mutex_unlock(&lock);errno=EINVAL;return -1;
 }
 if(op!=VB_EPOLL_CTL_DEL && !event){
  pthread_mutex_unlock(&lock);errno=EFAULT;return -1;
 }
 int existing=-1,empty=-1;
 for(int i=0;i<WATCH_MAX;i++){
  if(p->watch[i].target==fd)existing=i;
  if(p->watch[i].target==0&&empty<0)empty=i;
 }
 if(op==VB_EPOLL_CTL_DEL){
  if(existing<0){pthread_mutex_unlock(&lock);errno=ENOENT;return -1;}
  if(!is_eventfd){
    if(p->native_epfd<0){pthread_mutex_unlock(&lock);errno=EIO;return -1;}
    int rc=sceNetEpollControl(p->native_epfd,SCE_NET_EPOLL_CTL_DEL,native_socket,NULL);
    if(rc<0){pthread_mutex_unlock(&lock);errno=EIO;return -1;}
  }
  memset(&p->watch[existing],0,sizeof(Watch));
 } else {
  /* Stage 26: Linux always reports EPOLLERR/EPOLLHUP and accepts them in
     the interest mask; they are ignored there. ET/ONESHOT stay ENOTSUP. */
  uint32_t mask=event->events&~(VB_EPOLLERR|VB_EPOLLHUP);
  if((mask&~(VB_EPOLLIN|VB_EPOLLOUT))!=0){
   pthread_mutex_unlock(&lock);errno=ENOTSUP;return -1;
  }
  if(op==VB_EPOLL_CTL_ADD){
   if(existing>=0){pthread_mutex_unlock(&lock);errno=EEXIST;return -1;}
   if(empty<0){pthread_mutex_unlock(&lock);errno=ENOSPC;return -1;}
   existing=empty;
  }else if(existing<0){pthread_mutex_unlock(&lock);errno=ENOENT;return -1;}
  uint64_t data=0;
  memcpy(&data,(const unsigned char*)event+4,8);
  if(!is_eventfd) {
    if(p->native_epfd<0){
      p->native_epfd=sceNetEpollCreate("VitaBrowserMixed17",0);
      if(p->native_epfd<0){pthread_mutex_unlock(&lock);errno=EIO;return -1;}
    }
    SceNetEpollEvent native={0};
    if(mask&VB_EPOLLIN)native.events|=SCE_NET_EPOLLIN;
    if(mask&VB_EPOLLOUT)native.events|=SCE_NET_EPOLLOUT;
    native.data.u64=(uint64_t)(uint32_t)fd;
    int action=op==VB_EPOLL_CTL_ADD?SCE_NET_EPOLL_CTL_ADD:SCE_NET_EPOLL_CTL_MOD;
    int rc=sceNetEpollControl(p->native_epfd,action,native_socket,&native);
    if(rc<0){pthread_mutex_unlock(&lock);errno=EIO;return -1;}
  }
  p->watch[existing]=(Watch){epfd,fd,mask,data};
 }
 pthread_cond_broadcast(&p->cv);
 pthread_mutex_unlock(&lock);
 return 0;
}
int vb_posix_epoll_wait(int epfd,vb_musl_epoll_event*events,int maxevents,int timeout_ms){
 if(maxevents<=0||timeout_ms< -1){errno=EINVAL;return -1;}
 if(!events){errno=EFAULT;return -1;}
 pthread_mutex_lock(&lock);
 Poll*p=getpoll(epfd);
 if(!p){pthread_mutex_unlock(&lock);errno=EBADF;return -1;}
 struct timespec deadline={0};
 if(timeout_ms>0&&add_ms(&deadline,timeout_ms)!=0){
  pthread_mutex_unlock(&lock);errno=EIO;return -1;
 }
 int slices=0;
 for(;;){
  p=getpoll(epfd);
  if(!p){pthread_mutex_unlock(&lock);errno=EBADF;return -1;}
  int n=0;
  for(int i=0;i<WATCH_MAX&&n<maxevents;i++){
   Watch*w=&p->watch[i];
   if(!w->target)continue;
   Efd*e=getefd(w->target);
   if(!e)continue;
   uint32_t ready=0;
   if((w->interest&VB_EPOLLIN)&&e->count>0)ready|=VB_EPOLLIN;
   if((w->interest&VB_EPOLLOUT)&&e->count<UINT64_MAX-1)ready|=VB_EPOLLOUT;
   if(ready){
    vb_musl_epoll_event next;
    next.events=ready;
    memcpy((unsigned char*)&next+4,&w->data,8);
    memcpy((unsigned char*)events+(size_t)n*sizeof(next),&next,sizeof(next));
    n++;
   }
  }
  /* Native socket readiness and virtual eventfd readiness share the
     returned packed ARM/musl epoll_event stream, with distinct data64. */
  if(p->native_epfd>=0 && n<maxevents){
    SceNetEpollEvent native[WATCH_MAX]={{0}};
    int rc=sceNetEpollWait(p->native_epfd,native,WATCH_MAX,0);
    if(rc<0){pthread_mutex_unlock(&lock);errno=EIO;return -1;}
    for(int j=0;j<rc && n<maxevents;j++){
      int virtual_fd=(int)(uint32_t)native[j].data.u64;
      Watch*match=NULL;
      for(int k=0;k<WATCH_MAX;k++)
        if(p->watch[k].target==virtual_fd){match=&p->watch[k];break;}
      if(!match)continue;
      uint32_t mask=0;
      if(native[j].events&SCE_NET_EPOLLIN)mask|=VB_EPOLLIN;
      if(native[j].events&SCE_NET_EPOLLOUT)mask|=VB_EPOLLOUT;
      if(native[j].events&SCE_NET_EPOLLERR)mask|=VB_EPOLLERR;
      if(native[j].events&SCE_NET_EPOLLHUP)mask|=VB_EPOLLHUP;
      if(mask){
        vb_musl_epoll_event out={0};
        out.events=mask;
        memcpy((unsigned char*)&out+4,&match->data,8);
        memcpy((unsigned char*)events+(size_t)n*sizeof(out),&out,sizeof(out));
        n++;
      }
    }
  }
  if(n||timeout_ms==0){pthread_mutex_unlock(&lock);return n;}
  if(p->native_epfd>=0){
    /* Coarse fairness: blocking in native epoll for 10 ms maximum
       avoids indefinitely sleeping through an eventfd wake. */
    int delay=slices++<25?2:10; /* a reply often follows soon: react in 2 ms for the first 50 ms */
    if(timeout_ms>0) {
      struct timespec now={0};
      if(clock_gettime(CLOCK_REALTIME,&now)!=0){pthread_mutex_unlock(&lock);errno=EIO;return -1;}
      int64_t left_ms=(int64_t)(deadline.tv_sec-now.tv_sec)*1000+
              (int64_t)(deadline.tv_nsec-now.tv_nsec)/1000000;
      if(left_ms<=0){pthread_mutex_unlock(&lock);return 0;}
      if(left_ms<delay)delay=(int)left_ms;
      if(delay<1)delay=1;
    }
    SceNetEpollEvent wake[WATCH_MAX]={{0}};
    /* Stage 35: the native wait runs WITHOUT the global eventfd/epoll lock.
       Holding it here blocked every eventfd write (Chromium's message-pump
       wakeups) of every other thread for the whole epoll timeout: the
       network thread slept ~25 s inside the TLS handshake. The native epfd
       stays valid because epoll close takes the lock and this thread holds
       no reference besides the id; a closed id makes the wait fail, which
       is re-checked under the lock on the next pass. */
    int native_epfd=p->native_epfd;
    pthread_mutex_unlock(&lock);
    void*_if=vb_inflight_begin("sceNetEpollWait",(uint32_t)native_epfd);int rc=sceNetEpollWait(native_epfd,wake,WATCH_MAX,delay);vb_inflight_end(_if);
    pthread_mutex_lock(&lock);
    if(rc<0){
      if(!getpoll(epfd)){pthread_mutex_unlock(&lock);errno=EBADF;return -1;}
      if(getpoll(epfd)->native_epfd==native_epfd){pthread_mutex_unlock(&lock);errno=EIO;return -1;}
    }
    /* Readiness is recollected on the next pass using timeout 0. */
    continue;
  }
  int rc=(timeout_ms<0)?
    pthread_cond_wait(&p->cv,&lock):
    pthread_cond_timedwait(&p->cv,&lock,&deadline);
  if(rc==ETIMEDOUT){pthread_mutex_unlock(&lock);return 0;}
  if(rc!=0){pthread_mutex_unlock(&lock);errno=EIO;return -1;}
 }
}

int vb_posix_epoll_close(int fd){
 pthread_mutex_lock(&lock);
 Poll*p=getpoll(fd);
 if(!p){pthread_mutex_unlock(&lock);errno=EBADF;return -1;}
 if(p->native_epfd>=0){
  int rc=sceNetEpollDestroy(p->native_epfd);
  if(rc<0){pthread_mutex_unlock(&lock);errno=EIO;return -1;}
 }
 pthread_cond_broadcast(&p->cv);
 memset(p,0,sizeof(*p));
 pthread_cond_broadcast(&changed);
 pthread_mutex_unlock(&lock);
 return 0;
}

/* POSIX fcntl status metadata for virtual eventfds. Does not implement
 * process exec/fork; FD_CLOEXEC is recorded as a descriptor attribute. */
int vb_eventfd_get_status(int fd){
 pthread_mutex_lock(&lock);
 Efd*e=getefd(fd);
 int flags=e?(e->flags&VB_EFD_NONBLOCK):-1;
 pthread_mutex_unlock(&lock);
 if(flags<0)errno=EBADF;
 return flags;
}
int vb_eventfd_set_nonblocking(int fd,int enabled){
 if(enabled!=0 && enabled!=1){errno=EINVAL;return -1;}
 pthread_mutex_lock(&lock);
 Efd*e=getefd(fd);
 if(!e){pthread_mutex_unlock(&lock);errno=EBADF;return -1;}
 if(enabled)e->flags|=VB_EFD_NONBLOCK;else e->flags&=~VB_EFD_NONBLOCK;
 pthread_cond_broadcast(&changed);
 pthread_mutex_unlock(&lock);
 return 0;
}
int vb_eventfd_get_cloexec(int fd){
 pthread_mutex_lock(&lock);
 Efd*e=getefd(fd);
 int result=e?!!(e->flags&VB_EFD_CLOEXEC):-1;
 pthread_mutex_unlock(&lock);
 if(result<0)errno=EBADF;
 return result;
}
int vb_eventfd_set_cloexec(int fd,int enabled){
 if(enabled!=0&&enabled!=1){errno=EINVAL;return -1;}
 pthread_mutex_lock(&lock);
 Efd*e=getefd(fd);
 if(!e){pthread_mutex_unlock(&lock);errno=EBADF;return -1;}
 if(enabled)e->flags|=VB_EFD_CLOEXEC;else e->flags&=~VB_EFD_CLOEXEC;
 pthread_mutex_unlock(&lock);
 return 0;
}
