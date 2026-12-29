#include "tool_scheduler.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
static SemaphoreHandle_t admission;
void tools_admission_init(void) {
    admission = xSemaphoreCreateRecursiveMutex();
    configASSERT(admission);
}
void tools_admission_enter(void) {
    configASSERT(admission);
    BaseType_t result = xSemaphoreTakeRecursive(admission, portMAX_DELAY);
    configASSERT(result == pdTRUE);
    (void)result;
}
void tools_admission_leave(void) {
    BaseType_t result = xSemaphoreGiveRecursive(admission);
    configASSERT(result == pdTRUE);
    (void)result;
}
