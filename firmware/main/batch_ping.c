#include <stdio.h>
#include <string.h>
#include "batch_ping.h"
#include "ip_range.h"
#include "ping/ping_sock.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "lwip/inet.h"
static esp_netif_t *eth;
static SemaphoreHandle_t lock;
static bool busy,cancel,limited;
static unsigned first,last,progress,total,count,task_id;
static int state,error;
static int64_t started,duration;
static struct {uint32_t ip,ms;} rows[1024];
static bool stopped(void){xSemaphoreTake(lock,portMAX_DELAY);bool value=cancel;xSemaphoreGive(lock);return value;}
static void ended(esp_ping_handle_t handle,void *arg){xTaskNotifyGive((TaskHandle_t)arg);}
static void worker(void *arg){
 int rc=0;esp_netif_ip_info_t initial={0};esp_netif_get_ip_info(eth,&initial);
 for(uint32_t address=first;address<=last&&!stopped();address++){
 if(esp_timer_get_time()-started>=60000000LL){xSemaphoreTake(lock,portMAX_DELAY);limited=true;xSemaphoreGive(lock);break;}
 esp_netif_ip_info_t now={0};esp_netif_get_ip_info(eth,&now);if(!esp_netif_is_netif_up(eth)||initial.ip.addr!=now.ip.addr||initial.netmask.addr!=now.netmask.addr){rc=ESP_ERR_INVALID_STATE;break;}
 esp_ping_config_t cfg=ESP_PING_DEFAULT_CONFIG();cfg.target_addr.type=IPADDR_TYPE_V4;cfg.target_addr.u_addr.ip4.addr=htonl(address);cfg.count=1;cfg.interval_ms=0;cfg.timeout_ms=300;cfg.interface=esp_netif_get_netif_impl_index(eth);
 esp_ping_callbacks_t cb={.on_ping_end=ended,.cb_args=xTaskGetCurrentTaskHandle()};esp_ping_handle_t handle;
 rc=esp_ping_new_session(&cfg,&cb,&handle);if(rc!=ESP_OK)break;
 rc=esp_ping_start(handle);if(rc!=ESP_OK){esp_ping_delete_session(handle);break;}
 ulTaskNotifyTake(pdTRUE,portMAX_DELAY);
 uint32_t received=0,ms=0;esp_ping_get_profile(handle,ESP_PING_PROF_REPLY,&received,sizeof(received));esp_ping_get_profile(handle,ESP_PING_PROF_TIMEGAP,&ms,sizeof(ms));esp_ping_delete_session(handle);
 xSemaphoreTake(lock,portMAX_DELAY);progress++;if(received&&count<1024){rows[count].ip=htonl(address);rows[count++].ms=ms;}xSemaphoreGive(lock);
 }
 xSemaphoreTake(lock,portMAX_DELAY);error=rc;state=cancel?3:rc?4:2;duration=(esp_timer_get_time()-started)/1000;busy=false;xSemaphoreGive(lock);vTaskDelete(NULL);
}
void batch_ping_init(esp_netif_t *n){eth=n;lock=xSemaphoreCreateMutex();configASSERT(lock);}
bool batch_ping_running(void){xSemaphoreTake(lock,portMAX_DELAY);bool value=busy;xSemaphoreGive(lock);return value;}
int batch_ping_start(const uint8_t start[4],const uint8_t end[4]){
 uint32_t a,b;memcpy(&a,start,4);memcpy(&b,end,4);a=ntohl(a);b=ntohl(b);esp_netif_ip_info_t ip={0};esp_netif_get_ip_info(eth,&ip);
 if(!esp_netif_is_netif_up(eth)||validate_ip_range(a,b,ntohl(ip.ip.addr),ntohl(ip.netmask.addr),1024))return 1;
 xSemaphoreTake(lock,portMAX_DELAY);if(busy){xSemaphoreGive(lock);return 2;}first=a;last=b;progress=count=0;total=b-a+1;busy=true;cancel=limited=false;state=1;error=0;task_id++;started=esp_timer_get_time();duration=0;
 if(xTaskCreate(worker,"batch_ping",4096,NULL,3,NULL)!=pdPASS){busy=false;state=4;xSemaphoreGive(lock);return 3;}xSemaphoreGive(lock);return 0;
}
void batch_ping_cancel(void){if(!lock)return;xSemaphoreTake(lock,portMAX_DELAY);cancel=true;xSemaphoreGive(lock);}
int batch_ping_json(char *out,int capacity,unsigned cursor){
 if(!out||capacity<=0)return -1;
 xSemaphoreTake(lock,portMAX_DELAY);
 if(cursor>count)cursor=count;
 unsigned end=cursor+4;
 if(end>count)end=count;
 int n=snprintf(out,capacity,"{\"task\":%u,\"state\":%d,\"error\":%d,\"done\":%u,\"total\":%u,\"count\":%u,\"next\":%u,\"limited\":%s,\"ms\":%lld,\"rows\":[",task_id,state,error,progress,total,count,end,limited?"true":"false",busy?(esp_timer_get_time()-started)/1000:duration);
 if(n<0||n>=capacity)goto too_small;
 for(unsigned i=cursor;i<end;i++){
     esp_ip4_addr_t ip={.addr=rows[i].ip};
     int remaining=capacity-n;
     int size=snprintf(out+n,remaining,"%s{\"ip\":\"" IPSTR "\",\"ms\":%lu}",i==cursor?"":",",IP2STR(&ip),(unsigned long)rows[i].ms);
     if(size<0||size>=remaining)goto too_small;
     n+=size;
 }
 if(capacity-n<3)goto too_small;
 memcpy(out+n,"]}",3);
 xSemaphoreGive(lock);
 return n+2;
too_small:
 out[0]=0;
 xSemaphoreGive(lock);
 return -1;
}
