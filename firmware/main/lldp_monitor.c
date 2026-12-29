#include "cdp_parser.h"
#include "lldp_listen.h"
#include "lldp_monitor.h"
#include "lldp_cache.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "esp_timer.h"
#include "cJSON.h"
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
static SemaphoreHandle_t lock;
static struct lldp_cache cache;
static unsigned generation;
static unsigned cache_epoch;
void lldp_monitor_init(void){lock=xSemaphoreCreateMutex();configASSERT(lock);}
void lldp_monitor_clear(void){if(!lock)return;xSemaphoreTake(lock,portMAX_DELAY);memset(&cache,0,sizeof(cache));cache_epoch++;generation++;xSemaphoreGive(lock);}
void lldp_monitor_frame(const uint8_t *frame,size_t length){
 if(!lock||length<14||length>1600)return;
 xSemaphoreTake(lock,portMAX_DELAY);
 unsigned epoch=cache_epoch;
 xSemaphoreGive(lock);
 struct lldp_neighbor *neighbor=malloc(sizeof(*neighbor));if(!neighbor)return;
 int parsed=lldp_parse_ethernet(frame,length,neighbor);if(parsed!=0)parsed=cdp_parse_ethernet(frame,length,neighbor);
 if(parsed==0){
  xSemaphoreTake(lock,portMAX_DELAY);
  if(epoch==cache_epoch){
   lldp_cache_update(&cache,frame+6,neighbor,esp_timer_get_time()/1000);
   generation++;
  }
  xSemaphoreGive(lock);
 }
 free(neighbor);
}
int lldp_monitor_json(unsigned index,unsigned field,unsigned offset,char *out,int capacity){
 if(!lock||field>4)return snprintf(out,capacity,"{\"error\":1}");
 struct lldp_entry *entry=calloc(1,sizeof(*entry));if(!entry)return snprintf(out,capacity,"{\"error\":257}");
 unsigned count=0,evicted=0,version=0;uint64_t now=esp_timer_get_time()/1000;
 xSemaphoreTake(lock,portMAX_DELAY);unsigned before=0,after=0;for(unsigned i=0;i<LLDP_CACHE_SIZE;i++)before+=cache.entries[i].used;lldp_cache_expire(&cache,now);for(unsigned i=0;i<LLDP_CACHE_SIZE;i++)after+=cache.entries[i].used;if(before!=after)generation++;evicted=cache.evicted;version=generation;
 for(unsigned i=0;i<LLDP_CACHE_SIZE;i++)if(cache.entries[i].used){if(count==index)*entry=cache.entries[i];count++;}
 xSemaphoreGive(lock);
 cJSON *j=cJSON_CreateObject();if(!j){free(entry);return snprintf(out,capacity,"{\"error\":257}");}
 cJSON_AddBoolToObject(j,"listening",lldp_listen_running());cJSON_AddNumberToObject(j,"listen_error",lldp_listen_error());
 cJSON_AddNumberToObject(j,"generation",version);cJSON_AddNumberToObject(j,"count",count);cJSON_AddNumberToObject(j,"evicted",evicted);
 if(entry->used){
 cJSON_AddStringToObject(j,"protocol",entry->neighbor.protocol==2?"CDP":"LLDP");
 cJSON_AddStringToObject(j,"management_ipv4",entry->neighbor.management_ipv4);cJSON_AddNumberToObject(j,"capabilities",entry->neighbor.capabilities);cJSON_AddNumberToObject(j,"enabled_capabilities",entry->neighbor.enabled_capabilities);
 if(field==0&&entry->neighbor.has_management_ipv6){
     char address[40];
     const uint8_t *ipv6=entry->neighbor.management_ipv6;
     for(unsigned i=0;i<8;i++){
         snprintf(address+i*5,sizeof(address)-i*5,"%02x%02x%s",ipv6[i*2],ipv6[i*2+1],i==7?"":":");
     }
     cJSON_AddStringToObject(j,"management_ipv6",address);
 }
 const char *value=field==0?entry->neighbor.chassis:field==1?entry->neighbor.port:field==2?entry->neighbor.name:field==3?entry->neighbor.port_description:entry->neighbor.description;
 size_t length=strlen(value);
 if(offset>length){cJSON_Delete(j);free(entry);return snprintf(out,capacity,"{\"error\":1}");}
 cJSON *text=cJSON_AddStringToObject(j,"value","");
 cJSON *next=cJSON_AddNumberToObject(j,"next",0);
 cJSON *truncated=cJSON_AddBoolToObject(j,"truncated",entry->neighbor.truncated);
 cJSON_AddBoolToObject(j,"source_truncated",entry->neighbor.truncated);
 cJSON_AddNumberToObject(j,"field",field);
 cJSON_AddNumberToObject(j,"age_ms",now-entry->received_ms);
 cJSON_AddNumberToObject(j,"remaining_ms",entry->expires_ms-now);
 char source[18];snprintf(source,sizeof(source),"%02X:%02X:%02X:%02X:%02X:%02X",entry->source[0],entry->source[1],entry->source[2],entry->source[3],entry->source[4],entry->source[5]);cJSON_AddStringToObject(j,"source",source);
 if(!text||!next||!truncated){cJSON_Delete(j);free(entry);return snprintf(out,capacity,"{\"error\":257}");}
 size_t page_length=length-offset;
 char page[sizeof(entry->neighbor.description)];
 while(true){
     memcpy(page,value+offset,page_length);
     page[page_length]=0;
     bool more=offset+page_length<length;
     cJSON_SetNumberValue(next,more?offset+page_length:0);
     cJSON_SetBoolValue(truncated,more||entry->neighbor.truncated);
     if(!cJSON_SetValuestring(text,page))break;
     if(cJSON_PrintPreallocated(j,out,capacity,false)){
         cJSON_Delete(j);free(entry);return strlen(out);
     }
     if(page_length<=1)break;
     page_length-=page_length>32?32:1;
 }
 cJSON_Delete(j);free(entry);return snprintf(out,capacity,"{\"error\":258}");
 }
 bool ok=cJSON_PrintPreallocated(j,out,capacity,false);cJSON_Delete(j);free(entry);if(!ok)return snprintf(out,capacity,"{\"error\":258}");return strlen(out);
}

static bool cursor_number(const cJSON *input,const char *key,unsigned max,unsigned *result)
{
    const cJSON *item=cJSON_GetObjectItemCaseSensitive(input,key);
    if(!cJSON_IsNumber(item)||!(item->valuedouble>=0 && item->valuedouble<=max))return false;
    *result=(unsigned)item->valuedouble;
    return *result==item->valuedouble;
}

uint8_t lldp_command(const cJSON *input,char *out,size_t capacity)
{
    const char *op=cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(input,"op"));
    int fields=cJSON_GetArraySize(input);
    if(op && fields==1){
        int rc=0;
        if(!strcmp(op,"start"))rc=lldp_listen_start();
        else if(!strcmp(op,"stop"))lldp_listen_cancel();
        else if(strcmp(op,"status"))goto invalid;
        snprintf(out,capacity,"{\"listening\":%s,\"listen_error\":%d}",
                 lldp_listen_running()?"true":"false",lldp_listen_error());
        return rc==2?3:rc?5:0;
    }
    unsigned index,field,offset;
    if(op && !strcmp(op,"read") && fields==4 &&
       cursor_number(input,"index",7,&index) && cursor_number(input,"field",4,&field) &&
       cursor_number(input,"offset",255,&offset)){
        int length=lldp_monitor_json(index,field,offset,out,capacity);
        if(length<=0 || (size_t)length>=capacity)return 5;
        if(!strncmp(out,"{\"error\":",9))return !strcmp(out,"{\"error\":1}")?1:5;
        return 0;
    }
invalid:
    snprintf(out,capacity,"{\"error\":\"invalid_neighbor_request\"}");
    return 1;
}
