#include "trace_tool.h"
#include "trace_packets.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "lwip/sockets.h"
#include "cJSON.h"
#include <stdio.h>
#include <string.h>
#include <errno.h>
static SemaphoreHandle_t lock;static esp_netif_t *network;
static bool busy,cancel,reached,limited;static unsigned requested,count,task_id,state;static int error;
static uint8_t target[4];
struct hop {unsigned kind,code;uint8_t source[4];int ms;};static struct hop rows[16];
static bool stopped(void){xSemaphoreTake(lock,portMAX_DELAY);bool value=cancel;xSemaphoreGive(lock);return value;}
static void worker(void *arg){
 int fd=-1,rc=0;esp_netif_ip_info_t initial={0};esp_netif_get_ip_info(network,&initial);
 fd=socket(AF_INET,SOCK_RAW,IPPROTO_ICMP);if(fd<0){rc=errno;goto finish;}
 struct sockaddr_in local={.sin_family=AF_INET,.sin_addr.s_addr=initial.ip.addr},destination={.sin_family=AF_INET};memcpy(&destination.sin_addr.s_addr,target,4);
 if(bind(fd,(struct sockaddr*)&local,sizeof(local))<0){rc=errno;goto finish;}
 struct timeval timeout={.tv_usec=200000};if(setsockopt(fd,SOL_SOCKET,SO_RCVTIMEO,&timeout,sizeof(timeout))<0){rc=errno;goto finish;}
 uint16_t id=esp_random();int64_t total_end=esp_timer_get_time()+20000000;
 for(unsigned hop=1;hop<=requested&&!stopped()&&esp_timer_get_time()<total_end;hop++){
 esp_netif_ip_info_t current={0};esp_netif_get_ip_info(network,&current);
 if(!esp_netif_is_netif_up(network)||current.ip.addr!=initial.ip.addr||current.netmask.addr!=initial.netmask.addr||current.gw.addr!=initial.gw.addr){rc=ENETDOWN;break;}
 int ttl=hop;if(setsockopt(fd,IPPROTO_IP,IP_TTL,&ttl,sizeof(ttl))<0){rc=errno;break;}
 uint8_t packet[16],nonce[8],response[512];esp_fill_random(nonce,sizeof(nonce));trace_echo(id,hop,nonce,packet);
 int64_t sent=esp_timer_get_time();if(sendto(fd,packet,sizeof(packet),0,(struct sockaddr*)&destination,sizeof(destination))!=sizeof(packet)){rc=errno;break;}
 struct hop row={.ms=-1};
 while(!stopped()&&esp_timer_get_time()-sent<1000000){
 int n=recv(fd,response,sizeof(response),0);if(n<0){if(errno==EAGAIN||errno==EWOULDBLOCK)continue;rc=errno;break;}
 struct trace_reply reply;if(trace_response(response,n,target,id,hop,nonce,&reply))continue;
 row.kind=reply.kind;row.code=reply.code;memcpy(row.source,reply.source,4);row.ms=(esp_timer_get_time()-sent)/1000;break;
 }
 if(rc||stopped())break;
 xSemaphoreTake(lock,portMAX_DELAY);rows[count++]=row;reached=row.kind==1;xSemaphoreGive(lock);
 if(row.kind==1||row.kind==3)break;
 }
finish:
 if(fd>=0)close(fd);
 xSemaphoreTake(lock,portMAX_DELAY);error=rc;limited=!reached&&count==requested&&rows[count-1].kind!=3;state=cancel?3:rc?4:2;busy=false;xSemaphoreGive(lock);vTaskDelete(NULL);
}
void trace_tool_init(esp_netif_t *eth){network=eth;lock=xSemaphoreCreateMutex();configASSERT(lock);}
bool trace_tool_running(void){if(!lock)return false;xSemaphoreTake(lock,portMAX_DELAY);bool value=busy;xSemaphoreGive(lock);return value;}
void trace_tool_cancel(void){if(!lock)return;xSemaphoreTake(lock,portMAX_DELAY);cancel=true;xSemaphoreGive(lock);}
int trace_tool_start(const uint8_t address[4],unsigned hops){
 if(!lock||!hops||hops>16||!address[0]||address[0]==127||address[0]>=224)return 1;
 esp_netif_ip_info_t info={0};esp_netif_get_ip_info(network,&info);if(!info.ip.addr||!esp_netif_is_netif_up(network))return 1;
 xSemaphoreTake(lock,portMAX_DELAY);if(busy){xSemaphoreGive(lock);return 2;}memcpy(target,address,4);requested=hops;count=0;busy=true;cancel=reached=limited=false;state=1;error=0;task_id++;memset(rows,0,sizeof(rows));xSemaphoreGive(lock);
 if(xTaskCreate(worker,"traceroute",6144,NULL,3,NULL)!=pdPASS){xSemaphoreTake(lock,portMAX_DELAY);busy=false;state=4;error=ENOMEM;xSemaphoreGive(lock);return 3;}return 0;
}
int trace_tool_json(unsigned index,char *out,int capacity){
 cJSON *j=cJSON_CreateObject();if(!j)return snprintf(out,capacity,"{\"error\":257}");
 xSemaphoreTake(lock,portMAX_DELAY);cJSON_AddNumberToObject(j,"task",task_id);cJSON_AddNumberToObject(j,"state",state);cJSON_AddNumberToObject(j,"error",error);cJSON_AddNumberToObject(j,"count",count);cJSON_AddBoolToObject(j,"reached",reached);cJSON_AddBoolToObject(j,"limited",limited);
 if(index<count){struct hop *row=&rows[index];char ip[16];snprintf(ip,sizeof(ip),"%u.%u.%u.%u",row->source[0],row->source[1],row->source[2],row->source[3]);cJSON_AddStringToObject(j,"source",ip);cJSON_AddNumberToObject(j,"hop",index+1);cJSON_AddNumberToObject(j,"kind",row->kind);cJSON_AddNumberToObject(j,"code",row->code);cJSON_AddNumberToObject(j,"ms",row->ms);}
 xSemaphoreGive(lock);bool ok=cJSON_PrintPreallocated(j,out,capacity,false);cJSON_Delete(j);if(!ok)return snprintf(out,capacity,"{\"error\":258}");return strlen(out);
}
