#include "health_target.h"
#include "cJSON.h"
#include "dns_check.h"
#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <stdint.h>
static void (*job)(void*);static int64_t clock_us;static bool ping_busy,port_busy,external_busy,ap_busy,up=true,fail_alloc;static unsigned ping_ticks,port_ticks,port_done,port_count;static uint16_t configured[8];static unsigned ping_calls,dns_calls;static uint32_t server=0x0101a8c0;static int mode;static esp_netif_ip_info_t info={.ip={0x0101a8c0},.netmask={0xffffff},.gw={0x0101a8c0}};
static int address_mode;
int net_config_mode(void){return address_mode;}
int esp_netif_get_dns_info(esp_netif_t *n,int type,esp_netif_dns_info_t *out){out->ip.type=ESP_IPADDR_TYPE_V4;out->ip.u_addr.ip4.addr=server;return 0;}
int dns_check_run(uint32_t local,uint32_t remote,const char *name,int(*stop)(void*),void *ctx,struct dns_check_result *out){dns_calls++;clock_us+=100000;if(mode==5){health_target_cancel();return stop(ctx);}if(mode==6){server++;return stop(ctx);}if(mode==7){address_mode=-1;return stop(ctx);}*out=(struct dns_check_result){.status=remote?1:6,.error=remote?0:ENODATA,.ms=remote?100:-1};return 0;}
int64_t esp_timer_get_time(void){return clock_us;}
int esp_netif_get_ip_info(esp_netif_t *n,esp_netif_ip_info_t *out){*out=info;return 0;}
bool esp_netif_is_netif_up(esp_netif_t *n){return up;}
void tools_admission_enter(void){}void tools_admission_leave(void){}
static bool queue_reserved;
bool tools_backend_busy(void){return external_busy||health_target_running()||ping_busy||port_busy;}
bool tools_busy(void){return queue_reserved||tools_backend_busy();}
bool hotspot_blocks_scan(void){return ap_busy;}
int xTaskCreate(void(*fn)(void*),const char *name,unsigned stack,void *arg,unsigned priority,void *handle){if(fail_alloc)return 0;job=fn;return 1;}
void vTaskDelete(void *p){}
void vTaskDelay(unsigned ms){
 assert(health_target_running());clock_us+=(mode==3?1000000:ms*1000);
 if(mode==1){health_target_cancel();mode=0;}if(mode==2){info.gw.addr++;mode=0;}
 if(ping_busy&&ping_ticks&&!--ping_ticks)ping_busy=false;
 if(port_busy){if(port_done<port_count)port_done++;if(port_ticks&&!--port_ticks)port_busy=false;}
}
int ping_tool_start(const uint8_t *ip,unsigned count){ping_calls++;ping_busy=true;ping_ticks=mode==3?1000:2;return 0;}
bool ping_tool_running(void){return ping_busy;}
void ping_tool_cancel(void){if(ping_ticks>2)ping_ticks=2;}
int ping_tool_json(char *out,int cap){return snprintf(out,cap,"{\"state\":2,\"error\":0,\"received\":%d}",mode==4?0:3);}
int port_scan_config(const uint8_t *ip){port_count=port_done=0;return 0;}
int port_scan_add(const uint16_t *ports,unsigned count){memcpy(configured,ports,count*sizeof(*ports));port_count=count;return 0;}
int port_scan_start(void){port_busy=true;port_ticks=port_count;return 0;}
bool port_scan_running(void){return port_busy;}
void port_scan_cancel(void){if(port_ticks>2)port_ticks=2;}
int port_scan_json(char *out,int cap,unsigned next){
 int n=snprintf(out,cap,"{\"state\":%d,\"rows\":[",port_busy?1:2);
 unsigned end=next+5;if(end>port_done)end=port_done;
 for(unsigned i=next;i<end;i++)n+=snprintf(out+n,cap-n,"%s{\"port\":%u,\"status\":%u,\"error\":0,\"elapsed\":%u}",i==next?"":",",configured[i],i%3+1,i*10);
 n+=snprintf(out+n,cap-n,"]}");return n;
}
static int value(const char *key){char b[800];health_target_json(0,b,sizeof(b));cJSON *j=cJSON_Parse(b);assert(j);int n=cJSON_GetNumberValue(cJSON_GetObjectItem(j,key));cJSON_Delete(j);return n;}
int main(void){uint8_t ip[4]={192,168,1,9};uint16_t ports[8]={22,23,80,443,445,554,8080,8443};health_target_init(0);
 assert(!health_target_start(ip,ports,8));assert(health_target_running());assert(health_target_start(ip,ports,8)==2);job(0);assert(!health_target_running());assert(value("state")==2&&value("done")==9);char b[800];health_target_json(8,b,sizeof(b));assert(strstr(b,"\"port\":8443")&&strstr(b,"\"elapsed\":70"));
 for(mode=1;mode<=2;){int m=mode;assert(!health_target_start(ip,ports,8));job(0);assert(!health_target_running());assert(value("state")== (m==1?3:4));mode=m+1;}
 mode=3;assert(!health_target_start(ip,ports,8));job(0);assert(value("state")==4&&value("error")==ETIMEDOUT);mode=4;assert(!health_target_start(ip,ports,0));job(0);assert(value("state")==2);health_target_json(0,b,sizeof(b));assert(strstr(b,"\"status\":3"));mode=0;
 external_busy=true;assert(health_target_start(ip,ports,8)==2);external_busy=false;ap_busy=true;assert(health_target_start(ip,ports,8)==2);ap_busy=false;up=false;assert(health_target_start(ip,ports,8)==1);up=true;fail_alloc=true;assert(health_target_start(ip,ports,8)==3&&!health_target_running());fail_alloc=false;
 uint16_t duplicate[2]={80,80};assert(health_target_start(ip,duplicate,2)==1);assert(health_target_start(ip,ports,9)==1);ip[0]=127;assert(health_target_start(ip,ports,1)==1);
 ip[0]=192;mode=0;ping_calls=dns_calls=0;
 assert(!health_target_full_start(ip,ports,8));job(0);assert(value("state")==2&&value("done")==14&&value("base")==5);assert(ping_calls==3&&dns_calls==1);health_target_json(13,b,sizeof(b));assert(strstr(b,"\"port\":8443")&&strstr(b,"\"kind\":2"));
 up=false;ping_calls=dns_calls=0;assert(!health_target_full_start(ip,ports,8));job(0);assert(value("state")==2&&value("done")==14);assert(!ping_calls&&!dns_calls);health_target_json(1,b,sizeof(b));assert(strstr(b,"\"status\":4"));health_target_json(2,b,sizeof(b));assert(strstr(b,"\"status\":6"));up=true;
 uint32_t saved_ip=info.ip.addr;info.ip.addr=0;assert(!health_target_full_start(ip,ports,0));job(0);assert(value("state")==2);info.ip.addr=saved_ip;
 uint8_t no_target[4]={0};ping_calls=dns_calls=0;assert(!health_target_full_start(no_target,ports,0));job(0);assert(value("done")==6&&ping_calls==2&&dns_calls==1);health_target_json(5,b,sizeof(b));assert(strstr(b,"\"status\":6"));assert(health_target_full_start(no_target,ports,1)==1);
 address_mode=-1;
 assert(health_target_full_start(ip,ports,0)==HEALTH_START_ADDRESS_MODE_UNKNOWN);
 address_mode=0;mode=7;
 assert(!health_target_full_start(ip,ports,0));job(0);
 assert(value("state")==4&&value("error")==ENETRESET);
 address_mode=0;
 mode=5;assert(!health_target_full_start(ip,ports,0));job(0);assert(value("state")==3&&value("error")==ECANCELED);
 mode=6;assert(!health_target_full_start(ip,ports,0));job(0);assert(value("state")==4&&value("error")==ENETRESET);mode=0;
 assert(!health_target_full_start(ip,ports,0));health_target_network_down();job(0);assert(value("state")==4&&value("error")==ENETDOWN);
 queue_reserved=true;
 assert(health_target_full_start(ip,ports,0)==2);
 ap_busy=true;assert(health_target_start_queued(ip,ports,0,true)==2);ap_busy=false;
 external_busy=true;assert(health_target_start_queued(ip,ports,0,true)==2);external_busy=false;
 up=false;assert(!health_target_start_queued(ip,ports,0,true));job(0);
 assert(value("state")==2&&value("done")==6);up=true;queue_reserved=false;
 uint32_t saved_gw=info.gw.addr,saved_server=server;info.gw.addr=server=0;assert(!health_target_full_start(ip,ports,0));job(0);assert(value("state")==2);health_target_json(2,b,sizeof(b));assert(strstr(b,"\"status\":6"));health_target_json(3,b,sizeof(b));assert(strstr(b,"\"status\":6"));info.gw.addr=saved_gw;server=saved_server;
 puts("PASS: production management-target coordinator: ICMP plus 8 ports, result paging, cancellation, network change, timeout, no reply, exclusion and allocation failure; full round, no-link/address/target/gateway/DNS skips and DNS cancellation/configuration change; simulated child tools only");}
