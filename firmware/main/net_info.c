#include <stdio.h>
#include <inttypes.h>
#include <stdlib.h>
#include "traffic_stats.h"
#include "net_info.h"
#include "net_config.h"
#include "esp_netif_net_stack.h"
#include "esp_timer.h"
#include "lwip/dhcp.h"
#include "lwip/tcpip.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
static esp_netif_t *eth;
static esp_eth_handle_t handle;
struct lease_values {uint32_t server,seconds;unsigned state;bool ready;};
struct lease_request {
    struct lease_values values;
    SemaphoreHandle_t done;
    unsigned refs;
};

static void release_lease_request(struct lease_request *request)
{
    if (__atomic_sub_fetch(&request->refs,1,__ATOMIC_ACQ_REL)==0) {
        vSemaphoreDelete(request->done);
        free(request);
    }
}

static void lease_read(void *arg)
{
    struct lease_request *request=arg;
    struct netif *netif=esp_netif_get_netif_impl(eth);
    struct dhcp *dhcp=netif?netif_dhcp_data(netif):NULL;
    if(dhcp){
        request->values.state=dhcp->state;
        request->values.seconds=dhcp->offered_t0_lease;
        request->values.server=ip_2_ip4(&dhcp->server_ip_addr)->addr;
    }
    request->values.ready=true;
    xSemaphoreGive(request->done);
    release_lease_request(request);
}

static struct lease_values read_lease(void)
{
    struct lease_values result={0};
    struct lease_request *request=calloc(1,sizeof(*request));
    if(!request)return result;
    request->done=xSemaphoreCreateBinary();
    if(!request->done){free(request);return result;}
    request->refs=2;
    if(tcpip_try_callback(lease_read,request)==ERR_OK){
        if(xSemaphoreTake(request->done,pdMS_TO_TICKS(100))==pdTRUE)result=request->values;
    }else{
        release_lease_request(request);
    }
    release_lease_request(request);
    return result;
}

void net_info_init(esp_netif_t *n,esp_eth_handle_t driver){eth=n;handle=driver;}
static uint32_t read_dns_address(void)
{
    esp_netif_dns_info_t dns={0};
    if(esp_netif_get_dns_info(eth,ESP_NETIF_DNS_MAIN,&dns)!=ESP_OK||
       dns.ip.type!=ESP_IPADDR_TYPE_V4)return 0;
    return dns.ip.u_addr.ip4.addr;
}

int net_info_sample_json(char *out,int capacity,esp_netif_ip_info_t *sample){
 esp_netif_ip_info_t ip={0};
 if(esp_netif_get_ip_info(eth,&ip)!=ESP_OK)return -1;
 bool up=esp_netif_is_netif_up(eth);
 int address_mode=net_config_mode();
 uint32_t dns=read_dns_address();
 uint8_t mac[6]={0};esp_netif_get_mac(eth,mac);
 eth_speed_t speed;eth_duplex_t duplex;int mbps=0,full=-1;
 if(up&&esp_eth_ioctl(handle,ETH_CMD_G_SPEED,&speed)==ESP_OK)mbps=speed==ETH_SPEED_100M?100:10;
 if(up&&esp_eth_ioctl(handle,ETH_CMD_G_DUPLEX_MODE,&duplex)==ESP_OK)full=duplex==ETH_DUPLEX_FULL;
 bool lease_expected=up&&ip.ip.addr&&address_mode==0;
 struct lease_values lease={0};
 if(lease_expected)lease=read_lease();
 esp_netif_ip_info_t current={0};
 if(esp_netif_get_ip_info(eth,&current)!=ESP_OK)return -1;
 if(ip.ip.addr!=current.ip.addr||ip.netmask.addr!=current.netmask.addr||ip.gw.addr!=current.gw.addr||
    up!=esp_netif_is_netif_up(eth)||address_mode!=net_config_mode()||dns!=read_dns_address())return -2;
 if(!up){ip=(esp_netif_ip_info_t){0};dns=0;}
 if(sample)*sample=ip;
 esp_ip4_addr_t server={.addr=lease.server},dns_ip={.addr=dns};
 struct traffic_snapshot traffic;traffic_stats_read(&traffic);
 return snprintf(out,capacity,"{\"mac\":\"%02X:%02X:%02X:%02X:%02X:%02X\",\"dns\":\"" IPSTR "\",\"dhcp_server\":\"" IPSTR "\",\"lease_seconds\":%lu,\"dhcp_state\":%u,\"lease_pending\":%s,\"speed\":%d,\"full_duplex\":%d,\"up\":%s,\"static\":%s,\"rx_packets\":\"%" PRIu64 "\",\"tx_packets\":\"%" PRIu64 "\",\"rx_bytes\":\"%" PRIu64 "\",\"tx_bytes\":\"%" PRIu64 "\",\"rx_errors\":\"%" PRIu64 "\",\"tx_errors\":\"%" PRIu64 "\",\"uptime\":%lld}",mac[0],mac[1],mac[2],mac[3],mac[4],mac[5],IP2STR(&dns_ip),IP2STR(&server),(unsigned long)lease.seconds,lease.state,lease_expected&&!lease.ready?"true":"false",mbps,full,up?"true":"false",address_mode<0?"null":address_mode?"true":"false",traffic.rx_packets,traffic.tx_packets,traffic.rx_bytes,traffic.tx_bytes,traffic.rx_errors,traffic.tx_errors,esp_timer_get_time()/1000000);
}

int net_info_json(char *out,int capacity){return net_info_sample_json(out,capacity,NULL);}
