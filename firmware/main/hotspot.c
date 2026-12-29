#include <stdio.h>
#include <string.h>
#include "nvs.h"
#include "hotspot.h"
#include "arp_scan.h"
#include "port_scan.h"
#include "ping_tool.h"
#include "telnet.h"
#include "http_probe.h"
#include "ssh_terminal.h"
#include "tool_scheduler.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
static esp_netif_t *ap_netif,*eth_netif;
static SemaphoreHandle_t lock;
static bool enabled,pending,desired;
static esp_err_t error;
static int64_t empty_since = -1;
struct hotspot_settings {
    char ssid[33];
    char pass[64];
};
static struct hotspot_settings settings = {"ESP32-Probe-M2", "12345678"};

static bool valid_settings(const struct hotspot_settings *value)
{
    size_t ssid_len = strnlen(value->ssid, sizeof(value->ssid));
    size_t pass_len = strnlen(value->pass, sizeof(value->pass));
    if (!ssid_len || ssid_len > 32 || pass_len < 8 || pass_len > 63) return false;
    for (size_t i = 0; i < ssid_len; i++) {
        unsigned char c = value->ssid[i];
        if (c < 32 || c > 126 || c == '"' || c == 92) return false;
    }
    for (size_t i = 0; i < pass_len; i++) {
        unsigned char c = value->pass[i];
        if (c < 32 || c > 126) return false;
    }
    return true;
}

static esp_err_t apply_settings(const struct hotspot_settings *value)
{
    wifi_config_t config = {.ap = {.channel = 1, .max_connection = 2,
        .authmode = WIFI_AUTH_WPA2_PSK, .pmf_cfg = {.required = true}}};
    config.ap.ssid_len = strlen(value->ssid);
    memcpy(config.ap.ssid, value->ssid, config.ap.ssid_len);
    memcpy(config.ap.password, value->pass, strlen(value->pass));
    esp_err_t rc = esp_wifi_set_config(WIFI_IF_AP, &config);
    explicit_bzero(&config, sizeof(config));
    return rc;
}

esp_err_t hotspot_load_settings(void)
{
    nvs_handle_t handle;
    struct hotspot_settings stored = {0};
    if (nvs_open("hotspot", NVS_READONLY, &handle) == ESP_OK) {
        size_t length = sizeof(stored);
        if (nvs_get_blob(handle, "settings", &stored, &length) == ESP_OK &&
            length == sizeof(stored) && valid_settings(&stored)) settings = stored;
        nvs_close(handle);
    }
    explicit_bzero(&stored, sizeof(stored));
    return apply_settings(&settings);
}

int hotspot_configure(const char *ssid, const char *pass)
{
    struct hotspot_settings next = {0};
    if (!ssid || !pass || strlen(ssid) >= sizeof(next.ssid) || strlen(pass) >= sizeof(next.pass)) return 1;
    strcpy(next.ssid, ssid);
    strcpy(next.pass, pass);
    int status = 1;
    if (!valid_settings(&next)) goto end;
    xSemaphoreTake(lock, portMAX_DELAY);
    if (enabled || pending) {
        status = 3;
    } else {
        nvs_handle_t handle;
        esp_err_t rc = nvs_open("hotspot", NVS_READWRITE, &handle);
        if (rc == ESP_OK) {
            rc = nvs_set_blob(handle, "settings", &next, sizeof(next));
            if (rc == ESP_OK) rc = nvs_commit(handle);
            nvs_close(handle);
        }
        // Wi-Fi is stopped. The worker applies the saved values before starting it.
        if (rc == ESP_OK) settings = next;
        status = rc == ESP_OK ? 0 : 5;
    }
    xSemaphoreGive(lock);
end:
    explicit_bzero(&next, sizeof(next));
    return status;
}

static bool idle_timeout_elapsed(int64_t now, bool count_known, int clients)
{
    if (!count_known || clients > 0) {
        empty_since = -1;
        return false;
    }
    if (empty_since < 0) empty_since = now;
    return now - empty_since >= 600000000LL;
}

static esp_err_t stop_hotspot(void)
{
    const esp_err_t disable_rc = esp_netif_napt_disable(ap_netif);
    const esp_err_t stop_rc = esp_wifi_stop();
    if (stop_rc != ESP_OK && disable_rc == ESP_OK) {
        const esp_err_t restore_rc = esp_netif_napt_enable(ap_netif);
        if (restore_rc != ESP_OK) {
            printf("Hotspot forwarding restore failed: %s\n", esp_err_to_name(restore_rc));
        }
    }
    return stop_rc;
}

static esp_err_t prepare_hotspot_dhcp(void)
{
    esp_netif_dns_info_t dns = {0};
    if (esp_netif_get_dns_info(eth_netif, ESP_NETIF_DNS_MAIN, &dns) == ESP_OK &&
        dns.ip.type == ESP_IPADDR_TYPE_V4 && dns.ip.u_addr.ip4.addr) {
        esp_err_t dns_rc = esp_netif_dhcps_stop(ap_netif);
        if (dns_rc == ESP_OK || dns_rc == ESP_ERR_ESP_NETIF_DHCP_ALREADY_STOPPED) {
            dns_rc = esp_netif_set_dns_info(ap_netif, ESP_NETIF_DNS_MAIN, &dns);
            if (dns_rc == ESP_OK) {
                uint8_t offer = 1;
                dns_rc = esp_netif_dhcps_option(ap_netif, ESP_NETIF_OP_SET,
                                               ESP_NETIF_DOMAIN_NAME_SERVER, &offer, sizeof(offer));
            }
        }
        if (dns_rc != ESP_OK) {
            printf("Hotspot DHCP DNS update failed: %s\n", esp_err_to_name(dns_rc));
        }
    }
    const esp_err_t start_rc = esp_netif_dhcps_start(ap_netif);
    return start_rc == ESP_ERR_ESP_NETIF_DHCP_ALREADY_STARTED ? ESP_OK : start_rc;
}

static void worker(void *arg){
 for(;;){
 xSemaphoreTake(lock,portMAX_DELAY);bool change=pending,want=desired;xSemaphoreGive(lock);
 if(change){
 esp_err_t rc;
 if(want){
 rc=apply_settings(&settings);
 if(rc==ESP_OK)rc=esp_wifi_start();
 if(rc==ESP_OK){
 // Wi-Fi starts before the AP_START handler brings the network interface up.
 const int64_t deadline=esp_timer_get_time()+2000000;
 while(!esp_netif_is_netif_up(ap_netif)&&esp_timer_get_time()<deadline)
     vTaskDelay(pdMS_TO_TICKS(20));
 if(!esp_netif_is_netif_up(ap_netif)){
     rc=ESP_ERR_TIMEOUT;
     esp_wifi_stop();
 }else{
 rc=prepare_hotspot_dhcp();
 if(rc==ESP_OK)rc=esp_netif_napt_enable(ap_netif);
 if(rc!=ESP_OK)esp_wifi_stop();
 }
 }
 }else{
 rc=stop_hotspot();
 }
 xSemaphoreTake(lock,portMAX_DELAY);error=rc;if(rc==ESP_OK)enabled=want;empty_since=-1;pending=false;xSemaphoreGive(lock);
 printf("Hotspot requested=%d result=%s\n",want,esp_err_to_name(rc));
 }
 xSemaphoreTake(lock,portMAX_DELAY);bool on=enabled;xSemaphoreGive(lock);
 if(on){
     wifi_sta_list_t clients={0};
     bool count_known=esp_wifi_ap_get_sta_list(&clients)==ESP_OK;
     if(idle_timeout_elapsed(esp_timer_get_time(),count_known,clients.num))hotspot_request(false);
 }
 vTaskDelay(pdMS_TO_TICKS(250));
 }
}
void hotspot_init(esp_netif_t *ap,esp_netif_t *eth){ap_netif=ap;eth_netif=eth;lock=xSemaphoreCreateMutex();configASSERT(lock);configASSERT(xTaskCreate(worker,"hotspot",4096,NULL,3,NULL)==pdPASS);}
static int request_locked(bool on){
 if(on&&tools_busy())return 2;
 xSemaphoreTake(lock,portMAX_DELAY);if(pending){xSemaphoreGive(lock);return 2;}
 if(enabled!=on){pending=true;desired=on;}xSemaphoreGive(lock);return 0;
}
bool hotspot_blocks_scan(void){xSemaphoreTake(lock,portMAX_DELAY);bool block=enabled||pending;xSemaphoreGive(lock);return block;}
static int toggle_locked(void)
{
    xSemaphoreTake(lock, portMAX_DELAY);
    bool on = enabled;
    bool switching = pending;
    xSemaphoreGive(lock);
    if (switching) return 2;
    return request_locked(!on);
}
int hotspot_json(char *out,int capacity){
 xSemaphoreTake(lock,portMAX_DELAY);bool on=enabled,busy=pending;esp_err_t err=error;
 char ssid[sizeof(settings.ssid)]; memcpy(ssid,settings.ssid,sizeof(ssid));xSemaphoreGive(lock);
 wifi_sta_list_t clients={0};
 bool clients_known=!on||esp_wifi_ap_get_sta_list(&clients)==ESP_OK;
 return snprintf(out,capacity,"{\"on\":%s,\"busy\":%s,\"clients\":%d,\"clients_known\":%s,\"error\":%d,\"control\":true,\"configurable\":true,\"ssid\":\"%s\",\"ip\":\"192.168.4.1\"}",on?"true":"false",busy?"true":"false",clients.num,clients_known?"true":"false",err,ssid);
}

int hotspot_request(bool on){tools_admission_enter();int rc=request_locked(on);tools_admission_leave();return rc;}
int hotspot_toggle(void){tools_admission_enter();int rc=toggle_locked();tools_admission_leave();return rc;}
