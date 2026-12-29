"""Exercise the production identify command and all four production evidence readers."""
from pathlib import Path
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parents[1]
cjson = Path(sys.argv[1]) / 'components/json/cJSON'
source = (root / 'main/identify_command.c').read_text()
source = source.replace('#include "job_runner.h"', 'unsigned job_runner_link_generation(void);')
source = source.replace('#include "lwip/inet.h"\n#include "lwip/sockets.h"', '#include <arpa/inet.h>')
main_source = (root / 'main/main.c').read_text()
address_handlers = main_source[main_source.index('static void on_eth_ip('):main_source.index('static void on_eth_disconnect(')]
event_fixture = r"""
typedef void *esp_event_base_t;
typedef struct { bool ip_changed; void *esp_netif; } ip_event_got_ip_t;
static int adapter;
static void *eth_netif = &adapter;
#define ESP_LOGI(...)
#define IPSTR ""
#define ESP_ERROR_CHECK(...)
"""
dispatcher = (root / 'main/probe_dispatch.c').read_text()
dispatch = dispatcher[dispatcher.index('int probe_dispatch('):dispatcher.index(' if(request->command==0x18)')]
dispatch += 'return -1;\n' + dispatcher[dispatcher.index('\nreply:'):]
dispatch_adapter = r"""
#include <string.h>
#include "probe_json.h"
#include "probe_frame.h"
#define ESP_OK 0
typedef struct { struct { uint32_t addr; } ip; } esp_netif_ip_info_t;
static int network = 1;
static bool ready = true;
static bool has_address = true;
static bool esp_netif_is_netif_up(int value) { return value && ready; }
static int esp_netif_get_ip_info(int value, esp_netif_ip_info_t *info) {
    info->ip.addr = value && has_address;
    return ESP_OK;
}
static uint8_t access_history_json(double count, char *out, size_t capacity) { return 1; }
"""
fixture = r'''
#include <assert.h>
#include <stdio.h>
#include <stdbool.h>
#include <string.h>
static unsigned generation;
unsigned job_runner_link_generation(void) { return generation; }
void set_arp(void);
void set_tcp(void);
void set_http(void);
void set_snmp(void);
void invalidate_snmp(void);
static unsigned run(const char *request, char *out, size_t size) {
    cJSON *input = cJSON_Parse(request);
    assert(input);
    unsigned status = identify_command(input, out, size);
    cJSON_Delete(input);
    return status;
}
static unsigned response_status(bool connected, const char *request) {
    uint8_t in[128], out[1006];
    int size = probe_frame_encode(0x13, 251, 0, false, (const uint8_t *)request, strlen(request), in, sizeof in);
    struct probe_frame decoded;
    assert(size > 0 && probe_frame_decode(in, size, false, &decoded)==0);
    int length=probe_dispatch(&decoded, connected, out, sizeof out);
    assert(length>0 && probe_frame_decode(out, length, true, &decoded)==0);
    assert(decoded.command==0x13 && decoded.sequence==251);
    return decoded.status;
}
int main(void) {
    char out[1000];
    assert(response_status(false,"{\"ip\":\"192.168.1.1\"}")==4);
    ready=false;
    assert(response_status(true,"{\"ip\":\"192.168.1.1\"}")==3);
    ready=true; has_address=false;
    assert(response_status(true,"{\"ip\":\"192.168.1.1\"}")==3);
    has_address=true;
    assert(response_status(true,"{\"ip\":\"192.168.1.1\"}")==0);
    assert(response_status(true,"{\"ip\":\"bad\"}")==1);

    set_arp(); set_tcp(); set_http(); set_snmp();
    assert(run("{\"ip\":\"192.168.1.1\"}",out,sizeof out)==0);
    assert(strstr(out,"00:01:02:03:04:05") && strstr(out,"[554]") &&
           strstr(out,"Camera") && strstr(out,"Model"));
    assert(run("{\"ip\":\"192.168.1.2\"}",out,sizeof out)==0);
    assert(strstr(out,"\"evidence\":{}"));
    assert(run("{\"ip\":\"127.0.0.1\"}",out,sizeof out)==1);
    assert(run("{\"ip\":\"192.168.1\"}",out,sizeof out)==1);
    assert(run("{\"ip\":\"192.168.1.1\",\"other\":1}",out,sizeof out)==1);
    assert(run("{\"ip\":\"192.168.1.1\"}",out,16)==5);
    invalidate_snmp();
    assert(run("{\"ip\":\"192.168.1.1\"}",out,sizeof out)==0);
    assert(!strstr(out,"\"sys_descr\"") && strstr(out,"Camera"));
    ++generation;
    assert(run("{\"ip\":\"192.168.1.1\"}",out,sizeof out)==0 && strstr(out,"\"evidence\":{}"));
    set_arp(); set_tcp(); set_http(); set_snmp();
    ip_event_got_ip_t event = {.esp_netif=eth_netif};
    on_eth_ip(NULL,NULL,0,&event);
    assert(run("{\"ip\":\"192.168.1.1\"}",out,sizeof out)==0 && strstr(out,"Camera"));
    event.ip_changed=true;
    on_eth_ip(NULL,NULL,0,&event);
    assert(run("{\"ip\":\"192.168.1.1\"}",out,sizeof out)==0 && strstr(out,"\"evidence\":{}"));
    set_arp(); set_tcp(); set_http(); set_snmp();
    on_eth_lost_ip(NULL,NULL,0,&event);
    assert(run("{\"ip\":\"192.168.1.1\"}",out,sizeof out)==0 && strstr(out,"\"evidence\":{}"));

    set_arp(); set_tcp(); set_http(); set_snmp();
    identify_invalidate_observations();
    assert(run("{\"ip\":\"192.168.1.1\"}",out,sizeof out)==0 && strstr(out,"\"evidence\":{}"));
    puts("PASS: identify validates IPv4, bundles recorded evidence, rejects stale observations and truncated SNMP evidence");
}
'''
fixtures = {
    'arp': ('arp_scan', """
static unsigned count=1;
static struct {uint32_t ip; unsigned char mac[6];} rows[1]={{0,{0,1,2,3,4,5}}};
""", 'rows[0].ip=address;'),
    'tcp': ('port_scan', """
static uint32_t target;
static unsigned progress=2;
static uint16_t ports[]={554,443};
static uint8_t results[]={1,3};
""", 'target=address;'),
    'http': ('http_probe', """
static bool running;
static int status=200;
static char host[]="192.168.1.1", title[]="Camera", server[]="";
""", ''),
    'snmp': ('snmp_client', """
#include "snmp_codec.h"
static uint8_t target[4];
static unsigned row_count=1;
static struct snmp_value rows[]={{.oid="1.3.6.1.2.1.1.1.0",.value="Model",.type=4}};
void invalidate_snmp(void){ rows[0].truncated=true; }
""", 'memcpy(target,&address,sizeof target); rows[0].truncated=false;'),
}
adapter = r"""
#include "identify_command.h"
#include <arpa/inet.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#define portMAX_DELAY 0
static int lock, state=2;
static unsigned link_at_start, observation_session;
unsigned job_runner_link_generation(void);
static void xSemaphoreTake(int mutex,int wait){}
static void xSemaphoreGive(int mutex){}
"""
with tempfile.TemporaryDirectory() as temp:
    unit = Path(temp) / 'identify.c'
    binary = Path(temp) / 'identify'
    unit.write_text(source + event_fixture + address_handlers + dispatch_adapter + dispatch + fixture)
    units = [unit]
    for kind, (module, state, setup) in fixtures.items():
        implementation = (root / f'main/{module}.c').read_text()
        accessor = implementation[implementation.index(f'void identify_append_{kind}('):]
        unit = Path(temp) / (kind + '.c')
        unit.write_text(adapter + state + accessor + f"""
void set_{kind}(void){{
    const uint32_t address=htonl(0xc0a80101);
    (void)address;
    link_at_start=job_runner_link_generation();
    observation_session=identify_session();
    {setup}
}}
""")
        units.append(unit)
    subprocess.run(['cc', '-std=c11', '-fsanitize=address,undefined', '-Wno-deprecated-declarations', '-I', root / 'main',
                    '-I', cjson, *units, root / 'main/probe_json.c', root / 'main/probe_frame.c',
                    cjson / 'cJSON.c', '-lm', '-o', binary], check=True)
    subprocess.run([binary], check=True)
