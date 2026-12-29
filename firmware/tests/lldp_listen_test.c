#include "lldp_listen.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
static void(*task)(void*);static int64_t now;static int enable_error,restore_failures,enables,restores;static bool cancel_early,other_busy,hotspot,task_fail;
int esp_eth_ioctl(esp_eth_handle_t h,int cmd,void *value){(void)h;(void)cmd;if(*(bool*)value){enables++;return enable_error;}restores++;assert(lldp_listen_running());if(restore_failures){restore_failures--;return -1;}return 0;}
const char *esp_err_to_name(int e){(void)e;return "test";}
int64_t esp_timer_get_time(void){return now;}
int xTaskCreate(void(*f)(void*),const char*n,unsigned s,void*a,unsigned p,void*h){(void)n;(void)s;(void)a;(void)p;(void)h;task=f;return task_fail?0:1;}
void vTaskDelay(unsigned ms){now+=(int64_t)ms*1000;if(cancel_early&&now>=1000000)lldp_listen_cancel();}
void vTaskDelete(void *p){(void)p;}
void tools_admission_enter(void){}void tools_admission_leave(void){}
bool tools_busy(void){return other_busy||lldp_listen_running();}bool hotspot_blocks_scan(void){return hotspot;}
void lldp_monitor_clear(void){}
static void reset(void){now=0;enable_error=restore_failures=enables=restores=0;cancel_early=other_busy=hotspot=task_fail=false;}
int main(void){
 lldp_listen_init((void*)1);reset();assert(lldp_listen_start()==0);assert(lldp_listen_start()==2);task(NULL);assert(now==30000000&&enables==1&&restores==1&&!lldp_listen_running());
 reset();cancel_early=true;assert(lldp_listen_start()==0);task(NULL);assert(now==1000000&&!lldp_listen_running());
 reset();enable_error=-7;restore_failures=2;assert(lldp_listen_start()==0);task(NULL);assert(restores==3&&now==2000000&&lldp_listen_error()==-7&&!lldp_listen_running());
 reset();other_busy=true;assert(lldp_listen_start()==2);other_busy=false;hotspot=true;assert(lldp_listen_start()==2);hotspot=false;task_fail=true;assert(lldp_listen_start()==3&&!lldp_listen_running());
 puts("PASS: production listener timeout/cancel, enable failure, restore retries keep busy, admission and task allocation failure; simulated driver only");
}
