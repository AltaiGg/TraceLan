#include "config_command.h"
#include "net_config.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static int locked,starts,busy,stops;
void tools_admission_enter(void){assert(!locked);locked=1;}
void tools_admission_leave(void){assert(locked);locked=0;}
bool tools_busy(void){return busy;}
bool hotspot_blocks_scan(void){return false;}
int net_config_start_checked(const uint8_t v[16],bool dhcp,const unsigned *expected_link){
 assert(!expected_link);
 assert(locked);starts++;
 uint8_t expected[16]={192,168,11,230,255,255,255,0,192,168,11,1};
 if(dhcp)memset(expected,0,16);
 assert(!memcmp(v,expected,16));return 0;
}
int net_config_json(char *out,int n){assert(locked);return snprintf(out,n,"{\"task\":7}");}
int net_config_task_json(unsigned task,bool cancel,char *out,int n){
 if(task!=7)return -1;
 stops+=cancel;return net_config_json(out,n);
}
static int run(const char *s){
 cJSON *obj=cJSON_Parse(s);assert(obj);char out[256];
 int status=config_command(obj,out,sizeof out);assert(!locked);
 if(!status)assert(!strcmp(out,"{\"task\":7}"));
 cJSON_Delete(obj);return status;
}
int main(void){
 assert(run("{\"mode\":\"static\",\"ip\":\"192.168.11.230\",\"mask\":\"255.255.255.0\",\"gw\":\"192.168.11.1\"}")==0);
 assert(run("{\"mode\":\"dhcp\"}")==0);
 busy=1;assert(run("{\"mode\":\"dhcp\"}")==3);
 assert(run("{\"mode\":\"dhcp\",\"ip\":0}")==1);
 assert(run("{\"mode\":\"static\",\"ip\":\"01.2.3.4\",\"mask\":\"255.255.255.0\"}")==1);
 assert(run("{\"mode\":\"cancel\",\"task\":7.5}")==1);
 assert(run("{\"mode\":\"cancel\",\"task\":6}")==1);
 assert(run("{\"mode\":\"read\",\"task\":7}")==0);
 assert(run("{\"mode\":\"cancel\",\"task\":7}")==0);
 assert(starts==2&&stops==1);
 puts("PASS: unified set_ip byte order, optional DNS, admission, task checks and invalid requests");
}
