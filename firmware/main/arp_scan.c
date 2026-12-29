#include <stdio.h>
#include <string.h>
#include <errno.h>
#include "arp_scan.h"
#include "job_runner.h"
#include "identify_command.h"
#include "ip_range.h"
#include "esp_netif_net_stack.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "lwip/etharp.h"
#include "lwip/tcpip.h"
#include "lwip/inet.h"
static esp_netif_t *eth;
static SemaphoreHandle_t lock,done;
static unsigned first,last,progress,total,count,task_id,link_at_start;
static bool running,cancel;
static int state,error;
static int64_t started,duration;
static unsigned observation_session;
static struct {uint32_t ip; unsigned char mac[6];} rows[1024];
struct query {ip4_addr_t ip; unsigned char mac[6]; bool found,send;err_t result;};
static void callback(void *arg) {
 struct query *q=arg; struct netif *n=esp_netif_get_netif_impl(eth);
 q->result=ERR_OK;
 if(!n)q->result=ERR_IF;
 else if(q->send)q->result=etharp_request(n,&q->ip);
 else {struct eth_addr *mac; const ip4_addr_t *ip;
 if(etharp_find_addr(n,&q->ip,&mac,&ip)>=0) {memcpy(q->mac,mac->addr,6);q->found=true;}}
 xSemaphoreGive(done);
}
static bool query(struct query *q)
{
    if(tcpip_try_callback(callback,q)!=ERR_OK)return false;
    xSemaphoreTake(done,portMAX_DELAY);
    return q->result==ERR_OK;
}
static bool cancelled(void)
{
    xSemaphoreTake(lock,portMAX_DELAY);
    bool value=cancel;
    xSemaphoreGive(lock);
    return value;
}

static void worker(void *arg) {
 esp_netif_ip_info_t initial={0};
 int failure=esp_netif_get_ip_info(eth,&initial)==ESP_OK?0:ENETDOWN;
 for(unsigned host=first;!failure&&host<=last;host++) {
     if(cancelled())break;
     esp_netif_ip_info_t ip={0};
     if(link_at_start!=job_runner_link_generation()||esp_netif_get_ip_info(eth,&ip)!=ESP_OK||!esp_netif_is_netif_up(eth)||
        ip.ip.addr!=initial.ip.addr||ip.netmask.addr!=initial.netmask.addr||ip.gw.addr!=initial.gw.addr){
         failure=ENETDOWN;
         break;
     }
     struct query q={.ip={.addr=htonl(host)},.send=true};
     for(int attempt=0;attempt<2&&!q.found;attempt++){
         q.send=true;
         if(!query(&q)){failure=EIO;break;}
         vTaskDelay(pdMS_TO_TICKS(100));
         if(cancelled())break;
         q.send=false;
         if(!query(&q)){failure=EIO;break;}
     }
     if(failure)break;
     xSemaphoreTake(lock,portMAX_DELAY);
     if(cancel){xSemaphoreGive(lock);break;}
     if(q.found&&count<1024){
         rows[count].ip=q.ip.addr;memcpy(rows[count].mac,q.mac,6);count++;
     }
     progress++;
     xSemaphoreGive(lock);
 }
 xSemaphoreTake(lock,portMAX_DELAY);
 state=cancel?3:failure?4:2;
 error=failure;
 duration=(esp_timer_get_time()-started)/1000;
 running=false;
 printf("ARP task=%u state=%d done=%u found=%u ms=%lld\n",task_id,state,progress,count,duration);
 xSemaphoreGive(lock);
 vTaskDelete(NULL);
}
void arp_scan_init(esp_netif_t *n){eth=n;lock=xSemaphoreCreateMutex();done=xSemaphoreCreateBinary();configASSERT(lock&&done);}
int arp_scan_start(const char *a,const char *b){
 const unsigned generation=job_runner_link_generation();
 ip4_addr_t x,y;esp_netif_ip_info_t ip={0};esp_netif_get_ip_info(eth,&ip);
 if(!ip4addr_aton(a,&x)||!ip4addr_aton(b,&y)||!ip.ip.addr||!esp_netif_is_netif_up(eth))return 1;
 uint32_t lo=ntohl(x.addr),hi=ntohl(y.addr),mask=ntohl(ip.netmask.addr);
 if(validate_ip_range(lo,hi,ntohl(ip.ip.addr),mask,1024))return 1;
 xSemaphoreTake(lock,portMAX_DELAY);if(running){xSemaphoreGive(lock);return 2;}
 if(generation!=job_runner_link_generation()){xSemaphoreGive(lock);return 1;}
 link_at_start=generation;observation_session=identify_session();first=lo;last=hi;total=hi-lo+1;progress=count=0;error=0;cancel=false;running=true;state=1;task_id++;started=esp_timer_get_time();duration=0;
 if(xTaskCreate(worker,"arp_scan",4096,NULL,3,NULL)!=pdPASS){running=false;state=0;xSemaphoreGive(lock);return 3;}xSemaphoreGive(lock);return 0;
}
void arp_scan_cancel(void){xSemaphoreTake(lock,portMAX_DELAY);cancel=true;xSemaphoreGive(lock);}
int arp_scan_json(char *out,int capacity,unsigned cursor){
 if(!out||capacity<=0)return -1;
 xSemaphoreTake(lock,portMAX_DELAY);
 const bool stale=state!=0 && link_at_start!=job_runner_link_generation();
 const unsigned visible_count=stale?0:count;
 if(cursor>visible_count)cursor=visible_count;
 unsigned end=cursor+3;
 if(end>visible_count)end=visible_count;
 int written=snprintf(out,capacity,"{\"task\":%u,\"state\":%d,\"error\":%d,\"done\":%u,\"total\":%u,\"count\":%u,\"next\":%u,\"ms\":%lld,%s\"rows\":[",task_id,stale?4:state,stale?ENETDOWN:error,stale?0:progress,total,visible_count,end,running?(esp_timer_get_time()-started)/1000:duration,stale?"\"network_changed\":true,":"");
 if(written<0||written>=capacity)goto too_small;
 for(unsigned i=cursor;i<end;i++){
     const unsigned char *mac=rows[i].mac;
     esp_ip4_addr_t ip={.addr=rows[i].ip};
     int remaining=capacity-written;
     int size=snprintf(out+written,remaining,"%s{\"ip\":\"" IPSTR "\",\"mac\":\"%02X:%02X:%02X:%02X:%02X:%02X\"}",i==cursor?"":",",IP2STR(&ip),mac[0],mac[1],mac[2],mac[3],mac[4],mac[5]);
     if(size<0||size>=remaining)goto too_small;
     written+=size;
 }
 if(capacity-written<3)goto too_small;
 memcpy(out+written,"]}",3);
 xSemaphoreGive(lock);
 return written+2;
too_small:
 out[0]=0;
 xSemaphoreGive(lock);
 return -1;
}

bool arp_scan_running(void){xSemaphoreTake(lock,portMAX_DELAY);bool value=running;xSemaphoreGive(lock);return value;}

void identify_append_arp(uint32_t address, cJSON *evidence)
{
    xSemaphoreTake(lock, portMAX_DELAY);
    if (state && link_at_start == job_runner_link_generation() && observation_session == identify_session()) {
        for (unsigned i = 0; i < count; ++i) {
            if (rows[i].ip != address) continue;
            const unsigned char *mac = rows[i].mac;
            char result[18];
            snprintf(result, sizeof result, "%02X:%02X:%02X:%02X:%02X:%02X",
                     mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
            cJSON_AddStringToObject(evidence, "mac", result);
            break;
        }
    }
    xSemaphoreGive(lock);
}
