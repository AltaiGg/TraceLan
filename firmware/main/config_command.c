#include "config_command.h"
#include "net_config.h"
#include "hotspot.h"
#include "tool_scheduler.h"

#include <string.h>
#include <stdio.h>

static uint8_t failure(char *out, size_t capacity, uint8_t code, const char *reason) {
    snprintf(out, capacity, "{\"error\":\"%s\"}", reason);
    return code;
}

static bool parse_ipv4(const char *s, uint8_t *bytes) {
    for (int i=0;i<4;i++) {
        unsigned value=0, digits=0;
        while (*s>='0' && *s<='9') {
            if (++digits>3 || (digits>1 && !value)) return false;
            value=value*10+(*s++-'0');
        }
        if (!digits || value>255 || *s!=(i==3?0:'.')) return false;
        bytes[i]=value;
        if (i<3) s++;
    }
    return true;
}

uint8_t config_command(const cJSON *input, char *out, size_t capacity) {
    const char *mode = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(input,"mode"));
    int count = cJSON_GetArraySize(input);
    uint8_t values[16] = {0};
    if (!mode || capacity < 192) goto invalid;
    bool dhcp = !strcmp(mode,"dhcp");
    if (dhcp || !strcmp(mode,"static")) {
        int expected = 1;
        unsigned generation=0;
        const cJSON *link=cJSON_GetObjectItemCaseSensitive(input,"link_generation");
        if(link){
            if(dhcp || !cJSON_IsNumber(link) || !(link->valuedouble>=0 && link->valuedouble<=UINT32_MAX)
               || link->valuedouble!=(unsigned)link->valuedouble)goto invalid;
            generation=(unsigned)link->valuedouble;
            expected++;
        }
        if (!dhcp) {
            const char *keys[] = {"ip","mask","gw","dns"};
            for (int i=0; i<4; i++) {
                const cJSON *field = cJSON_GetObjectItemCaseSensitive(input,keys[i]);
                if (!field && i>=2) continue;
                if (!cJSON_IsString(field) || !parse_ipv4(field->valuestring,values+4*i)) goto invalid;
                expected++;
            }
        }
        if (count!=expected) goto invalid;
        tools_admission_enter();
        int rc = (hotspot_blocks_scan() || tools_busy()) ? 2 : net_config_start_checked(values,dhcp,link?&generation:NULL);
        int written = rc ? 0 : net_config_json(out,capacity);
        tools_admission_leave();
        if (rc==4) return failure(out,capacity,1,"link_changed");
        if (rc==1) goto invalid;
        if (rc==2) return failure(out,capacity,3,"busy");
        if (rc==3) return failure(out,capacity,5,"task_start_failed");
        if (rc || written<=0 || (size_t)written>=capacity) return failure(out,capacity,5,"config_failed");
        return 0;
    }
    bool cancel = !strcmp(mode,"cancel");
    if ((!cancel && strcmp(mode,"read")) || count!=2) goto invalid;
    const cJSON *task = cJSON_GetObjectItemCaseSensitive(input,"task");
    if (!cJSON_IsNumber(task) || !(task->valuedouble>=0 && task->valuedouble<=UINT32_MAX) ||
        task->valuedouble!=(uint32_t)task->valuedouble) goto invalid;
    tools_admission_enter();
    int written = net_config_task_json((uint32_t)task->valuedouble,cancel,out,capacity);
    tools_admission_leave();
    if (written<0) return failure(out,capacity,1,"task_changed");
    if (!written || (size_t)written>=capacity) return failure(out,capacity,5,"config_failed");
    return 0;
invalid:
    return failure(out,capacity,1,"invalid_config");
}
