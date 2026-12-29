#include "health_command.h"
#include "health_target.h"
#include "tool_scheduler.h"
#include <string.h>
#include <stdio.h>
#include <stdint.h>
static unsigned owned;
void health_command_reset(void){owned=0;}
static uint8_t reply(char *out,size_t capacity,uint8_t status,const char *error){snprintf(out,capacity,"{\"error\":\"%s\"}",error);return status;}
static bool integer(const cJSON *v,double min,double max){return cJSON_IsNumber(v)&&v->valuedouble>=min&&v->valuedouble<=max&&v->valuedouble==(double)(uint32_t)v->valuedouble;}
static bool address(const char *text,uint8_t bytes[4]){
 if(!text)return false;
 for(unsigned i=0;i<4;i++){
  unsigned value=0,digits=0;
  while(*text>='0'&&*text<='9'){if(++digits>3)return false;value=value*10+(*text++-'0');}
  if(!digits||value>255)return false;
  bytes[i]=value;
  if(i<3){if(*text++!='.')return false;}else if(*text)return false;
 }
 return true;
}
uint8_t health_command(const cJSON *input,char *out,size_t capacity){
 if(!out||!capacity)return 5;
 if(!cJSON_IsObject(input))return reply(out,capacity,1,"expected_object");
 const cJSON *op=cJSON_GetObjectItemCaseSensitive(input,"op");
 if(!cJSON_IsString(op))return reply(out,capacity,1,"operation_required");
 if(!strcmp(op->valuestring,"start")){
  const cJSON *ip=cJSON_GetObjectItemCaseSensitive(input,"ip"),*list=cJSON_GetObjectItemCaseSensitive(input,"ports");
  const cJSON *full_item=cJSON_GetObjectItemCaseSensitive(input,"full");
  if(full_item&&!cJSON_IsBool(full_item))return reply(out,capacity,1,"invalid_mode");
  bool full=cJSON_IsTrue(full_item);
  uint8_t bytes[4];uint16_t ports[8];
  if(cJSON_GetArraySize(input)!=(full_item?4:3)||!cJSON_IsString(ip)||!address(ip->valuestring,bytes)||!cJSON_IsArray(list)||cJSON_GetArraySize(list)>8)return reply(out,capacity,1,"invalid_parameters");
  unsigned count=cJSON_GetArraySize(list);
  bool optional=full&&!(bytes[0]|bytes[1]|bytes[2]|bytes[3]);
  if((!optional&&(!bytes[0]||bytes[0]==127||bytes[0]>=224))||(optional&&count))return reply(out,capacity,1,"invalid_target");
  for(unsigned i=0;i<count;i++){
   const cJSON *item=cJSON_GetArrayItem(list,i);if(!integer(item,1,65535))return reply(out,capacity,1,"invalid_port");ports[i]=item->valuedouble;
   for(unsigned k=0;k<i;k++)if(ports[k]==ports[i])return reply(out,capacity,1,"duplicate_port");
  }
  tools_admission_enter();int rc=full?health_target_full_start(bytes,ports,count):health_target_start(bytes,ports,count);
  if(rc){tools_admission_leave();return reply(out,capacity,rc==1?1:(rc==2||rc==HEALTH_START_ADDRESS_MODE_UNKNOWN)?3:5,
    rc==HEALTH_START_ADDRESS_MODE_UNKNOWN?"address_mode_unknown":"start_failed");}
  owned=health_target_task();int n=health_target_json(0,out,capacity);if(n<0||(size_t)n>=capacity)health_target_cancel();tools_admission_leave();
  return n<0||(size_t)n>=capacity?reply(out,capacity,5,"result_too_large"):0;
 }
 bool read=!strcmp(op->valuestring,"read"),stop=!strcmp(op->valuestring,"stop");
 if(!read&&!stop)return reply(out,capacity,1,"unknown_operation");
 const cJSON *task=cJSON_GetObjectItemCaseSensitive(input,"task"),*index=cJSON_GetObjectItemCaseSensitive(input,"index");
 if(cJSON_GetArraySize(input)!=(read?3:2)||!integer(task,1,UINT32_MAX)||(read&&!integer(index,0,13)))return reply(out,capacity,1,"invalid_task_or_index");
 tools_admission_enter();
 if(!owned||owned!=(unsigned)task->valuedouble||owned!=health_target_task()){tools_admission_leave();return reply(out,capacity,6,"task_not_owned_or_replaced");}
 if(stop)health_target_cancel();
 int n=health_target_json(read?(unsigned)index->valuedouble:0,out,capacity);tools_admission_leave();
 if(n<0)return reply(out,capacity,1,"index_out_of_range");
 return (size_t)n>=capacity?reply(out,capacity,5,"result_too_large"):0;
}
