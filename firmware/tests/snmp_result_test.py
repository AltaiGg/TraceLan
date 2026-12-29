"""Exercise SNMP target reset and allocation failure with the production serializer."""
from pathlib import Path
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parents[1]
sdk = Path(sys.argv[1])
cjson = sdk / 'components/json/cJSON'
source = (root / 'main/snmp_client.c').read_text()
implementation = source[source.index('int snmp_client_config('):source.index('void identify_append_snmp(')]
adapter = r'''
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <errno.h>
#include "cJSON.h"
#include "snmp_codec.h"

#define portMAX_DELAY 0
#define pdPASS 1
typedef struct { struct { int addr; } ip; } esp_netif_ip_info_t;
static int lock, eth, secret_timer, state=4, error=9, agent_error=3;
static int64_t started, duration=123;
static uint8_t target[4];
static unsigned oid_count=1, row_count=1, task_id, link_at_start, link_generation;
static unsigned job_runner_link_generation(void) { return link_generation; }
static bool disconnect_on_sample;
static unsigned observation_session;
static unsigned identify_session(void) { return 0; }
static bool busy, cancel, walk, limited=true;
static char community[65]="old", oid_input[1537], oids[8][192];
static struct snmp_value rows[64];

static void wipe(void *data, size_t length) { memset(data, 0, length); }
static void xSemaphoreTake(int mutex, int wait) {}
static void xSemaphoreGive(int mutex) {}
static int esp_timer_stop(int timer) { return 0; }
static int esp_timer_start_once(int timer, int64_t delay) { return 0; }
static int esp_timer_get_time(void) { return 0; }
static void esp_netif_get_ip_info(int net, esp_netif_ip_info_t *info) { info->ip.addr=1; if(disconnect_on_sample)++link_generation; }
static bool esp_netif_is_netif_up(int net) { return true; }
static void worker(void *arg) {}
static int xTaskCreate(void (*fn)(void *), const char *name, int stack,
                       void *arg, int priority, void *handle) { return 0; }
'''
scenario = r'''
int main(void) {
    const uint8_t ip[4]={192,168,1,1};
    char out[513];
    ++link_generation;
    assert(snmp_client_json(out, sizeof out, 1, 0)>0);
    assert(strstr(out, "\"network_changed\":true") && strstr(out, "\"count\":0"));
    assert(!strstr(out, "\"oid\"") && !strstr(out, "\"value\""));

    assert(snmp_client_config(ip, false)==0);
    assert(snmp_client_json(out, sizeof out, 0, 0)>0);
    assert(strstr(out, "\"state\":0") && strstr(out, "\"error\":0") &&
           strstr(out, "\"agent_error\":0") && strstr(out, "\"count\":0") &&
           strstr(out, "\"limited\":false") && strstr(out, "\"ms\":0"));

    const uint8_t oid[]="1.3.6.1.2.1.1.1.0";
    assert(snmp_client_community((const uint8_t *)"test", 4)==0);
    assert(snmp_client_oids(oid, sizeof oid-1)==0);
    disconnect_on_sample=true;
    assert(snmp_client_start()==1 && !busy && task_id==0);
    disconnect_on_sample=false;
    assert(snmp_client_start()==3 && !busy && !community[0]);
    assert(snmp_client_json(out, sizeof out, 0, 0)>0);
    cJSON *response = cJSON_Parse(out);
    assert(response);
    assert(cJSON_GetObjectItemCaseSensitive(response, "state")->valueint==4);
    assert(cJSON_GetObjectItemCaseSensitive(response, "error")->valueint==ENOMEM);
    assert(!strcmp(cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(response, "target")), "192.168.1.1"));
    cJSON_Delete(response);
    state=2; row_count=64; task_id=UINT32_MAX;
    struct snmp_value *value=&rows[63];
    strcpy(value->oid,"1.3");
    while (strlen(value->oid)+11<sizeof value->oid) strcat(value->oid,".4294967295");
    assert(strlen(value->oid)>180);
    memset(value->value,'a',254);
    value->type=4;
    value->hex=true;
    value->truncated=true;
    size_t total=0;
    for (unsigned part=0;part<4;part++) {
        assert(snmp_client_json(out,sizeof out,63,part)>0);
        response=cJSON_Parse(out);
        assert(response);
        assert(!strcmp(cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(response,"target")),"192.168.1.1"));
        assert(!strcmp(cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(response,"oid")),value->oid));
        const char *chunk=cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(response,"value"));
        assert(chunk);
        total+=strlen(chunk);
        assert(cJSON_GetObjectItemCaseSensitive(response,"next")->valueint==(part==3?64:63));
        assert(cJSON_GetObjectItemCaseSensitive(response,"part")->valueint==(part==3?0:(int)part+1));
        cJSON_Delete(response);
    }
    assert(total==254);
    puts("PASS: long SNMP OID and a full hex value retain the target in all 513-byte pages");
    puts("PASS: SNMP reconfiguration clears old result metadata and allocation failure reports ENOMEM");
}
'''
with tempfile.TemporaryDirectory() as temp:
    unit = Path(temp) / 'check.c'
    binary = Path(temp) / 'check'
    unit.write_text(adapter + implementation + scenario)
    subprocess.run(['cc', '-std=c11', '-Wno-deprecated-declarations',
                    '-I', root / 'main', '-I', cjson, unit, root / 'main/snmp_codec.c',
                    cjson / 'cJSON.c', '-lm', '-o', binary], check=True)
    subprocess.run([binary], check=True)
