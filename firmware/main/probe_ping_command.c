#include "probe_ping_command.h"
#include "ping_tool.h"
#include "tool_scheduler.h"
#include "hotspot.h"
#include <string.h>
#include <stdio.h>
#include <stdint.h>
static unsigned owned_task;
void probe_ping_command_reset(void){owned_task=0;}
static uint8_t error(char *out,size_t capacity,uint8_t status,const char *message){snprintf(out,capacity,"{\"error\":\"%s\"}",message);return status;}
static bool integer(const cJSON *item,double low,double high){return cJSON_IsNumber(item)&&item->valuedouble>=low&&item->valuedouble<=high&&item->valuedouble==(double)(uint32_t)item->valuedouble;}
static bool ipv4(const char *text,uint8_t out[4]){
 if(!text)return false;
 for(unsigned part=0;part<4;part++){unsigned value=0,digits=0;while(*text>='0'&&*text<='9'){if(++digits>3)return false;value=value*10+(*text++-'0');}if(!digits||value>255)return false;out[part]=value;if(part<3){if(*text++!='.')return false;}else if(*text)return false;}
 return true;
}
uint8_t probe_ping_command(uint8_t command,const cJSON *input,char *out,size_t capacity){
 if(!out||!capacity)return 5;
 if(!cJSON_IsObject(input))return error(out,capacity,1,"expected_object");
 const cJSON *task=cJSON_GetObjectItemCaseSensitive(input,"task");
 if(task){
 if(cJSON_GetArraySize(input)!=1||!integer(task,1,UINT32_MAX))return error(out,capacity,1,"invalid_task");
 tools_admission_enter();unsigned current=ping_tool_task_id();
 if((unsigned)task->valuedouble!=owned_task||!owned_task||current!=owned_task){tools_admission_leave();return error(out,capacity,6,"task_not_owned_or_replaced");}
 if(command==5)ping_tool_cancel();
 int length=ping_tool_json(out,capacity);tools_admission_leave();
 return length<0||(size_t)length>=capacity?error(out,capacity,5,"result_too_large"):0;
 }
 if(command!=6)return error(out,capacity,1,"task_required");
 const cJSON *ip=cJSON_GetObjectItemCaseSensitive(input,"ip"),*count=cJSON_GetObjectItemCaseSensitive(input,"count");uint8_t address[4];
 if(cJSON_GetArraySize(input)!=2||!cJSON_IsString(ip)||!ipv4(ip->valuestring,address)||!integer(count,1,100))return error(out,capacity,1,"invalid_ping_parameters");
 tools_admission_enter();
 if(hotspot_blocks_scan()||tools_busy()){tools_admission_leave();return error(out,capacity,3,"tool_busy");}
 int rc=ping_tool_start(address,(unsigned)count->valuedouble);
 if(rc){tools_admission_leave();return error(out,capacity,rc==1?1:rc==2?3:5,"ping_start_failed");}
 owned_task=ping_tool_task_id();int length=ping_tool_json(out,capacity);tools_admission_leave();
 return length<0||(size_t)length>=capacity?error(out,capacity,5,"result_too_large"):0;
}
