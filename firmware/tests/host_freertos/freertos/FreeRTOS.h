#pragma once
#include <assert.h>
typedef int BaseType_t;
#define pdTRUE 1
#define portMAX_DELAY 0xffffffffU
#ifdef ADMISSION_ASSERTIONS_OFF
#define configASSERT(value) ((void)0)
#else
#define configASSERT(value) assert(value)
#endif
