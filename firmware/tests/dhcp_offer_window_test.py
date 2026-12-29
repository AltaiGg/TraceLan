"""Run the production Offer receiver with controlled time and decoding."""
from pathlib import Path
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parents[1]
source = (root / 'main/dhcp_probe.c').read_text()
receiver = source[source.index('static bool accepts_offer'):]
cjson = Path(sys.argv[1]) / 'components/json/cJSON'
stubs = r'''
#include "dhcp_probe_packets.h"
#include "read_snapshot.h"
#include "cJSON.h"
#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#define portMAX_DELAY 0
static int admission, starts, rc;
static void tools_admission_enter(void){assert(!admission);admission=1;}
static void tools_admission_leave(void){assert(admission);admission=0;}
static int dhcp_probe_start(void){assert(admission);starts++;return rc;}
static int lock=1, parsed, advance;
static int64_t now, offer_deadline_us;
static bool busy=true,cancel,limited;
static unsigned count,task_id=1,state=2,revision;
static int error;
static uint32_t transaction=1;
static uint8_t mac[6];
static struct dhcp_offer offers[8];
static void xSemaphoreTake(int l,int ticks){(void)l;(void)ticks;}
static void xSemaphoreGive(int l){(void)l;}
static int64_t esp_timer_get_time(void){return now;}
static int dhcp_offer_frame(const uint8_t *frame,size_t length,uint32_t id,const uint8_t address[6],struct dhcp_offer *offer){
    (void)address;assert(id==transaction);
    parsed++;now+=advance;memset(offer,0,sizeof(*offer));offer->server[3]=length ? 1 : parsed;
    if(length)offer->source_mac[5]=frame[0];
    return 0;
}
'''
cases = r'''
static int request(const char *text){
 char data[512];cJSON *obj=cJSON_Parse(text);assert(obj);
 int status=dhcp_probe_command(obj,data,sizeof(data));cJSON_Delete(obj);
 assert(!admission);
 if(!status){obj=cJSON_Parse(data);assert(obj&&cJSON_GetObjectItem(obj,"task")->valuedouble==task_id);cJSON_Delete(obj);}
 return status;
}
int main(void){
    dhcp_probe_receive(NULL,0);
    assert(parsed==0&&count==0);
    offer_deadline_us=10;now=9;
    dhcp_probe_receive(NULL,0);assert(parsed==1&&count==1);
    now=10;
    dhcp_probe_receive(NULL,0);assert(parsed==1&&count==1);
    now=9;advance=1;
    dhcp_probe_receive(NULL,0);assert(parsed==2&&count==1);
    now=9;cancel=true;
    dhcp_probe_receive(NULL,0);assert(parsed==2&&count==1);
    cancel=false;advance=0;
    const uint8_t first=1, second=2;
    dhcp_probe_receive(&first,1);
    dhcp_probe_receive(&second,1);
    dhcp_probe_receive(&first,1);
    assert(count==3&&offers[1].source_mac[5]==1&&offers[2].source_mac[5]==2);
    assert(revision==3);
    offers[1].gateway[3]=42;
    dhcp_probe_receive(&first,1);
    assert(revision==4&&count==3&&offers[1].gateway[3]==0);
    dhcp_probe_receive(&first,1);assert(revision==4);
    char value[READ_SNAPSHOT_CAPACITY];
    struct dhcp_offer *offer=&offers[2];
    memset(offer,255,sizeof(*offer));
    memcpy(offer->source_mac,(const uint8_t[]){2,9,8,7,6,5},6);
    task_id=UINT32_MAX;
    limited=true;
    int size=dhcp_probe_json(2,value,sizeof(value));
    assert(size>0&&(size_t)size<sizeof(value)&&(size_t)size==strlen(value));
    cJSON *page=cJSON_Parse(value);
    assert(page);
    assert(strcmp(cJSON_GetObjectItem(page,"source_mac")->valuestring,"02:09:08:07:06:05")==0);
    assert(strcmp(cJSON_GetObjectItem(page,"gateway")->valuestring,"255.255.255.255")==0);
    assert(cJSON_GetObjectItem(page,"lease_seconds")->valuedouble==UINT32_MAX);
    assert(cJSON_GetArraySize(page)==14);
    assert(cJSON_GetObjectItem(page,"revision")->valuedouble==4);
    assert(cJSON_GetObjectItem(page,"index")->valuedouble==2);
    cJSON_Delete(page);
    assert(dhcp_probe_json(7,value,sizeof(value))>0);
    page=cJSON_Parse(value);
    assert(page&&!cJSON_HasObjectItem(page,"source_mac"));
    cJSON_Delete(page);
    task_id=9;busy=true;cancel=false;state=1;
    assert(request("{}")==0);
    rc=2;assert(request("{}")==3);
    assert(request("{\"op\":\"cancel\",\"task\":8}")==1&&!cancel);
    assert(request("{\"op\":\"read\",\"task\":9,\"index\":8}")==1);
    assert(request("{\"op\":\"read\",\"task\":9,\"index\":0.5}")==1);
    assert(request("{\"op\":\"read\",\"task\":9,\"index\":2}")==0);
    assert(request("{\"op\":\"cancel\",\"task\":9}")==0&&cancel&&starts==2);
    puts("PASS: DHCP Offer receiver rejects packets outside the collection window, preserves distinct sources, and serializes within the BLE limit");
}
'''
with tempfile.TemporaryDirectory() as tmp:
    unit = Path(tmp) / 'test.c'
    binary = Path(tmp) / 'test'
    unit.write_text(stubs + receiver + cases)
    subprocess.run(['cc', '-std=c11', '-Wall', '-Wextra', '-Werror', '-Wno-deprecated-declarations',
                    '-fsanitize=address,undefined', '-I', root / 'main', '-I', cjson,
                    unit, cjson / 'cJSON.c', '-lm', '-o', binary], check=True)
    subprocess.run([binary], check=True)
