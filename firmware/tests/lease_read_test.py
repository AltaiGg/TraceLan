"""Exercise the production DHCP callback lifetime with deterministic scheduling."""
from pathlib import Path
import subprocess
import tempfile

source = (Path(__file__).resolve().parents[1] / 'main/net_info.c').read_text()
lease = source[source.index('struct lease_values'):]
stubs = r'''
#include <assert.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdlib.h>
#include <stdio.h>
#include <inttypes.h>
#include <string.h>
typedef int *SemaphoreHandle_t;
typedef struct {uint32_t addr;} ip4_addr_t;
typedef ip4_addr_t esp_ip4_addr_t;
struct dhcp {unsigned state;uint32_t offered_t0_lease;ip4_addr_t server_ip_addr;};
struct netif {struct dhcp *dhcp;};
static struct dhcp data={10,86400,{123}};
static struct netif interface={&data};
typedef struct {ip4_addr_t ip,netmask,gw;} esp_netif_ip_info_t;
typedef struct {struct {int type;union {ip4_addr_t ip4;} u_addr;} ip;} esp_netif_dns_info_t;
typedef void esp_netif_t;
typedef void *esp_eth_handle_t;
typedef int eth_speed_t;
typedef int eth_duplex_t;
static void *eth,*handle;
static unsigned ip_reads, change;
static bool link_down;
static const esp_netif_ip_info_t address={{0xc0a80102},{0xffffff00},{0xc0a80101}};
#define ESP_OK 0
#define ESP_NETIF_DNS_MAIN 0
#define ESP_IPADDR_TYPE_V4 0
#define ETH_CMD_G_SPEED 1
#define ETH_CMD_G_DUPLEX_MODE 2
#define ETH_SPEED_100M 1
#define ETH_DUPLEX_FULL 1
#define IPSTR "%u.%u.%u.%u"
#define IP2STR(p) (unsigned)((p)->addr>>24), (unsigned)((p)->addr>>16&255), \
                  (unsigned)((p)->addr>>8&255), (unsigned)((p)->addr&255)
static int esp_netif_get_ip_info(void *n,esp_netif_ip_info_t *out){
    (void)n;*out=address;ip_reads++;
    if(ip_reads==2&&change==1)out->ip.addr++;
    return ESP_OK;
}
static bool esp_netif_is_netif_up(void *n){(void)n;return !link_down&&!(change==2&&ip_reads==2);}
static int net_config_mode(void){return change==5?-1:(change==3&&ip_reads==2);}
static int esp_netif_get_dns_info(void *n,int type,esp_netif_dns_info_t *dns){
    (void)n;(void)type;dns->ip.u_addr.ip4.addr=address.gw.addr;
    if(change==4&&ip_reads==2)dns->ip.u_addr.ip4.addr=0x01010101;
    return ESP_OK;
}
static void esp_netif_get_mac(void *n,uint8_t *mac){(void)n;memset(mac,0,6);}
static int esp_eth_ioctl(void *n,int cmd,int *result){(void)n;(void)cmd;*result=1;return ESP_OK;}
struct traffic_snapshot {uint64_t rx_packets,tx_packets,rx_bytes,tx_bytes,rx_errors,tx_errors;};
static void traffic_stats_read(struct traffic_snapshot *value){memset(value,0,sizeof(*value));}
static long long esp_timer_get_time(void){return 1000000;}
static int mode,deleted;
static void *later_arg;
static void (*later)(void *);
#define ERR_OK 0
#define pdTRUE 1
#define pdMS_TO_TICKS(x) (x)
#define ip_2_ip4(x) (x)
#define netif_dhcp_data(x) ((x)->dhcp)
static struct netif *esp_netif_get_netif_impl(void *unused){(void)unused;return &interface;}
static SemaphoreHandle_t xSemaphoreCreateBinary(void){return mode==3?NULL:calloc(1,sizeof(int));}
static void vSemaphoreDelete(SemaphoreHandle_t sem){deleted++;free(sem);}
static void xSemaphoreGive(SemaphoreHandle_t sem){*sem=1;}
static int xSemaphoreTake(SemaphoreHandle_t sem,unsigned wait){assert(wait==100);return *sem;}
static int tcpip_try_callback(void (*fn)(void *),void *arg){
    if(mode==2)return -1;
    if(mode==1){later=fn;later_arg=arg;}else fn(arg);
    return 0;
}
'''
cases = r'''
int main(void){
    struct lease_values result=read_lease();
    assert(result.ready&&result.seconds==86400&&result.server==123&&deleted==1);
    mode=1;result=read_lease();assert(!result.ready&&result.seconds==0&&deleted==1);
    later(later_arg);assert(deleted==2);
    mode=2;result=read_lease();assert(!result.ready&&result.seconds==0&&deleted==3);
    mode=3;result=read_lease();assert(!result.ready&&result.seconds==0&&deleted==3);
    char json[513];
    esp_netif_ip_info_t sample={0};
    mode=0;ip_reads=0;
    assert(net_info_sample_json(json,sizeof(json),&sample)>0);
    assert(sample.ip.addr==address.ip.addr&&sample.gw.addr==address.gw.addr);
    assert(strstr(json,"\"lease_seconds\":86400")&&strstr(json,"\"lease_pending\":false"));
    mode=1;ip_reads=0;
    assert(net_info_sample_json(json,sizeof(json),&sample)>0);
    assert(strstr(json,"\"lease_seconds\":0")&&strstr(json,"\"lease_pending\":true"));
    later(later_arg);
    mode=0;
    for(change=1;change<=4;change++){
        ip_reads=0;sample=(esp_netif_ip_info_t){0};json[0]=0;
        assert(net_info_sample_json(json,sizeof(json),&sample)==-2);
        assert(sample.ip.addr==0&&json[0]==0);
    }
    change=5;ip_reads=0;
    assert(net_info_sample_json(json,sizeof(json),&sample)>0);
    assert(strstr(json,"\"static\":null") && strstr(json,"\"lease_seconds\":0"));
    change=0;ip_reads=0;link_down=true;
    sample=address;
    assert(net_info_sample_json(json,sizeof(json),&sample)>0);
    assert(sample.ip.addr==0&&sample.netmask.addr==0&&sample.gw.addr==0);
    assert(strstr(json,"\"up\":false")&&strstr(json,"\"dns\":\"0.0.0.0\""));
    link_down=false;ip_reads=0;
    assert(net_info_sample_json(json,sizeof(json),&sample)>0);
    assert(sample.ip.addr==address.ip.addr&&strstr(json,"\"up\":true"));
    puts("PASS: production status keeps IP and lease together, emits lease-pending, and rejects changes to IP, link, DNS or static mode");
    puts("PASS: production lease callback completes, times out safely, and releases on queue or allocation failure");
}
'''
with tempfile.TemporaryDirectory() as temp:
    path = Path(temp) / 'test.c'
    binary = Path(temp) / 'test'
    path.write_text(stubs + lease + cases)
    subprocess.run(['cc', '-std=c11', '-Wall', '-Wextra', '-Werror', '-fsanitize=address,undefined',
                    path, '-o', binary], check=True)
    subprocess.run([binary], check=True)
