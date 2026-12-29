#include "dhcp_probe.h"
#include "dhcp_probe_frames.h"
#include "tool_scheduler.h"
#include "hotspot.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "cJSON.h"
#include <string.h>
#include <stdio.h>
static SemaphoreHandle_t lock;
static esp_eth_handle_t driver;
static esp_netif_t *network;
static bool busy,cancel,limited;
static uint32_t transaction;
static int64_t offer_deadline_us;
static uint8_t mac[6];
static unsigned count,task_id,state,revision;
static int error;
static struct dhcp_offer offers[8];
static bool stopped(void){xSemaphoreTake(lock,portMAX_DELAY);bool value=cancel;xSemaphoreGive(lock);return value;}
static void worker(void *arg)
{
    uint8_t frame[342];
    int length=dhcp_discover_frame(transaction,mac,frame,sizeof(frame));
    esp_err_t rc=ESP_ERR_INVALID_ARG;
    if(length>=0){
        xSemaphoreTake(lock,portMAX_DELAY);
        bool sending=!cancel;
        int64_t end=esp_timer_get_time()+5000000;
        if(sending)offer_deadline_us=end;
        xSemaphoreGive(lock);
        rc=sending?esp_eth_transmit(driver,frame,length):ESP_OK;
        while(rc==ESP_OK&&!stopped()&&esp_timer_get_time()<end)vTaskDelay(pdMS_TO_TICKS(100));
    }
    xSemaphoreTake(lock,portMAX_DELAY);
    offer_deadline_us=0;
    error=rc;
    state=cancel?3:rc?4:2;
    busy=false;
    xSemaphoreGive(lock);
    vTaskDelete(NULL);
}
void dhcp_probe_init(esp_eth_handle_t h,esp_netif_t *eth){driver=h;network=eth;lock=xSemaphoreCreateMutex();configASSERT(lock);}
bool dhcp_probe_running(void){if(!lock)return false;xSemaphoreTake(lock,portMAX_DELAY);bool value=busy;xSemaphoreGive(lock);return value;}
void dhcp_probe_cancel(void){if(!lock)return;xSemaphoreTake(lock,portMAX_DELAY);cancel=true;xSemaphoreGive(lock);}
int dhcp_probe_start(void){
 tools_admission_enter();
 if(!lock||tools_busy()||hotspot_blocks_scan()||!esp_netif_is_netif_up(network)){tools_admission_leave();return 2;}
 uint8_t address[6];if(esp_netif_get_mac(network,address)!=ESP_OK){tools_admission_leave();return 1;}
 xSemaphoreTake(lock,portMAX_DELAY);memcpy(mac,address,6);transaction=esp_random();busy=true;offer_deadline_us=0;cancel=limited=false;revision=0;count=0;error=0;state=1;if(++task_id==0)task_id=1;memset(offers,0,sizeof(offers));xSemaphoreGive(lock);
 BaseType_t result=xTaskCreate(worker,"dhcp_probe",4096,NULL,3,NULL);
 if(result!=pdPASS){xSemaphoreTake(lock,portMAX_DELAY);busy=false;state=4;error=ESP_ERR_NO_MEM;xSemaphoreGive(lock);}
 tools_admission_leave();return result==pdPASS?0:3;
}
static bool accepts_offer(void)
{
    return busy&&!cancel&&offer_deadline_us>0&&esp_timer_get_time()<offer_deadline_us;
}

void dhcp_probe_receive(const uint8_t *frame,size_t length){
 if(!lock)return;
 uint8_t address[6];uint32_t id;unsigned generation;
 xSemaphoreTake(lock,portMAX_DELAY);bool accept=accepts_offer();id=transaction;generation=task_id;memcpy(address,mac,6);xSemaphoreGive(lock);
 if(!accept)return;
 struct dhcp_offer offer;if(dhcp_offer_frame(frame,length,id,address,&offer))return;
 xSemaphoreTake(lock,portMAX_DELAY);
 if(accepts_offer()&&generation==task_id&&id==transaction){
  unsigned index=0;
  while(index<count&&(memcmp(offers[index].server,offer.server,4)||
                      memcmp(offers[index].source_mac,offer.source_mac,6))){
   index++;
  }
  if(index<8){
   const struct dhcp_offer *old=&offers[index];
   if(index==count || old->lease_seconds!=offer.lease_seconds ||
      memcmp(old->offered,offer.offered,4) || memcmp(old->mask,offer.mask,4) ||
      memcmp(old->gateway,offer.gateway,4) || memcmp(old->dns,offer.dns,4))revision++;
   offers[index]=offer;
   if(index==count)count++;
  }else if(!limited){limited=true;revision++;}
 }
 xSemaphoreGive(lock);
}
static void add_address(cJSON *json,const char *key,const uint8_t address[4]){char text[16];snprintf(text,sizeof(text),"%u.%u.%u.%u",address[0],address[1],address[2],address[3]);cJSON_AddStringToObject(json,key,text);}
int dhcp_probe_json(unsigned index,char *out,int capacity){
 if(!lock)return snprintf(out,capacity,"{\"error\":1}");
 cJSON *j=cJSON_CreateObject();if(!j)return snprintf(out,capacity,"{\"error\":257}");
 xSemaphoreTake(lock,portMAX_DELAY);cJSON_AddNumberToObject(j,"task",task_id);cJSON_AddNumberToObject(j,"state",state);cJSON_AddNumberToObject(j,"count",count);cJSON_AddNumberToObject(j,"error",error);cJSON_AddBoolToObject(j,"limited",limited);
 cJSON_AddNumberToObject(j,"revision",revision);cJSON_AddNumberToObject(j,"index",index);
 if(index<count){struct dhcp_offer *o=&offers[index];add_address(j,"server",o->server);add_address(j,"offered",o->offered);add_address(j,"mask",o->mask);add_address(j,"gateway",o->gateway);add_address(j,"dns",o->dns);cJSON_AddNumberToObject(j,"lease_seconds",o->lease_seconds);
  const uint8_t *source=o->source_mac;char source_text[18];
  snprintf(source_text,sizeof(source_text),"%02X:%02X:%02X:%02X:%02X:%02X",
           source[0],source[1],source[2],source[3],source[4],source[5]);
  cJSON_AddStringToObject(j,"source_mac",source_text);
 }
 xSemaphoreGive(lock);bool ok=cJSON_PrintPreallocated(j,out,capacity,false);cJSON_Delete(j);if(!ok)return snprintf(out,capacity,"{\"error\":258}");return strlen(out);
}

/* Admission is recursive and prevents replacement between selection and copy. */
uint8_t dhcp_probe_command(const cJSON *input,char *out,size_t capacity)
{
    int fields=cJSON_GetArraySize(input);
    bool stop=false;
    unsigned requested=0,index=0;
    if(fields){
        const char *op=cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(input,"op"));
        const cJSON *task=cJSON_GetObjectItemCaseSensitive(input,"task");
        if(!op || !cJSON_IsNumber(task) || !(task->valuedouble>=1 && task->valuedouble<=UINT32_MAX)
           || task->valuedouble!=(unsigned)task->valuedouble)goto invalid;
        requested=(unsigned)task->valuedouble;
        if(!strcmp(op,"cancel") && fields==2)stop=true;
        else if(!strcmp(op,"read") && fields==3){
            const cJSON *page=cJSON_GetObjectItemCaseSensitive(input,"index");
            if(!cJSON_IsNumber(page) || !(page->valuedouble>=0 && page->valuedouble<8)
               || page->valuedouble!=(unsigned)page->valuedouble)goto invalid;
            index=(unsigned)page->valuedouble;
        }else goto invalid;
    }
    tools_admission_enter();
    if(!fields){
        int rc=dhcp_probe_start();
        if(rc){
            tools_admission_leave();
            snprintf(out,capacity,"{\"error\":%d}",rc);
            return rc==2?3:5;
        }
    }else{
        if(!lock){tools_admission_leave();goto invalid;}
        xSemaphoreTake(lock,portMAX_DELAY);
        bool matches=task_id==requested && state!=0 && (!index || index<count);
        if(matches && stop && busy)cancel=true;
        xSemaphoreGive(lock);
        if(!matches){tools_admission_leave();goto invalid;}
    }
    int size=dhcp_probe_json(index,out,capacity);
    tools_admission_leave();
    return size>0 && (size_t)size<capacity && strstr(out,"\"task\":") ? 0 : 5;
invalid:
    snprintf(out,capacity,"{\"error\":\"invalid_dhcp_request\"}");
    return 1;
}
