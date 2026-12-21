/* VitaBrowser stage 26: musl getaddrinfo ABI over SceNet resolver (IPv4). */
#include "musl_dns.h"
#include "musl_net26.h"
#include <psp2/net/net.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

static volatile int last_native=0;
int vb_musl_dns_last_native(void){return last_native;}

typedef struct{vb_musl_addrinfo ai;vb_musl_sockaddr_in sa;char canon[];}Node;

static int parse_port(const char*service,int flags,int*port){
  *port=0;
  if(!service)return 0;
  if(*service){
    char*end=NULL;long v=strtol(service,&end,10);
    if(end&&*end==0&&service[0]>='0'&&service[0]<='9'){
      if(v<0||v>65535)return VB_EAI_SERVICE;
      *port=(int)v;return 0;
    }
  }
  if(flags&VB_AI_NUMERICSERV)return VB_EAI_NONAME;
  /* IANA well-known names that Chromium may pass; nothing else is guessed. */
  if(strcmp(service,"http")==0){*port=80;return 0;}
  if(strcmp(service,"https")==0){*port=443;return 0;}
  return VB_EAI_SERVICE;
}
/* Strict dotted-quad parse (sceNetInetPton semantics, no legacy forms). */
static int parse_ipv4(const char*s,uint32_t*be){
  SceNetInAddr a;
  if(sceNetInetPton(SCE_NET_AF_INET,s,&a)!=1)return 0;
  *be=a.s_addr;return 1;
}
static int resolve(const char*node,uint32_t*be){
  if(vb_net_init()<0)return VB_EAI_SYSTEM;
  int rid=sceNetResolverCreate("VB_getaddrinfo",NULL,0);
  if(rid<0){last_native=rid;errno=ENOMEM;return VB_EAI_SYSTEM;}
  SceNetInAddr a={0};
  /* timeout/retry 0 = system defaults (blocking lookup on this thread). */
  int rc=sceNetResolverStartNtoa(rid,node,&a,0,0,0);
  sceNetResolverDestroy(rid);
  last_native=rc;
  if(rc>=0){
    if(a.s_addr==0)return VB_EAI_NONAME;
    *be=a.s_addr;return 0;
  }
  unsigned low=(unsigned)rc&0xFFu;
  if(((unsigned)rc&0xFFFFFF00u)!=0x80410100u)return VB_EAI_FAIL;
  switch(low){
    case SCE_NET_RESOLVER_ENOHOST:case SCE_NET_RESOLVER_ENORECORD:
    case SCE_NET_RESOLVER_EFORMAT:return VB_EAI_NONAME;
    case SCE_NET_RESOLVER_ETIMEDOUT:case SCE_NET_RESOLVER_ENODNS:
    case SCE_NET_RESOLVER_EBUSY:case SCE_NET_RESOLVER_ESERVERFAILURE:
      return VB_EAI_AGAIN;
    case SCE_NET_RESOLVER_ENOSPACE:return VB_EAI_MEMORY;
    case 0x0C:return VB_EAI_MEMORY; /* ENOMEM */
    /* Vita3K reports an unknown host as SCE_NET_ERROR_EHOSTUNREACH
       (0x80410141, observed in stage 26); a real Vita uses ENOHOST. */
    case SCE_NET_EHOSTUNREACH:return VB_EAI_NONAME;
    default:return VB_EAI_FAIL;
  }
}
int vb_musl_getaddrinfo(const char*node,const char*service,
                        const vb_musl_addrinfo*hints,vb_musl_addrinfo**res){
  if(!res)return VB_EAI_BADFLAGS;
  *res=NULL;
  int flags=0,family=0,socktype=0,protocol=0;
  if(hints){
    flags=hints->ai_flags;family=hints->ai_family;
    socktype=hints->ai_socktype;protocol=hints->ai_protocol;
    if(hints->ai_addrlen||hints->ai_addr||hints->ai_canonname||hints->ai_next)
      return VB_EAI_BADFLAGS; /* POSIX: other hint members must be zero */
  }
  const int known=VB_AI_PASSIVE|VB_AI_CANONNAME|VB_AI_NUMERICHOST|VB_AI_V4MAPPED|
                  VB_AI_ALL|VB_AI_ADDRCONFIG|VB_AI_NUMERICSERV;
  if(flags&~known)return VB_EAI_BADFLAGS;
  if(!node&&!service)return VB_EAI_NONAME;
  if(family!=0&&family!=VB_AF_INET)return VB_EAI_FAMILY;
  if(socktype!=0&&socktype!=VB_SOCK_STREAM&&socktype!=VB_SOCK_DGRAM)return VB_EAI_SOCKTYPE;
  if(protocol!=0&&protocol!=VB_TCP&&protocol!=VB_UDP)return VB_EAI_SOCKTYPE;
  if((socktype==VB_SOCK_STREAM&&protocol==VB_UDP)||(socktype==VB_SOCK_DGRAM&&protocol==VB_TCP))
    return VB_EAI_SOCKTYPE;
  int port=0,err=parse_port(service,flags,&port);
  if(err)return err;
  uint32_t be=0;
  if(!node){
    be=sceNetHtonl((flags&VB_AI_PASSIVE)?0u:0x7f000001u);
  }else if(parse_ipv4(node,&be)){
    /* numeric */
  }else if(strchr(node,':')){
    return VB_EAI_FAMILY; /* IPv6 literal, no IPv6 on SceNet */
  }else if(flags&VB_AI_NUMERICHOST){
    return VB_EAI_NONAME;
  }else if(strcasecmp(node,"localhost")==0||strcasecmp(node,"localhost.")==0){
    be=sceNetHtonl(0x7f000001u); /* RFC 6761 6.3 */
  }else{
    size_t n=strlen(node);
    if(n==0||n>SCE_NET_RESOLVER_HOSTNAME_LEN_MAX)return VB_EAI_NONAME;
    err=resolve(node,&be);
    if(err)return err;
  }
  const char*canon=(flags&VB_AI_CANONNAME)&&node?node:NULL;
  size_t canon_len=canon?strlen(canon)+1:0;
  struct{int type,proto;}kinds[2];int nk=0;
  if((socktype==0||socktype==VB_SOCK_STREAM)&&(protocol==0||protocol==VB_TCP))
    kinds[nk++]=(typeof(kinds[0])){VB_SOCK_STREAM,VB_TCP};
  if((socktype==0||socktype==VB_SOCK_DGRAM)&&(protocol==0||protocol==VB_UDP))
    kinds[nk++]=(typeof(kinds[0])){VB_SOCK_DGRAM,VB_UDP};
  vb_musl_addrinfo*head=NULL,**tail=&head;
  for(int i=0;i<nk;i++){
    size_t extra=(i==0)?canon_len:0;
    Node*x=(Node*)calloc(1,sizeof(Node)+extra);
    if(!x){vb_musl_freeaddrinfo(head);return VB_EAI_MEMORY;}
    x->sa.family=VB_AF_INET;
    x->sa.port_be=sceNetHtons((unsigned short)port);
    x->sa.address_be=be;
    x->ai.ai_flags=flags;
    x->ai.ai_family=VB_AF_INET;
    x->ai.ai_socktype=kinds[i].type;
    x->ai.ai_protocol=kinds[i].proto;
    x->ai.ai_addrlen=sizeof(vb_musl_sockaddr_in);
    x->ai.ai_addr=&x->sa;
    if(extra){memcpy(x->canon,canon,canon_len);x->ai.ai_canonname=x->canon;}
    *tail=&x->ai;tail=&x->ai.ai_next;
  }
  *res=head;
  return 0;
}
void vb_musl_freeaddrinfo(vb_musl_addrinfo*ai){
  while(ai){
    vb_musl_addrinfo*next=ai->ai_next;
    free(ai); /* ai is the first member of its single Node allocation */
    ai=next;
  }
}
const char*vb_musl_gai_strerror(int code){
  switch(code){
    case 0:return "Success";
    case VB_EAI_BADFLAGS:return "Invalid flags";
    case VB_EAI_NONAME:return "Name does not resolve";
    case VB_EAI_AGAIN:return "Try again";
    case VB_EAI_FAIL:return "Non-recoverable error";
    case VB_EAI_NODATA:return "Name has no usable address";
    case VB_EAI_FAMILY:return "Unrecognized address family or invalid length";
    case VB_EAI_SOCKTYPE:return "Unrecognized socket type";
    case VB_EAI_SERVICE:return "Unrecognized service";
    case VB_EAI_MEMORY:return "Out of memory";
    case VB_EAI_SYSTEM:return "System error";
    case VB_EAI_OVERFLOW:return "Overflow";
    default:return "Unknown error";
  }
}
