#include <stdio.h>
#include <string.h>
#include <errno.h>
#include "net_tools.h"
#include "net_packets.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "lwip/sockets.h"
#include "lwip/inet.h"
#include "cJSON.h"
static SemaphoreHandle_t lock;
static esp_netif_t *eth;
static bool running,cancel;
static unsigned kind,task_id;
static uint8_t target[6];
static int state,error;
static uint32_t timestamp;
static unsigned stratum;
static int64_t started,duration;
static char value[256];
static bool stopped(void){xSemaphoreTake(lock,portMAX_DELAY);bool stop=cancel;xSemaphoreGive(lock);return stop;}
static int exchange(int fd,const uint8_t *request,int size,uint8_t *reply,int capacity){
 if(send(fd,request,size,0)!=size)return -1;
 int64_t deadline=esp_timer_get_time()+3000000;
 while(!stopped()&&esp_timer_get_time()<deadline){int n=recv(fd,reply,capacity,0);if(n>=0)return n;if(errno!=EAGAIN&&errno!=EWOULDBLOCK)return -1;}
 errno=ETIMEDOUT;return -1;
}
static void worker(void *arg){
 int fd=-1,err=0;uint8_t packet[512]={0},response[512]={0};esp_netif_ip_info_t ip={0};esp_netif_get_ip_info(eth,&ip);
 fd=socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP);if(fd<0){err=errno;goto finish;}
 struct timeval timeout={.tv_sec=0,.tv_usec=250000};setsockopt(fd,SOL_SOCKET,SO_RCVTIMEO,&timeout,sizeof(timeout));
 struct sockaddr_in local={.sin_family=AF_INET,.sin_addr.s_addr=ip.ip.addr};
 if(bind(fd,(struct sockaddr*)&local,sizeof(local))<0){err=errno;goto finish;}
 struct sockaddr_in address={.sin_family=AF_INET};
 if(kind==2){
 int yes=1;setsockopt(fd,SOL_SOCKET,SO_BROADCAST,&yes,sizeof(yes));address.sin_addr.s_addr=ip.ip.addr|~ip.netmask.addr;address.sin_port=htons(9);
 int n=build_wol(target,packet);if(n<0){err=EINVAL;goto finish;}
 if(sendto(fd,packet,n,0,(struct sockaddr*)&address,sizeof(address))!=n)err=errno;
 else snprintf(value,sizeof(value),"Magic packet sent; wake-up not confirmed");
 }else{
 if(kind==1){esp_netif_dns_info_t dns={0};esp_netif_get_dns_info(eth,ESP_NETIF_DNS_MAIN,&dns);if(dns.ip.type!=ESP_IPADDR_TYPE_V4||!dns.ip.u_addr.ip4.addr){err=ENETUNREACH;goto finish;}address.sin_addr.s_addr=dns.ip.u_addr.ip4.addr;address.sin_port=htons(53);}
 else{memcpy(&address.sin_addr.s_addr,target,4);address.sin_port=htons(kind==4?137:123);}
 if(connect(fd,(struct sockaddr*)&address,sizeof(address))<0){err=errno;goto finish;}
 if(kind==1){
 uint16_t id=esp_random();int n=dns_ptr_query(target,id,packet,sizeof(packet));int received=exchange(fd,packet,n,response,sizeof(response));
 if(received<0)err=errno;else{int result=dns_ptr_answer(response,received,id,packet,n,value,sizeof(value));if(result==1)snprintf(value,sizeof(value),"No PTR record");else if(result<0)err=EPROTO;}
 }else if(kind==4){
 uint16_t id=esp_random();int n=nbns_status_query(id,packet,sizeof(packet));int received=exchange(fd,packet,n,response,sizeof(response));
 if(received<0)err=errno;else{int result=nbns_status_answer(response,received,id,value,sizeof(value));if(result==1)snprintf(value,sizeof(value),"No unique active name");else if(result<0)err=EPROTO;}
 }else{
 packet[0]=0x23;esp_fill_random(packet+40,8);uint32_t seconds=htonl(2208988800UL+(uint32_t)(esp_timer_get_time()/1000000));memcpy(packet+40,&seconds,4);
 int received=exchange(fd,packet,48,response,sizeof(response));if(received<0)err=errno;else if(ntp_reply(response,received,packet+40,&timestamp,&stratum))err=EPROTO;
 }
 }
finish:
 if(fd>=0){close(fd);}
 xSemaphoreTake(lock,portMAX_DELAY);error=err;state=cancel?3:err?4:2;duration=(esp_timer_get_time()-started)/1000;running=false;xSemaphoreGive(lock);vTaskDelete(NULL);
}
void net_tools_init(esp_netif_t *n){eth=n;lock=xSemaphoreCreateMutex();configASSERT(lock);}
bool net_tools_running(void){xSemaphoreTake(lock,portMAX_DELAY);bool result=running;xSemaphoreGive(lock);return result;}
int net_tools_start(unsigned operation,const uint8_t *bytes){
 esp_netif_ip_info_t ip={0};esp_netif_get_ip_info(eth,&ip);if(operation<1||operation>4||!ip.ip.addr||!esp_netif_is_netif_up(eth))return 1;
 if(operation!=2&&(!bytes[0]||bytes[0]>=224||bytes[0]==127))return 1;
 uint8_t magic[102];if(operation==2&&build_wol(bytes,magic)<0)return 1;
 xSemaphoreTake(lock,portMAX_DELAY);if(running){xSemaphoreGive(lock);return 2;}kind=operation;memcpy(target,bytes,operation==2?6:4);value[0]=0;timestamp=stratum=0;cancel=false;running=true;state=1;error=0;task_id++;started=esp_timer_get_time();duration=0;
 if(xTaskCreate(worker,"net_tools",6144,NULL,3,NULL)!=pdPASS){
     running=false;
     state=4;
     error=ENOMEM;
     xSemaphoreGive(lock);
     return 3;
 }
 xSemaphoreGive(lock);
 return 0;
}
void net_tools_cancel(void){if(!lock)return;xSemaphoreTake(lock,portMAX_DELAY);cancel=true;xSemaphoreGive(lock);}
int net_tools_json(char *out,int capacity){
 xSemaphoreTake(lock,portMAX_DELAY);cJSON *j=cJSON_CreateObject();if(!j){xSemaphoreGive(lock);return snprintf(out,capacity,"{\"state\":4,\"error\":257}");}
 cJSON_AddNumberToObject(j,"task",task_id);cJSON_AddNumberToObject(j,"kind",kind);cJSON_AddNumberToObject(j,"state",state);cJSON_AddNumberToObject(j,"error",error);cJSON_AddNumberToObject(j,"ms",running?(esp_timer_get_time()-started)/1000:duration);
 if(!running){cJSON_AddStringToObject(j,"value",value);cJSON_AddNumberToObject(j,"timestamp",timestamp);cJSON_AddNumberToObject(j,"stratum",stratum);}
 bool ok=cJSON_PrintPreallocated(j,out,capacity,false);cJSON_Delete(j);xSemaphoreGive(lock);if(!ok)return snprintf(out,capacity,"{\"state\":4,\"error\":258}");return strlen(out);
}
