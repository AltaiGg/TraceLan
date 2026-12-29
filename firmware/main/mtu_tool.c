#include "mtu_tool.h"
#include "mtu_packets.h"
#include "mtu_search.h"
#include "mtu_send.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "lwip/sockets.h"
#include "cJSON.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <errno.h>
static esp_netif_t *network;static SemaphoreHandle_t lock;
static bool busy,cancel;static uint8_t target[4];static unsigned state,task_id,probes,last_size,last_kind,last_code,advertised;static int error;
static struct mtu_search search;
static bool stopped(void){xSemaphoreTake(lock,portMAX_DELAY);bool value=cancel;xSemaphoreGive(lock);return value;}
static void worker(void *arg){
 int fd=-1,rc=0;uint8_t *packet=malloc(1500),*response=malloc(1600);struct mtu_search model;mtu_search_init(&model);
 esp_netif_ip_info_t initial={0};esp_netif_get_ip_info(network,&initial);
 if(!packet||!response){rc=ENOMEM;goto finish;}
 fd=socket(AF_INET,SOCK_RAW,IPPROTO_ICMP);if(fd<0){rc=errno;goto finish;}
 struct sockaddr_in local={.sin_family=AF_INET,.sin_addr.s_addr=initial.ip.addr};if(bind(fd,(struct sockaddr*)&local,sizeof(local))<0){rc=errno;goto finish;}
 struct timeval timeout={.tv_usec=200000};if(setsockopt(fd,SOL_SOCKET,SO_RCVTIMEO,&timeout,sizeof(timeout))<0){rc=errno;goto finish;}
 uint16_t id=esp_random(),sequence=0;int64_t end=esp_timer_get_time()+30000000;
 while(!model.done&&!stopped()&&esp_timer_get_time()<end&&sequence<32){
 esp_netif_ip_info_t current={0};esp_netif_get_ip_info(network,&current);
 if(!esp_netif_is_netif_up(network)||current.ip.addr!=initial.ip.addr||current.netmask.addr!=initial.netmask.addr||current.gw.addr!=initial.gw.addr){rc=ENETDOWN;break;}
 uint8_t nonce[8];esp_fill_random(nonce,8);sequence++;
 if(mtu_probe_packet((uint8_t*)&initial.ip.addr,target,model.current,id,sequence,nonce,packet,1500)<0){rc=EINVAL;break;}
 int64_t sent=esp_timer_get_time();int send_error=mtu_send_packet(network,packet,model.current);if(send_error){rc=EIO;break;}
 struct mtu_reply reply={0};
 while(!stopped()&&esp_timer_get_time()-sent<1000000){
 int n=recv(fd,response,1600,0);if(n<0){if(errno==EAGAIN||errno==EWOULDBLOCK)continue;rc=errno;break;}
 if(!mtu_probe_response(response,n,target,model.current,id,sequence,nonce,&reply))break;
 memset(&reply,0,sizeof(reply));
 }
 if(rc||stopped())break;
 unsigned tested=model.current;mtu_search_result(&model,reply.kind);
 xSemaphoreTake(lock,portMAX_DELAY);search=model;probes=sequence;last_size=tested;last_kind=reply.kind;last_code=reply.code;advertised=reply.advertised_mtu;xSemaphoreGive(lock);
 }
finish:
 if(fd>=0)close(fd);
 free(packet);free(response);
 if(!model.done)model.inconclusive=true;
 xSemaphoreTake(lock,portMAX_DELAY);search=model;error=rc;state=cancel?3:rc?4:2;busy=false;xSemaphoreGive(lock);vTaskDelete(NULL);
}
void mtu_tool_init(esp_netif_t *eth){network=eth;lock=xSemaphoreCreateMutex();configASSERT(lock);}
bool mtu_tool_running(void){if(!lock)return false;xSemaphoreTake(lock,portMAX_DELAY);bool value=busy;xSemaphoreGive(lock);return value;}
void mtu_tool_cancel(void){if(!lock)return;xSemaphoreTake(lock,portMAX_DELAY);cancel=true;xSemaphoreGive(lock);}
int mtu_tool_start(const uint8_t address[4]){
 if(!lock||!address[0]||address[0]==127||address[0]>=224)return 1;
 esp_netif_ip_info_t info={0};esp_netif_get_ip_info(network,&info);if(!info.ip.addr||!esp_netif_is_netif_up(network))return 1;
 xSemaphoreTake(lock,portMAX_DELAY);if(busy){xSemaphoreGive(lock);return 2;}memcpy(target,address,4);busy=true;cancel=false;state=1;error=0;task_id++;probes=last_size=last_kind=last_code=advertised=0;mtu_search_init(&search);xSemaphoreGive(lock);
 if(xTaskCreate(worker,"mtu_probe",6144,NULL,3,NULL)!=pdPASS){xSemaphoreTake(lock,portMAX_DELAY);busy=false;state=4;error=ENOMEM;xSemaphoreGive(lock);return 3;}return 0;
}
int mtu_tool_json(char *out,int capacity){
 cJSON *j=cJSON_CreateObject();if(!j)return snprintf(out,capacity,"{\"error\":257}");
 xSemaphoreTake(lock,portMAX_DELAY);cJSON_AddNumberToObject(j,"task",task_id);cJSON_AddNumberToObject(j,"state",state);cJSON_AddNumberToObject(j,"error",error);cJSON_AddNumberToObject(j,"passed",search.passed);cJSON_AddNumberToObject(j,"failed",search.failed==1501?0:search.failed);cJSON_AddBoolToObject(j,"inconclusive",search.inconclusive);cJSON_AddBoolToObject(j,"capped",search.capped);cJSON_AddBoolToObject(j,"inconsistent",search.inconsistent);cJSON_AddNumberToObject(j,"probes",probes);cJSON_AddNumberToObject(j,"last_size",last_size);cJSON_AddNumberToObject(j,"last_kind",last_kind);cJSON_AddNumberToObject(j,"last_code",last_code);cJSON_AddNumberToObject(j,"advertised_mtu",advertised);
 xSemaphoreGive(lock);bool ok=cJSON_PrintPreallocated(j,out,capacity,false);cJSON_Delete(j);if(!ok)return snprintf(out,capacity,"{\"error\":258}");return strlen(out);
}
