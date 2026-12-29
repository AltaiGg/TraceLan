#include "traffic_stats.h"
#include "lldp_monitor.h"
#include "dhcp_probe.h"
#include <stdlib.h>
#include "esp_netif_net_stack.h"
#include "esp_check.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "lwip/netif.h"
#include "lwip/tcpip.h"
static portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;
static struct traffic_snapshot counts;
static netif_input_fn original_input;
static netif_linkoutput_fn original_output;
struct install_context { esp_netif_t *eth; SemaphoreHandle_t done; bool installed; };
static err_t count_input(struct pbuf *packet, struct netif *netif) {
    uint16_t bytes = packet->tot_len;
    uint8_t header[22];
    if (bytes >= 14 && bytes <= 1600 && pbuf_copy_partial(packet, header, bytes < sizeof(header) ? bytes : sizeof(header), 0) >= 14) {
        unsigned type = ((unsigned)header[12] << 8) | header[13];
        unsigned pos = 14;
        for (unsigned tag = 0; tag < 2 && (type == 0x8100 || type == 0x88a8) && pos + 4 <= bytes; tag++) {
            type = ((unsigned)header[pos+2] << 8) | header[pos+3]; pos += 4;
        }
        bool cdp = header[0]==1 && header[1]==0 && header[2]==0x0c && header[3]==0xcc && header[4]==0xcc && header[5]==0xcc;
        if (type == 0x88cc || cdp || (type == 0x0800 && dhcp_probe_running())) {
            uint8_t *frame = malloc(bytes);
            if (frame) { if (pbuf_copy_partial(packet, frame, bytes, 0) == bytes) { if(type == 0x88cc || cdp) lldp_monitor_frame(frame, bytes); else dhcp_probe_receive(frame, bytes); } free(frame); }
        }
    }
    err_t result = original_input(packet, netif);
    portENTER_CRITICAL(&lock);
    counts.rx_packets++; counts.rx_bytes += bytes;
    if (result != ERR_OK) counts.rx_errors++;
    portEXIT_CRITICAL(&lock);
    return result;
}
static err_t count_output(struct netif *netif, struct pbuf *packet) {
    uint16_t bytes = packet->tot_len;
    err_t result = original_output(netif, packet);
    portENTER_CRITICAL(&lock);
    if (result == ERR_OK) { counts.tx_packets++; counts.tx_bytes += bytes; }
    else counts.tx_errors++;
    portEXIT_CRITICAL(&lock);
    return result;
}
static void install(void *arg) {
    struct install_context *context = arg;
    struct netif *netif = esp_netif_get_netif_impl(context->eth);
    if (netif && netif->input && netif->linkoutput) {
        if (netif->input != count_input) original_input = netif->input;
        if (netif->linkoutput != count_output) original_output = netif->linkoutput;
        netif->input = count_input; netif->linkoutput = count_output;
        context->installed = true;
    }
    xSemaphoreGive(context->done);
}
void traffic_stats_init(esp_netif_t *eth) {
    // Called after the default ETH start handler initializes lwIP, before link-up.
    struct install_context context = { .eth = eth, .done = xSemaphoreCreateBinary() };
    ESP_ERROR_CHECK(context.done ? ESP_OK : ESP_ERR_NO_MEM);
    ESP_ERROR_CHECK(tcpip_callback(install, &context) == ERR_OK ? ESP_OK : ESP_FAIL);
    xSemaphoreTake(context.done, portMAX_DELAY);
    vSemaphoreDelete(context.done);
    ESP_ERROR_CHECK(context.installed ? ESP_OK : ESP_FAIL);
}
void traffic_stats_read(struct traffic_snapshot *out) {
    portENTER_CRITICAL(&lock); *out = counts; portEXIT_CRITICAL(&lock);
}
