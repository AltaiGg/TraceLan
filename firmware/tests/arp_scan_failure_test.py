"""Exercise the production ARP worker against a deterministic network adapter."""
from pathlib import Path
import subprocess
import tempfile

source = (Path(__file__).resolve().parents[1] / 'main/arp_scan.c').read_text()
worker = source[source.index('static esp_netif_t *eth;'):source.index('void arp_scan_init')]
stubs = r'''
#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
typedef void esp_netif_t;
typedef int SemaphoreHandle_t;
typedef int err_t;
typedef struct {uint32_t addr;} ip4_addr_t;
typedef struct {ip4_addr_t ip,netmask,gw;} esp_netif_ip_info_t;
struct netif {int unused;};
struct eth_addr {unsigned char addr[6];};
static struct netif interface;
static struct eth_addr expected={{2,0,0,0,0,1}};
static ip4_addr_t found_ip;
static unsigned fail_send,fail_schedule,sends,callbacks;
static int64_t elapsed;
static unsigned cancel_on_send, disconnect_on_send, generation;
static unsigned job_runner_link_generation(void){return generation;}
#define ESP_OK 0
#define ERR_OK 0
#define ERR_IF -1
#define portMAX_DELAY 0
#define pdMS_TO_TICKS(x) (x)
#define htonl(x) (x)
static struct netif *esp_netif_get_netif_impl(void *n){(void)n;return &interface;}
static int esp_netif_get_ip_info(void *n,esp_netif_ip_info_t *o){(void)n;*o=(esp_netif_ip_info_t){{1},{0xffffff00},{2}};return 0;}
static bool esp_netif_is_netif_up(void *n){(void)n;return true;}
static err_t etharp_request(struct netif *n,ip4_addr_t *ip){
    (void)n;found_ip=*ip;return ++sends==fail_send?ERR_IF:ERR_OK;
}
static int etharp_find_addr(struct netif *n,ip4_addr_t *ip,struct eth_addr **mac,const ip4_addr_t **entry){
    (void)n;assert(found_ip.addr==ip->addr);*mac=&expected;*entry=&found_ip;return 0;
}
static err_t tcpip_try_callback(void (*fn)(void *),void *arg){
    if(++callbacks==fail_schedule)return ERR_IF;
    fn(arg);return ERR_OK;
}
static void xSemaphoreGive(int l){(void)l;}
static void xSemaphoreTake(int l,int t){(void)l;(void)t;}
static void vTaskDelay(unsigned ticks);
static long long esp_timer_get_time(void){return elapsed;}
static void vTaskDelete(void *task){(void)task;}
'''
cases = r'''
static void vTaskDelay(unsigned ticks){elapsed+=ticks*1000;if(sends==cancel_on_send)cancel=true;if(sends==disconnect_on_send)generation++;}
static void reset(void){
    observation_session=0;first=1;last=2;total=2;started=0;task_id=1;state=1;error=0;running=true;cancel=false;
    count=progress=fail_send=fail_schedule=sends=callbacks=cancel_on_send=disconnect_on_send=generation=link_at_start=0;elapsed=0;
}
int main(void){
    reset();worker(NULL);assert(state==2&&progress==2&&count==2);
    reset();fail_send=2;worker(NULL);
    assert(state==4&&error==EIO&&!running&&progress==1&&count==1&&rows[0].ip==1);
    reset();fail_schedule=1;worker(NULL);
    assert(state==4&&error==EIO&&!running&&progress==0&&count==0&&sends==0);
    reset();cancel_on_send=2;worker(NULL);
    assert(state==3&&error==0&&!running&&progress==1&&count==1&&callbacks==3);
    reset();disconnect_on_send=1;worker(NULL);
    assert(state==4&&error==ENETDOWN&&!running&&sends==1);
    puts("PASS: production ARP worker preserves partial results and excludes unprobed addresses on send or scheduling failure and cancellation while waiting");
}
'''
with tempfile.TemporaryDirectory() as tmp:
    unit = Path(tmp) / 'test.c'
    binary = Path(tmp) / 'test'
    unit.write_text(stubs + worker + cases)
    subprocess.run(['cc', '-std=c11', '-Wall', '-Wextra', '-Werror', '-Wno-unused-parameter',
                    '-fsanitize=address,undefined', unit, '-o', binary], check=True)
    subprocess.run([binary], check=True)
