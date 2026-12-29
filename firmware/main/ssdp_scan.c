#include <stdio.h>
#include <string.h>
#include <errno.h>
#include "ssdp_scan.h"
#include "ssdp_parser.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "lwip/sockets.h"
#include "lwip/inet.h"
#include "cJSON.h"
static SemaphoreHandle_t lock;
static esp_netif_t *eth;
static bool running,cancel,limited;
static unsigned count,task_id,invalid;
static int state,error;
static int64_t started,duration;
static struct {uint32_t ip;struct ssdp_record data;} rows[32];
static bool stopped(void){xSemaphoreTake(lock,portMAX_DELAY);bool value=cancel;xSemaphoreGive(lock);return value;}
static void worker(void *arg){
 int fd=-1,rc=0;esp_netif_ip_info_t initial={0};esp_netif_get_ip_info(eth,&initial);
 fd=socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP);if(fd<0){rc=errno;goto finish;}
 struct in_addr iface={.s_addr=initial.ip.addr};unsigned char ttl=2;struct timeval timeout={.tv_sec=0,.tv_usec=200000};
 if(setsockopt(fd,IPPROTO_IP,IP_MULTICAST_IF,&iface,sizeof(iface))<0){rc=errno;goto finish;}
 setsockopt(fd,IPPROTO_IP,IP_MULTICAST_TTL,&ttl,sizeof(ttl));setsockopt(fd,SOL_SOCKET,SO_RCVTIMEO,&timeout,sizeof(timeout));
 struct sockaddr_in local={.sin_family=AF_INET,.sin_addr={.s_addr=initial.ip.addr},.sin_port=0};if(bind(fd,(struct sockaddr*)&local,sizeof(local))<0){rc=errno;goto finish;}
 struct sockaddr_in destination={.sin_family=AF_INET,.sin_port=htons(1900),.sin_addr={.s_addr=inet_addr("239.255.255.250")}};
 const char request[]="M-SEARCH * HTTP/1.1\r\nHOST: 239.255.255.250:1900\r\nMAN: \"ssdp:discover\"\r\nMX: 2\r\nST: ssdp:all\r\n\r\n";
 if(sendto(fd,request,sizeof(request)-1,0,(struct sockaddr*)&destination,sizeof(destination))!=(int)sizeof(request)-1){rc=errno;goto finish;}
 while(!stopped()&&esp_timer_get_time()-started<4000000LL){
 esp_netif_ip_info_t now={0};esp_netif_get_ip_info(eth,&now);if(!esp_netif_is_netif_up(eth)||now.ip.addr!=initial.ip.addr){rc=ENETDOWN;break;}
 char buffer[1536];struct sockaddr_in peer;socklen_t size=sizeof(peer);int n=recvfrom(fd,buffer,sizeof(buffer),0,(struct sockaddr*)&peer,&size);
 if(n<0){if(errno==EAGAIN||errno==EWOULDBLOCK)continue;rc=errno;break;}
 struct ssdp_record record;if(ssdp_parse(buffer,n,&record)){invalid++;continue;}
 xSemaphoreTake(lock,portMAX_DELAY);bool duplicate=false;
 for(unsigned i=0;i<count;i++)if(rows[i].ip==peer.sin_addr.s_addr&&!strcmp(rows[i].data.usn,record.usn)&&!strcmp(rows[i].data.service,record.service))duplicate=true;
 if(!duplicate){if(count==32){limited=true;}else{rows[count].ip=peer.sin_addr.s_addr;rows[count++].data=record;}}
 xSemaphoreGive(lock);
 }
finish:
 if(fd>=0){close(fd);}
 xSemaphoreTake(lock,portMAX_DELAY);error=rc;state=cancel?3:rc?4:2;duration=(esp_timer_get_time()-started)/1000;running=false;xSemaphoreGive(lock);vTaskDelete(NULL);
}
void ssdp_scan_init(esp_netif_t *n){eth=n;lock=xSemaphoreCreateMutex();configASSERT(lock);}
bool ssdp_scan_running(void){xSemaphoreTake(lock,portMAX_DELAY);bool value=running;xSemaphoreGive(lock);return value;}
int ssdp_scan_start(void){
 esp_netif_ip_info_t ip={0};esp_netif_get_ip_info(eth,&ip);if(!ip.ip.addr||!esp_netif_is_netif_up(eth))return 1;
 xSemaphoreTake(lock,portMAX_DELAY);if(running){xSemaphoreGive(lock);return 2;}cancel=limited=false;running=true;count=invalid=0;state=1;error=0;task_id++;started=esp_timer_get_time();duration=0;
 if(xTaskCreate(worker,"ssdp",6144,NULL,3,NULL)!=pdPASS){running=false;state=4;xSemaphoreGive(lock);return 3;}xSemaphoreGive(lock);return 0;
}
void ssdp_scan_cancel(void){if(!lock)return;xSemaphoreTake(lock,portMAX_DELAY);cancel=true;xSemaphoreGive(lock);}
int ssdp_scan_json(char *out,int capacity,unsigned cursor,unsigned field){
 xSemaphoreTake(lock,portMAX_DELAY);if(cursor>count)cursor=count;if(field>3)field=0;cJSON *j=cJSON_CreateObject();
 if(!j){xSemaphoreGive(lock);return snprintf(out,capacity,"{\"state\":4,\"error\":257}");}
 cJSON_AddNumberToObject(j,"task",task_id);cJSON_AddNumberToObject(j,"state",state);cJSON_AddNumberToObject(j,"error",error);cJSON_AddNumberToObject(j,"count",count);cJSON_AddBoolToObject(j,"limited",limited);cJSON_AddNumberToObject(j,"ms",running?(esp_timer_get_time()-started)/1000:duration);
 if(cursor<count){char ip[16];struct in_addr address={.s_addr=rows[cursor].ip};inet_ntoa_r(address,ip,sizeof(ip));struct ssdp_record *r=&rows[cursor].data;const char *values[]={r->server,r->location,r->usn,r->service};cJSON_AddStringToObject(j,"ip",ip);cJSON_AddNumberToObject(j,"field",field);cJSON_AddStringToObject(j,"value",values[field]);cJSON_AddBoolToObject(j,"truncated",r->truncated);cJSON_AddNumberToObject(j,"next",field==3?cursor+1:cursor);cJSON_AddNumberToObject(j,"part",field==3?0:field+1);}
 else{cJSON_AddNumberToObject(j,"next",cursor);cJSON_AddNumberToObject(j,"part",0);}
 bool ok=cJSON_PrintPreallocated(j,out,capacity,false);cJSON_Delete(j);xSemaphoreGive(lock);if(!ok)return snprintf(out,capacity,"{\"state\":4,\"error\":258}");return strlen(out);
}
