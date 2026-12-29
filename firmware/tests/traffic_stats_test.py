"""Exercise production netif wrappers with host adapters, not a real IDF driver."""
from pathlib import Path
import subprocess
import tempfile
root = Path(__file__).resolve().parent.parent
headers = {
'esp_eth.h':'#pragma once\ntypedef void *esp_eth_handle_t;\n',
'esp_netif.h': '#pragma once\ntypedef struct esp_netif { void *impl; } esp_netif_t;\n',
'esp_netif_net_stack.h': '#include "esp_netif.h"\nstatic inline void *esp_netif_get_netif_impl(esp_netif_t *n){return n->impl;}\n',
'esp_check.h': '#include <assert.h>\n#define ESP_OK 0\n#define ESP_FAIL -1\n#define ESP_ERR_NO_MEM -2\n#define ESP_ERROR_CHECK(x) assert((x)==0)\n',
'freertos/FreeRTOS.h': '#pragma once\n#include <stdbool.h>\n#include <pthread.h>\n#define portMAX_DELAY 0xffffffffU\n#define portMUX_TYPE pthread_mutex_t\n#define portMUX_INITIALIZER_UNLOCKED PTHREAD_MUTEX_INITIALIZER\n#define portENTER_CRITICAL(p) pthread_mutex_lock(p)\n#define portEXIT_CRITICAL(p) pthread_mutex_unlock(p)\n',
'freertos/semphr.h': '#pragma once\ntypedef int SemaphoreHandle_t;\nstatic inline int xSemaphoreCreateBinary(void){return 1;}\nstatic inline int xSemaphoreTake(int s,unsigned t){(void)s;(void)t;return 1;}\nstatic inline void xSemaphoreGive(int s){(void)s;}\nstatic inline void vSemaphoreDelete(int s){(void)s;}\n',
'lwip/netif.h': '#pragma once\n#include <stdint.h>\ntypedef int err_t;\n#define ERR_OK 0\nstruct pbuf {uint16_t tot_len;};\nstruct netif;\ntypedef err_t (*netif_input_fn)(struct pbuf*,struct netif*);\ntypedef err_t (*netif_linkoutput_fn)(struct netif*,struct pbuf*);\nstruct netif {netif_input_fn input;netif_linkoutput_fn linkoutput;};\n#include <string.h>\nstatic inline unsigned pbuf_copy_partial(struct pbuf *p,void *out,unsigned n,unsigned offset){(void)p;(void)offset;memset(out,0,n);return n;}\n',
'lwip/pbuf.h': '#include "netif.h"\n',
'lwip/tcpip.h': '#include "netif.h"\nstatic inline err_t tcpip_callback(void (*f)(void*),void *p){f(p);return 0;}\n'
}
with tempfile.TemporaryDirectory(prefix='probe-traffic-') as name:
    temp=Path(name)
    for path,text in headers.items():
        p=temp/path;p.parent.mkdir(parents=True,exist_ok=True);p.write_text(text)
    binary=temp/'test'
    subprocess.run(['cc','-std=c11','-pthread','-fsanitize=address,undefined','-I',str(temp),'-I',str(root/'main'),str(root/'tests/traffic_stats_test.c'),str(root/'main/traffic_stats.c'),'-o',str(binary)],check=True)
    subprocess.run([str(binary)],check=True)
