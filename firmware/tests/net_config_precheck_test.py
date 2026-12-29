"""Run the production static-address precheck with a deterministic ARP adapter."""
from pathlib import Path
import subprocess
import tempfile

source = (Path(__file__).resolve().parents[1] / 'main/net_config.c').read_text()
precheck = source[source.index('static esp_netif_t *eth;'):source.index('static esp_err_t save')]
static_impl = source[source.index('static esp_err_t set_static'):source.index('static esp_err_t set_dhcp')].replace('set_static(', 'apply_static(')
dhcp = source[source.index('static esp_err_t set_dhcp'):source.index('static void worker')]
worker = source[source.index('static void worker'):source.index('void net_config_init')]
boot = source[source.index('void net_config_init'):source.index('bool net_config_busy')].replace('set_static(', 'apply_static(')
stubs = r'''
#include <assert.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
typedef void esp_netif_t;
typedef int SemaphoreHandle_t;
typedef int esp_err_t;
typedef int err_t;
typedef struct {uint32_t addr;} ip4_addr_t;
typedef struct {ip4_addr_t ip,netmask,gw;} esp_netif_ip_info_t;
typedef struct {struct {int type;union {ip4_addr_t ip4;} u_addr;} ip;} esp_netif_dns_info_t;
struct netif {int unused;};
struct eth_addr {unsigned char addr[6];};
static struct netif interface;
static struct eth_addr neighbor={{4,0,0,0,0,1}};
static unsigned mode,sends,applied,saved;
#define ESP_OK 0
#define ESP_IPADDR_TYPE_V4 0
#define ESP_ERR_ESP_NETIF_DHCP_ALREADY_STOPPED 20
#define ESP_ERR_ESP_NETIF_DHCP_ALREADY_STARTED 21
static unsigned step,fail_at;
static bool already_stopped,want_static;
static uint32_t dns_addr;
static int dhcp_step(void){return ++step==fail_at?-1:ESP_OK;}
static int esp_netif_dhcpc_stop(void *n){(void)n;int rc=dhcp_step();return rc==ESP_OK&&already_stopped?ESP_ERR_ESP_NETIF_DHCP_ALREADY_STOPPED:rc;}
static int esp_netif_set_ip_info(void *n,const esp_netif_ip_info_t *out){(void)n;assert(out->ip.addr==(want_static&&step==1?3u:0u));dns_addr=0;return dhcp_step();}
static int esp_netif_dhcpc_start(void *n){(void)n;return dhcp_step();}
#define ESP_FAIL -1
#define ESP_ERR_INVALID_STATE 3
#define ESP_ERR_NO_MEM 0x101
#define ESP_NETIF_DNS_MAIN 0
#define ERR_OK 0
#define ERR_IF -1
#define portMAX_DELAY 0
#define pdMS_TO_TICKS(x) (x)
static struct netif *esp_netif_get_netif_impl(void *n){(void)n;return mode==3?NULL:&interface;}
static int esp_netif_get_ip_info(void *n,esp_netif_ip_info_t *out){(void)n;out->ip.addr=1;return mode==5?ESP_FAIL:ESP_OK;}
static int esp_netif_set_dns_info(void *n,int slot,esp_netif_dns_info_t *in){
    (void)n;assert(slot==ESP_NETIF_DNS_MAIN&&in->ip.u_addr.ip4.addr);
    dns_addr=in->ip.u_addr.ip4.addr;return dhcp_step();
}
static int esp_netif_get_dns_info(void *n,int slot,esp_netif_dns_info_t *out){(void)n;(void)slot;out->ip.u_addr.ip4.addr=2;return mode==6?ESP_FAIL:ESP_OK;}
static int esp_netif_get_mac(void *n,uint8_t *mac){(void)n;memset(mac,0,6);if(mode==13)memcpy(mac,neighbor.addr,6);return mode==11?ESP_FAIL:ESP_OK;}
static bool esp_netif_is_netif_up(void *n){(void)n;return mode!=12;}
static err_t etharp_request(struct netif *n,ip4_addr_t *ip){(void)n;(void)ip;sends++;return mode==1?ERR_IF:ERR_OK;}
static int etharp_find_addr(struct netif *n,ip4_addr_t *ip,struct eth_addr **mac,const ip4_addr_t **found){
    (void)n;*mac=&neighbor;*found=ip;return (mode==4||mode==13)?0:-1;
}
static err_t tcpip_try_callback(void (*fn)(void *),void *arg){if(mode==2)return ERR_IF;fn(arg);return ERR_OK;}
static void xSemaphoreGive(int l){(void)l;}
static void xSemaphoreTake(int l,int t){(void)l;(void)t;}
static unsigned link_count;
static unsigned job_runner_link_generation(void){return link_count;}
static void vTaskDelay(unsigned ticks){(void)ticks;if(mode==9)link_count++;}
static void vTaskDelete(void *task){(void)task;}
'''
cases = r'''
static esp_err_t set_static(const struct config *value){(void)value;applied++;if(mode==10)link_count++;return mode==8&&applied==2?ESP_ERR_INVALID_STATE:ESP_OK;}
static esp_err_t save(const struct config *value,int *restore_error){(void)value;saved++;return (mode==7||mode==8)?ESP_FAIL:ESP_OK;}
'''
boot_stubs = r'''
#define xSemaphoreCreateMutex() 1
#define xSemaphoreCreateBinary() 2
#define configASSERT assert
#define NVS_READONLY 1
#define ntohl(x) (x)
typedef int nvs_handle_t;
static struct config stored;
static int nvs_open(const char *name,int flags,int *h){*h=1;return ESP_OK;}
static int nvs_get_blob(int h,const char *key,void *out,size_t *size){
    assert(*size==sizeof(stored));memcpy(out,&stored,*size);return ESP_OK;
}
static void nvs_close(int h){}
static int validate_static_ip(uint32_t ip,uint32_t mask,uint32_t gw,uint32_t dns){return ip!=3;}
'''
main = r'''
int main(void){
    want_static=true;
    stored=(struct config){.version=1,.ip=3,.dns=42};
    for(fail_at=1;fail_at<=3;fail_at++){
        step=0;state=error=rollback_state=0;
        net_config_init(&interface);
        assert(!static_mode&&state==6&&error==ESP_FAIL&&rollback_state==1);
        assert(step==fail_at+3&&dns_addr==0&&stored.dns==42&&saved==0);
    }
    fail_at=step=0;
    net_config_init(&interface);
    assert(static_mode&&step==3&&dns_addr==42);
    static_mode=false;step=0;stored.ip=0;
    net_config_init(&interface);
    assert(!static_mode&&!step);
    puts("PASS: boot restores saved static address, re-arms DHCP on each restore failure and preserves NVS");

    struct config cfg={.ip=3,.dns=42};
    assert(apply_static(&cfg)==ESP_OK&&step==3&&dns_addr==42);
    cfg.dns=0;step=0;already_stopped=true;
    assert(apply_static(&cfg)==ESP_OK&&step==2&&dns_addr==0);
    want_static=already_stopped=false;
    puts("PASS: static IP with explicit DNS then blank DNS");
    for(mode=0;mode<7;mode++){
        sends=applied=saved=0;
        candidate.ip=3;
        task_id=1;busy=true;state=1;static_mode=mode==6;error=0;
        worker(NULL);
        assert(!busy&&task_id==1);
        if(mode==0)assert(state==2&&sends==3&&applied==1&&saved==1);
        else {
            assert(applied==0&&saved==0&&static_mode==(mode==6));
            if(mode>=5)assert(sends==0);
            if(mode==4)assert(state==4&&strcmp(conflict_mac,"04:00:00:00:00:01")==0);
            else assert(state==6&&error==ESP_FAIL);
        }
    }
    mode=13;
    sends=applied=saved=0;
    conflict_mac[0]=0;
    busy=true;
    worker(NULL);
    assert(!busy&&state==2&&error==ESP_OK&&conflict_mac[0]==0);
    assert(sends==3&&applied==1&&saved==1);
    mode=11;
    sends=applied=saved=0;
    busy=true;
    worker(NULL);
    assert(!busy&&state==6&&error==ESP_FAIL&&rollback_state==0);
    assert(sends==0&&applied==0&&saved==0);
    mode=12;
    busy=true;
    worker(NULL);
    assert(!busy&&state==6&&error==ESP_ERR_INVALID_STATE&&rollback_state==0);
    assert(sends==0&&applied==0&&saved==0);
    for(mode=7;mode<=8;mode++){
        candidate.ip=3;
        applied=saved=0;
        static_mode=busy=true;
        worker(NULL);
        assert(state==6&&error==ESP_FAIL&&applied==2&&saved==1);
        assert(rollback_state==(mode==7?1:2));
        assert(mode_unknown==(mode==8));
        assert(rollback_error==(mode==7?ESP_OK:ESP_ERR_INVALID_STATE));
    }
    for(fail_at=0;fail_at<=3;fail_at++){
        step=0;
        assert(set_dhcp()==(fail_at?ESP_FAIL:ESP_OK));
        assert(step==(fail_at?fail_at:3));
    }
    want_dhcp=true;
    already_stopped=true;
    candidate=(struct config){.version=1};
    for(unsigned scenario=0;scenario<3;scenario++){
        mode=scenario==2?12:0;
        static_mode=busy=true;
        applied=saved=step=0;
        dns_addr=2;
        fail_at=scenario==1?3:0;
        worker(NULL);
        assert(step==3&&!busy);
        if(scenario!=1)assert(state==2&&error==ESP_OK&&saved==1&&applied==0&&!static_mode&&dns_addr==0);
        else assert(state==6&&error==ESP_FAIL&&saved==0&&applied==1&&static_mode&&rollback_state==1);
    }
    puts("PASS: restore DHCP with link up or down clears static DNS before any lease");
    puts("PASS: restore DHCP from static mode with link up or down, save success and roll back on DHCP startup failure");
    puts("PASS: static address precheck ignores the interface MAC and blocks on a different MAC, send failure, queue failure, missing or down interface, unreadable MAC or unavailable rollback configuration");
}
'''
with tempfile.TemporaryDirectory() as tmp:
    unit = Path(tmp) / 'test.c'
    binary = Path(tmp) / 'test'
    unit.write_text(stubs + precheck + static_impl + cases + dhcp + worker + boot_stubs + boot + main)
    subprocess.run(['cc', '-std=c11', '-Wall', '-Wextra', '-Werror', '-Wno-unused-parameter',
                    '-fsanitize=address,undefined', unit, '-o', binary], check=True)
    subprocess.run([binary], check=True)

# Exercise the actual dispatcher adapter, task start, worker and JSON status together.
# Only RTOS scheduling, persistence and the network driver are simulated.
import json
import sys
root = Path(__file__).resolve().parents[1]
sdk = Path(sys.argv[1]) if len(sys.argv)>1 else Path.home()/'esp/esp-idf'
cjson = sdk/'components/json/cJSON'
adapter = r'''
#include "config_command.h"
#include "ip_validation.h"
#ifndef ntohl
#define ntohl(v) __builtin_bswap32(v)
#endif
#define pdPASS 1
static void (*pending)(void *);
static bool reject_task;
static int xTaskCreate(void (*fn)(void *),const char *name,int stack,void *arg,int prio,void *handle){
 assert(!pending);if(reject_task){reject_task=false;return 0;}pending=fn;return pdPASS;
}
static bool admission;
void tools_admission_enter(void){assert(!admission);admission=true;}
void tools_admission_leave(void){assert(admission);admission=false;}
bool tools_busy(void){assert(admission);return busy;}
bool hotspot_blocks_scan(void){return false;}
'''
driver = r'''
int main(void){
 char input[512], out[256];
 lock=1;reply=2;task_id=UINT32_MAX-1;
 while(fgets(input,sizeof(input),stdin)){
  if(input[0]=='#'){reject_task=true;continue;}
  if(input[0]=='!'){
   assert(pending&&busy&&!admission);
   mode=atoi(input+1);
   void (*run)(void *)=pending;pending=NULL;
   run(NULL);assert(!busy);continue;
  }
  cJSON *request=cJSON_Parse(input);assert(request);
  int rc=config_command(request,out,sizeof(out));cJSON_Delete(request);
  assert(!admission);
  printf("[%d,%s,%u,%u]\n",rc,out,applied,saved);
 }
 assert(!pending);
}
'''
with tempfile.TemporaryDirectory() as tmp:
    folder=Path(tmp)
    (folder/'esp_netif.h').write_text('#pragma once\n#include <stdbool.h>\ntypedef void esp_netif_t;\n')
    unit=folder/'flow.c'
    unit.write_text('#include <stdlib.h>\n'+stubs+precheck+cases+dhcp+worker+adapter+
                    source[source.index('bool net_config_busy'):]+driver)
    binary=folder/'flow'
    subprocess.run(['cc','-std=c11','-Wno-deprecated-declarations','-fsanitize=address,undefined',
        '-I',folder,'-I',root/'main','-I',cjson,unit,root/'main/config_command.c',
        root/'main/ip_validation.c',cjson/'cJSON.c','-lm','-o',binary],check=True)
    static=dict(mode='static',link_generation=0,ip='192.168.11.230',mask='255.255.255.0',gw='192.168.11.1')
    def task(mode,n):
        return dict(mode=mode,task=n)
    last=2**32-1
    requests=[dict(static,gw='192.168.12.1'),static,dict(mode='dhcp'),task('cancel',last),
              '!0',task('read',last),static,task('cancel',last),'!4',task('read',0),
              static,task('cancel',0),'!0',task('read',1),dict(mode='dhcp'),'!0',task('read',2),static,'!9',task('read',3),static,dict(static,link_generation=-1),
              dict(static,link_generation=3),'!10',task('read',4),
              '#',dict(mode='dhcp'),task('read',5),dict(mode='dhcp'),'!0',task('read',6)]
    stream=''.join((v if isinstance(v,str) else json.dumps(v))+'\n' for v in requests)
    result=subprocess.run([binary],input=stream,capture_output=True,text=True,check=True)
    rows=[json.loads(line) for line in result.stdout.splitlines()]
    assert [row[0] for row in rows]==[1,0,3,0,0,0,1,0,0,1,0,0,0,0,0,1,1,0,0,5,0,0,0],rows
    assert rows[1][1]['task']==last and rows[4][1]['state']==3 and rows[4][2:]==[0,0]
    assert rows[5][1]['task']==0 and rows[7][1]['state']==4 and rows[7][2:]==[0,0]
    assert rows[7][1]['conflict']=='04:00:00:00:00:01'
    assert rows[10][1]==dict(task=1,state=2,error=0,rollback=0,rollback_error=0,static=True,conflict='')
    assert rows[10][2:]==[1,1] and rows[12][2:]==[1,2]
    assert rows[12][1]['state']==2 and rows[12][1]['static'] is False
    assert rows[14][1]['state']==3 and rows[14][2:]==[1,2]
    assert rows[15][1]['error']=='link_changed'
    assert rows[18][1]['state']==6 and rows[18][1]['rollback']==1 and rows[18][2:]==[2,2]
    assert rows[19][1]['error']=='task_start_failed'
    assert rows[20][1]['state']==6 and rows[20][1]['error']==0x101 and rows[20][1]['rollback']==0
    assert rows[20][2:]==rows[18][2:]
    assert rows[21][1]['task']==6 and rows[22][1]['state']==2
    print('PASS: failed task creation reports no memory, performs no writes and allows the next command')
    print('PASS: stale static configuration rejected and link change during precheck prevents persistence')
    print('PASS: set_ip JSON through real worker, cancellation, wraparound, stale task rejection, conflict, static and DHCP receipts')

# Use the actual persistence, startup, static, DHCP and task functions together.
with tempfile.TemporaryDirectory() as tmp:
    folder=Path(tmp)
    (folder/'esp_netif.h').write_text('#pragma once\n#include <stdbool.h>\ntypedef void esp_netif_t;\n')
    (folder/'network_impl.inc').write_text(source[source.index('static esp_err_t save'):])
    live_stubs=stubs.replace('static uint32_t dns_addr;', 'static uint32_t dns_addr; static esp_netif_ip_info_t live;')
    live_stubs=live_stubs.replace('assert(out->ip.addr==(want_static&&step==1?3u:0u));','live=*out;')
    live_stubs=live_stubs.replace('out->ip.addr=1;', '*out=live;').replace('out->ip.u_addr.ip4.addr=2;', 'out->ip.u_addr.ip4.addr=dns_addr;')
    unit=folder/'reboot.c'
    unit.write_text(live_stubs+precheck+adapter+(root/'tests/config_reboot_test.c').read_text())
    binary=folder/'reboot'
    subprocess.run(['cc','-std=c11','-Wno-deprecated-declarations','-fsanitize=address,undefined',
        '-I',folder,'-I',root/'main','-I',cjson,unit,root/'main/ip_validation.c',cjson/'cJSON.c','-lm','-o',binary],check=True)
    subprocess.run([binary],check=True)
