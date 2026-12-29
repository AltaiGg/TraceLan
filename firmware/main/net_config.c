#include "job_runner.h"
#include <stdio.h>
#include <string.h>
#include "net_config.h"
#include "ip_validation.h"
#include "esp_netif_net_stack.h"
#include "esp_timer.h"
#include "nvs.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "lwip/etharp.h"
#include "lwip/tcpip.h"
#include "lwip/inet.h"
static esp_netif_t *eth;
static SemaphoreHandle_t lock,reply;
static bool busy,cancel,static_mode,want_dhcp,mode_unknown;
static unsigned config_generation;
static unsigned task_id;
static int state,error,rollback_state,rollback_error;
static int storage_rollback_error,interface_rollback_error;
static char conflict_mac[18];
struct config {uint32_t version,ip,mask,gateway,dns;};
static struct config candidate;
struct arp_query {ip4_addr_t address;bool send,found;err_t result;uint8_t mac[6];};
static void inspect(void *arg){
 struct arp_query *q=arg;struct netif *n=esp_netif_get_netif_impl(eth);
 q->result=ERR_OK;
 if(!n)q->result=ERR_IF;
 else if(q->send)q->result=etharp_request(n,&q->address);
 else{struct eth_addr *mac;const ip4_addr_t *ip;if(etharp_find_addr(n,&q->address,&mac,&ip)>=0){q->found=true;memcpy(q->mac,mac->addr,6);}}
 xSemaphoreGive(reply);
}
static bool cancelled(void){xSemaphoreTake(lock,portMAX_DELAY);bool value=cancel;xSemaphoreGive(lock);return value;}
static esp_err_t save(const struct config *value, int *restore_error){
    nvs_handle_t h;
    esp_err_t rc=nvs_open("network",NVS_READWRITE,&h);
    if(rc!=ESP_OK)return rc;
    // Missing configuration boots in DHCP mode. Preserve the exact stored
    // settings otherwise, which may differ from the live interface.
    struct config before={.version=1}, check={0};
    size_t size=sizeof(before);
    rc=nvs_get_blob(h,"config",&before,&size);
    bool missing=rc==ESP_ERR_NVS_NOT_FOUND;
    if(missing || rc==ESP_ERR_NVS_INVALID_LENGTH || (rc==ESP_OK && size!=sizeof(before))){
        // Match boot's DHCP fallback for absent or wrong-sized records.
        before=(struct config){.version=1};
    }else if(rc!=ESP_OK){
        nvs_close(h);
        return rc;
    }
    rc=nvs_set_blob(h,"config",value,sizeof(*value));
    if(rc==ESP_OK)rc=nvs_commit(h);
    nvs_close(h);
    if(rc==ESP_OK)return ESP_OK;

    // A write can change flash even when the operation reports failure.
    *restore_error=nvs_open("network",NVS_READWRITE,&h);
    if(*restore_error!=ESP_OK)return rc;
    size=sizeof(check);
    esp_err_t read=nvs_get_blob(h,"config",&check,&size);
    if(!(missing && read==ESP_ERR_NVS_NOT_FOUND) &&
       (read!=ESP_OK || size!=sizeof(check) || memcmp(&before,&check,sizeof(check)))){
        *restore_error=nvs_set_blob(h,"config",&before,sizeof(before));
        if(*restore_error==ESP_OK)*restore_error=nvs_commit(h);
        if(*restore_error==ESP_OK){
            size=sizeof(check);
            *restore_error=nvs_get_blob(h,"config",&check,&size);
            if(*restore_error==ESP_OK && (size!=sizeof(check) || memcmp(&before,&check,sizeof(check))))
                *restore_error=ESP_FAIL;
        }
    }
    nvs_close(h);
    return rc;
}
static esp_err_t set_static(const struct config *value){
 esp_err_t rc=esp_netif_dhcpc_stop(eth);if(rc!=ESP_OK&&rc!=ESP_ERR_ESP_NETIF_DHCP_ALREADY_STOPPED)return rc;
 esp_netif_ip_info_t ip={.ip={.addr=value->ip},.netmask={.addr=value->mask},.gw={.addr=value->gateway}};
 rc=esp_netif_set_ip_info(eth,&ip);if(rc!=ESP_OK)return rc;
 /* set_ip_info clears main and backup DNS on DHCP-client interfaces. */
 if(!value->dns)return ESP_OK;
 esp_netif_dns_info_t dns={0};dns.ip.type=ESP_IPADDR_TYPE_V4;dns.ip.u_addr.ip4.addr=value->dns;return esp_netif_set_dns_info(eth,ESP_NETIF_DNS_MAIN,&dns);
}
static esp_err_t set_dhcp(void)
{
    esp_err_t rc=esp_netif_dhcpc_stop(eth);
    if(rc!=ESP_OK&&rc!=ESP_ERR_ESP_NETIF_DHCP_ALREADY_STOPPED)return rc;
    esp_netif_ip_info_t zero={0};
    rc=esp_netif_set_ip_info(eth,&zero);
    if(rc!=ESP_OK)return rc;
    /* DHCP startup clears the old DNS list. The DNS setter rejects 0.0.0.0. */
    rc=esp_netif_dhcpc_start(eth);
    return rc==ESP_ERR_ESP_NETIF_DHCP_ALREADY_STARTED?ESP_OK:rc;
}
static void worker(void *arg){
 int rc=0,final_state=2,recovery=0,recovery_error=0,storage_error=0;
 bool changed=false,previous_static=static_mode;
 esp_netif_ip_info_t old_ip={0};
 esp_netif_dns_info_t old_dns={0};
 rc=esp_netif_get_ip_info(eth,&old_ip);
 if(rc!=ESP_OK)goto finish;
 if(previous_static){
     rc=esp_netif_get_dns_info(eth,ESP_NETIF_DNS_MAIN,&old_dns);
     if(rc!=ESP_OK)goto finish;
     if(old_dns.ip.type!=ESP_IPADDR_TYPE_V4){rc=ESP_ERR_INVALID_STATE;goto finish;}
 }
 if(!want_dhcp){
 if(!esp_netif_is_netif_up(eth)){rc=ESP_ERR_INVALID_STATE;goto finish;}
 if(candidate.ip!=old_ip.ip.addr){
 uint8_t own[6]={0};
 rc=esp_netif_get_mac(eth,own);
 if(rc!=ESP_OK)goto finish;
 struct arp_query q={.address={.addr=candidate.ip},.send=true};
 for(unsigned i=0;i<3&&!cancelled();i++){
 q.send=true;if(tcpip_try_callback(inspect,&q)!=ERR_OK){rc=ESP_FAIL;goto finish;}xSemaphoreTake(reply,portMAX_DELAY);
 if(q.result!=ERR_OK){rc=ESP_FAIL;goto finish;}
 vTaskDelay(pdMS_TO_TICKS(250));if(cancelled())break;
 q.send=false;if(tcpip_try_callback(inspect,&q)!=ERR_OK){rc=ESP_FAIL;goto finish;}xSemaphoreTake(reply,portMAX_DELAY);
 if(q.result!=ERR_OK){rc=ESP_FAIL;goto finish;}
 if(q.found&&memcmp(q.mac,own,6)){
 snprintf(conflict_mac,sizeof(conflict_mac),"%02X:%02X:%02X:%02X:%02X:%02X",q.mac[0],q.mac[1],q.mac[2],q.mac[3],q.mac[4],q.mac[5]);final_state=4;goto finish;}
 }
 }
 }
 if(cancelled()){final_state=3;goto finish;}
 if(!want_dhcp&&!esp_netif_is_netif_up(eth)){rc=ESP_ERR_INVALID_STATE;goto finish;}
 xSemaphoreTake(lock,portMAX_DELAY);
 if(cancel||(!want_dhcp&&config_generation!=job_runner_link_generation())){xSemaphoreGive(lock);final_state=3;goto finish;}
 state=5;xSemaphoreGive(lock);
 rc=want_dhcp?set_dhcp():set_static(&candidate);
 if(rc==ESP_OK&&!want_dhcp&&config_generation!=job_runner_link_generation())rc=ESP_ERR_INVALID_STATE;
 if(rc==ESP_OK)rc=save(&candidate,&storage_error);
 if(rc!=ESP_OK){
 struct config rollback={.version=1,.ip=old_ip.ip.addr,.mask=old_ip.netmask.addr,.gateway=old_ip.gw.addr,.dns=old_dns.ip.u_addr.ip4.addr};
 recovery_error=previous_static?set_static(&rollback):set_dhcp();
 recovery=(recovery_error==ESP_OK && storage_error==ESP_OK)?1:2;
 }else changed=true;
finish:
 xSemaphoreTake(lock,portMAX_DELAY);if(changed){static_mode=!want_dhcp;mode_unknown=false;}
 else if(recovery_error!=ESP_OK)mode_unknown=true;
 error=rc;rollback_state=recovery;
 interface_rollback_error=recovery_error;
 storage_rollback_error=storage_error;
 rollback_error=recovery_error!=ESP_OK?recovery_error:storage_error;
 state=rc?6:final_state;busy=false;xSemaphoreGive(lock);vTaskDelete(NULL);
}
void net_config_init(esp_netif_t *n){
 static_mode=false;mode_unknown=false;
 eth=n;lock=xSemaphoreCreateMutex();reply=xSemaphoreCreateBinary();configASSERT(lock&&reply);
 nvs_handle_t h;if(nvs_open("network",NVS_READONLY,&h)!=ESP_OK)return;
 struct config value={0};size_t size=sizeof(value);esp_err_t rc=nvs_get_blob(h,"config",&value,&size);nvs_close(h);
 if(rc!=ESP_OK||size!=sizeof(value)||value.version!=1||!value.ip)return;
 if(validate_static_ip(ntohl(value.ip),ntohl(value.mask),ntohl(value.gateway),ntohl(value.dns)))return;
 rc=set_static(&value);
 if(rc==ESP_OK){static_mode=true;return;}
 /* A partial restore may have stopped DHCP or installed only the IP.
    Re-arm DHCP before Ethernet starts. Preserve NVS for the next boot. */
 error=rc;
 state=6;
 storage_rollback_error=0;
 interface_rollback_error=rollback_error=set_dhcp();
 mode_unknown=rollback_error!=ESP_OK;
 rollback_state=rollback_error==ESP_OK?1:2;
}
bool net_config_busy(void){xSemaphoreTake(lock,portMAX_DELAY);bool value=busy;xSemaphoreGive(lock);return value;}
int net_config_start_checked(const uint8_t values[16],bool dhcp,const unsigned *expected){
 unsigned generation=job_runner_link_generation();
 if(!dhcp&&expected&&*expected!=generation)return 4;
 struct config next={.version=1};
 if(!dhcp){memcpy(&next.ip,values,4);memcpy(&next.mask,values+4,4);memcpy(&next.gateway,values+8,4);memcpy(&next.dns,values+12,4);if(validate_static_ip(ntohl(next.ip),ntohl(next.mask),ntohl(next.gateway),ntohl(next.dns)))return 1;}
 xSemaphoreTake(lock,portMAX_DELAY);if(busy){xSemaphoreGive(lock);return 2;}config_generation=generation;candidate=next;want_dhcp=dhcp;cancel=false;busy=true;state=1;error=rollback_state=rollback_error=storage_rollback_error=interface_rollback_error=0;conflict_mac[0]=0;task_id++;
 if(xTaskCreate(worker,"net_config",4096,NULL,3,NULL)!=pdPASS){busy=false;state=6;error=ESP_ERR_NO_MEM;xSemaphoreGive(lock);return 3;}xSemaphoreGive(lock);return 0;
}
int net_config_start(const uint8_t values[16],bool dhcp){
 return net_config_start_checked(values,dhcp,NULL);
}
void net_config_cancel(void){if(!lock)return;xSemaphoreTake(lock,portMAX_DELAY);if(state==1)cancel=true;xSemaphoreGive(lock);}
int net_config_json(char *out,int capacity){
 xSemaphoreTake(lock,portMAX_DELAY);
 char details[80]={0};
 if(rollback_state==2){
    snprintf(details,sizeof(details),",\"interface_error\":%d,\"storage_error\":%d",
             interface_rollback_error,storage_rollback_error);
 }
 int n=snprintf(out,capacity,"{\"task\":%u,\"state\":%d,\"error\":%d,\"rollback\":%d,\"rollback_error\":%d,\"static\":%s,\"conflict\":\"%s\"%s}",
                task_id,state,error,rollback_state,rollback_error,static_mode?"true":"false",busy?"":conflict_mac,details);
 xSemaphoreGive(lock);
 return n;
}

int net_config_mode(void){
 xSemaphoreTake(lock,portMAX_DELAY);
 int result=(mode_unknown || state==5) ? -1 : (int)static_mode;
 xSemaphoreGive(lock);
 return result;
}

bool net_config_static(void){xSemaphoreTake(lock,portMAX_DELAY);bool value=static_mode;xSemaphoreGive(lock);return value;}

/* Caller holds admission across task selection and status capture. */
int net_config_task_json(unsigned task,bool stop,char *out,int capacity){
 xSemaphoreTake(lock,portMAX_DELAY);
 bool matches=task==task_id && state!=0;
 if(matches && stop && state==1)cancel=true;
 xSemaphoreGive(lock);
 return matches?net_config_json(out,capacity):-1;
}
