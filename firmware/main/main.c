#include "identify_command.h"
#include "probe_dispatch.h"
#include "job_runner.h"
#include "health_target.h"
#include "mtu_tool.h"
#include "trace_tool.h"
#include "dhcp_probe.h"
#include "esp_event.h"
#include "hotspot.h"
#include "boot_button.h"
#include "net_info.h"
#include "traffic_stats.h"
#include "lldp_monitor.h"
#include "lldp_listen.h"
#include "net_config.h"
#include "snmp_client.h"
#include "ssdp_scan.h"
#include "mdns_scan.h"
#include "batch_ping.h"
#include "net_tools.h"
#include "ping_tool.h"
#include "telnet.h"
#include "http_probe.h"
#include "ssh_terminal.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_netif.h"
#include "esp_wifi.h"
#include "nvs_flash.h"
#include "w5500_board.h"
void ble_status_start(esp_netif_t *eth, esp_netif_t *ap);
static const char *TAG = "eth_ap_gateway";
static esp_netif_t *ap_netif, *eth_netif;
static void on_eth_started(void *arg, esp_event_base_t base, int32_t id, void *data) {
    /* The default ETH start handler adds and initializes the lwIP netif first.
     * Link-up events are handled later on this same event loop. */
    traffic_stats_init(eth_netif);
    ESP_LOGI(TAG, "Ethernet traffic counters ready");
}
static void on_eth_ip(void *arg, esp_event_base_t base, int32_t id, void *data) {
    ip_event_got_ip_t *event = data;
    if (!event || event->esp_netif != eth_netif) return;
    if (event->ip_changed) identify_invalidate_observations();
    ESP_LOGI(TAG, "Ethernet IP " IPSTR " mask " IPSTR " gateway " IPSTR,
             IP2STR(&event->ip_info.ip), IP2STR(&event->ip_info.netmask), IP2STR(&event->ip_info.gw));
    ESP_ERROR_CHECK(esp_netif_set_default_netif(eth_netif));
    ESP_LOGI(TAG, "Ethernet is default route; AP NAPT ready");
}
static void on_eth_lost_ip(void *arg, esp_event_base_t base, int32_t id, void *data) {
    ip_event_got_ip_t *event = data;
    if (event && event->esp_netif == eth_netif) identify_invalidate_observations();
}
static void on_eth_disconnect(void *arg, esp_event_base_t base, int32_t id, void *data) {
    job_runner_link_down();
    health_target_network_down();
    mtu_tool_cancel();
    trace_tool_cancel();
    dhcp_probe_cancel();
    lldp_listen_cancel();
    lldp_monitor_clear();
    ping_tool_cancel();
    telnet_disconnect();
    http_probe_cancel();
    net_tools_cancel();
    net_config_cancel();
    snmp_client_cancel();
    ssdp_scan_cancel();
    mdns_scan_cancel();
    batch_ping_cancel();
    ssh_terminal_disconnect();
    ESP_LOGW(TAG, "Ethernet link down; AP remains available, upstream unavailable");
}
void app_main(void) {
    const esp_reset_reason_t reason = esp_reset_reason();
    switch (reason) {
    case ESP_RST_POWERON:
        ESP_LOGI(TAG, "Boot reset reason: power-on");
        break;
    case ESP_RST_TASK_WDT:
        ESP_LOGW(TAG, "Boot reset reason: task watchdog");
        break;
    case ESP_RST_INT_WDT:
        ESP_LOGW(TAG, "Boot reset reason: interrupt watchdog");
        break;
    case ESP_RST_WDT:
        ESP_LOGW(TAG, "Boot reset reason: other watchdog");
        break;
    default:
        ESP_LOGI(TAG, "Boot reset reason: %d", (int)reason);
        break;
    }
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) { ESP_ERROR_CHECK(nvs_flash_erase()); err = nvs_flash_init(); }
    ESP_ERROR_CHECK(err);
    ESP_ERROR_CHECK(probe_system_restore_if_requested());
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_eth_handle_t eth_handle;
    ESP_ERROR_CHECK(w5500_board_initialize(false, &eth_handle, &eth_netif));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_ETH_GOT_IP, on_eth_ip, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_ETH_LOST_IP, on_eth_lost_ip, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(ETH_EVENT, ETHERNET_EVENT_START, on_eth_started, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(ETH_EVENT, ETHERNET_EVENT_DISCONNECTED, on_eth_disconnect, NULL));
    ap_netif = esp_netif_create_default_wifi_ap();
    wifi_init_config_t init = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&init));
    ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));
    ESP_ERROR_CHECK(hotspot_load_settings());
    net_config_init(eth_netif);
    dhcp_probe_init(eth_handle,eth_netif);
    lldp_monitor_init();
    lldp_listen_init(eth_handle);
    ESP_ERROR_CHECK(esp_eth_start(eth_handle));
    net_info_init(eth_netif, eth_handle);
    ble_status_start(eth_netif, ap_netif);
    boot_button_start();

}
