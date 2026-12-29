"""Exercise real coordinator with deterministic network/child-tool adapters."""
from pathlib import Path
import tempfile,subprocess
root=Path(__file__).resolve().parent.parent
headers={
'esp_netif.h':'#pragma once\n#include <stdint.h>\n#include <stdbool.h>\ntypedef void esp_netif_t;typedef struct {uint32_t addr;} ip_t;typedef struct {ip_t ip,netmask,gw;} esp_netif_ip_info_t;typedef ip_t esp_ip4_addr_t;typedef struct {struct {int type;union {ip_t ip4;}u_addr;}ip;}esp_netif_dns_info_t;\n#define ESP_NETIF_DNS_MAIN 0\n#define ESP_IPADDR_TYPE_V4 0\nint esp_netif_get_dns_info(esp_netif_t*,int,esp_netif_dns_info_t*);\n#define ESP_OK 0\n#define IPSTR "%u.%u.%u.%u"\n#define IP2STR(p) ((uint8_t*)&((p)->addr))[0],((uint8_t*)&((p)->addr))[1],((uint8_t*)&((p)->addr))[2],((uint8_t*)&((p)->addr))[3]\nint esp_netif_get_ip_info(esp_netif_t*,esp_netif_ip_info_t*);bool esp_netif_is_netif_up(esp_netif_t*);\n',
'esp_timer.h':'#include <stdint.h>\nint64_t esp_timer_get_time(void);\n',
'freertos/FreeRTOS.h':'#pragma once\n#include <assert.h>\n#define configASSERT(x) assert(x)\n#define portMAX_DELAY 0xffffffffU\n#define pdPASS 1\n#define pdMS_TO_TICKS(x) (x)\n',
'freertos/semphr.h':'#pragma once\ntypedef int SemaphoreHandle_t;\nstatic inline int xSemaphoreCreateMutex(void){return 1;}\nstatic inline void xSemaphoreTake(int s,unsigned t){}\nstatic inline void xSemaphoreGive(int s){}\n',
'freertos/task.h':'#pragma once\nint xTaskCreate(void(*)(void*),const char*,unsigned,void*,unsigned,void*);void vTaskDelay(unsigned);void vTaskDelete(void*);\n'}
cjson=Path('/Users/zhonghao/esp/esp-idf/components/json/cJSON')
with tempfile.TemporaryDirectory(prefix='probe-health-') as path:
 t=Path(path)
 for name,body in headers.items():
  p=t/name;p.parent.mkdir(parents=True,exist_ok=True);p.write_text(body)
 b=t/'test'
 subprocess.run(['cc','-std=c11','-Wno-deprecated-declarations','-Wno-format','-fsanitize=address,undefined','-I',str(t),'-I',str(root/'main'),'-I',str(cjson),str(root/'tests/health_target_test.c'),str(root/'main/health_target.c'),str(cjson/'cJSON.c'),'-lm','-o',str(b)],check=True)
 subprocess.run([str(b)],check=True,timeout=20)
