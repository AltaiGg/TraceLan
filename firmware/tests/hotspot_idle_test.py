"""Exercise the production hotspot idle timer with controlled time and clients."""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
source = (root / 'main/hotspot.c').read_text()
start = source.index('static bool idle_timeout_elapsed(')
end = source.index('static void worker(', start)
status_start = source.index('int hotspot_json(')
status_end = source.index('\n}', status_start) + 2
prefix = r'''
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#define ESP_OK 0
#define portMAX_DELAY 0
typedef int esp_err_t;
typedef struct { int num; } wifi_sta_list_t;
static int lock, error, wifi_error, station_count, station_queries;
static int disable_error, stop_error, restore_calls, restore_error;
static void *ap_netif;
static int esp_netif_napt_disable(void *netif) { assert(netif == ap_netif); return disable_error; }
static int esp_wifi_stop(void) { return stop_error; }
static int esp_netif_napt_enable(void *netif) {
    assert(netif == ap_netif);
    restore_calls++;
    return restore_error;
}
static const char *esp_err_to_name(int error) { (void)error; return "error"; }
static bool enabled, pending;
static const struct { char ssid[33]; } settings = { "Test" };
#define ESP_NETIF_DNS_MAIN 0
#define ESP_IPADDR_TYPE_V4 0
#define ESP_ERR_ESP_NETIF_DHCP_ALREADY_STARTED 7
#define ESP_ERR_ESP_NETIF_DHCP_ALREADY_STOPPED 8
#define ESP_NETIF_OP_SET 1
#define ESP_NETIF_DOMAIN_NAME_SERVER 2
typedef struct {
    struct { int type; struct { struct { uint32_t addr; } ip4; } u_addr; } ip;
} esp_netif_dns_info_t;
static int dns_set_rc, dhcp_stop_calls, dhcp_start_calls, dhcp_start_rc, dns_option_calls;
static uint32_t upstream_dns;
static void *eth_netif;
static int esp_netif_get_dns_info(void *netif, int type, esp_netif_dns_info_t *dns) {
    assert(netif == eth_netif && type == ESP_NETIF_DNS_MAIN);
    dns->ip.u_addr.ip4.addr = upstream_dns;
    return ESP_OK;
}
static int esp_netif_dhcps_stop(void *netif) {
    assert(netif == ap_netif);
    dhcp_stop_calls++;
    return ESP_OK;
}
static int esp_netif_set_dns_info(void *netif, int type, const esp_netif_dns_info_t *dns) {
    assert(netif == ap_netif && type == ESP_NETIF_DNS_MAIN && dns->ip.u_addr.ip4.addr == upstream_dns);
    return dns_set_rc;
}
static int esp_netif_dhcps_option(void *netif, int operation, int option, uint8_t *value, size_t size) {
    assert(netif == ap_netif && operation == ESP_NETIF_OP_SET && option == ESP_NETIF_DOMAIN_NAME_SERVER);
    assert(size == 1 && *value == 1);
    dns_option_calls++;
    return ESP_OK;
}
static int esp_netif_dhcps_start(void *netif) {
    assert(netif == ap_netif);
    dhcp_start_calls++;
    return dhcp_start_rc;
}
static int64_t empty_since = -1;
static void xSemaphoreTake(int mutex, int wait) { (void)mutex; (void)wait; }
static void xSemaphoreGive(int mutex) { (void)mutex; }
static esp_err_t esp_wifi_ap_get_sta_list(wifi_sta_list_t *clients) {
    station_queries++;
    if (wifi_error == ESP_OK) clients->num = station_count;
    return wifi_error;
}
'''
cases = r'''
int main(void) {
    assert(!idle_timeout_elapsed(0, true, 0));
    assert(!idle_timeout_elapsed(599999999, true, 0));
    assert(idle_timeout_elapsed(600000000, true, 0));
    assert(!idle_timeout_elapsed(700000000, true, 1));
    assert(!idle_timeout_elapsed(900000000, true, 0));
    assert(!idle_timeout_elapsed(1400000000, false, 0));
    assert(!idle_timeout_elapsed(1500000000, true, 0));
    assert(!idle_timeout_elapsed(2099999999, true, 0));
    assert(idle_timeout_elapsed(2100000000, true, 0));

    assert(stop_hotspot() == ESP_OK && restore_calls == 0);
    stop_error = 3;
    assert(stop_hotspot() == 3 && restore_calls == 1);
    disable_error = 4;
    assert(stop_hotspot() == 3 && restore_calls == 1);
    disable_error = ESP_OK;
    restore_error = 5;
    assert(stop_hotspot() == 3 && restore_calls == 2);

    dhcp_start_rc = ESP_ERR_ESP_NETIF_DHCP_ALREADY_STARTED;
    assert(prepare_hotspot_dhcp() == ESP_OK && dhcp_start_calls == 1 && dhcp_stop_calls == 0);
    upstream_dns = 1;
    dhcp_start_rc = ESP_OK;
    assert(prepare_hotspot_dhcp() == ESP_OK && dhcp_start_calls == 2 && dns_option_calls == 1);
    dns_set_rc = 4;
    assert(prepare_hotspot_dhcp() == ESP_OK && dhcp_start_calls == 3 && dns_option_calls == 1);
    dhcp_start_rc = 5;
    assert(prepare_hotspot_dhcp() == 5 && dhcp_start_calls == 4 && dhcp_stop_calls == 3);

    char json[513];
    enabled = false;
    assert(hotspot_json(json,sizeof(json)) > 0);
    assert(strstr(json,"\"clients\":0,\"clients_known\":true") && station_queries == 0);
    enabled = true;
    assert(hotspot_json(json,sizeof(json)) > 0);
    assert(strstr(json,"\"clients\":0,\"clients_known\":true") && station_queries == 1);
    station_count = 2;
    assert(hotspot_json(json,sizeof(json)) > 0);
    assert(strstr(json,"\"clients\":2,\"clients_known\":true"));
    wifi_error = 1;
    assert(hotspot_json(json,sizeof(json)) > 0);
    assert(strstr(json,"\"clients_known\":false"));

}
'''
with tempfile.TemporaryDirectory() as tmp:
    unit = Path(tmp) / 'test.c'
    binary = Path(tmp) / 'test'
    unit.write_text(prefix + source[start:end] + source[status_start:status_end] + cases)
    subprocess.run(['cc', '-std=c11', '-Wall', '-Wextra', '-Werror',
                    '-fsanitize=address,undefined', unit, '-o', binary], check=True)
    result = subprocess.run([binary], check=True, capture_output=True, text=True)
    assert result.stdout.count('Hotspot forwarding restore failed: error') == 1
    assert result.stdout.count('Hotspot DHCP DNS update failed: error') == 2
print('PASS: hotspot timeout, client status DHCP restart and forwarding recovery after failed shutdown')
