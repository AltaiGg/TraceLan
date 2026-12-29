"""Check the production TCP and ARP result serializers at every capacity boundary."""
from pathlib import Path
import subprocess
import tempfile

source = (Path(__file__).resolve().parents[1] / 'main/port_scan.c').read_text()
serializer = source[source.index('int port_scan_json('):source.index('void identify_append_tcp(')]
adapter = r'''
#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#define portMAX_DELAY 0
static int lock, state=2, held;
static unsigned progress=5, count=5, task_id=1, link_at_start, link_generation;
static unsigned job_runner_link_generation(void) { return link_generation; }
static unsigned ports[5]={22,80,443,8080,65535}, results[5]={1,2,3,4,5};
static int errors[5]={0,111,104,110,0}, elapsed_ms[5]={1,20,300,4000,50};
static long long started, duration=500;
static bool running;
static long long esp_timer_get_time(void) { return 0; }
static void xSemaphoreTake(int semaphore, int wait) { assert(!held); held=1; }
static void xSemaphoreGive(int semaphore) { assert(held); held=0; }
'''
scenario = r'''
int main(void) {
    char expected[513], actual[513];
    int length=port_scan_json(expected,sizeof expected,0);
    assert(length>0 && length==(int)strlen(expected));
    assert(strstr(expected,"\"next\":5") && strstr(expected,"\"port\":65535"));
    for(int capacity=1;capacity<=(int)sizeof actual;capacity++){
        memset(actual,'~',sizeof actual);
        int result=port_scan_json(actual,capacity,0);
        if(capacity<=length) assert(result==-1 && actual[0]==0);
        else assert(result==length && !strcmp(expected,actual));
        for(int offset=capacity;offset<(int)sizeof actual;offset++) assert(actual[offset]=='~');
        assert(!held);
    }
    assert(port_scan_json(NULL,0,0)==-1);
    assert(port_scan_json(actual,sizeof actual,10)>0 && strstr(actual,"\"rows\":[]"));
    ++link_generation;
    assert(port_scan_json(actual,sizeof actual,4)>0 && strstr(actual,"\"network_changed\":true"));
    assert(strstr(actual,"\"rows\":[]") && strstr(actual,"\"state\":4"));
    puts("PASS: TCP page rejects short buffers, preserves canaries, and writes complete JSON at exact fit");
}
'''
def check_page(source_code, fixture, checks):
    with tempfile.TemporaryDirectory() as temp:
        unit = Path(temp) / 'page.c'
        binary = Path(temp) / 'page'
        unit.write_text(fixture + source_code + checks)
        subprocess.run(['cc', '-std=c11', '-fsanitize=address,undefined',
                        unit, '-o', binary], check=True)
        subprocess.run([binary], check=True)


check_page(serializer, adapter, scenario)

arp_source = (Path(__file__).resolve().parents[1] / 'main/arp_scan.c').read_text()
arp_serializer = arp_source[arp_source.index('int arp_scan_json('):arp_source.index('bool arp_scan_running(')]
arp_adapter = adapter[:adapter.index('static unsigned progress')] + r"""
#include <stdint.h>
#define IPSTR "%u.%u.%u.%u"
#define IP2STR(ip) 192U,168U,123U,(unsigned)((ip)->addr)
typedef struct {uint32_t addr;} esp_ip4_addr_t;
static unsigned progress=3, total=3, count=3, task_id=1;
static int error;
#define ENETDOWN 50
static unsigned link_at_start, link_generation;
static unsigned job_runner_link_generation(void) { return link_generation; }
static struct {uint32_t ip; unsigned char mac[6];} rows[3]={
    {1,{0,1,2,3,4,5}}, {2,{6,7,8,9,10,11}}, {254,{12,13,14,15,16,17}}
};
""" + adapter[adapter.index('static long long started'):]
arp_base = scenario[:scenario.index("    ++link_generation;")] + scenario[scenario.index('    puts("PASS:'): ]
arp_scenario = arp_base.replace('port_scan_json','arp_scan_json').replace('TCP page','ARP page')
arp_scenario = arp_scenario.replace(r'next\":5',r'next\":3').replace(r'\"port\":65535','192.168.123.254')
arp_checks = arp_scenario.replace('    puts(', r'''    ++link_generation;
    assert(arp_scan_json(actual,sizeof actual,2)>0 && strstr(actual,"\"network_changed\":true"));
    assert(strstr(actual,"\"count\":0") && strstr(actual,"\"rows\":[]"));
    puts(''',1)
check_page(arp_serializer, arp_adapter, arp_checks)

batch_source = (Path(__file__).resolve().parents[1] / 'main/batch_ping.c').read_text()
batch_adapter = arp_adapter.replace('unsigned char mac[6]', 'unsigned ms').replace(
    '{1,{0,1,2,3,4,5}}, {2,{6,7,8,9,10,11}}, {254,{12,13,14,15,16,17}}',
    '{1,0}, {2,5}, {254,1000}').replace('static bool running;', 'static bool busy, limited;')
check_page(batch_source[batch_source.index('int batch_ping_json('):], batch_adapter,
           arp_scenario.replace('arp_scan_json', 'batch_ping_json').replace('ARP page', 'Batch Ping page'))

terminal_adapter = (adapter[:adapter.index('static unsigned progress')] +
                    adapter[adapter.index('static void xSemaphoreTake'):]) + r"""
#include <stdint.h>
#define RX_SIZE 256
static int error;
static uint32_t session_id=1, begin=UINT32_MAX-3, end=UINT32_MAX;
static uint8_t rx[RX_SIZE]={[252]=0x0a,[253]=0x80,[254]=0xff};
"""
for terminal in ('telnet', 'ssh_terminal'):
    terminal_source = (Path(__file__).resolve().parents[1] / f'main/{terminal}.c').read_text()
    terminal_scenario = arp_scenario.replace('arp_scan_json', f'{terminal}_json').replace(
        r'next\":3', r'next\":4294967295').replace('192.168.123.254', '0a80ff').replace(
        'sizeof actual,10', 'sizeof actual,UINT32_MAX').replace(r'\"rows\":[]', r'\"hex\":\"\"').replace('ARP page', terminal)
    fixture = terminal_adapter + ('static char fingerprint[]="host-key";\n' if terminal == 'ssh_terminal' else '')
    check_page(terminal_source[terminal_source.index(f'int {terminal}_json('):], fixture, terminal_scenario)
