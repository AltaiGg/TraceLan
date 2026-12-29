#include "lldp_monitor.h"
#include "cJSON.h"
#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

int64_t esp_timer_get_time(void) { return 1000000; }
static bool running;
int lldp_listen_start(void){if(running)return 2;running=true;return 0;}
void lldp_listen_cancel(void){running=false;}
bool lldp_listen_running(void) { return running; }
static int command(const char *text,char *out){
    cJSON *input=cJSON_Parse(text);assert(input);
    int result=lldp_command(input,out,513);
    cJSON_Delete(input);return result;
}
int lldp_listen_error(void) { return 0; }

int main(void)
{
    uint8_t frame[300] = {
        1,0x80,0xc2,0,0,0x0e,2,1,2,3,4,5,0x88,0xcc,
        2,2,7,'S',4,2,7,'P',6,2,0,120,12,255
    };
    memset(frame+28,'"',255);
    lldp_monitor_init();
    lldp_monitor_frame(frame, 285);

    unsigned offset = 0, pages = 0, received = 0;
    do {
        char json[513];
        int length = lldp_monitor_json(0,4,offset,json,sizeof(json));
        assert(length > 0 && length <= 512 && (size_t)length == strlen(json));
        cJSON *page = cJSON_Parse(json);
        assert(page && !cJSON_GetObjectItemCaseSensitive(page,"error"));
        const char *value = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(page,"value"));
        assert(value && *value && strspn(value,"\"") == strlen(value));
        received += strlen(value);
        offset = cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(page,"next"));
        assert(!offset || offset == received);
        assert(!cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(page,"source_truncated")));
        assert(cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(page,"truncated")) == (offset != 0));
        cJSON_Delete(page);
        pages++;
    } while (offset);
    assert(received == 255 && pages > 1);

    char json[513];
    lldp_monitor_json(0,0,2,json,sizeof(json));
    assert(strstr(json,"\"error\":1"));
    lldp_monitor_json(0,0,0,json,sizeof(json));
    assert(strstr(json,"\"value\":\"S\""));
    assert(command("{\"op\":\"start\"}",json)==0&&running);
    assert(command("{\"op\":\"start\"}",json)==3);
    assert(command("{\"op\":\"status\"}",json)==0&&strstr(json,"\"listening\":true"));
    assert(command("{\"op\":\"stop\",\"extra\":1}",json)==1&&running);
    assert(command("{\"op\":\"read\",\"index\":0,\"field\":0,\"offset\":0}",json)==0&&strstr(json,"\"value\":\"S\""));
    assert(command("{\"op\":\"read\",\"index\":0,\"field\":0,\"offset\":2}",json)==1);
    assert(command("{\"op\":\"read\",\"index\":8,\"field\":0,\"offset\":0}",json)==1);
    assert(command("{\"op\":\"read\",\"index\":0,\"field\":0.5,\"offset\":0}",json)==1);
    assert(command("{\"op\":\"stop\"}",json)==0&&!running);
    puts("PASS: LLDP production serializer stays within 512 bytes and reconstructs a 255-byte field after JSON escaping");
}
