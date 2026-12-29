#include "identify_command.h"
#include "job_runner.h"
#include "lwip/inet.h"
#include "lwip/sockets.h"
#include <stdbool.h>
#include <limits.h>

static unsigned session;

unsigned identify_session(void)
{
    return __atomic_load_n(&session, __ATOMIC_RELAXED);
}

void identify_invalidate_observations(void)
{
    __atomic_add_fetch(&session, 1, __ATOMIC_RELAXED);
}

uint8_t identify_command(const cJSON *input, char *out, size_t capacity)
{
    if (!out || capacity > INT_MAX || !capacity) return 5;
    const char *target = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(input, "ip"));
    struct in_addr address;
    if (cJSON_GetArraySize(input) != 1 || !target || inet_pton(AF_INET, target, &address) != 1) return 1;
    uint32_t host = ntohl(address.s_addr);
    unsigned first = host >> 24;
    if (!first || first == 127 || first >= 224) return 1;

    const unsigned link = job_runner_link_generation();
    const unsigned owner = identify_session();
    cJSON *answer = cJSON_CreateObject();
    if (!answer) return 5;
    cJSON *evidence = cJSON_AddObjectToObject(answer, "evidence");
    uint8_t status = 5;
    if (evidence && cJSON_AddStringToObject(answer, "ip", target)) {
        identify_append_arp(address.s_addr, evidence);
        identify_append_tcp(address.s_addr, evidence);
        identify_append_http(target, evidence);
        identify_append_snmp(address.s_addr, evidence);
        if (link != job_runner_link_generation() || owner != identify_session()) status = 3;
        else {
            bool fits = cJSON_PrintPreallocated(answer, out, capacity, false);
            if (!fits && cJSON_AddBoolToObject(answer, "details_limited", true)) {
                const char *optional[] = {"http", "sys_descr", "open_ports"};
                for (size_t i = 0; !fits && i < sizeof optional / sizeof *optional; ++i) {
                    cJSON_DeleteItemFromObjectCaseSensitive(evidence, optional[i]);
                    fits = cJSON_PrintPreallocated(answer, out, capacity, false);
                }
            }
            if (fits) status = 0;
        }
    }
    cJSON_Delete(answer);
    return status;
}
