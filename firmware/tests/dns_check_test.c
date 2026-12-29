#include "dns_check.h"
#include <sys/socket.h>
#include <netinet/in.h>
#include <errno.h>
#include <stdio.h>
#include <assert.h>
#include <string.h>
static int mode,calls,opened,closed;static int64_t now;static unsigned char query[300];static size_t size;
int64_t esp_timer_get_time(void){return now;}unsigned esp_random(void){return 0x1234;}
int fake_socket(int domain,int type,int proto){assert(domain==AF_INET&&type==SOCK_DGRAM&&proto==IPPROTO_UDP);if(mode==4){errno=EMFILE;return -1;}opened++;return 42;}
int fake_bind(int fd,const struct sockaddr *s,socklen_t n){assert(fd==42&&((struct sockaddr_in*)s)->sin_addr.s_addr==0x0201a8c0);if(mode==5){errno=EADDRNOTAVAIL;return -1;}return 0;}
int fake_connect(int fd,const struct sockaddr *s,socklen_t n){assert(((struct sockaddr_in*)s)->sin_port==htons(53));if(mode==6){errno=ENETUNREACH;return -1;}return 0;}
int fake_setsockopt(int fd,int level,int key,const void *v,socklen_t n){assert(key==SO_RCVTIMEO);return 0;}
ssize_t fake_send(int fd,const void *p,size_t n,int flags){memcpy(query,p,n);size=n;return n;}
ssize_t fake_recv(int fd,void *p,size_t cap,int flags){calls++;now+=100000;if(mode==1||mode==2||mode==3||mode==7){errno=EAGAIN;return -1;}
 unsigned char *b=p;assert(cap>=size+16);memcpy(b,query,size);b[2]=mode==8?0x83:0x81;b[3]=0x80;b[7]=1;unsigned char rr[]={0xc0,12,0,1,0,1,0,0,0,60,0,4,1,2,3,4};memcpy(b+size,rr,sizeof(rr));if(mode==9&&calls==1)b[0]^=1;return size+sizeof(rr);}
int fake_close(int fd){assert(fd==42);closed++;return 0;}
static int stop(void *ctx){if(mode==2&&calls>=2)return ECANCELED;if(mode==3&&calls>=2)return ENETDOWN;return 0;}
static struct dns_check_result run(int m,int expected){mode=m;calls=opened=closed=0;now=0;struct dns_check_result out;int rc=dns_check_run(0x0201a8c0,0x0101a8c0,"www.baidu.com",stop,0,&out);assert(rc==expected);assert(opened==closed);return out;}
int main(void){struct dns_check_result out=run(0,0);assert(out.status==1&&out.address[0]==1&&out.ms==100);out=run(1,0);assert(out.status==3&&out.error==ETIMEDOUT&&out.ms==2500);run(2,ECANCELED);run(3,ENETDOWN);out=run(4,0);assert(out.error==EMFILE);out=run(5,0);assert(out.error==EADDRNOTAVAIL);out=run(6,0);assert(out.error==ENETUNREACH);out=run(8,0);assert(out.status==4&&out.error==EMSGSIZE);out=run(9,0);assert(out.status==1&&calls==2);
 assert(!dns_check_run(0,0,"x",0,0,&out)&&out.status==6&&out.ms==-1);assert(!dns_check_run(1,1,"bad..name",0,0,&out)&&out.error==EINVAL);
 puts("PASS: production bounded DNS query: local bind, connected server, deadline, cancel/network abort, descriptor cleanup, resource failures, TC and wrong-ID discard; simulated sockets only");}
