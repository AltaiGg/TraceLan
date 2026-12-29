#include <stdio.h>
#include <string.h>
#include <errno.h>
#include <fcntl.h>
#include "telnet.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "lwip/sockets.h"
#include "lwip/inet.h"
#define RX_SIZE 4096
#define TX_SIZE 512
static SemaphoreHandle_t lock;
static esp_netif_t *eth;
static bool active,stop;
static int state,error;
static uint32_t target,begin,end,session_id;
static unsigned port,tx_length;
static uint8_t rx[RX_SIZE],tx[TX_SIZE];
static void clear_private(void *p,size_t length){volatile uint8_t *v=p;while(length--)*v++=0;}
static void append(uint8_t c){xSemaphoreTake(lock,portMAX_DELAY);rx[end%RX_SIZE]=c;end++;if(end-begin>RX_SIZE)begin=end-RX_SIZE;xSemaphoreGive(lock);}
static bool stopping(void){xSemaphoreTake(lock,portMAX_DELAY);bool value=stop;xSemaphoreGive(lock);return value;}
/* Streaming Telnet IAC decoder: state persists across TCP reads. */
static unsigned parser;
static uint8_t verb;
static int option_reply(uint8_t command,uint8_t option){
 uint8_t reply[3]={255,command,option};return telnet_send(reply,3);
}
static void decode(uint8_t c){
 switch(parser){
 case 0:if(c==255)parser=1;else append(c);break;
 case 1:if(c==255){append(255);parser=0;}else if(c==251||c==252||c==253||c==254){verb=c;parser=2;}else if(c==250)parser=3;else parser=0;break;
 case 2:if(verb==251)option_reply(c==1||c==3?253:254,c);else if(verb==253)option_reply(c==3?251:252,c);parser=0;break;
 case 3:if(c==255)parser=4;break;
 case 4:parser=c==240?0:3;break;
 }
}
static void worker(void *arg){
 int fd=-1,err=0;esp_netif_ip_info_t initial={0};esp_netif_get_ip_info(eth,&initial);
 fd=socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);if(fd<0){err=errno;goto finish;}
 if(fcntl(fd,F_SETFL,O_NONBLOCK)<0){err=errno;goto finish;}
 struct sockaddr_in address={.sin_family=AF_INET,.sin_port=htons(port),.sin_addr={.s_addr=target}};
 if(connect(fd,(struct sockaddr*)&address,sizeof(address))<0){
 if(errno!=EINPROGRESS){err=errno;goto finish;}
 bool ready=false;
 for(int i=0;i<30&&!stopping();i++){
 fd_set wf;FD_ZERO(&wf);FD_SET(fd,&wf);struct timeval tv={.tv_sec=0,.tv_usec=100000};
 int rc=select(fd+1,NULL,&wf,NULL,&tv);if(rc<0){err=errno;goto finish;}if(rc>0){socklen_t n=sizeof(err);if(getsockopt(fd,SOL_SOCKET,SO_ERROR,&err,&n)<0)err=errno;if(err)goto finish;ready=true;break;}
 }
 if(!ready){if(!stopping())err=ETIMEDOUT;goto finish;}
 }
 xSemaphoreTake(lock,portMAX_DELAY);state=2;xSemaphoreGive(lock);
 int64_t activity=esp_timer_get_time();
 while(!stopping()){
 esp_netif_ip_info_t current={0};esp_netif_get_ip_info(eth,&current);
 if(!esp_netif_is_netif_up(eth)||current.ip.addr!=initial.ip.addr){err=ENETDOWN;break;}
 if(esp_timer_get_time()-activity>600000000LL){err=ETIMEDOUT;break;}
 xSemaphoreTake(lock,portMAX_DELAY);
 if(tx_length){int n=send(fd,tx,tx_length,0);if(n>0){memmove(tx,tx+n,tx_length-n);clear_private(tx+tx_length-n,n);tx_length-=n;activity=esp_timer_get_time();}else if(n<0&&errno!=EAGAIN&&errno!=EWOULDBLOCK){err=errno;}}
 xSemaphoreGive(lock);if(err)break;
 uint8_t buffer[256];int n=recv(fd,buffer,sizeof(buffer),0);
 if(n==0)break;
 if(n<0&&errno!=EAGAIN&&errno!=EWOULDBLOCK){err=errno;break;}
 if(n>0){activity=esp_timer_get_time();for(int i=0;i<n;i++)decode(buffer[i]);clear_private(buffer,sizeof(buffer));}
 vTaskDelay(pdMS_TO_TICKS(20));
 }
finish:
 if(fd>=0)close(fd);
 xSemaphoreTake(lock,portMAX_DELAY);clear_private(tx,sizeof(tx));tx_length=0;error=err;state=stop?3:err?4:5;active=false;xSemaphoreGive(lock);vTaskDelete(NULL);
}
void telnet_init(esp_netif_t *n){eth=n;lock=xSemaphoreCreateMutex();configASSERT(lock);}
bool telnet_active(void){xSemaphoreTake(lock,portMAX_DELAY);bool value=active;xSemaphoreGive(lock);return value;}
int telnet_connect(const uint8_t *ip,unsigned number){
 uint32_t host=((uint32_t)ip[0]<<24)|((uint32_t)ip[1]<<16)|((uint32_t)ip[2]<<8)|ip[3];esp_netif_ip_info_t info={0};esp_netif_get_ip_info(eth,&info);
 if(!number||number>65535||!info.ip.addr||!esp_netif_is_netif_up(eth)||ip[0]==0||ip[0]>=224||ip[0]==127)return 1;
 uint32_t mask=ntohl(info.netmask.addr),network=ntohl(info.ip.addr)&mask;if(host==network||host==(network|~mask))return 1;
 xSemaphoreTake(lock,portMAX_DELAY);if(active){xSemaphoreGive(lock);return 2;}
 target=htonl(host);port=number;active=true;stop=false;state=1;error=0;begin=end=0;parser=0;tx_length=0;session_id++;clear_private(rx,sizeof(rx));clear_private(tx,sizeof(tx));
 if(xTaskCreate(worker,"telnet",6144,NULL,3,NULL)!=pdPASS){active=false;state=4;error=ENOMEM;xSemaphoreGive(lock);return 3;}xSemaphoreGive(lock);return 0;
}
int telnet_send(const uint8_t *data,unsigned length){xSemaphoreTake(lock,portMAX_DELAY);if(state!=2||!active||tx_length+length>TX_SIZE){xSemaphoreGive(lock);return 1;}memcpy(tx+tx_length,data,length);tx_length+=length;xSemaphoreGive(lock);return 0;}
void telnet_disconnect(void){if(!lock)return;xSemaphoreTake(lock,portMAX_DELAY);stop=true;clear_private(tx,sizeof(tx));tx_length=0;xSemaphoreGive(lock);}
int telnet_json(char *out,int capacity,uint32_t cursor){
 if(!out||capacity<=0)return -1;
 xSemaphoreTake(lock,portMAX_DELAY);
 bool lost=cursor<begin;
 if(cursor<begin)cursor=begin;
 if(cursor>end)cursor=end;
 uint32_t available=end-cursor;
 uint32_t limit=cursor+(available>160?160:available);
 int n=snprintf(out,capacity,"{\"session\":%lu,\"state\":%d,\"error\":%d,\"next\":%lu,\"end\":%lu,\"lost\":%s,\"hex\":\"",(unsigned long)session_id,state,error,(unsigned long)limit,(unsigned long)end,lost?"true":"false");
 if(n<0||n>=capacity||capacity-n<3||(limit-cursor)>(unsigned)(capacity-n-3)/2){
     out[0]=0;
     xSemaphoreGive(lock);
     return -1;
 }
 const char digits[]="0123456789abcdef";
 for(uint32_t i=cursor;i<limit;i++){
     uint8_t byte=rx[i%RX_SIZE];
     out[n++]=digits[byte>>4];
     out[n++]=digits[byte&15];
 }
 out[n++]='"';
 out[n++]='}';
 out[n]=0;
 xSemaphoreGive(lock);
 return n;
}
