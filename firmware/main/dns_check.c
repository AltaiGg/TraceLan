#include "dns_check.h"
#include "net_packets.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "lwip/sockets.h"
#include <errno.h>
#include <string.h>
int dns_check_run(uint32_t local,uint32_t server,const char *name,int (*stop)(void *),void *context,struct dns_check_result *out){
 if(!out)return EINVAL;
 *out=(struct dns_check_result){.status=4,.ms=-1};
 if(!local||!server){out->status=6;out->error=ENODATA;return 0;}
 int reason=stop?stop(context):0;if(reason)return reason;
 uint8_t query[272],packet[512];uint16_t id=esp_random();int size=dns_a_query(name,id,query,sizeof(query));
 if(size<0){out->error=EINVAL;return 0;}
 int fd=-1;int64_t started=esp_timer_get_time();
 fd=socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP);if(fd<0){out->error=errno;goto finish;}
 struct sockaddr_in source={.sin_family=AF_INET,.sin_addr.s_addr=local};
 struct sockaddr_in remote={.sin_family=AF_INET,.sin_port=htons(53),.sin_addr.s_addr=server};
 if(bind(fd,(struct sockaddr*)&source,sizeof(source))<0||connect(fd,(struct sockaddr*)&remote,sizeof(remote))<0){out->error=errno;goto finish;}
 struct timeval timeout={.tv_sec=0,.tv_usec=100000};if(setsockopt(fd,SOL_SOCKET,SO_RCVTIMEO,&timeout,sizeof(timeout))<0){out->error=errno;goto finish;}
 if(send(fd,query,size,0)!=size){out->error=errno?errno:EIO;goto finish;}
 while(esp_timer_get_time()-started<2500000){
  reason=stop?stop(context):0;if(reason)goto finish;
  int n=recv(fd,packet,sizeof(packet),0);
  if(n<0){if(errno==EAGAIN||errno==EWOULDBLOCK||errno==EINTR)continue;out->error=errno;goto finish;}
  int parsed=dns_a_answer(packet,n,id,query,size,out->address);
  if(parsed==-1)continue;
  out->status=parsed==0?1:4;out->error=parsed==0?0:parsed==-3?EMSGSIZE:parsed==-2?EHOSTUNREACH:ENOENT;goto finish;
 }
 out->status=3;out->error=ETIMEDOUT;
finish:
 if(fd>=0)close(fd);
 out->ms=(esp_timer_get_time()-started)/1000;return reason;
}
