#include <stdio.h>
#include <string.h>
#include "mdns_scan.h"
#include "mdns.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "cJSON.h"
#include "lwip/inet.h"
#include "lwip/sockets.h"
#if LWIP_IPV6
#include "lwip/ip6_addr.h"
#endif
static SemaphoreHandle_t lock;
static esp_netif_t *eth;
static bool running,cancel,limited;
static unsigned count,task_id;
static int state,error;
static int64_t started,duration;
static char requested[80];
static struct {char instance[97],hostname[97],service[80],addresses[145],txt[145];unsigned port;bool truncated;} rows[32];
static bool stopped(void){xSemaphoreTake(lock,portMAX_DELAY);bool value=cancel;xSemaphoreGive(lock);return value;}
static void copy(char *out,size_t capacity,const char *value,bool *truncated){if(!value){out[0]=0;return;}if(strlen(value)>=capacity)*truncated=true;snprintf(out,capacity,"%s",value);}
static mdns_result_t *query(const char *service,const char *proto,unsigned timeout,int *error){
 mdns_search_once_t *search=mdns_query_async_new(NULL,service,proto,MDNS_TYPE_PTR,timeout,32,NULL);if(!search){*error=ESP_ERR_NO_MEM;return NULL;}
 mdns_result_t *results=NULL;
 while(!stopped()&&esp_timer_get_time()-started<27000000LL){if(mdns_query_async_get_results(search,100,&results,NULL))break;}
 mdns_query_async_delete(search);return results;
}
static void collect(mdns_result_t *r,const char *service,const char *proto){
 for(;r;r=r->next){
 if(r->esp_netif!=eth)continue;
 xSemaphoreTake(lock,portMAX_DELAY);
 bool duplicate=false;char fullname[80];snprintf(fullname,sizeof(fullname),"%s.%s",service,proto);
 for(unsigned i=0;i<count;i++)if(!strcmp(rows[i].instance,r->instance_name?r->instance_name:"")&&!strcmp(rows[i].service,fullname))duplicate=true;
 if(duplicate){xSemaphoreGive(lock);continue;}
 if(count==32){limited=true;xSemaphoreGive(lock);break;}
 unsigned i=count++;if(count==32)limited=true;memset(&rows[i],0,sizeof(rows[i]));copy(rows[i].instance,sizeof(rows[i].instance),r->instance_name,&rows[i].truncated);copy(rows[i].hostname,sizeof(rows[i].hostname),r->hostname,&rows[i].truncated);copy(rows[i].service,sizeof(rows[i].service),fullname,&rows[i].truncated);rows[i].port=r->port;
 for(mdns_ip_addr_t *a=r->addr;a;a=a->next){char ip[48]={0};if(a->addr.type==ESP_IPADDR_TYPE_V4){struct in_addr v4={.s_addr=a->addr.u_addr.ip4.addr};inet_ntoa_r(v4,ip,sizeof(ip));}else{
#if LWIP_IPV6
 ip6addr_ntoa_r((const ip6_addr_t*)&a->addr.u_addr.ip6,ip,sizeof(ip));
#else
 continue;
#endif
 }size_t used=strlen(rows[i].addresses);int n=snprintf(rows[i].addresses+used,sizeof(rows[i].addresses)-used,"%s%s",used?", ":"",ip);if(n<0||(size_t)n>=sizeof(rows[i].addresses)-used){rows[i].truncated=true;break;}}
 for(unsigned t=0;t<r->txt_count;t++){
 const char *key=r->txt[t].key?r->txt[t].key:"";const char *value=r->txt[t].value?r->txt[t].value:"";unsigned length=r->txt_value_len?r->txt_value_len[t]:strlen(value);size_t used=strlen(rows[i].txt);
 int n=snprintf(rows[i].txt+used,sizeof(rows[i].txt)-used,"%s%s=%.*s",used?"; ":"",key,(int)length,value);if(n<0||(size_t)n>=sizeof(rows[i].txt)-used){rows[i].truncated=true;break;}}
 xSemaphoreGive(lock);
 }
}
static void worker(void *arg){
 int rc=mdns_init();bool initialized=rc==ESP_OK;if(!initialized)goto finish;
 esp_netif_ip_info_t initial={0};esp_netif_get_ip_info(eth,&initial);
 char services[16][64],protocols[16][8];unsigned types=0;
 if(requested[0]){char *dot=strrchr(requested,'.');size_t n=dot-requested;memcpy(services[0],requested,n);services[0][n]=0;snprintf(protocols[0],sizeof(protocols[0]),"%s",dot+1);types=1;}
 else{
 mdns_result_t *results=query("_services._dns-sd","_udp",2000,&rc);
 for(mdns_result_t *r=results;r;r=r->next){if(r->esp_netif!=eth||!r->service_type||!r->proto)continue;if(types==16){xSemaphoreTake(lock,portMAX_DELAY);limited=true;xSemaphoreGive(lock);break;}if(strlen(r->service_type)>=64||strlen(r->proto)>=8)continue;bool duplicate=false;for(unsigned i=0;i<types;i++)if(!strcmp(services[i],r->service_type)&&!strcmp(protocols[i],r->proto))duplicate=true;if(!duplicate){strcpy(services[types],r->service_type);strcpy(protocols[types++],r->proto);}}
 mdns_query_results_free(results);
 }
 for(unsigned i=0;i<types&&!stopped()&&rc==ESP_OK;i++){
 if(esp_timer_get_time()-started>25000000LL){xSemaphoreTake(lock,portMAX_DELAY);limited=true;xSemaphoreGive(lock);break;}
 esp_netif_ip_info_t now={0};esp_netif_get_ip_info(eth,&now);if(!esp_netif_is_netif_up(eth)||now.ip.addr!=initial.ip.addr){rc=ESP_ERR_INVALID_STATE;break;}
 mdns_result_t *results=query(services[i],protocols[i],requested[0]?3000:1200,&rc);collect(results,services[i],protocols[i]);mdns_query_results_free(results);
 }
 mdns_free();
finish:
 xSemaphoreTake(lock,portMAX_DELAY);error=rc;state=cancel?3:rc?4:2;duration=(esp_timer_get_time()-started)/1000;running=false;xSemaphoreGive(lock);vTaskDelete(NULL);
}
void mdns_scan_init(esp_netif_t *n){eth=n;lock=xSemaphoreCreateMutex();configASSERT(lock);}
bool mdns_scan_running(void){xSemaphoreTake(lock,portMAX_DELAY);bool value=running;xSemaphoreGive(lock);return value;}
int mdns_scan_reset(void){xSemaphoreTake(lock,portMAX_DELAY);if(running){xSemaphoreGive(lock);return 1;}requested[0]=0;xSemaphoreGive(lock);return 0;}
int mdns_scan_service(const uint8_t *text,unsigned length){xSemaphoreTake(lock,portMAX_DELAY);size_t used=strlen(requested);if(running||used+length>=sizeof(requested)||memchr(text,0,length)){xSemaphoreGive(lock);return 1;}memcpy(requested+used,text,length);requested[used+length]=0;xSemaphoreGive(lock);return 0;}
int mdns_scan_start(void){
 esp_netif_ip_info_t ip={0};esp_netif_get_ip_info(eth,&ip);if(!ip.ip.addr||!esp_netif_is_netif_up(eth))return 1;
 xSemaphoreTake(lock,portMAX_DELAY);if(running){xSemaphoreGive(lock);return 2;}
 if(requested[0]){char *dot=strrchr(requested,'.');if(!dot||dot-requested<2||dot-requested>=64||requested[0]!='_'||(strcmp(dot+1,"_tcp")&&strcmp(dot+1,"_udp"))){xSemaphoreGive(lock);return 1;}for(char *p=requested+1;p<dot;p++)if(!((*p>='a'&&*p<='z')||(*p>='A'&&*p<='Z')||(*p>='0'&&*p<='9')||*p=='-')){xSemaphoreGive(lock);return 1;}}
 running=true;cancel=limited=false;count=0;state=1;error=0;task_id++;started=esp_timer_get_time();duration=0;
 if(xTaskCreate(worker,"mdns_scan",8192,NULL,3,NULL)!=pdPASS){running=false;state=4;xSemaphoreGive(lock);return 3;}xSemaphoreGive(lock);return 0;
}
void mdns_scan_cancel(void){if(!lock)return;xSemaphoreTake(lock,portMAX_DELAY);cancel=true;xSemaphoreGive(lock);}
int mdns_scan_json(char *out,int capacity,unsigned cursor,unsigned field){
 xSemaphoreTake(lock,portMAX_DELAY);if(cursor>count)cursor=count;if(field>4)field=0;cJSON *j=cJSON_CreateObject();if(!j){xSemaphoreGive(lock);return snprintf(out,capacity,"{\"state\":4,\"error\":257}");}
 cJSON_AddNumberToObject(j,"task",task_id);cJSON_AddNumberToObject(j,"state",state);cJSON_AddNumberToObject(j,"error",error);cJSON_AddNumberToObject(j,"count",count);cJSON_AddBoolToObject(j,"limited",limited);cJSON_AddNumberToObject(j,"ms",running?(esp_timer_get_time()-started)/1000:duration);
 if(cursor<count){const char *values[]={rows[cursor].instance,rows[cursor].hostname,rows[cursor].service,rows[cursor].addresses,rows[cursor].txt};cJSON_AddNumberToObject(j,"field",field);cJSON_AddStringToObject(j,"value",values[field]);cJSON_AddNumberToObject(j,"port",rows[cursor].port);cJSON_AddBoolToObject(j,"truncated",rows[cursor].truncated);cJSON_AddNumberToObject(j,"next",field==4?cursor+1:cursor);cJSON_AddNumberToObject(j,"part",field==4?0:field+1);}else{cJSON_AddNumberToObject(j,"next",cursor);cJSON_AddNumberToObject(j,"part",0);}
 bool ok=cJSON_PrintPreallocated(j,out,capacity,false);cJSON_Delete(j);xSemaphoreGive(lock);if(!ok)return snprintf(out,capacity,"{\"state\":4,\"error\":258}");return strlen(out);
}
