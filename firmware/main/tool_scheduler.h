#pragma once
#include <stdbool.h>
/* Serialize check-and-start across BLE and physical button tasks.
 * Recursive because a BLE write may call hotspot_request().
 * Never take this while holding a tool's state mutex. */
void tools_admission_init(void);
void tools_admission_enter(void);
void tools_admission_leave(void);
bool tools_busy(void);

bool tools_backend_busy(void);
