#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <ctype.h>
#include "http_probe.h"
#include "http_title.h"
#include "job_runner.h"
#include "identify_command.h"
#include "esp_http_client.h"
#include "esp_crt_bundle.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "cJSON.h"
#include "lwip/inet.h"
static SemaphoreHandle_t lock;
static esp_netif_t *eth;
static bool running,cancel,tls,truncated;
static unsigned port,task_id,link_at_start;
static int state,status,error;
static int64_t started,duration;
static unsigned observation_session;
static char host[16],path[97],server[65],title[97],location[97];
static bool stopped(void){xSemaphoreTake(lock,portMAX_DELAY);bool value=cancel||link_at_start!=job_runner_link_generation();xSemaphoreGive(lock);return value;}
static esp_err_t event(esp_http_client_event_t *e){
 if(e->event_id==HTTP_EVENT_ON_HEADER&&e->header_key&&e->header_value){
 if(!strcasecmp(e->header_key,"Server"))snprintf(server,sizeof(server),"%s",e->header_value);
 if(!strcasecmp(e->header_key,"Location"))snprintf(location,sizeof(location),"%s",e->header_value);
 }return stopped()?ESP_FAIL:ESP_OK;
}
static void worker(void *arg){
 char url[160];snprintf(url,sizeof(url),"%s://%s:%u%s",tls?"https":"http",host,port,path);
 esp_http_client_config_t cfg={.url=url,.timeout_ms=3000,.disable_auto_redirect=true,.event_handler=event,.crt_bundle_attach=tls?esp_crt_bundle_attach:NULL,.buffer_size=1024};
 esp_http_client_handle_t client=esp_http_client_init(&cfg);int rc=client?ESP_OK:ESP_ERR_NO_MEM;char *body=NULL;int used=0;
 if(!client)goto finish;
 if(stopped()){rc=ESP_ERR_INVALID_STATE;goto finish;}
 rc=esp_http_client_open(client,0);if(rc!=ESP_OK)goto finish;
 if(esp_http_client_fetch_headers(client)<0){rc=ESP_FAIL;goto finish;}
 status=esp_http_client_get_status_code(client);
 body=calloc(1,4097);if(!body){rc=ESP_ERR_NO_MEM;goto finish;}
 while(used<4096&&!stopped()&&esp_timer_get_time()-started<15000000LL){
 int n=esp_http_client_read(client,body+used,4096-used);if(n<0){rc=ESP_FAIL;break;}if(!n)break;used+=n;
 }
 body[used]=0;http_extract_title(body,title,sizeof(title));truncated=used==4096;
 if(esp_timer_get_time()-started>=15000000LL)rc=ESP_ERR_TIMEOUT;
finish:
 if(body){free(body);}
 if(client){esp_http_client_close(client);esp_http_client_cleanup(client);}
 xSemaphoreTake(lock,portMAX_DELAY);error=rc;state=cancel?3:rc==ESP_OK?2:4;duration=(esp_timer_get_time()-started)/1000;running=false;xSemaphoreGive(lock);vTaskDelete(NULL);
}
void http_probe_init(esp_netif_t *n){eth=n;lock=xSemaphoreCreateMutex();configASSERT(lock);strcpy(path,"/");}
bool http_probe_running(void){xSemaphoreTake(lock,portMAX_DELAY);bool value=running;xSemaphoreGive(lock);return value;}
int http_probe_config(const uint8_t *ip,unsigned number,bool secure){
 if(!number||number>65535||!ip[0]||ip[0]>=224||ip[0]==127)return 1;
 xSemaphoreTake(lock,portMAX_DELAY);if(running){xSemaphoreGive(lock);return 2;}snprintf(host,sizeof(host),"%u.%u.%u.%u",ip[0],ip[1],ip[2],ip[3]);port=number;tls=secure;strcpy(path,"/");state=0;xSemaphoreGive(lock);return 0;
}
int http_probe_path(const uint8_t *bytes,unsigned length){
 xSemaphoreTake(lock,portMAX_DELAY);unsigned used=strlen(path);if(running||used+length>=sizeof(path)){xSemaphoreGive(lock);return 1;}
 for(unsigned i=0;i<length;i++)if(bytes[i]<=32||bytes[i]>=127){xSemaphoreGive(lock);return 1;}
 memcpy(path+used,bytes,length);path[used+length]=0;xSemaphoreGive(lock);return 0;
}
int http_probe_start(void){
 const unsigned generation=job_runner_link_generation();
 esp_netif_ip_info_t ip={0};esp_netif_get_ip_info(eth,&ip);if(!ip.ip.addr||!esp_netif_is_netif_up(eth))return 1;
 xSemaphoreTake(lock,portMAX_DELAY);if(running||!host[0]||!port){xSemaphoreGive(lock);return 2;}if(generation!=job_runner_link_generation()){xSemaphoreGive(lock);return 1;}
 link_at_start=generation;observation_session=identify_session();running=true;cancel=false;state=1;status=error=0;server[0]=title[0]=location[0]=0;truncated=false;task_id++;started=esp_timer_get_time();duration=0;
 if(xTaskCreate(worker,"http_probe",8192,NULL,3,NULL)!=pdPASS){running=false;state=4;error=ESP_ERR_NO_MEM;xSemaphoreGive(lock);return 3;}xSemaphoreGive(lock);return 0;
}
void http_probe_cancel(void){if(!lock)return;xSemaphoreTake(lock,portMAX_DELAY);cancel=true;xSemaphoreGive(lock);}
int http_probe_json(char *out,int capacity){
 xSemaphoreTake(lock,portMAX_DELAY);cJSON *j=cJSON_CreateObject();
 if(!j){xSemaphoreGive(lock);return snprintf(out,capacity,"{\"state\":4,\"error\":257}");}
 const bool stale=state!=0 && link_at_start!=job_runner_link_generation();
 const bool has_result=state!=0 && !running && !stale;
 cJSON_AddNumberToObject(j,"task",task_id);cJSON_AddNumberToObject(j,"state",stale?4:state);cJSON_AddNumberToObject(j,"status",has_result?status:0);cJSON_AddNumberToObject(j,"error",stale?ESP_ERR_INVALID_STATE:state?error:0);cJSON_AddNumberToObject(j,"ms",running?(esp_timer_get_time()-started)/1000:has_result?duration:0);cJSON_AddBoolToObject(j,"truncated",has_result&&truncated);
 if(state){
    cJSON_AddStringToObject(j,"target",host);
    cJSON_AddNumberToObject(j,"port",port);
    cJSON_AddBoolToObject(j,"tls",tls);
 }
 if(has_result){cJSON_AddStringToObject(j,"server",server);cJSON_AddStringToObject(j,"title",title);cJSON_AddStringToObject(j,"location",location);}
 bool ok=cJSON_PrintPreallocated(j,out,capacity,false);
 if(!ok && has_result){
    // Keep the target and status readable even if JSON escaping expands the details.
    const char *optional[]={"location","title","server"};
    cJSON_AddBoolToObject(j,"details_limited",true);
    for(unsigned i=0;i<sizeof(optional)/sizeof(optional[0]) && !ok;i++){
        cJSON_DeleteItemFromObjectCaseSensitive(j,optional[i]);
        ok=cJSON_PrintPreallocated(j,out,capacity,false);
    }
 }
 cJSON_Delete(j);xSemaphoreGive(lock);
 if(!ok){return snprintf(out,capacity,"{\"state\":4,\"error\":258}");}
 return strlen(out);
}

void identify_append_http(const char *address, cJSON *evidence)
{
    xSemaphoreTake(lock, portMAX_DELAY);
    if (!running && state == 2 && status >= 100 && status <= 599 && !strcmp(address, host) &&
        link_at_start == job_runner_link_generation() && observation_session == identify_session()) {
        cJSON *http = cJSON_AddObjectToObject(evidence, "http");
        if (http) {
            cJSON_AddStringToObject(http, "title", title);
            cJSON_AddStringToObject(http, "server", server);
        }
    }
    xSemaphoreGive(lock);
}
