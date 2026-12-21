/* Stage 26 tests. Every call goes through a pointer read back from the
 * patched Cobalt import slot (JUMP_SLOT), never directly to the adapter. */
#define FN(type,name) ((type)(uintptr_t)*(uint32_t*)(img+SLOT(name)))
typedef int*(*T_errno)(void);
typedef int(*T_socket)(int,int,int);
typedef int(*T_bind)(int,const vb_musl_sockaddr_in*,unsigned);
typedef int(*T_name)(int,vb_musl_sockaddr_in*,unsigned*);
typedef int(*T_listen)(int,int);
typedef int(*T_accept)(int,vb_musl_sockaddr_in*,unsigned*);
typedef int(*T_close)(int);
typedef int(*T_getopt)(int,int,int,void*,unsigned*);
typedef int(*T_clock)(int,vb_musl_timespec*);
typedef int(*T_pair)(int,int,int,int*);
typedef ssize_t(*T_rw)(int,void*,size_t);
typedef ssize_t(*T_wr)(int,const void*,size_t);
typedef int(*T_gai)(const char*,const char*,const vb_musl_addrinfo*,vb_musl_addrinfo**);
typedef void(*T_freeai)(vb_musl_addrinfo*);
typedef const char*(*T_gaistr)(int);
typedef int(*T_epc)(int);
typedef int(*T_epctl)(int,int,int,const vb_musl_epoll_event*);
typedef int(*T_epw)(int,vb_musl_epoll_event*,int,int);

static int stage26_errno_tests(void){
  T_errno loc=FN(T_errno,"__errno_location");
  T_socket mk=FN(T_socket,"socket");
  T_bind bnd=FN(T_bind,"bind");
  T_getopt gopt=FN(T_getopt,"getsockopt");
  T_clock clk=FN(T_clock,"clock_gettime");
  T_close cls=FN(T_close,"close");
  int *e1=loc(),*e2=loc();
  vb_musl_sockaddr_in any={0};any.family=VB_AF_INET;
  *e1=0;
  int r_badf=bnd(0x1FFFFF,&any,sizeof(any));int v_badf=*e1;
  int r_v6=mk(VB_AF_INET6,VB_SOCK_STREAM,0);int v_v6=*e1;
  int r_raw=mk(VB_AF_INET,3,0);int v_raw=*e1;
  int s=mk(VB_AF_INET,VB_SOCK_DGRAM,0);
  int opt=0;unsigned ol=sizeof(opt);
  int r_opt=s>=0?gopt(s,VB_SOL_SOCKET,0x7777,&opt,&ol):0;int v_opt=*e1;
  *e1=1234;
  vb_musl_timespec ts={0};
  int r_ok=clk(VB_MUSL_CLOCK_MONOTONIC,&ts);int v_ok=*e1;
  int r_einval=clk(77,&ts);int v_einval=*e1;
  int closed=s>=0?cls(s):-1;
  logmsg("STAGE26_ERRNO loc=%p/%p badf=%d/%d v6=%d/%d raw=%d/%d opt=%d/%d keep=%d/%d badclock=%d/%d close=%d fallbacks=%u unmapped=%u",
    (void*)e1,(void*)e2,r_badf,v_badf,r_v6,v_v6,r_raw,v_raw,r_opt,v_opt,r_ok,v_ok,
    r_einval,v_einval,closed,vb_musl_errno_fallbacks(),vb_musl_errno_unmapped());
  return e1&&e1==e2&&r_badf==-1&&v_badf==VB_LINUX_EBADF&&
    r_v6==-1&&v_v6==VB_LINUX_EAFNOSUPPORT&&r_raw==-1&&v_raw==94&&
    s>=0&&r_opt==-1&&v_opt==92&&r_ok==0&&v_ok==1234&&
    r_einval==-1&&v_einval==VB_LINUX_EINVAL&&closed==0&&
    vb_musl_errno_fallbacks()==0&&vb_musl_errno_unmapped()==0;
}

static int wait_writable(int fd,int ms,unsigned*mask){
  T_epc epc=FN(T_epc,"epoll_create1");T_epctl ctl=FN(T_epctl,"epoll_ctl");
  T_epw epw=FN(T_epw,"epoll_wait");T_close cls=FN(T_close,"close");
  int ep=epc(0);if(ep<0)return -1;
  vb_musl_epoll_event in={0},out[2]={{0}};
  in.events=VB_EPOLLOUT|VB_EPOLLERR|VB_EPOLLHUP;
  uint64_t tag=(uint64_t)(uint32_t)fd;memcpy((unsigned char*)&in+4,&tag,8);
  int n=-1;
  if(ctl(ep,VB_EPOLL_CTL_ADD,fd,&in)==0)n=epw(ep,out,2,ms);
  *mask=n>0?out[0].events:0;
  cls(ep);
  return n;
}

static int stage26_connect_tests(void){
  T_errno loc=FN(T_errno,"__errno_location");
  T_socket mk=FN(T_socket,"socket");T_bind bnd=FN(T_bind,"bind");
  T_name nm=FN(T_name,"getsockname");T_listen lst=FN(T_listen,"listen");
  T_bind con=FN(T_bind,"connect");T_accept acc=FN(T_accept,"accept");
  T_getopt gopt=FN(T_getopt,"getsockopt");T_close cls=FN(T_close,"close");
  int *err=loc();
  /* 1) non-blocking connect to a live loopback listener */
  int srv=mk(VB_AF_INET,VB_SOCK_STREAM,0);
  vb_musl_sockaddr_in a={0};a.family=VB_AF_INET;a.address_be=sceNetHtonl(0x7f000001u);
  unsigned al=sizeof(a);
  int b=bnd(srv,&a,sizeof(a)),n=nm(srv,&a,&al),l=lst(srv,4);
  int cli=mk(VB_AF_INET,VB_SOCK_STREAM|VB_SOCK_NONBLOCK|VB_SOCK_CLOEXEC,0);
  *err=0;
  int c=con(cli,&a,sizeof(a));int ce=*err;
  unsigned m1=0;int w1=wait_writable(cli,1500,&m1);
  int soerr=-1;unsigned sl=sizeof(soerr);int g1=gopt(cli,VB_SOL_SOCKET,VB_SO_ERROR,&soerr,&sl);
  vb_musl_sockaddr_in pa={0};unsigned pl=sizeof(pa);
  int acc_fd=acc(srv,&pa,&pl);
  int cl1=cls(cli),cl2=acc_fd>=0?cls(acc_fd):-1;
  /* 2) refused: port taken from a listener that is then closed */
  int cl3=cls(srv);
  int cli2=mk(VB_AF_INET,VB_SOCK_STREAM|VB_SOCK_NONBLOCK,0);
  *err=0;
  int c2=con(cli2,&a,sizeof(a));int ce2=*err;
  /* Windows hosts retry a refused loopback SYN for ~2 s, so allow 6 s. */
  unsigned m2=0;int w2=(c2<0&&ce2==VB_LINUX_EINPROGRESS)?wait_writable(cli2,6000,&m2):0;
  int soerr2=-1;unsigned sl2=sizeof(soerr2);
  int g2=gopt(cli2,VB_SOL_SOCKET,VB_SO_ERROR,&soerr2,&sl2);
  *err=0;int again2=con(cli2,&a,sizeof(a));int again2_err=*err;
  int final_err=(c2<0&&ce2!=VB_LINUX_EINPROGRESS)?ce2:soerr2;
  int cl4=cls(cli2);
  logmsg("STAGE26_CONNECT live: bind=%d name=%d listen=%d connect=%d errno=%d epoll=%d mask=0x%x so_error=%d/%d accept=%d closes=%d/%d/%d",
    b,n,l,c,ce,w1,m1,g1,soerr,acc_fd,cl1,cl2,cl3);
  logmsg("STAGE26_CONNECT refused: connect=%d errno=%d epoll=%d mask=0x%x so_error=%d/%d reconnect=%d/%d final=%d close=%d open=%d",
    c2,ce2,w2,m2,g2,soerr2,again2,again2_err,final_err,cl4,vb_net_open_count());
  int live_ok=b==0&&n==0&&l==0&&(c==0||(c==-1&&ce==VB_LINUX_EINPROGRESS))&&
    w1==1&&(m1&VB_EPOLLOUT)&&g1==0&&soerr==0&&acc_fd>=0&&cl1==0&&cl2==0&&cl3==0;
  int refused_ok=(final_err==VB_LINUX_ECONNREFUSED||again2_err==VB_LINUX_ECONNREFUSED)&&g2==0&&cl4==0&&vb_net_open_count()==0;
  return live_ok&&refused_ok;
}

static int stage26_socketpair_tests(void){
  T_errno loc=FN(T_errno,"__errno_location");
  T_pair pair=FN(T_pair,"socketpair");
  T_wr wr=FN(T_wr,"write");T_rw rd=FN(T_rw,"read");T_close cls=FN(T_close,"close");
  int *err=loc();
  int sv[2]={-1,-1};
  int r=pair(VB_AF_UNIX,VB_SOCK_STREAM|VB_SOCK_CLOEXEC,0,sv);
  const char ping[]="stage26 ping",pong[]="stage26 pong!";
  char b1[32]={0},b2[32]={0};
  ssize_t w1=r==0?wr(sv[0],ping,sizeof(ping)):-1;
  ssize_t r1=w1>0?rd(sv[1],b1,sizeof(b1)):-1;
  ssize_t w2=r==0?wr(sv[1],pong,sizeof(pong)):-1;
  ssize_t r2=w2>0?rd(sv[0],b2,sizeof(b2)):-1;
  int c0=r==0?cls(sv[0]):-1,c1=r==0?cls(sv[1]):-1;
  int nb[2]={-1,-1};
  int rnb=pair(VB_AF_UNIX,VB_SOCK_STREAM|VB_SOCK_NONBLOCK,0,nb);
  char empty[4];*err=0;
  ssize_t again=rnb==0?rd(nb[0],empty,sizeof(empty)):0;int again_err=*err;
  int c2=rnb==0?cls(nb[0]):-1,c3=rnb==0?cls(nb[1]):-1;
  int dummy[2];
  *err=0;int rd_dgram=pair(VB_AF_UNIX,VB_SOCK_DGRAM,0,dummy);int e_dgram=*err;
  *err=0;int rd_inet=pair(VB_AF_INET,VB_SOCK_STREAM,0,dummy);int e_inet=*err;
  logmsg("STAGE26_SOCKETPAIR r=%d sv=%d/%d w=%d/%d r=%d/%d close=%d/%d nonblock=%d read=%d errno=%d close=%d/%d dgram=%d/%d inet=%d/%d open=%d",
    r,sv[0],sv[1],(int)w1,(int)w2,(int)r1,(int)r2,c0,c1,rnb,(int)again,again_err,c2,c3,
    rd_dgram,e_dgram,rd_inet,e_inet,vb_net_open_count());
  return r==0&&w1==(ssize_t)sizeof(ping)&&r1==(ssize_t)sizeof(ping)&&!memcmp(b1,ping,sizeof(ping))&&
    w2==(ssize_t)sizeof(pong)&&r2==(ssize_t)sizeof(pong)&&!memcmp(b2,pong,sizeof(pong))&&
    c0==0&&c1==0&&rnb==0&&again==-1&&again_err==VB_LINUX_EAGAIN&&c2==0&&c3==0&&
    rd_dgram==-1&&e_dgram==VB_LINUX_EOPNOTSUPP&&rd_inet==-1&&e_inet==VB_LINUX_EOPNOTSUPP&&
    vb_net_open_count()==0;
}

static int count_ai(const vb_musl_addrinfo*ai){int n=0;for(;ai;ai=ai->ai_next)n++;return n;}
static int ai_is(const vb_musl_addrinfo*ai,uint32_t host,int port,int type){
  if(!ai||ai->ai_family!=VB_AF_INET||ai->ai_addrlen!=16||!ai->ai_addr)return 0;
  const vb_musl_sockaddr_in*sa=(const vb_musl_sockaddr_in*)ai->ai_addr;
  return sa->family==VB_AF_INET&&sa->address_be==sceNetHtonl(host)&&
         sa->port_be==sceNetHtons((unsigned short)port)&&(type==0||ai->ai_socktype==type);
}
static int stage26_dns_tests(void){
  T_gai gai=FN(T_gai,"getaddrinfo");T_freeai fai=FN(T_freeai,"freeaddrinfo");
  T_gaistr gstr=FN(T_gaistr,"gai_strerror");
  vb_musl_addrinfo h={0},*r1=NULL,*r2=NULL,*r3=NULL,*bad=NULL;
  h.ai_socktype=VB_SOCK_STREAM;
  int g1=gai("127.0.0.1","8080",&h,&r1);
  int ok1=g1==0&&count_ai(r1)==1&&ai_is(r1,0x7f000001u,8080,VB_SOCK_STREAM)&&r1->ai_protocol==VB_TCP;
  int g2=gai("LocalHost",NULL,NULL,&r2);
  int ok2=g2==0&&count_ai(r2)==2&&ai_is(r2,0x7f000001u,0,VB_SOCK_STREAM)&&ai_is(r2->ai_next,0x7f000001u,0,VB_SOCK_DGRAM);
  vb_musl_addrinfo hp={0};hp.ai_flags=VB_AI_PASSIVE|VB_AI_NUMERICSERV;hp.ai_socktype=VB_SOCK_DGRAM;
  int g3=gai(NULL,"443",&hp,&r3);
  int ok3=g3==0&&count_ai(r3)==1&&ai_is(r3,0,443,VB_SOCK_DGRAM)&&r3->ai_protocol==VB_UDP;
  vb_musl_addrinfo h6={0};h6.ai_family=VB_AF_INET6;
  vb_musl_addrinfo hn={0};hn.ai_flags=VB_AI_NUMERICHOST;
  vb_musl_addrinfo hf={0};hf.ai_flags=0x8000;
  int e_v6lit=gai("::1",NULL,NULL,&bad);
  int e_v6fam=gai("127.0.0.1",NULL,&h6,&bad);
  int e_num=gai("vita.invalid",NULL,&hn,&bad);
  int e_srv=gai("127.0.0.1","no-such-service",NULL,&bad);
  int e_flags=gai("127.0.0.1",NULL,&hf,&bad);
  int e_none=gai(NULL,NULL,NULL,&bad);
  const char*msg=gstr(VB_EAI_NONAME);
  fai(r1);fai(r2);fai(r3);
  logmsg("STAGE26_GAI numeric=%d/%d localhost=%d/%d passive=%d/%d v6lit=%d v6fam=%d numerichost=%d service=%d flags=%d none=%d bad=%p str='%s'",
    g1,ok1,g2,ok2,g3,ok3,e_v6lit,e_v6fam,e_num,e_srv,e_flags,e_none,(void*)bad,msg?msg:"(null)");
  /* Real DNS through the SceNet resolver: informational only, because the
   * emulator host network may be offline. Not a pass/fail criterion. */
  vb_musl_addrinfo hs={0},*d=NULL;hs.ai_socktype=VB_SOCK_STREAM;
  int gd=gai("example.com","443",&hs,&d);
  const vb_musl_sockaddr_in*ds=d?(const vb_musl_sockaddr_in*)d->ai_addr:NULL;
  uint32_t ip=ds?ds->address_be:0;
  logmsg("STAGE26_DNS_INFO example.com rc=%d native=0x%08x n=%d ip=%u.%u.%u.%u",
    gd,(unsigned)vb_musl_dns_last_native(),count_ai(d),ip&255,(ip>>8)&255,(ip>>16)&255,ip>>24);
  fai(d);
  vb_musl_addrinfo*x=NULL;
  int gx=gai("vitabrowser-nonexistent.invalid",NULL,NULL,&x);
  logmsg("STAGE26_DNS_INFO invalid rc=%d native=0x%08x n=%d",gx,(unsigned)vb_musl_dns_last_native(),count_ai(x));
  fai(x);
  return ok1&&ok2&&ok3&&e_v6lit==VB_EAI_FAMILY&&e_v6fam==VB_EAI_FAMILY&&
    e_num==VB_EAI_NONAME&&e_srv==VB_EAI_SERVICE&&e_flags==VB_EAI_BADFLAGS&&
    e_none==VB_EAI_NONAME&&bad==NULL&&msg&&strcmp(msg,"Name does not resolve")==0;
}

static int stage26_clock64_test(void){
  const BindSlot*b=&bind_slots[bind_index("__clock_gettime64")];
  T_clock viajump=(T_clock)(uintptr_t)*(uint32_t*)(img+b->jump);
  T_clock viaglob=(T_clock)(uintptr_t)*(uint32_t*)(img+b->glob);
  vb_musl_timespec t1={0},t2={0};
  int r1=viajump(VB_MUSL_CLOCK_MONOTONIC,&t1);
  int r2=viaglob(VB_MUSL_CLOCK_REALTIME,&t2);
  logmsg("STAGE26_CLOCK64 jump=%d sec=%lld nsec=%d glob=%d realtime_sec=%lld same_fn=%d",
    r1,(long long)t1.tv_sec,t1.tv_nsec,r2,(long long)t2.tv_sec,viajump==viaglob);
  return r1==0&&r2==0&&viajump==viaglob&&t1.tv_nsec>=0&&t1.tv_nsec<1000000000&&t2.tv_sec>1700000000LL;
}

static int stage26_tests(void){
  int e=stage26_errno_tests();logmsg("STAGE26_RESULT errno=%d",e);
  int c=stage26_connect_tests();logmsg("STAGE26_RESULT connect_so_error=%d",c);
  int p=stage26_socketpair_tests();logmsg("STAGE26_RESULT socketpair=%d",p);
  int d=stage26_dns_tests();logmsg("STAGE26_RESULT getaddrinfo=%d",d);
  int k=stage26_clock64_test();logmsg("STAGE26_RESULT clock64=%d",k);
  int term=vb_net_finish();
  logmsg("STAGE26_SUMMARY errno=%d connect=%d socketpair=%d dns=%d clock64=%d net_term=%d",e,c,p,d,k,term);
  return e&&c&&p&&d&&k&&term==0;
}
