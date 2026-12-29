#include "tool_scheduler.h"
#include <assert.h>
#include <pthread.h>
#include <stdio.h>
#include <sched.h>
static unsigned count;
static void *compete(void *arg) {
 (void)arg;
 for(unsigned i=0;i<10000;i++) {
  tools_admission_enter();
  // BLE hotspot writes enter again; physical button runs in the competing task.
  tools_admission_enter(); unsigned previous=count; sched_yield(); count=previous+1;
  tools_admission_leave(); tools_admission_leave();
 }
 return NULL;
}
int main(void) {
 tools_admission_init(); pthread_t a,b;
 assert(pthread_create(&a,NULL,compete,NULL)==0);assert(pthread_create(&b,NULL,compete,NULL)==0);
 assert(pthread_join(a,NULL)==0);assert(pthread_join(b,NULL)==0);assert(count==20000);
 puts("PASS: shared admission 20000 competing nested operations; host pthread adapter, not FreeRTOS runtime validation");
}
