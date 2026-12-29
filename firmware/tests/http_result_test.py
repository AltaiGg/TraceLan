"""Verify HTTP result ownership with the production serializer and start path."""
from pathlib import Path
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parents[1]
sdk = Path(sys.argv[1])
cjson = sdk / 'components/json/cJSON'
source = (root / 'main/http_probe.c').read_text()
start = source[source.index('int http_probe_config('):source.index('void http_probe_cancel(')]
serializer = source[source.index('int http_probe_json('):source.index('void identify_append_http(')]
adapter = r'''
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "cJSON.h"

#define portMAX_DELAY 0
#define pdPASS 1
#define ESP_ERR_NO_MEM 257
#define ESP_ERR_INVALID_STATE 259
typedef struct { struct { unsigned addr; } ip; } esp_netif_ip_info_t;
static int lock, eth, state, status, error, started, duration;
static bool running, cancel, tls, truncated;
static unsigned port, task_id, link_at_start, link_generation;
static unsigned job_runner_link_generation(void) { return link_generation; }
static bool disconnect_on_sample;
static unsigned observation_session;
static unsigned identify_session(void) { return 0; }
static char host[16], path[97], server[65], title[97], location[97];

static void xSemaphoreTake(int mutex, int wait) {}
static void xSemaphoreGive(int mutex) {}
static void esp_netif_get_ip_info(int net, esp_netif_ip_info_t *info) { info->ip.addr = 1; if(disconnect_on_sample)++link_generation; }
static bool esp_netif_is_netif_up(int net) { return true; }
static int esp_timer_get_time(void) { return 1000; }
static void worker(void *arg) {}
static int xTaskCreate(void (*callback)(void *), const char *name, int stack,
                       void *arg, int priority, void *handle) { return 0; }
'''
scenario = r'''
int main(void) {
    char out[512];
    state = 2; status = 200; duration = 13; truncated = true;
    strcpy(server, "OLD_SERVER"); strcpy(title, "OLD_TITLE"); strcpy(location, "OLD_LOCATION");
    assert(http_probe_json(out, sizeof out) > 0);
    assert(strstr(out, "OLD_SERVER") && strstr(out, "OLD_TITLE") && strstr(out, "OLD_LOCATION"));

    ++link_generation;
    assert(http_probe_json(out, sizeof out) > 0);
    assert(strstr(out, "\"state\":4") && strstr(out, "\"error\":259"));
    assert(strstr(out, "\"status\":0") && !strstr(out, "OLD_"));

    const uint8_t target[4] = {192, 168, 1, 2};
    assert(http_probe_config(target, 80, false) == 0);
    assert(http_probe_json(out, sizeof out) > 0);
    assert(!strstr(out, "OLD_") && !strstr(out, "\"server\"") && !strstr(out, "\"location\"") && !strstr(out, "\"target\""));
    assert(strstr(out, "\"status\":0") && strstr(out, "\"ms\":0") && strstr(out, "\"truncated\":false"));

    disconnect_on_sample=true;
    assert(http_probe_start() == 1 && !running && task_id==0);
    disconnect_on_sample=false;
    assert(http_probe_start() == 3 && !running);
    assert(http_probe_json(out, sizeof out) > 0);
    assert(strstr(out, "\"state\":4") && strstr(out, "\"error\":257") && !strstr(out, "OLD_"));
    assert(strstr(out, "\"target\":\"192.168.1.2\""));
    state = 2; status = 200;
    memset(title, '"', sizeof title - 1);
    memset(location, '"', sizeof location - 1);
    memset(server, '"', sizeof server - 1);
    char page[513];
    assert(http_probe_json(page, sizeof page) > 0);
    cJSON *result = cJSON_Parse(page);
    assert(result);
    assert(cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(result, "details_limited")));
    assert(cJSON_GetObjectItemCaseSensitive(result, "status")->valueint == 200);
    assert(!strcmp(cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(result, "target")), "192.168.1.2"));
    assert(cJSON_GetObjectItemCaseSensitive(result, "port")->valueint == 80);
    assert(cJSON_IsFalse(cJSON_GetObjectItemCaseSensitive(result, "tls")));
    assert(!cJSON_HasObjectItem(result, "location"));
    assert(cJSON_HasObjectItem(result, "server"));
    cJSON_Delete(result);
    memset(title, 1, sizeof title - 1);
    memset(server, 1, sizeof server - 1);
    assert(http_probe_json(page, sizeof page) > 0);
    result = cJSON_Parse(page);
    assert(result);
    assert(cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(result, "details_limited")));
    assert(cJSON_GetObjectItemCaseSensitive(result, "status")->valueint == 200);
    assert(!strcmp(cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(result, "target")), "192.168.1.2"));
    assert(!cJSON_HasObjectItem(result, "title"));
    assert(!cJSON_HasObjectItem(result, "server"));
    assert(!cJSON_HasObjectItem(result, "location"));
    cJSON_Delete(result);
    puts("PASS: HTTP target reconfiguration hides previous evidence and task allocation failure reports ENOMEM; oversized details preserve target and status");
}
'''
with tempfile.TemporaryDirectory() as temp:
    unit = Path(temp) / 'check.c'
    binary = Path(temp) / 'check'
    unit.write_text(adapter + start + serializer + scenario)
    subprocess.run(['cc', '-std=c11', '-Wno-deprecated-declarations',
                    '-I', cjson, unit, cjson / 'cJSON.c', '-lm', '-o', binary], check=True)
    subprocess.run([binary], check=True)
