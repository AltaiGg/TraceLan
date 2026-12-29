#include "boot_button.h"
#include "button_state.h"
#include "hotspot.h"
#include "driver/gpio.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
// Waveshare ESP32-S3-ETH BOOT connects GPIO0 to ground.
static void worker(void *arg) {
    struct button_state state;
    button_state_init(&state, gpio_get_level(GPIO_NUM_0) == 0, (uint32_t)(esp_timer_get_time() / 1000));
    for (;;) {
        if (button_state_update(&state, gpio_get_level(GPIO_NUM_0) == 0, (uint32_t)(esp_timer_get_time() / 1000))) {
            int rc = hotspot_toggle();
            ESP_LOGI("boot_button", "short press hotspot toggle: %s", rc == 0 ? "accepted" : "busy; ignored");
        }
        vTaskDelay(pdMS_TO_TICKS(20));
    }
}
void boot_button_start(void) {
    gpio_config_t config = { .pin_bit_mask = 1ULL << GPIO_NUM_0, .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE, .pull_down_en = GPIO_PULLDOWN_DISABLE, .intr_type = GPIO_INTR_DISABLE };
    ESP_ERROR_CHECK(gpio_config(&config));
    configASSERT(xTaskCreate(worker, "boot_button", 2048, NULL, 2, NULL) == pdPASS);
}
