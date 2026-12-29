#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include "lldp_cache.h"

typedef int SemaphoreHandle_t;
#define portMAX_DELAY 0
#define configASSERT assert
static int held;
static int clear_during_parse;
static int xSemaphoreCreateMutex(void) { return 1; }
static void xSemaphoreTake(int lock, int timeout) { assert(lock && !held); held = 1; }
static void xSemaphoreGive(int lock) { assert(lock && held); held = 0; }
static uint64_t esp_timer_get_time(void) { return 1000000; }
void lldp_monitor_clear(void);
int lldp_parse_ethernet(const uint8_t *frame, size_t length, struct lldp_neighbor *out)
{
    if (clear_during_parse) lldp_monitor_clear();
    *out = (struct lldp_neighbor){.ttl=120, .chassis_length=2, .port_length=2};
    return 0;
}
static int cdp_parse_ethernet(const uint8_t *frame, size_t length, struct lldp_neighbor *out) { return -1; }

#include "lldp_monitor_receive.inc"

int main(void)
{
    const uint8_t frame[14] = {0};
    lldp_monitor_init();
    lldp_monitor_frame(frame, sizeof(frame));
    assert(cache.entries[0].used);
    clear_during_parse = 1;
    lldp_monitor_frame(frame, sizeof(frame));
    for (unsigned i = 0; i < LLDP_CACHE_SIZE; i++) assert(!cache.entries[i].used);
    clear_during_parse = 0;
    lldp_monitor_frame(frame, sizeof(frame));
    assert(cache.entries[0].used);
    puts("PASS: neighbor cache clear rejects in-flight announcement and accepts subsequent frames");
}
