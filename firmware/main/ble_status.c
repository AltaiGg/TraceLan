#include "identify_command.h"
#include "job_runner.h"
#include "health_target.h"
#include "dns_check.h"
#include <errno.h>
#include "probe_gatt.h"
#include "read_snapshot.h"
#include "esp_timer.h"
#include "mtu_tool.h"
#include "trace_tool.h"
#include "dhcp_probe.h"
#include "lldp_listen.h"
#include "lldp_monitor.h"
#include <stdio.h>
#include "arp_scan.h"
#include "port_scan.h"
#include "ping_tool.h"
#include "telnet.h"
#include "ssh_terminal.h"
#include "hotspot.h"
#include "net_info.h"
#include "net_config.h"
#include "net_tools.h"
#include "snmp_client.h"
#include "ssdp_scan.h"
#include "mdns_scan.h"
#include "batch_ping.h"
#include "tool_scheduler.h"
#include "http_probe.h"
#include "cJSON.h"
#include <string.h>
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "ping/ping_sock.h"
#include "lwip/netdb.h"
#include "esp_netif.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "host/ble_hs.h"
#include "services/gap/ble_svc_gap.h"
#include "services/gatt/ble_svc_gatt.h"

static const char *TAG = "ble_status";
static esp_netif_t *s_eth;
static uint8_t s_addr_type;
static const ble_uuid128_t svc_uuid = BLE_UUID128_INIT(0x53,0x42,0x4f,0x52,0x50,0x2d,0x32,0x33,0x50,0x53,0x45,0x76,0x00,0x00,0x00,0x01);
static const ble_uuid128_t chr_uuid = BLE_UUID128_INIT(0x53,0x42,0x4f,0x52,0x50,0x2d,0x32,0x33,0x50,0x53,0x45,0x76,0x00,0x00,0x00,0x02);

static SemaphoreHandle_t diag_lock;
static int gw_result = -1, dns_result = -1, wan_result = -1;
static int gateway_elapsed = -1, dns_elapsed = -1, internet_elapsed = -1;
static struct read_snapshot_pool legacy_reads;
_Static_assert(CONFIG_BT_NIMBLE_MAX_CONNECTIONS <= READ_SNAPSHOT_SLOTS, "status snapshot capacity");
static int gateway_ms = -1, internet_ms = -1, gateway_loss = -1, internet_loss = -1;
static uint32_t rtt_sum, rtt_count;
static uint32_t checked_ip, checked_mask, checked_gateway, checked_dns_server;
static TickType_t checked_at;
static void ping_done(esp_ping_handle_t handle, void *arg) {
    uint32_t received = 0;
    esp_ping_get_profile(handle, ESP_PING_PROF_REPLY, &received, sizeof(received));
    xTaskNotifyGive((TaskHandle_t)arg);
}
static void ping_reply(esp_ping_handle_t handle, void *arg) {
    uint32_t elapsed = 0;
    esp_ping_get_profile(handle, ESP_PING_PROF_TIMEGAP, &elapsed, sizeof(elapsed));
    rtt_sum += elapsed; rtt_count++;
}
static int ping_address(uint32_t address, int *ms, int *loss) {
    rtt_sum = rtt_count = 0; *ms = -1; *loss = 100;
    esp_ping_config_t config = ESP_PING_DEFAULT_CONFIG();
    config.target_addr.type = IPADDR_TYPE_V4;
    config.target_addr.u_addr.ip4.addr = address;
    config.count = 4;
    config.interval_ms = 300;
    config.timeout_ms = 1000;
    esp_ping_callbacks_t callbacks = { .on_ping_end = ping_done, .on_ping_success = ping_reply, .cb_args = xTaskGetCurrentTaskHandle() };
    esp_ping_handle_t handle;
    if (esp_ping_new_session(&config, &callbacks, &handle) != ESP_OK) return 0;
    if (esp_ping_start(handle) != ESP_OK) { esp_ping_delete_session(handle); return 0; }
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    uint32_t received = 0;
    esp_ping_get_profile(handle, ESP_PING_PROF_REPLY, &received, sizeof(received));
    uint32_t sent = 0;
    esp_ping_get_profile(handle, ESP_PING_PROF_REQUEST, &sent, sizeof(sent));
    *loss = sent ? (int)((sent - received) * 100 / sent) : 100;
    *ms = rtt_count ? (int)(rtt_sum / rtt_count) : -1;
    esp_ping_delete_session(handle);
    return received > 0;
}
struct diagnostic_dns_context { esp_netif_ip_info_t ip; uint32_t server; };
static uint32_t diagnostic_dns_server(void) {
    esp_netif_dns_info_t dns={0};
    return esp_netif_get_dns_info(s_eth,ESP_NETIF_DNS_MAIN,&dns)==ESP_OK&&dns.ip.type==IPADDR_TYPE_V4?dns.ip.u_addr.ip4.addr:0;
}
static int diagnostic_dns_stop(void *context) {
    const struct diagnostic_dns_context *before=context;esp_netif_ip_info_t now={0};
    if(esp_netif_get_ip_info(s_eth,&now)!=ESP_OK||!esp_netif_is_netif_up(s_eth)||now.ip.addr!=before->ip.ip.addr||now.netmask.addr!=before->ip.netmask.addr||now.gw.addr!=before->ip.gw.addr)return ENETDOWN;
    return diagnostic_dns_server()!=before->server?ENETRESET:0;
}
static void diagnostics_task(void *arg) {
    for (;;) {
        esp_netif_ip_info_t before = {0}, after = {0};
        esp_netif_get_ip_info(s_eth, &before);
        if (before.ip.addr) {
            int gm = -1, wm = -1, gl = 100, wl = 100;
            int64_t step_started = esp_timer_get_time();
            int gateway = before.gw.addr ? ping_address(before.gw.addr, &gm, &gl) : 0;
            int ge = before.gw.addr ? (int)((esp_timer_get_time()-step_started)/1000) : -1;
            step_started = esp_timer_get_time();
            int internet = ping_address(inet_addr("223.5.5.5"), &wm, &wl);
            int we = (int)((esp_timer_get_time()-step_started)/1000);
            step_started = esp_timer_get_time();
            struct diagnostic_dns_context dns_context={.ip=before,.server=diagnostic_dns_server()};
            struct dns_check_result dns_check={0};
            int dns_error=dns_check_run(before.ip.addr,dns_context.server,"www.baidu.com",diagnostic_dns_stop,&dns_context,&dns_check);
            if(!dns_error)dns_error=diagnostic_dns_stop(&dns_context);
            int dns=dns_error?-1:dns_check.status==1?1:dns_check.status==3||dns_check.error==ENOENT?0:-1;
            int de=dns_check.ms;
            esp_netif_get_ip_info(s_eth, &after);
            if (before.ip.addr == after.ip.addr && before.netmask.addr == after.netmask.addr && before.gw.addr == after.gw.addr && esp_netif_is_netif_up(s_eth)) {
                xSemaphoreTake(diag_lock, portMAX_DELAY);
                gateway_elapsed=ge; dns_elapsed=de; internet_elapsed=we;
                gateway_ms = gm; internet_ms = wm; gateway_loss = gl; internet_loss = wl;
                checked_dns_server=dns_context.server;
                gw_result = gateway; dns_result = dns; wan_result = internet; checked_ip = before.ip.addr; checked_mask = before.netmask.addr; checked_gateway = before.gw.addr; checked_at = xTaskGetTickCount();
                xSemaphoreGive(diag_lock);
                ESP_LOGI(TAG, "diagnostics gateway=%d dns=%d internet=%d", gateway, dns, internet);
            }
        } else {
            xSemaphoreTake(diag_lock, portMAX_DELAY);
            checked_ip = 0; gw_result = dns_result = wan_result = -1;
            xSemaphoreGive(diag_lock);
        }
        vTaskDelay(pdMS_TO_TICKS(10000));
    }
}

static int read_status(uint16_t conn, uint16_t attr, struct ble_gatt_access_ctxt *ctxt, void *arg)
{
    struct read_snapshot_slot *snapshot=read_snapshot_get(&legacy_reads,conn,attr,ctxt->offset==0);
    if(!snapshot)return BLE_ATT_ERR_INSUFFICIENT_RES;
    if(ctxt->offset)return os_mbuf_append(ctxt->om,snapshot->value,snapshot->length)==0?0:BLE_ATT_ERR_INSUFFICIENT_RES;
    esp_netif_ip_info_t ip = {0};
    esp_netif_get_ip_info(s_eth, &ip);
    if (!esp_netif_is_netif_up(s_eth)) ip = (esp_netif_ip_info_t){0};
    uint32_t current_dns=diagnostic_dns_server();
    xSemaphoreTake(diag_lock, portMAX_DELAY);
    bool valid = ip.ip.addr && ip.ip.addr == checked_ip && ip.netmask.addr == checked_mask && ip.gw.addr == checked_gateway && esp_netif_is_netif_up(s_eth);
    int age = valid ? (int)((xTaskGetTickCount() - checked_at) / configTICK_RATE_HZ) : -1;
    valid = valid && age <= 30;
    bool dns_valid=valid&&current_dns==checked_dns_server;
    int g = valid ? gw_result : -1, d = dns_valid ? dns_result : -1, w = valid ? wan_result : -1;
    int ge=valid?gateway_elapsed:-1,de=dns_valid?dns_elapsed:-1,we=valid?internet_elapsed:-1;
    int gm = valid ? gateway_ms : -1, wm = valid ? internet_ms : -1;
    int gl = valid ? gateway_loss : -1, wl = valid ? internet_loss : -1;
    xSemaphoreGive(diag_lock);
    char *out=snapshot->value;
    int len = snprintf(out, sizeof(snapshot->value), "{\"ip\":\"" IPSTR "\",\"mask\":\"" IPSTR
        "\",\"gw\":\"" IPSTR "\",\"link\":%s,\"ping\":%d,\"dns\":%d,\"wan\":%d,\"age\":%d,\"gm\":%d,\"wm\":%d,\"gl\":%d,\"wl\":%d,\"ge\":%d,\"de\":%d,\"we\":%d}",
        IP2STR(&ip.ip), IP2STR(&ip.netmask), IP2STR(&ip.gw),
        ip.ip.addr ? "true" : "false", g, d, w, age, gm, wm, gl, wl, ge, de, we);
    if(len<0||(size_t)len>=sizeof(snapshot->value)){snapshot->length=0;return BLE_ATT_ERR_INSUFFICIENT_RES;}
    snapshot->length=len;
    return os_mbuf_append(ctxt->om, out, len) == 0 ? 0 : BLE_ATT_ERR_INSUFFICIENT_RES;
}

typedef int (*cursor_snapshot_fn)(char *,int,unsigned);

static int read_cursor_snapshot(uint16_t conn, uint16_t attr,
                                struct ble_gatt_access_ctxt *ctxt, cursor_snapshot_fn generate,
                                unsigned cursor)
{
    struct read_snapshot_slot *snapshot=read_snapshot_get(&legacy_reads,conn,attr,ctxt->offset==0);
    if(!snapshot)return BLE_ATT_ERR_INSUFFICIENT_RES;
    if(!ctxt->offset){
        snapshot->length=generate(snapshot->value,sizeof(snapshot->value),cursor);
        if(snapshot->length<=0||snapshot->length>=sizeof(snapshot->value)){
            memset(snapshot,0,sizeof(*snapshot));
            return BLE_ATT_ERR_INSUFFICIENT_RES;
        }
    }
    return os_mbuf_append(ctxt->om,snapshot->value,snapshot->length)==0?0:BLE_ATT_ERR_INSUFFICIENT_RES;
}

static unsigned scan_cursor;
static const ble_uuid128_t scan_uuid = BLE_UUID128_INIT(0x53,0x42,0x4f,0x52,0x50,0x2d,0x32,0x33,0x50,0x53,0x45,0x76,0x00,0x00,0x00,0x03);
static int scan_access(uint16_t conn,uint16_t attr,struct ble_gatt_access_ctxt *ctxt,void *arg){
 if(ctxt->op==BLE_GATT_ACCESS_OP_READ_CHR)return read_cursor_snapshot(conn,attr,ctxt,arp_scan_json,scan_cursor);
 uint8_t input[9];uint16_t size=0;
 if(ble_hs_mbuf_to_flat(ctxt->om,input,sizeof(input),&size)!=0||size<1)return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
 int rc=0;
 if(input[0]==4&&size==9){char a[16],b[16];snprintf(a,sizeof(a),"%u.%u.%u.%u",input[1],input[2],input[3],input[4]);snprintf(b,sizeof(b),"%u.%u.%u.%u",input[5],input[6],input[7],input[8]);rc=(hotspot_blocks_scan()||tools_busy())?2:arp_scan_start(a,b);if(!rc)scan_cursor=0;}
 else if(input[0]==5&&size==1){if(job_runner_controls_arp())rc=1;else arp_scan_cancel();}
 else if(input[0]==20&&size==3)scan_cursor=input[1]|(input[2]<<8);
 else {rc=1;}
 return rc?BLE_ATT_ERR_UNLIKELY:0;
}
static unsigned port_cursor;
static const ble_uuid128_t port_uuid = BLE_UUID128_INIT(0x53,0x42,0x4f,0x52,0x50,0x2d,0x32,0x33,0x50,0x53,0x45,0x76,0x00,0x00,0x00,0x04);
static int port_access(uint16_t conn,uint16_t attr,struct ble_gatt_access_ctxt *ctxt,void *arg){
 if(ctxt->op==BLE_GATT_ACCESS_OP_READ_CHR)return read_cursor_snapshot(conn,attr,ctxt,port_scan_json,port_cursor);
 uint8_t in[20];uint16_t size=0;if(ble_hs_mbuf_to_flat(ctxt->om,in,sizeof(in),&size)!=0||!size)return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
 int rc=0;
 if(in[0]==7&&size==5)rc=(job_runner_controls_tcp()||health_target_running())?2:port_scan_config(in+1);
 else if(in[0]==8&&size>=3&&(size%2)==1){uint16_t ports[9];unsigned n=(size-1)/2;for(unsigned i=0;i<n;i++)ports[i]=in[1+i*2]|(in[2+i*2]<<8);rc=(job_runner_controls_tcp()||health_target_running())?2:port_scan_add(ports,n);}
 else if(in[0]==9&&size==1){rc=(hotspot_blocks_scan()||tools_busy())?2:port_scan_start();if(!rc)port_cursor=0;}
 else if(in[0]==10&&size==1){if(job_runner_controls_tcp()||health_target_running())rc=1;else port_scan_cancel();}
 else if(in[0]==21&&size==3)port_cursor=in[1]|(in[2]<<8);
 else {rc=1;}
 return rc?BLE_ATT_ERR_UNLIKELY:0;
}
static int hotspot_read_page(char *out,int capacity,unsigned cursor)
{
    (void)cursor;
    return hotspot_json(out,capacity);
}
static const ble_uuid128_t hotspot_uuid = BLE_UUID128_INIT(0x53,0x42,0x4f,0x52,0x50,0x2d,0x32,0x33,0x50,0x53,0x45,0x76,0x00,0x00,0x00,0x05);
static int hotspot_access(uint16_t conn,uint16_t attr,struct ble_gatt_access_ctxt *ctxt,void *arg){
 if(ctxt->op==BLE_GATT_ACCESS_OP_READ_CHR)return read_cursor_snapshot(conn,attr,ctxt,hotspot_read_page,0);
 uint8_t value;uint16_t size;
 if(ble_hs_mbuf_to_flat(ctxt->om,&value,1,&size)!=0||size!=1||value>1)return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
 return hotspot_request(value)?BLE_ATT_ERR_UNLIKELY:0;
}
static int ping_read_page(char *out,int capacity,unsigned cursor)
{
    (void)cursor;
    return ping_tool_json(out,capacity);
}
static const ble_uuid128_t ping_uuid = BLE_UUID128_INIT(0x53,0x42,0x4f,0x52,0x50,0x2d,0x32,0x33,0x50,0x53,0x45,0x76,0x00,0x00,0x00,0x06);
static int ping_access(uint16_t conn,uint16_t attr,struct ble_gatt_access_ctxt *ctxt,void *arg){
 if(ctxt->op==BLE_GATT_ACCESS_OP_READ_CHR)return read_cursor_snapshot(conn,attr,ctxt,ping_read_page,0);
 uint8_t in[6];uint16_t size=0;if(ble_hs_mbuf_to_flat(ctxt->om,in,sizeof(in),&size)!=0||!size)return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
 if(in[0]==0&&size==1)return 0;
 if(in[0]==5&&size==1){if(job_runner_controls_ping()||health_target_running())return BLE_ATT_ERR_UNLIKELY;ping_tool_cancel();return 0;}
 if(in[0]!=6||size!=6)return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
 if(hotspot_blocks_scan()||tools_busy())return BLE_ATT_ERR_UNLIKELY;
 return ping_tool_start(in+1,in[5])?BLE_ATT_ERR_UNLIKELY:0;
}
static uint32_t terminal_cursor;
static const ble_uuid128_t terminal_uuid = BLE_UUID128_INIT(0x53,0x42,0x4f,0x52,0x50,0x2d,0x32,0x33,0x50,0x53,0x45,0x76,0x00,0x00,0x00,0x07);
static int terminal_read_page(char *out,int capacity,unsigned cursor)
{
    return telnet_json(out,capacity,cursor);
}
static int terminal_access(uint16_t conn,uint16_t attr,struct ble_gatt_access_ctxt *ctxt,void *arg){
 if(ctxt->op==BLE_GATT_ACCESS_OP_READ_CHR)return read_cursor_snapshot(conn,attr,ctxt,terminal_read_page,terminal_cursor);
 uint8_t in[20];uint16_t size=0;if(ble_hs_mbuf_to_flat(ctxt->om,in,sizeof(in),&size)!=0||!size)return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
 int rc=0;
 if(in[0]==1&&size==7){if(hotspot_blocks_scan()||tools_busy())return BLE_ATT_ERR_UNLIKELY;rc=telnet_connect(in+1,in[5]|(in[6]<<8));if(!rc)terminal_cursor=0;}
 else if(in[0]==2&&size>1)rc=telnet_send(in+1,size-1);
 else if(in[0]==3&&size==1)telnet_disconnect();
 else if(in[0]==0&&size==5)terminal_cursor=(uint32_t)in[1]|((uint32_t)in[2]<<8)|((uint32_t)in[3]<<16)|((uint32_t)in[4]<<24);
 else {rc=1;}
 /* Never log or persist terminal input, including passwords. */
 for(volatile uint8_t *p=in;p<in+sizeof(in);p++)*p=0;
 return rc?BLE_ATT_ERR_UNLIKELY:0;
}
static uint32_t ssh_cursor;
static const ble_uuid128_t ssh_uuid = BLE_UUID128_INIT(0x53,0x42,0x4f,0x52,0x50,0x2d,0x32,0x33,0x50,0x53,0x45,0x76,0x00,0x00,0x00,0x08);
static int ssh_read_page(char *out,int capacity,unsigned cursor)
{
    return ssh_terminal_json(out,capacity,cursor);
}
static int ssh_access(uint16_t conn,uint16_t attr,struct ble_gatt_access_ctxt *ctxt,void *arg){
 struct ble_gap_conn_desc desc;
 if(ble_gap_conn_find(conn,&desc)!=0)return BLE_ATT_ERR_INSUFFICIENT_AUTHEN;
 if(ctxt->op==BLE_GATT_ACCESS_OP_READ_CHR)return read_cursor_snapshot(conn,attr,ctxt,ssh_read_page,ssh_cursor);
 uint8_t in[20];uint16_t size=0;if(ble_hs_mbuf_to_flat(ctxt->om,in,sizeof(in),&size)!=0||!size)return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
 int rc=0;
 if(in[0]==1&&size==7){if(hotspot_blocks_scan()||tools_busy())rc=1;else{rc=ssh_terminal_connect(in+1,in[5]|(in[6]<<8));if(!rc)ssh_cursor=0;}}
 else if(in[0]==2&&size>1)rc=ssh_terminal_send(in+1,size-1);
 else if(in[0]==3&&size==1)ssh_terminal_disconnect();
 else if(in[0]==4&&size==1)rc=ssh_terminal_approve();
 else if(in[0]==5&&size>=3)rc=ssh_terminal_credentials(in[1],in+3,size-3,in[2]!=0);
 else if(in[0]==0&&size==5)ssh_cursor=(uint32_t)in[1]|((uint32_t)in[2]<<8)|((uint32_t)in[3]<<16)|((uint32_t)in[4]<<24);
 else {rc=1;}
 for(volatile uint8_t *p=in;p<in+sizeof(in);p++)*p=0;
 return rc?BLE_ATT_ERR_UNLIKELY:0;
}
static const ble_uuid128_t http_uuid = BLE_UUID128_INIT(0x53,0x42,0x4f,0x52,0x50,0x2d,0x32,0x33,0x50,0x53,0x45,0x76,0x00,0x00,0x00,0x09);
static int http_read_page(char *out,int capacity,unsigned cursor)
{
    (void)cursor;
    return http_probe_json(out,capacity);
}
static int http_access(uint16_t conn,uint16_t attr,struct ble_gatt_access_ctxt *ctxt,void *arg){
 if(ctxt->op==BLE_GATT_ACCESS_OP_READ_CHR)return read_cursor_snapshot(conn,attr,ctxt,http_read_page,0);
 uint8_t in[20];uint16_t size=0;if(ble_hs_mbuf_to_flat(ctxt->om,in,sizeof(in),&size)!=0||!size)return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
 int rc=0;
 if(in[0]==0&&size==1)return 0;
 if(in[0]==1&&size==8){if(in[7]>1)return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;rc=http_probe_config(in+1,in[5]|(in[6]<<8),in[7]);}
 else if(in[0]==2&&size>1)rc=http_probe_path(in+1,size-1);
 else if(in[0]==3&&size==1){if(hotspot_blocks_scan()||tools_busy())return BLE_ATT_ERR_UNLIKELY;rc=http_probe_start();}
 else if(in[0]==4&&size==1)http_probe_cancel();
 else {rc=1;}
 return rc?BLE_ATT_ERR_UNLIKELY:0;
}
static const ble_uuid128_t info_uuid = BLE_UUID128_INIT(0x53,0x42,0x4f,0x52,0x50,0x2d,0x32,0x33,0x50,0x53,0x45,0x76,0x00,0x00,0x00,0x0a);
static int info_read_page(char *out,int capacity,unsigned cursor)
{
    (void)cursor;
    return net_info_json(out,capacity);
}
static int info_access(uint16_t conn,uint16_t attr,struct ble_gatt_access_ctxt *ctxt,void *arg){
 return read_cursor_snapshot(conn,attr,ctxt,info_read_page,0);
}
static const ble_uuid128_t tools_uuid = BLE_UUID128_INIT(0x53,0x42,0x4f,0x52,0x50,0x2d,0x32,0x33,0x50,0x53,0x45,0x76,0x00,0x00,0x00,0x0b);
static int tools_read_page(char *out,int capacity,unsigned cursor)
{
    (void)cursor;
    return net_tools_json(out,capacity);
}
static int tools_access(uint16_t conn,uint16_t attr,struct ble_gatt_access_ctxt *ctxt,void *arg){
 if(ctxt->op==BLE_GATT_ACCESS_OP_READ_CHR)return read_cursor_snapshot(conn,attr,ctxt,tools_read_page,0);
 uint8_t in[8];uint16_t size=0;if(ble_hs_mbuf_to_flat(ctxt->om,in,sizeof(in),&size)!=0||!size)return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
 if(in[0]==0&&size==1)return 0;
 if(in[0]==2&&size==1){net_tools_cancel();return 0;}
 if(in[0]!=1||size<2||in[1]<1||in[1]>4||size!=(in[1]==2?8:6))return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
 if(hotspot_blocks_scan()||tools_busy())return BLE_ATT_ERR_UNLIKELY;
 return net_tools_start(in[1],in+2)?BLE_ATT_ERR_UNLIKELY:0;
}
static const ble_uuid128_t config_uuid = BLE_UUID128_INIT(0x53,0x42,0x4f,0x52,0x50,0x2d,0x32,0x33,0x50,0x53,0x45,0x76,0x00,0x00,0x00,0x0c);
static int config_read_page(char *out,int capacity,unsigned cursor)
{
    (void)cursor;
    return net_config_json(out,capacity);
}
static int config_access(uint16_t conn,uint16_t attr,struct ble_gatt_access_ctxt *ctxt,void *arg){
 struct ble_gap_conn_desc desc;
 if(ble_gap_conn_find(conn,&desc)!=0)return BLE_ATT_ERR_INSUFFICIENT_AUTHEN;
 if(ctxt->op==BLE_GATT_ACCESS_OP_READ_CHR)return read_cursor_snapshot(conn,attr,ctxt,config_read_page,0);
 uint8_t in[17];uint16_t size=0;if(ble_hs_mbuf_to_flat(ctxt->om,in,sizeof(in),&size)!=0||!size)return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
 if(in[0]==0&&size==1)return 0;
 if(in[0]==3&&size==1){net_config_cancel();return 0;}
 if((in[0]!=1||size!=17)&&(in[0]!=2||size!=1))return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
 if(hotspot_blocks_scan()||tools_busy())return BLE_ATT_ERR_UNLIKELY;
 return net_config_start(in+1,in[0]==2)?BLE_ATT_ERR_UNLIKELY:0;
}
static unsigned snmp_cursor,snmp_part;
static const ble_uuid128_t snmp_uuid = BLE_UUID128_INIT(0x53,0x42,0x4f,0x52,0x50,0x2d,0x32,0x33,0x50,0x53,0x45,0x76,0x00,0x00,0x00,0x0d);
static int snmp_access(uint16_t conn,uint16_t attr,struct ble_gatt_access_ctxt *ctxt,void *arg){
 struct ble_gap_conn_desc desc;
 if(ble_gap_conn_find(conn,&desc)!=0)return BLE_ATT_ERR_INSUFFICIENT_AUTHEN;
 if(ctxt->op==BLE_GATT_ACCESS_OP_READ_CHR){
     struct read_snapshot_slot *snapshot=read_snapshot_get(&legacy_reads,conn,attr,ctxt->offset==0);
     if(!snapshot)return BLE_ATT_ERR_INSUFFICIENT_RES;
     if(!ctxt->offset){
         snapshot->length=snmp_client_json(snapshot->value,sizeof(snapshot->value),snmp_cursor,snmp_part);
         if(snapshot->length<=0||snapshot->length>=sizeof(snapshot->value)){
             memset(snapshot,0,sizeof(*snapshot));
             return BLE_ATT_ERR_INSUFFICIENT_RES;
         }
     }
     return os_mbuf_append(ctxt->om,snapshot->value,snapshot->length)==0?0:BLE_ATT_ERR_INSUFFICIENT_RES;
 }
 uint8_t in[20];uint16_t size=0;if(ble_hs_mbuf_to_flat(ctxt->om,in,sizeof(in),&size)!=0||!size)return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
 int rc=0;
 if(in[0]==0&&size==1)return 0;
 if(in[0]==1&&size==6&&in[5]<=1)rc=snmp_client_config(in+1,in[5]);
 else if(in[0]==2&&size>1)rc=snmp_client_community(in+1,size-1);
 else if(in[0]==3&&size>1)rc=snmp_client_oids(in+1,size-1);
 else if(in[0]==4&&size==1){if(hotspot_blocks_scan()||tools_busy())rc=1;else{rc=snmp_client_start();if(!rc)snmp_cursor=snmp_part=0;}}
 else if(in[0]==5&&size==1)snmp_client_cancel();
 else if(in[0]==6&&size==3){if(in[1]>64||in[2]>4)rc=1;else{snmp_cursor=in[1];snmp_part=in[2];}}
 else {rc=1;}
 for(volatile uint8_t *p=in;p<in+sizeof(in);p++)*p=0;
 return rc?BLE_ATT_ERR_UNLIKELY:0;
}
static unsigned ssdp_cursor,ssdp_field;
static const ble_uuid128_t ssdp_uuid = BLE_UUID128_INIT(0x53,0x42,0x4f,0x52,0x50,0x2d,0x32,0x33,0x50,0x53,0x45,0x76,0x00,0x00,0x00,0x0e);
static int ssdp_read_page(char *out,int capacity,unsigned cursor)
{
    return ssdp_scan_json(out,capacity,cursor,ssdp_field);
}
static int ssdp_access(uint16_t conn,uint16_t attr,struct ble_gatt_access_ctxt *ctxt,void *arg){
 if(ctxt->op==BLE_GATT_ACCESS_OP_READ_CHR)return read_cursor_snapshot(conn,attr,ctxt,ssdp_read_page,ssdp_cursor);
 uint8_t in[3];uint16_t size=0;if(ble_hs_mbuf_to_flat(ctxt->om,in,sizeof(in),&size)!=0||!size)return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
 if(in[0]==0&&size==1)return 0;
 if(in[0]==1&&size==1){if(hotspot_blocks_scan()||tools_busy())return BLE_ATT_ERR_UNLIKELY;int rc=ssdp_scan_start();if(!rc)ssdp_cursor=ssdp_field=0;return rc?BLE_ATT_ERR_UNLIKELY:0;}
 if(in[0]==2&&size==1){ssdp_scan_cancel();return 0;}
 if(in[0]==3&&size==3&&in[1]<=32&&in[2]<4){ssdp_cursor=in[1];ssdp_field=in[2];return 0;}
 return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
}
static unsigned mdns_cursor,mdns_field;
static const ble_uuid128_t mdns_uuid = BLE_UUID128_INIT(0x53,0x42,0x4f,0x52,0x50,0x2d,0x32,0x33,0x50,0x53,0x45,0x76,0x00,0x00,0x00,0x0f);
static int mdns_read_page(char *out,int capacity,unsigned cursor)
{
    return mdns_scan_json(out,capacity,cursor,mdns_field);
}
static int mdns_access(uint16_t conn,uint16_t attr,struct ble_gatt_access_ctxt *ctxt,void *arg){
 if(ctxt->op==BLE_GATT_ACCESS_OP_READ_CHR)return read_cursor_snapshot(conn,attr,ctxt,mdns_read_page,mdns_cursor);
 uint8_t in[20];uint16_t size=0;if(ble_hs_mbuf_to_flat(ctxt->om,in,sizeof(in),&size)!=0||!size)return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
 int rc=0;
 if(in[0]==0&&size==1)return 0;
 if(in[0]==1&&size==1)rc=mdns_scan_reset();
 else if(in[0]==2&&size>1)rc=mdns_scan_service(in+1,size-1);
 else if(in[0]==3&&size==1){if(hotspot_blocks_scan()||tools_busy())return BLE_ATT_ERR_UNLIKELY;rc=mdns_scan_start();if(!rc)mdns_cursor=mdns_field=0;}
 else if(in[0]==4&&size==1)mdns_scan_cancel();
 else if(in[0]==5&&size==3&&in[1]<=32&&in[2]<5){mdns_cursor=in[1];mdns_field=in[2];}
 else {rc=1;}
 return rc?BLE_ATT_ERR_UNLIKELY:0;
}
static unsigned batch_cursor;
static const ble_uuid128_t batch_uuid = BLE_UUID128_INIT(0x53,0x42,0x4f,0x52,0x50,0x2d,0x32,0x33,0x50,0x53,0x45,0x76,0x00,0x00,0x00,0x10);
static int batch_access(uint16_t conn,uint16_t attr,struct ble_gatt_access_ctxt *ctxt,void *arg){
 if(ctxt->op==BLE_GATT_ACCESS_OP_READ_CHR)return read_cursor_snapshot(conn,attr,ctxt,batch_ping_json,batch_cursor);
 uint8_t in[9];uint16_t size=0;if(ble_hs_mbuf_to_flat(ctxt->om,in,sizeof(in),&size)!=0||!size)return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
 if(in[0]==0&&size==1)return 0;
 if(in[0]==1&&size==9){if(hotspot_blocks_scan()||tools_busy())return BLE_ATT_ERR_UNLIKELY;int rc=batch_ping_start(in+1,in+5);if(!rc)batch_cursor=0;return rc?BLE_ATT_ERR_UNLIKELY:0;}
 if(in[0]==2&&size==1){batch_ping_cancel();return 0;}
 if(in[0]==3&&size==3){unsigned cursor=in[1]|(in[2]<<8);if(cursor>1024)return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;batch_cursor=cursor;return 0;}
 return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
}
static int scan_access_serialized(uint16_t conn,uint16_t attr,struct ble_gatt_access_ctxt *ctxt,void *arg){
 if(ctxt->op!=BLE_GATT_ACCESS_OP_WRITE_CHR)return scan_access(conn,attr,ctxt,arg);
 tools_admission_enter();
 int result=scan_access(conn,attr,ctxt,arg);
 tools_admission_leave();return result;
}
static int port_access_serialized(uint16_t conn,uint16_t attr,struct ble_gatt_access_ctxt *ctxt,void *arg){
 if(ctxt->op!=BLE_GATT_ACCESS_OP_WRITE_CHR)return port_access(conn,attr,ctxt,arg);
 tools_admission_enter();
 int result=port_access(conn,attr,ctxt,arg);
 tools_admission_leave();return result;
}
static int hotspot_access_serialized(uint16_t conn,uint16_t attr,struct ble_gatt_access_ctxt *ctxt,void *arg){
 if(ctxt->op!=BLE_GATT_ACCESS_OP_WRITE_CHR)return hotspot_access(conn,attr,ctxt,arg);
 tools_admission_enter();
 int result=hotspot_access(conn,attr,ctxt,arg);
 tools_admission_leave();return result;
}
static int ping_access_serialized(uint16_t conn,uint16_t attr,struct ble_gatt_access_ctxt *ctxt,void *arg){
 if(ctxt->op!=BLE_GATT_ACCESS_OP_WRITE_CHR)return ping_access(conn,attr,ctxt,arg);
 tools_admission_enter();
 int result=ping_access(conn,attr,ctxt,arg);
 tools_admission_leave();return result;
}
static int terminal_access_serialized(uint16_t conn,uint16_t attr,struct ble_gatt_access_ctxt *ctxt,void *arg){
 if(ctxt->op!=BLE_GATT_ACCESS_OP_WRITE_CHR)return terminal_access(conn,attr,ctxt,arg);
 tools_admission_enter();
 int result=terminal_access(conn,attr,ctxt,arg);
 tools_admission_leave();return result;
}
static int ssh_access_serialized(uint16_t conn,uint16_t attr,struct ble_gatt_access_ctxt *ctxt,void *arg){
 if(ctxt->op!=BLE_GATT_ACCESS_OP_WRITE_CHR)return ssh_access(conn,attr,ctxt,arg);
 tools_admission_enter();
 int result=ssh_access(conn,attr,ctxt,arg);
 tools_admission_leave();return result;
}
static int http_access_serialized(uint16_t conn,uint16_t attr,struct ble_gatt_access_ctxt *ctxt,void *arg){
 if(ctxt->op!=BLE_GATT_ACCESS_OP_WRITE_CHR)return http_access(conn,attr,ctxt,arg);
 tools_admission_enter();
 int result=http_access(conn,attr,ctxt,arg);
 tools_admission_leave();return result;
}
static int tools_access_serialized(uint16_t conn,uint16_t attr,struct ble_gatt_access_ctxt *ctxt,void *arg){
 if(ctxt->op!=BLE_GATT_ACCESS_OP_WRITE_CHR)return tools_access(conn,attr,ctxt,arg);
 tools_admission_enter();
 int result=tools_access(conn,attr,ctxt,arg);
 tools_admission_leave();return result;
}
static int config_access_serialized(uint16_t conn,uint16_t attr,struct ble_gatt_access_ctxt *ctxt,void *arg){
 if(ctxt->op!=BLE_GATT_ACCESS_OP_WRITE_CHR)return config_access(conn,attr,ctxt,arg);
 tools_admission_enter();
 int result=config_access(conn,attr,ctxt,arg);
 tools_admission_leave();return result;
}
static int snmp_access_serialized(uint16_t conn,uint16_t attr,struct ble_gatt_access_ctxt *ctxt,void *arg){
 if(ctxt->op!=BLE_GATT_ACCESS_OP_WRITE_CHR)return snmp_access(conn,attr,ctxt,arg);
 tools_admission_enter();
 int result=snmp_access(conn,attr,ctxt,arg);
 tools_admission_leave();return result;
}
static int ssdp_access_serialized(uint16_t conn,uint16_t attr,struct ble_gatt_access_ctxt *ctxt,void *arg){
 if(ctxt->op!=BLE_GATT_ACCESS_OP_WRITE_CHR)return ssdp_access(conn,attr,ctxt,arg);
 tools_admission_enter();
 int result=ssdp_access(conn,attr,ctxt,arg);
 tools_admission_leave();return result;
}
static int mdns_access_serialized(uint16_t conn,uint16_t attr,struct ble_gatt_access_ctxt *ctxt,void *arg){
 if(ctxt->op!=BLE_GATT_ACCESS_OP_WRITE_CHR)return mdns_access(conn,attr,ctxt,arg);
 tools_admission_enter();
 int result=mdns_access(conn,attr,ctxt,arg);
 tools_admission_leave();return result;
}
static int batch_access_serialized(uint16_t conn,uint16_t attr,struct ble_gatt_access_ctxt *ctxt,void *arg){
 if(ctxt->op!=BLE_GATT_ACCESS_OP_WRITE_CHR)return batch_access(conn,attr,ctxt,arg);
 tools_admission_enter();
 int result=batch_access(conn,attr,ctxt,arg);
 tools_admission_leave();return result;
}
static unsigned lldp_index,lldp_field,lldp_offset;
static const ble_uuid128_t lldp_uuid = BLE_UUID128_INIT(0x53,0x42,0x4f,0x52,0x50,0x2d,0x32,0x33,0x50,0x53,0x45,0x76,0x00,0x00,0x00,0x11);
static int lldp_read_page(char *out,int capacity,unsigned cursor)
{
    return lldp_monitor_json(cursor,lldp_field,lldp_offset,out,capacity);
}
static int lldp_access(uint16_t conn,uint16_t attr,struct ble_gatt_access_ctxt *ctxt,void *arg){
 if(ctxt->op==BLE_GATT_ACCESS_OP_READ_CHR)return read_cursor_snapshot(conn,attr,ctxt,lldp_read_page,lldp_index);
 uint8_t in[3];uint16_t size=0;if(ble_hs_mbuf_to_flat(ctxt->om,in,sizeof(in),&size)!=0)return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
 if(size==1&&in[0]==1)return lldp_listen_start()?BLE_ATT_ERR_UNLIKELY:0;
 if(size==1&&in[0]==2){lldp_listen_cancel();return 0;}
 if((size!=2&&size!=3)||in[0]>=8||in[1]>4)return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
 lldp_index=in[0];lldp_field=in[1];lldp_offset=size==3?in[2]:0;return 0;
}
static unsigned dhcp_index;
static const ble_uuid128_t dhcp_uuid = BLE_UUID128_INIT(0x53,0x42,0x4f,0x52,0x50,0x2d,0x32,0x33,0x50,0x53,0x45,0x76,0x00,0x00,0x00,0x12);
static int dhcp_read_page(char *out,int capacity,unsigned cursor)
{
    return dhcp_probe_json(cursor,out,capacity);
}
static int dhcp_access(uint16_t conn,uint16_t attr,struct ble_gatt_access_ctxt *ctxt,void *arg){
 if(ctxt->op==BLE_GATT_ACCESS_OP_READ_CHR)return read_cursor_snapshot(conn,attr,ctxt,dhcp_read_page,dhcp_index);
 uint8_t in[2];uint16_t size=0;if(ble_hs_mbuf_to_flat(ctxt->om,in,sizeof(in),&size)!=0)return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
 if(size==1&&in[0]==1){int rc=dhcp_probe_start();if(!rc)dhcp_index=0;return rc?BLE_ATT_ERR_UNLIKELY:0;}
 if(size==1&&in[0]==2){dhcp_probe_cancel();return 0;}
 if(size==2&&in[0]==3&&in[1]<8){dhcp_index=in[1];return 0;}
 return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
}
static unsigned trace_index;
static const ble_uuid128_t trace_uuid = BLE_UUID128_INIT(0x53,0x42,0x4f,0x52,0x50,0x2d,0x32,0x33,0x50,0x53,0x45,0x76,0x00,0x00,0x00,0x13);
static int trace_read_page(char *out,int capacity,unsigned cursor)
{
    return trace_tool_json(cursor,out,capacity);
}
static int trace_access(uint16_t conn,uint16_t attr,struct ble_gatt_access_ctxt *ctxt,void *arg){
 if(ctxt->op==BLE_GATT_ACCESS_OP_READ_CHR)return read_cursor_snapshot(conn,attr,ctxt,trace_read_page,trace_index);
 uint8_t in[6];uint16_t size=0;if(ble_hs_mbuf_to_flat(ctxt->om,in,sizeof(in),&size)!=0)return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
 if(size==6&&in[0]==1){tools_admission_enter();int rc=(tools_busy()||hotspot_blocks_scan())?2:trace_tool_start(in+1,in[5]);if(!rc)trace_index=0;tools_admission_leave();return rc?BLE_ATT_ERR_UNLIKELY:0;}
 if(size==1&&in[0]==2){tools_admission_enter();bool queued=job_runner_controls_trace();if(!queued)trace_tool_cancel();tools_admission_leave();return queued?BLE_ATT_ERR_UNLIKELY:0;}
 if(size==2&&in[0]==3&&in[1]<16){trace_index=in[1];return 0;}
 return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
}
static const ble_uuid128_t mtu_uuid = BLE_UUID128_INIT(0x53,0x42,0x4f,0x52,0x50,0x2d,0x32,0x33,0x50,0x53,0x45,0x76,0x00,0x00,0x00,0x14);
static int mtu_read_page(char *out,int capacity,unsigned cursor)
{
    (void)cursor;
    return mtu_tool_json(out,capacity);
}
static int mtu_access(uint16_t conn,uint16_t attr,struct ble_gatt_access_ctxt *ctxt,void *arg){
 if(ctxt->op==BLE_GATT_ACCESS_OP_READ_CHR)return read_cursor_snapshot(conn,attr,ctxt,mtu_read_page,0);
 uint8_t in[5];uint16_t size=0;if(ble_hs_mbuf_to_flat(ctxt->om,in,sizeof(in),&size)!=0)return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
 if(size==5&&in[0]==1){tools_admission_enter();int rc=(tools_busy()||hotspot_blocks_scan())?2:mtu_tool_start(in+1);tools_admission_leave();return rc?BLE_ATT_ERR_UNLIKELY:0;}
 if(size==1&&in[0]==2){tools_admission_enter();bool queued=job_runner_controls_mtu();if(!queued)mtu_tool_cancel();tools_admission_leave();return queued?BLE_ATT_ERR_UNLIKELY:0;}
 if(size==1&&in[0]==0)return 0;
 return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
}
static const ble_uuid128_t unified_rx_uuid = BLE_UUID128_INIT(0x53,0x42,0x4f,0x52,0x50,0x2d,0x32,0x33,0x50,0x53,0x45,0x76,0x00,0x00,0x00,0x20);
static const ble_uuid128_t unified_tx_uuid = BLE_UUID128_INIT(0x53,0x42,0x4f,0x52,0x50,0x2d,0x32,0x33,0x50,0x53,0x45,0x76,0x00,0x00,0x00,0x21);
static const ble_uuid128_t unified_event_uuid = BLE_UUID128_INIT(0x53,0x42,0x4f,0x52,0x50,0x2d,0x32,0x33,0x50,0x53,0x45,0x76,0x00,0x00,0x00,0x22);
static const struct ble_gatt_svc_def svcs[] = {{
    .type = BLE_GATT_SVC_TYPE_PRIMARY, .uuid = &svc_uuid.u,
    .characteristics = (struct ble_gatt_chr_def[]) {{
        .uuid = &chr_uuid.u, .access_cb = read_status, .flags = BLE_GATT_CHR_F_READ
    }, {.uuid=&scan_uuid.u,.access_cb=scan_access_serialized,.flags=BLE_GATT_CHR_F_READ|BLE_GATT_CHR_F_WRITE}, {.uuid=&port_uuid.u,.access_cb=port_access_serialized,.flags=BLE_GATT_CHR_F_READ|BLE_GATT_CHR_F_WRITE}, {.uuid=&hotspot_uuid.u,.access_cb=hotspot_access_serialized,.flags=BLE_GATT_CHR_F_READ|BLE_GATT_CHR_F_WRITE}, {.uuid=&ping_uuid.u,.access_cb=ping_access_serialized,.flags=BLE_GATT_CHR_F_READ|BLE_GATT_CHR_F_WRITE}, {.uuid=&terminal_uuid.u,.access_cb=terminal_access_serialized,.flags=BLE_GATT_CHR_F_READ|BLE_GATT_CHR_F_WRITE}, {.uuid=&ssh_uuid.u,.access_cb=ssh_access_serialized,.flags=BLE_GATT_CHR_F_READ|BLE_GATT_CHR_F_WRITE}, {.uuid=&http_uuid.u,.access_cb=http_access_serialized,.flags=BLE_GATT_CHR_F_READ|BLE_GATT_CHR_F_WRITE}, {.uuid=&info_uuid.u,.access_cb=info_access,.flags=BLE_GATT_CHR_F_READ}, {.uuid=&tools_uuid.u,.access_cb=tools_access_serialized,.flags=BLE_GATT_CHR_F_READ|BLE_GATT_CHR_F_WRITE}, {.uuid=&config_uuid.u,.access_cb=config_access_serialized,.flags=BLE_GATT_CHR_F_READ|BLE_GATT_CHR_F_WRITE}, {.uuid=&snmp_uuid.u,.access_cb=snmp_access_serialized,.flags=BLE_GATT_CHR_F_READ|BLE_GATT_CHR_F_WRITE}, {.uuid=&ssdp_uuid.u,.access_cb=ssdp_access_serialized,.flags=BLE_GATT_CHR_F_READ|BLE_GATT_CHR_F_WRITE}, {.uuid=&mdns_uuid.u,.access_cb=mdns_access_serialized,.flags=BLE_GATT_CHR_F_READ|BLE_GATT_CHR_F_WRITE}, {.uuid=&batch_uuid.u,.access_cb=batch_access_serialized,.flags=BLE_GATT_CHR_F_READ|BLE_GATT_CHR_F_WRITE}, {.uuid=&lldp_uuid.u,.access_cb=lldp_access,.flags=BLE_GATT_CHR_F_READ|BLE_GATT_CHR_F_WRITE}, {.uuid=&dhcp_uuid.u,.access_cb=dhcp_access,.flags=BLE_GATT_CHR_F_READ|BLE_GATT_CHR_F_WRITE}, {.uuid=&trace_uuid.u,.access_cb=trace_access,.flags=BLE_GATT_CHR_F_READ|BLE_GATT_CHR_F_WRITE}, {.uuid=&mtu_uuid.u,.access_cb=mtu_access,.flags=BLE_GATT_CHR_F_READ|BLE_GATT_CHR_F_WRITE}, {.uuid=&unified_rx_uuid.u,.access_cb=probe_gatt_rx,.flags=BLE_GATT_CHR_F_WRITE}, {.uuid=&unified_tx_uuid.u,.access_cb=probe_gatt_tx,.val_handle=&probe_tx_handle,.flags=BLE_GATT_CHR_F_READ|BLE_GATT_CHR_F_NOTIFY}, {.uuid=&unified_event_uuid.u,.access_cb=probe_gatt_tx,.val_handle=&probe_event_handle,.flags=BLE_GATT_CHR_F_NOTIFY}, {0}}
}, {0}};

static struct ble_npl_callout advertising_retry;
static void advertise(void);
static int gap_event(struct ble_gap_event *event, void *arg)
{
    if (event->type == BLE_GAP_EVENT_CONNECT) {
        ESP_LOGI(TAG, "GATT connection status=%d", event->connect.status);
        if (event->connect.status == 0) ble_npl_callout_stop(&advertising_retry);
    }
    if (event->type == BLE_GAP_EVENT_SUBSCRIBE && event->subscribe.attr_handle == probe_event_handle) probe_gatt_subscribe_events(event->subscribe.conn_handle,event->subscribe.cur_notify);
    if (event->type == BLE_GAP_EVENT_SUBSCRIBE && event->subscribe.attr_handle == probe_tx_handle) probe_gatt_subscribe(event->subscribe.conn_handle,event->subscribe.cur_notify);
    if (event->type == BLE_GAP_EVENT_DISCONNECT) { identify_invalidate_observations(); health_target_cancel(); read_snapshot_release(&legacy_reads,event->disconnect.conn.conn_handle); probe_gatt_disconnect(event->disconnect.conn.conn_handle); mtu_tool_cancel(); trace_tool_cancel(); dhcp_probe_cancel(); lldp_listen_cancel(); arp_scan_cancel(); port_scan_cancel(); tools_admission_enter(); if(!job_runner_controls_ping())ping_tool_cancel(); tools_admission_leave(); telnet_disconnect(); ssh_terminal_disconnect(); http_probe_cancel(); net_tools_cancel(); net_config_cancel(); snmp_client_cancel(); ssdp_scan_cancel(); mdns_scan_cancel(); batch_ping_cancel(); ESP_LOGI(TAG, "GATT disconnected"); }
    if (event->type == BLE_GAP_EVENT_DISCONNECT || event->type == BLE_GAP_EVENT_ADV_COMPLETE ||
        (event->type == BLE_GAP_EVENT_CONNECT && event->connect.status != 0)) advertise();
    return 0;
}
static void advertise(void)
{
    if (!ble_hs_synced() || ble_gap_adv_active()) return;
    struct ble_hs_adv_fields fields = {0};
    fields.flags = BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP;
    fields.name = (uint8_t *)"ESP32-Probe";
    fields.name_len = strlen((char *)fields.name);
    fields.name_is_complete = 1;
    int rc = ble_hs_id_infer_auto(0, &s_addr_type);
    if (rc == 0) rc = ble_gap_adv_set_fields(&fields);
    if (rc == 0) {
        struct ble_gap_adv_params params = {0};
        params.conn_mode = BLE_GAP_CONN_MODE_UND;
        params.disc_mode = BLE_GAP_DISC_MODE_GEN;
        rc = ble_gap_adv_start(s_addr_type, NULL, BLE_HS_FOREVER, &params, gap_event, NULL);
    }
    if (rc == 0) {
        ble_npl_callout_stop(&advertising_retry);
        ESP_LOGI(TAG, "advertising name=ESP32-Probe");
    } else {
        int retry_rc = ble_npl_callout_reset(&advertising_retry, ble_npl_time_ms_to_ticks32(2000));
        ESP_LOGW(TAG, "advertising failed rc=%d retry_rc=%d", rc, retry_rc);
    }
}
static void retry_advertising(struct ble_npl_event *event)
{
    (void)event;
    advertise();
}
static void on_sync(void)
{
    advertise();
}
static void host_task(void *arg)
{
    nimble_port_run();
    nimble_port_freertos_deinit();
}
void ble_status_start(esp_netif_t *eth, esp_netif_t *ap)
{
    s_eth = eth;

    tools_admission_init();
    health_target_init(eth);
    arp_scan_init(eth);
    port_scan_init(eth);
    ping_tool_init(eth);
    telnet_init(eth);
    ssh_terminal_init(eth);
    hotspot_init(ap, eth);
    http_probe_init(eth);
    net_tools_init(eth);
    snmp_client_init(eth);
    ssdp_scan_init(eth);
    mdns_scan_init(eth);
    batch_ping_init(eth);
    trace_tool_init(eth);
    mtu_tool_init(eth);
    diag_lock = xSemaphoreCreateMutex();
    ESP_ERROR_CHECK(diag_lock ? ESP_OK : ESP_ERR_NO_MEM);
    xTaskCreate(diagnostics_task, "net_diagnostics", 4096, NULL, 4, NULL);
    job_runner_init(eth);
    ESP_ERROR_CHECK(nimble_port_init());
    probe_gatt_init(eth);
    int retry_rc = ble_npl_callout_init(&advertising_retry, nimble_port_get_dflt_eventq(),
                                      retry_advertising, NULL);
    ESP_ERROR_CHECK(retry_rc == 0 ? ESP_OK : ESP_ERR_NO_MEM);
    ble_hs_cfg.sync_cb = on_sync;
    /* Temporary test pairing code; production pairing UX remains a release gate. */
    ble_hs_cfg.sm_io_cap = BLE_HS_IO_NO_INPUT_OUTPUT;
    ble_hs_cfg.sm_sc = 1;
    ble_hs_cfg.sm_mitm = 0;
    ble_hs_cfg.sm_bonding = 0;
    ble_svc_gap_init();
    ble_svc_gatt_init();
    ble_svc_gap_device_name_set("ESP32-Probe");
    int rc = ble_gatts_count_cfg(svcs);
    if (rc == 0) rc = ble_gatts_add_svcs(svcs);
    ESP_ERROR_CHECK(rc == 0 ? ESP_OK : ESP_FAIL);
    nimble_port_freertos_init(host_task);
}
