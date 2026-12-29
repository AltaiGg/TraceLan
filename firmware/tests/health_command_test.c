#include "health_command.h"
#include "cJSON.h"
#include <stdbool.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>
static unsigned full_calls;static unsigned task=7,ports_seen,start_calls,cancel_calls;static int start_rc,depth;static bool oversized;
void tools_admission_enter(void){depth++;}void tools_admission_leave(void){assert(depth>0);depth--;}
int health_target_start(const uint8_t *ip,const uint16_t *ports,unsigned n){assert(depth>0);assert(ip[0]==192);start_calls++;ports_seen=n;if(!start_rc)task++;return start_rc;}
int health_target_full_start(const uint8_t *ip,const uint16_t *ports,unsigned n){full_calls++;if(start_rc)return start_rc;task++;ports_seen=n+5;return 0;}
unsigned health_target_task(void){return task;}
void health_target_cancel(void){assert(depth);cancel_calls++;}
int health_target_json(unsigned index,char *out,int cap){if(index>ports_seen)return -1;if(oversized)return cap;return snprintf(out,cap,"{\"task\":%u,\"index\":%u}",task,index);}
static int run(const char *json){cJSON *input=cJSON_Parse(json);char out[500];int result=health_command(input,out,sizeof(out));cJSON_Delete(input);assert(!depth);return result;}
int main(void){
 health_command_reset();assert(run("{\"op\":\"read\",\"task\":7,\"index\":0}")==6);
 assert(!run("{\"op\":\"start\",\"ip\":\"192.168.1.1\",\"ports\":[80,443]}"));assert(task==8&&ports_seen==2);
 assert(!run("{\"op\":\"read\",\"task\":8,\"index\":2}"));assert(run("{\"op\":\"read\",\"task\":8,\"index\":3}")==1);
 assert(run("{\"op\":\"stop\",\"task\":7}")==6&&!cancel_calls);assert(!run("{\"op\":\"stop\",\"task\":8}")&&cancel_calls==1);
 task++;assert(run("{\"op\":\"stop\",\"task\":8}")==6);health_command_reset();assert(run("{\"op\":\"read\",\"task\":9,\"index\":0}")==6);
 unsigned before=start_calls;
 const char *bad[]={"{}","[]","{\"op\":\"start\",\"ip\":\"192.168.1.1\",\"ports\":[80,80]}","{\"op\":\"start\",\"ip\":\"192.168.1\",\"ports\":[]}","{\"op\":\"start\",\"ip\":\"192.168.1.1x\",\"ports\":[]}","{\"op\":\"start\",\"ip\":\"127.0.0.1\",\"ports\":[]}","{\"op\":\"start\",\"ip\":\"192.168.1.1\",\"ports\":[0]}","{\"op\":\"start\",\"ip\":\"192.168.1.1\",\"ports\":[1.5]}","{\"op\":\"start\",\"ip\":\"192.168.1.1\",\"ports\":[],\"extra\":0}","{\"op\":\"read\",\"task\":1.5,\"index\":0}","{\"op\":\"read\",\"task\":4294967296,\"index\":0}","{\"op\":\"read\",\"task\":1,\"index\":14}"};
 for(unsigned i=0;i<sizeof(bad)/sizeof(*bad);i++)assert(run(bad[i])==1);assert(before==start_calls);
 start_rc=2;assert(run("{\"op\":\"start\",\"ip\":\"192.168.1.1\",\"ports\":[]}")==3);start_rc=3;assert(run("{\"op\":\"start\",\"ip\":\"192.168.1.1\",\"ports\":[]}")==5);start_rc=0;oversized=true;assert(run("{\"op\":\"start\",\"ip\":\"192.168.1.1\",\"ports\":[]}")==5);assert(cancel_calls==2);
 oversized=false;assert(!run("{\"op\":\"start\",\"ip\":\"0.0.0.0\",\"ports\":[],\"full\":true}"));assert(full_calls==1&&ports_seen==5);
 assert(run("{\"op\":\"start\",\"ip\":\"0.0.0.0\",\"ports\":[80],\"full\":true}")==1);
 assert(run("{\"op\":\"start\",\"ip\":\"192.168.1.1\",\"ports\":[],\"full\":1}")==1);
 puts("PASS: production management command schema, bounds, ownership/reset/replacement, stop safety, exclusion result and serialization errors");}
