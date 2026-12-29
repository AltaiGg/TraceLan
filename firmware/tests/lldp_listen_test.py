"""Run production listener control with deterministic driver/task adapters."""
from pathlib import Path
import tempfile, subprocess
root=Path(__file__).resolve().parent.parent
headers={
'esp_eth.h':'#pragma once\n#include <stdbool.h>\ntypedef void* esp_eth_handle_t;typedef int esp_err_t;\n#define ESP_OK 0\n#define ESP_FAIL -1\n#define ETH_CMD_S_PROMISCUOUS 1\nint esp_eth_ioctl(esp_eth_handle_t,int,void*);\nconst char *esp_err_to_name(int);\n',
'esp_netif.h':'#pragma once\ntypedef void esp_netif_t;\n',
'esp_timer.h':'#include <stdint.h>\nint64_t esp_timer_get_time(void);\n',
'esp_log.h':'#define ESP_LOGE(...) ((void)0)\n#define ESP_LOGI(...) ((void)0)\n',
'freertos/FreeRTOS.h':'#pragma once\n#include <assert.h>\ntypedef int BaseType_t;\n#define configASSERT(x) assert(x)\n#define portMAX_DELAY 0xffffffffU\n#define pdPASS 1\n#define pdMS_TO_TICKS(x) (x)\n',
'freertos/semphr.h':'#pragma once\ntypedef int SemaphoreHandle_t;\nstatic inline int xSemaphoreCreateMutex(void){return 1;}\nstatic inline void xSemaphoreTake(int s,unsigned t){(void)s;(void)t;}\nstatic inline void xSemaphoreGive(int s){(void)s;}\n',
'freertos/task.h':'#pragma once\n#include "FreeRTOS.h"\nint xTaskCreate(void(*)(void*),const char*,unsigned,void*,unsigned,void*);\nvoid vTaskDelay(unsigned);\nvoid vTaskDelete(void*);\n'}
with tempfile.TemporaryDirectory(prefix='probe-listen-') as path:
 temp=Path(path)
 for name,text in headers.items():
  p=temp/name;p.parent.mkdir(parents=True,exist_ok=True);p.write_text(text)
 binary=temp/'test'
 subprocess.run(['cc','-std=c11','-fsanitize=address,undefined','-I',str(temp),'-I',str(root/'main'),str(root/'tests/lldp_listen_test.c'),str(root/'main/lldp_listen.c'),'-o',str(binary)],check=True)
 subprocess.run([str(binary)],check=True)
 cjson = Path.home() / 'esp/esp-idf/components/json/cJSON'
 subprocess.run(['cc','-std=c11','-fsanitize=address,undefined','-I',str(temp),'-I',str(root/'main'),
                 '-I',str(cjson),str(root/'tests/lldp_monitor_test.c'),str(root/'main/lldp_monitor.c'),
                 str(root/'main/lldp_cache.c'),str(root/'main/lldp_parser.c'),str(root/'main/cdp_parser.c'),
                 str(cjson/'cJSON.c'),'-lm','-o',str(binary)],check=True)
 subprocess.run([str(binary)],check=True)
