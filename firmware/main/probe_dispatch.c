#include "access_history.h"
#include "identify_command.h"
#include "lldp_monitor.h"
#include "dhcp_probe.h"
#include "config_command.h"
#include "job_runner.h"
#include "probe_dispatch.h"
#include "probe_json.h"
#include "probe_ping_command.h"
#include "health_command.h"
#include "net_info.h"
#include "hotspot.h"
#include <string.h>
#include <stdio.h>
#include "esp_system.h"
#include "esp_timer.h"
#include "tool_scheduler.h"
#include "nvs.h"
static esp_netif_t *network;
static esp_timer_handle_t restart_timer;

static esp_err_t update_reset_marker(bool pending)
{
    nvs_handle_t handle;
    esp_err_t rc = nvs_open("probe_system", NVS_READWRITE, &handle);
    if (rc != ESP_OK) return rc;
    rc = nvs_set_u8(handle, "reset_pending", pending ? 1 : 0);
    if (rc == ESP_OK) rc = nvs_commit(handle);
    nvs_close(handle);
    return rc;
}

esp_err_t probe_system_restore_if_requested(void)
{
    nvs_handle_t handle;
    uint8_t pending = 0;
    esp_err_t rc = nvs_open("probe_system", NVS_READONLY, &handle);
    if (rc == ESP_ERR_NVS_NOT_FOUND) return ESP_OK;
    if (rc != ESP_OK) return rc;
    rc = nvs_get_u8(handle, "reset_pending", &pending);
    nvs_close(handle);
    if (rc == ESP_ERR_NVS_NOT_FOUND || (rc == ESP_OK && !pending)) return ESP_OK;
    if (rc != ESP_OK) return rc;
    const char *names[] = {"network", "hotspot"};
    for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
        rc = nvs_open(names[i], NVS_READWRITE, &handle);
        if (rc != ESP_OK) return rc;
        rc = nvs_erase_all(handle);
        if (rc == ESP_OK) rc = nvs_commit(handle);
        nvs_close(handle);
        if (rc != ESP_OK) return rc;
    }
    return update_reset_marker(false);
}

static void restart_probe(void *arg)
{
    esp_restart();
}

static uint8_t request_restart(bool factory_reset)
{
    if (tools_busy() || hotspot_blocks_scan()) return 3;
    if (!restart_timer) {
        const esp_timer_create_args_t args = {.callback = restart_probe, .name = "probe_restart"};
        if (esp_timer_create(&args, &restart_timer) != ESP_OK) return 5;
    }
    if (esp_timer_is_active(restart_timer)) return 3;
    if (factory_reset && update_reset_marker(true) != ESP_OK) return 5;
    if (esp_timer_start_once(restart_timer, 1000000) == ESP_OK) return 0;
    if (factory_reset) update_reset_marker(false);
    return 5;
}
void probe_dispatch_init(esp_netif_t *eth){network=eth;}
int probe_dispatch(const struct probe_frame *request,bool connected,uint8_t *out,size_t capacity){
 if(!request||request->response)return -1;
 uint8_t status=0;char payload[1000]={0};cJSON *input=NULL,*info=NULL;
 if(!connected){status=4;strcpy(payload,"{\"error\":\"connection_required\"}");goto reply;}
 input=probe_json_object(request->payload,request->length);
 if(!input){status=1;strcpy(payload,"{\"error\":\"expected_empty_object\"}");goto reply;}
 if(request->command==0x0b){
    const cJSON *n=cJSON_GetObjectItemCaseSensitive(input,"n");
    status=cJSON_IsNumber(n) && !input->child->next ?
        access_history_json(n->valuedouble,payload,sizeof(payload)) : 1;
    if(status)strcpy(payload,status==1?"{\"error\":\"invalid_count\"}":"{}");
    goto reply;
 }
 if(request->command==0x13){
    esp_netif_ip_info_t ip={0};
    if(!network||!esp_netif_is_netif_up(network)||esp_netif_get_ip_info(network,&ip)!=ESP_OK||!ip.ip.addr){
        status=3;
    }else{
        status=identify_command(input,payload,sizeof(payload));
    }
    if(status)strcpy(payload,status==1?"{\"error\":\"invalid_target\"}":"{}");
    goto reply;
 }
 if(request->command==0x18){status=lldp_command(input,payload,sizeof(payload));goto reply;}
 if(request->command==0x11){status=dhcp_probe_command(input,payload,sizeof(payload));goto reply;}
 if(request->command==3){status=config_command(input,payload,sizeof(payload));goto reply;}
 if(request->command==0x17){status=job_runner_command(input,payload,sizeof(payload));goto reply;}
 if(request->command==0x16){status=health_command(input,payload,sizeof(payload));goto reply;}
 if(request->command==5||request->command==6){status=probe_ping_command(request->command,input,payload,sizeof(payload));goto reply;}
 if(request->command==0x1f){
  const char *op=cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(input,"op"));
  if(cJSON_GetArraySize(input)!=1||!op||(strcmp(op,"reboot")&&strcmp(op,"factory_reset"))){
   status=1;strcpy(payload,"{\"error\":\"invalid_system_operation\"}");goto reply;
  }
  tools_admission_enter();
  status=request_restart(!strcmp(op,"factory_reset"));
  tools_admission_leave();
  strcpy(payload,status==0?"{\"accepted\":true}":"{\"accepted\":false}");
  goto reply;
 }
 if(request->command==0x09){
  const cJSON *on=cJSON_GetObjectItemCaseSensitive(input,"on");
  const cJSON *ssid=cJSON_GetObjectItemCaseSensitive(input,"ssid");
  cJSON *pass=cJSON_GetObjectItemCaseSensitive(input,"pass");
  if(cJSON_GetArraySize(input)==1&&cJSON_IsBool(on)){
   status=hotspot_request(cJSON_IsTrue(on))?3:0;
  }else if(cJSON_GetArraySize(input)==2&&cJSON_IsString(ssid)&&cJSON_IsString(pass)){
   status=hotspot_configure(ssid->valuestring,pass->valuestring);
  }else status=1;
  if(cJSON_IsString(pass)) explicit_bzero(pass->valuestring,strlen(pass->valuestring));
  if(status){strcpy(payload,"{\"error\":\"hotspot_request_rejected\"}");goto reply;}
  int length=hotspot_json(payload,sizeof(payload));
  if(length<0||(size_t)length>=sizeof(payload)){status=5;strcpy(payload,"{\"error\":\"hotspot_info_failed\"}");}
  goto reply;
 }
 if(input->child){status=1;strcpy(payload,"{\"error\":\"expected_empty_object\"}");goto reply;}
 if(request->command==1||request->command==2){
 if(!network){status=5;strcpy(payload,"{\"error\":\"not_initialized\"}");goto reply;}
 esp_netif_ip_info_t ip={0};
 unsigned generation=job_runner_link_generation();
 int length=net_info_sample_json(payload,sizeof(payload),&ip);
 if(generation!=job_runner_link_generation())length=-2;
 if(length<0||(size_t)length>=sizeof(payload)){
     status=5;
     strcpy(payload,length==-2?"{\"error\":\"network_changed\"}":length<0?
         "{\"error\":\"ip_read_failed\"}":"{\"error\":\"info_too_large\"}");
     goto reply;
 }
 info=probe_json_object((const unsigned char*)payload,length);if(!info){status=5;strcpy(payload,"{\"error\":\"invalid_internal_info\"}");goto reply;}
 char text[16];snprintf(text,sizeof(text),IPSTR,IP2STR(&ip.ip));cJSON_AddStringToObject(info,"ip",text);snprintf(text,sizeof(text),IPSTR,IP2STR(&ip.netmask));cJSON_AddStringToObject(info,"mask",text);snprintf(text,sizeof(text),IPSTR,IP2STR(&ip.gw));cJSON_AddStringToObject(info,"gw",text);cJSON_AddNumberToObject(info,"protocol_version",1);cJSON_AddNumberToObject(info,"link_generation",generation);cJSON_AddBoolToObject(info,"system_control",true);cJSON_AddBoolToObject(info,"set_ip",true);cJSON_AddBoolToObject(info,"guard_ip",true);cJSON_AddBoolToObject(info,"dhcp_probe",true);cJSON_AddBoolToObject(info,"neighbors",true);cJSON_AddBoolToObject(info,"queued_mtu",true);cJSON_AddBoolToObject(info,"queued_trace",true);cJSON_AddBoolToObject(info,"queued_arp",true);cJSON_AddBoolToObject(info,"queued_tcp",true);cJSON_AddBoolToObject(info,"queued_health",true);
 if(!ip.ip.addr || (cJSON_IsBool(cJSON_GetObjectItemCaseSensitive(info,"static")) &&
    cJSON_IsFalse(cJSON_GetObjectItemCaseSensitive(info,"lease_pending"))))
    access_history_sample(ip.ip.addr,ip.netmask.addr,ip.gw.addr,generation,
                          (uint32_t)(esp_timer_get_time()/1000000));
 if(!cJSON_PrintPreallocated(info,payload,sizeof(payload),false)){status=5;strcpy(payload,"{\"error\":\"info_too_large\"}");}
 }else if(request->command==0x0a){int length=hotspot_json(payload,sizeof(payload));if(length<0||(size_t)length>=sizeof(payload)){status=5;strcpy(payload,"{\"error\":\"hotspot_info_failed\"}");}}
 else{status=2;strcpy(payload,"{\"error\":\"unsupported_command\"}");}
reply:
 cJSON_Delete(input);cJSON_Delete(info);
 return probe_frame_encode(request->command,request->sequence,status,true,(const uint8_t*)payload,strlen(payload),out,capacity);
}
