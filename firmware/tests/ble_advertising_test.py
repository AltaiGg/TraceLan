"""Exercise the production advertising retry with a simulated NimBLE host."""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
source = (root / 'main/ble_status.c').read_text()
start = source.index('static void advertise(void)\n{')
end = source.index('static void host_task(', start)
stubs = r'''
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#define BLE_HS_ADV_F_DISC_GEN 2
#define BLE_HS_ADV_F_BREDR_UNSUP 4
#define BLE_GAP_CONN_MODE_UND 1
#define BLE_GAP_DISC_MODE_GEN 2
#define BLE_HS_FOREVER 0
#define ESP_LOGI(...) ((void)0)
#define ESP_LOGW(...) ((void)retry_rc)
struct ble_hs_adv_fields { int flags; uint8_t *name; size_t name_len; int name_is_complete; };
struct ble_gap_adv_params { int conn_mode, disc_mode; };
struct ble_npl_event { int unused; };
static int advertising_retry, start_calls, address_error, start_error;
static bool synced, active, retry_pending;
static uint8_t s_addr_type;
static bool ble_hs_synced(void) { return synced; }
static bool ble_gap_adv_active(void) { return active; }
static int ble_hs_id_infer_auto(int privacy, uint8_t *address) {
    assert(privacy == 0);
    *address = 1;
    return address_error;
}
static int ble_gap_adv_set_fields(const struct ble_hs_adv_fields *fields) {
    assert(fields->name_len == strlen("ESP32-Probe") && fields->name_is_complete);
    return 0;
}
static int gap_event;
static int ble_gap_adv_start(uint8_t type, void *peer, int duration,
                             const struct ble_gap_adv_params *params, int callback, void *arg) {
    assert(type == 1 && !peer && duration == BLE_HS_FOREVER && !callback && !arg);
    assert(params->conn_mode == BLE_GAP_CONN_MODE_UND);
    start_calls++;
    active = start_error == 0;
    return start_error;
}
static int ble_npl_time_ms_to_ticks32(int ms) { return ms; }
static void ble_npl_callout_stop(int *timer) {
    assert(timer == &advertising_retry);
    retry_pending = false;
}
static int ble_npl_callout_reset(int *timer, int delay) {
    assert(timer == &advertising_retry && delay == 2000);
    retry_pending = true;
    return 0;
}
'''
cases = r'''
int main(void) {
    on_sync();
    assert(!retry_pending && start_calls == 0);
    synced = true;
    address_error = 1;
    on_sync();
    assert(retry_pending && start_calls == 0);
    address_error = 0;
    start_error = 1;
    retry_advertising(NULL);
    assert(retry_pending && !active && start_calls == 1);
    start_error = 0;
    retry_advertising(NULL);
    assert(!retry_pending && active && start_calls == 2);
    retry_advertising(NULL);
    assert(!retry_pending && start_calls == 2);
}
'''
with tempfile.TemporaryDirectory() as tmp:
    unit = Path(tmp) / 'test.c'
    binary = Path(tmp) / 'test'
    unit.write_text(stubs + source[start:end] + cases)
    subprocess.run(['cc', '-std=c11', '-Wall', '-Wextra', '-Werror',
                    '-fsanitize=address,undefined', unit, '-o', binary], check=True)
    subprocess.run([binary], check=True)
print('PASS: advertising retry handles address/start failures, recovers and skips active/unsynced host')
