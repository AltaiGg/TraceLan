#include "lldp_listen.h"
#include "lldp_monitor.h"
#include "tool_scheduler.h"
#include "hotspot.h"
#include "esp_timer.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
static esp_eth_handle_t driver;
static SemaphoreHandle_t lock;
static bool busy,cancel;
static int last_error;
static bool cancelled(void){xSemaphoreTake(lock,portMAX_DELAY);bool value=cancel;xSemaphoreGive(lock);return value;}
static void worker(void *arg){
 bool enabled=true;esp_err_t rc=esp_eth_ioctl(driver,ETH_CMD_S_PROMISCUOUS,&enabled);
 xSemaphoreTake(lock,portMAX_DELAY);last_error=rc;xSemaphoreGive(lock);
 if(rc==ESP_OK){
 int64_t end=esp_timer_get_time()+30000000;
 while(!cancelled()&&esp_timer_get_time()<end)vTaskDelay(pdMS_TO_TICKS(100));
 }
 // This project owns promiscuous mode: baseline is OFF. IDF has no GET command.
 // Keep admission busy until restoration succeeds, including a failed enable.
 enabled=false;
 while(esp_eth_ioctl(driver,ETH_CMD_S_PROMISCUOUS,&enabled)!=ESP_OK){
 xSemaphoreTake(lock,portMAX_DELAY);last_error=ESP_FAIL;xSemaphoreGive(lock);
 ESP_LOGE("lldp_listen","Cannot restore MAC filter; keeping tools blocked and retrying");vTaskDelay(pdMS_TO_TICKS(1000));
 }
 ESP_LOGI("lldp_listen","Listen ended; enable result=%s; MAC filter restored",esp_err_to_name(rc));
 xSemaphoreTake(lock,portMAX_DELAY);busy=false;last_error=rc;xSemaphoreGive(lock);vTaskDelete(NULL);
}
void lldp_listen_init(esp_eth_handle_t handle){driver=handle;lock=xSemaphoreCreateMutex();configASSERT(lock);}
bool lldp_listen_running(void){if(!lock)return false;xSemaphoreTake(lock,portMAX_DELAY);bool value=busy;xSemaphoreGive(lock);return value;}
void lldp_listen_cancel(void){if(!lock)return;xSemaphoreTake(lock,portMAX_DELAY);cancel=true;xSemaphoreGive(lock);}
int lldp_listen_start(void){
 tools_admission_enter();
 if(!lock||tools_busy()||hotspot_blocks_scan()){tools_admission_leave();return 2;}
 xSemaphoreTake(lock,portMAX_DELAY);busy=true;cancel=false;xSemaphoreGive(lock);
 lldp_monitor_clear();
 BaseType_t result=xTaskCreate(worker,"lldp_listen",4096,NULL,3,NULL);
 if(result!=pdPASS){xSemaphoreTake(lock,portMAX_DELAY);busy=false;xSemaphoreGive(lock);}
 tools_admission_leave();return result==pdPASS?0:3;
}

int lldp_listen_error(void){if(!lock)return 0;xSemaphoreTake(lock,portMAX_DELAY);int value=last_error;xSemaphoreGive(lock);return value;}
