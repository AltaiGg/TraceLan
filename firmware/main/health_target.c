#include "health_target.h"
#include "dns_check.h"
#include "ping_tool.h"
#include "port_scan.h"
#include "tool_scheduler.h"
#include "hotspot.h"
#include "net_config.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "cJSON.h"
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>
static SemaphoreHandle_t lock;
static esp_netif_t *network;
static bool busy,source_up,static_address;
static unsigned task,state,done,count,base;
static int error,stop_requested;
static int64_t started,elapsed;
static uint8_t target[4];static uint16_t ports[8];
static uint32_t dns_server;
static esp_netif_ip_info_t source;
/* kind 1 management ICMP, 2 TCP, 3 link, 4 address, 5 gateway, 6 DNS, 7 WAN.
 * status 0 pending, 1 response, 2 refused, 3 timeout, 4 error, 5 reset, 6 skipped. */
struct result {unsigned kind,port,status;int error,ms;};static struct result rows[14];
static uint32_t current_dns(void){esp_netif_dns_info_t value={0};return esp_netif_get_dns_info(network,ESP_NETIF_DNS_MAIN,&value)==ESP_OK&&value.ip.type==ESP_IPADDR_TYPE_V4?value.ip.u_addr.ip4.addr:0;}
static int stop_reason(void){
 xSemaphoreTake(lock,portMAX_DELAY);int reason=stop_requested;xSemaphoreGive(lock);if(reason)return reason;
 esp_netif_ip_info_t now={0};
 if(esp_netif_get_ip_info(network,&now)!=ESP_OK||esp_netif_is_netif_up(network)!=source_up||now.ip.addr!=source.ip.addr||now.netmask.addr!=source.netmask.addr||now.gw.addr!=source.gw.addr)return ENETDOWN;
 if(base&&(current_dns()!=dns_server||net_config_mode()!=(int)static_address))return ENETRESET;
 return esp_timer_get_time()-started>=(base?30000000:15000000)?ETIMEDOUT:0;
}
static int dns_stop(void *context){return stop_reason();}
static void put(unsigned index,unsigned status,int err,int ms){xSemaphoreTake(lock,portMAX_DELAY);rows[index].status=status;rows[index].error=err;rows[index].ms=ms;if(index+1>done)done=index+1;xSemaphoreGive(lock);}
static int number(cJSON *j,const char *key){const cJSON *v=cJSON_GetObjectItemCaseSensitive(j,key);return cJSON_IsNumber(v)&&v->valuedouble>=INT_MIN&&v->valuedouble<=INT_MAX?(int)v->valuedouble:-1;}
static int run_ping(unsigned index,const uint8_t address[4]){
 int failure=stop_reason();if(failure)return failure;
 int64_t step=esp_timer_get_time();tools_admission_enter();int rc=ping_tool_start(address,3);tools_admission_leave();
 if(rc){put(index,4,rc==1?EINVAL:rc==2?EBUSY:ENOMEM,(esp_timer_get_time()-step)/1000);return rc==2?EBUSY:0;}
 while(ping_tool_running()){int reason=stop_reason();if(reason){failure=reason;ping_tool_cancel();}vTaskDelay(pdMS_TO_TICKS(50));}
 if(!failure)failure=stop_reason();
 if(failure)return failure;
 char buffer[400];int n=ping_tool_json(buffer,sizeof(buffer));
 cJSON *j=n<0||n>=(int)sizeof(buffer)?NULL:cJSON_Parse(buffer);if(!j)return EPROTO;
 int child_state=number(j,"state"),code=number(j,"error"),received=number(j,"received");cJSON_Delete(j);
 if(child_state==3)return ECANCELED;
 if(child_state!=2&&child_state!=5)return EPROTO;
 if(code<0||received<0)return EPROTO;
 put(index,code||child_state==5?4:received>0?1:3,code,(esp_timer_get_time()-step)/1000);return 0;
}
static void worker(void *arg){
 int failure=stop_reason(),rc=0;bool port_owned=false;char buffer[800];cJSON *j=NULL;
 if(failure)goto finish;
 if(base){
  int64_t step=esp_timer_get_time();bool link=esp_netif_is_netif_up(network);
  put(0,link?1:4,link?0:ENETDOWN,(esp_timer_get_time()-step)/1000);
  step=esp_timer_get_time();esp_netif_ip_info_t current={0};rc=esp_netif_get_ip_info(network,&current);
  bool address=rc==ESP_OK&&current.ip.addr!=0&&link;
  put(1,address?1:4,address?0:EADDRNOTAVAIL,(esp_timer_get_time()-step)/1000);
  if((failure=stop_reason())!=0)goto finish;
  if(!link||!address){for(unsigned i=2;i<base+count+1;i++)put(i,6,!link?ENETDOWN:EADDRNOTAVAIL,-1);goto finish;}
  if(source.gw.addr){uint8_t gateway[4];memcpy(gateway,&source.gw.addr,4);failure=run_ping(2,gateway);if(failure)goto finish;}
  else put(2,6,ENETUNREACH,-1);
  struct dns_check_result result={0};failure=dns_check_run(source.ip.addr,dns_server,"www.baidu.com",dns_stop,NULL,&result);
  if(failure)goto finish;
  put(3,result.status,result.error,result.ms);
  uint8_t wan[4]={223,5,5,5};failure=run_ping(4,wan);if(failure)goto finish;
 }
 if(!target[0]){put(base,6,EINVAL,-1);goto finish;}
 failure=run_ping(base,target);if(failure||!count)goto finish;
 tools_admission_enter();failure=stop_reason();
 if(!failure){rc=port_scan_config(target);if(!rc)rc=port_scan_add(ports,count);if(!rc)rc=port_scan_start();if(rc)failure=rc==1?EINVAL:rc==2?EBUSY:ENOMEM;else port_owned=true;}
 tools_admission_leave();if(failure)goto finish;
 unsigned next=0;int child_state=1;
 do {
  int reason=stop_reason();if(reason){failure=reason;port_scan_cancel();}
  int n=port_scan_json(buffer,sizeof(buffer),next);
  if(n<0||n>=(int)sizeof(buffer)||(j=cJSON_Parse(buffer))==NULL){failure=EPROTO;port_scan_cancel();}
  if(j){
   child_state=number(j,"state");cJSON *list=cJSON_GetObjectItemCaseSensitive(j,"rows"),*item=NULL;
   if(!cJSON_IsArray(list)){failure=EPROTO;port_scan_cancel();}
   cJSON_ArrayForEach(item,list){
    if(next>=count||number(item,"port")!=ports[next]||number(item,"status")<1||number(item,"status")>5||number(item,"error")<0||number(item,"elapsed")<0){failure=EPROTO;port_scan_cancel();break;}
    put(base+next+1,number(item,"status"),number(item,"error"),number(item,"elapsed"));next++;
   }
   cJSON_Delete(j);j=NULL;
  }
  if(!port_scan_running()){
   port_owned=false;if(child_state==3&&!failure)failure=ECANCELED;if(child_state==4&&!failure)failure=ENETDOWN;
   if(next>=count||failure)break;
  }
  vTaskDelay(pdMS_TO_TICKS(50));
 }while(true);
finish:
 cJSON_Delete(j);
 if(port_owned){port_scan_cancel();while(port_scan_running())vTaskDelay(pdMS_TO_TICKS(50));}
 if(!failure)failure=stop_reason();
 xSemaphoreTake(lock,portMAX_DELAY);error=failure;state=failure==ECANCELED?3:failure?4:2;elapsed=(esp_timer_get_time()-started)/1000;busy=false;xSemaphoreGive(lock);vTaskDelete(NULL);
}
void health_target_init(esp_netif_t *eth){network=eth;lock=xSemaphoreCreateMutex();configASSERT(lock);}
bool health_target_running(void){if(!lock)return false;xSemaphoreTake(lock,portMAX_DELAY);bool value=busy;xSemaphoreGive(lock);return value;}
static void request_stop(int reason){if(!lock)return;xSemaphoreTake(lock,portMAX_DELAY);if(busy&&!stop_requested)stop_requested=reason;xSemaphoreGive(lock);}
void health_target_cancel(void){request_stop(ECANCELED);}
void health_target_network_down(void){request_stop(ENETDOWN);}
unsigned health_target_task(void){if(!lock)return 0;xSemaphoreTake(lock,portMAX_DELAY);unsigned value=task;xSemaphoreGive(lock);return value;}
static int start(const uint8_t ip[4],const uint16_t *values,unsigned size,bool full,bool queued){
 if(!lock||!ip||size>8||(size&&!values))return 1;
 bool optional=full&&!(ip[0]|ip[1]|ip[2]|ip[3]);
 if((!optional&&(!ip[0]||ip[0]==127||ip[0]>=224))||(optional&&size))return 1;
 for(unsigned i=0;i<size;i++){if(!values[i])return 1;for(unsigned k=0;k<i;k++)if(values[k]==values[i])return 1;}
 tools_admission_enter();if(hotspot_blocks_scan()||(queued?tools_backend_busy():tools_busy())){tools_admission_leave();return 2;}
 esp_netif_ip_info_t info={0};bool up=esp_netif_is_netif_up(network);
 if(esp_netif_get_ip_info(network,&info)!=ESP_OK||(!full&&(!info.ip.addr||!up))){tools_admission_leave();return 1;}
 int address_mode=full?net_config_mode():0;
 if(address_mode<0){tools_admission_leave();return HEALTH_START_ADDRESS_MODE_UNKNOWN;}
 uint32_t server=full?current_dns():0;
 bool configured_static=address_mode==1;
 xSemaphoreTake(lock,portMAX_DELAY);source=info;source_up=up;dns_server=server;static_address=configured_static;base=full?5:0;
 memcpy(target,ip,4);if(size)memcpy(ports,values,size*sizeof(*values));count=size;done=0;state=1;error=stop_requested=0;busy=true;task++;if(!task)task++;
 started=esp_timer_get_time();elapsed=0;memset(rows,0,sizeof(rows));
 for(unsigned i=0;i<base+size+1;i++){rows[i].ms=-1;rows[i].kind=i<base?i+3:i==base?1:2;if(i>base)rows[i].port=values[i-base-1];}
 xSemaphoreGive(lock);
 if(xTaskCreate(worker,"health_target",6144,NULL,3,NULL)!=pdPASS){xSemaphoreTake(lock,portMAX_DELAY);busy=false;state=4;error=ENOMEM;xSemaphoreGive(lock);tools_admission_leave();return 3;}
 tools_admission_leave();return 0;
}
int health_target_start(const uint8_t ip[4],const uint16_t *ports,unsigned count){return start(ip,ports,count,false,false);}
int health_target_full_start(const uint8_t ip[4],const uint16_t *ports,unsigned count){return start(ip,ports,count,true,false);}
int health_target_start_queued(const uint8_t ip[4],const uint16_t *ports,unsigned count,bool full){return start(ip,ports,count,full,true);}
int health_target_json(unsigned index,char *out,int capacity){
 xSemaphoreTake(lock,portMAX_DELAY);if(index>base+count){xSemaphoreGive(lock);return -1;}struct result row=rows[index];esp_ip4_addr_t dns={.addr=dns_server};
 const char *note=row.kind==6&&row.error==EMSGSIZE?"dns_tcp_required":row.kind==6&&row.error==ENOENT?"dns_no_ipv4":row.kind==6&&row.error==ENODATA?"dns_unconfigured":row.status==6&&row.kind==1&&!target[0]?"no_management_target":row.status==6&&row.kind==5&&!source.gw.addr?"gateway_unconfigured":row.status==6?"prerequisite_missing":"";
 int n=snprintf(out,capacity,"{\"task\":%u,\"state\":%u,\"done\":%u,\"total\":%u,\"base\":%u,\"static\":%s,\"dns_server\":\"" IPSTR "\",\"error\":%d,\"ms\":%lld,\"target\":\"%u.%u.%u.%u\",\"local\":\"" IPSTR "\",\"mask\":\"" IPSTR "\",\"gw\":\"" IPSTR "\",\"index\":%u,\"kind\":%u,\"port\":%u,\"status\":%u,\"code\":%d,\"elapsed\":%d,\"note\":\"%s\"}",task,state,done,base+count+1,base,static_address?"true":"false",IP2STR(&dns),error,busy?(esp_timer_get_time()-started)/1000:elapsed,target[0],target[1],target[2],target[3],IP2STR(&source.ip),IP2STR(&source.netmask),IP2STR(&source.gw),index,row.kind,row.port,row.status,row.error,row.ms,note);
 xSemaphoreGive(lock);return n;
}
