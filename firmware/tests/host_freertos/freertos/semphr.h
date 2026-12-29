#pragma once
#include <pthread.h>
#include <stdlib.h>
#include "FreeRTOS.h"
typedef pthread_mutex_t *SemaphoreHandle_t;
static inline SemaphoreHandle_t xSemaphoreCreateRecursiveMutex(void) {
 pthread_mutex_t *lock=malloc(sizeof(*lock)); pthread_mutexattr_t attr;
 assert(pthread_mutexattr_init(&attr)==0);
 assert(pthread_mutexattr_settype(&attr,PTHREAD_MUTEX_RECURSIVE)==0);
 assert(pthread_mutex_init(lock,&attr)==0); pthread_mutexattr_destroy(&attr); return lock;
}
static inline BaseType_t xSemaphoreTakeRecursive(SemaphoreHandle_t lock,unsigned timeout) {
 (void)timeout; return pthread_mutex_lock(lock)==0;
}
static inline BaseType_t xSemaphoreGiveRecursive(SemaphoreHandle_t lock) {return pthread_mutex_unlock(lock)==0;}
