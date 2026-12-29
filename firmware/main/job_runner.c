#include "job_runner.h"
#include "job_queue.h"
#include "tool_scheduler.h"
#include "hotspot.h"
#include "ping_tool.h"
#include "mtu_tool.h"
#include "trace_tool.h"
#include "arp_scan.h"
#include "port_scan.h"
#include "health_target.h"
#include "net_config.h"
#include "ip_range.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lwip/inet.h"
#include "lwip/sockets.h"
#include <errno.h>
#include <stdio.h>
#include <string.h>

struct network_job_request {
    esp_netif_ip_info_t source;
    unsigned link_generation;
    uint8_t address[4];
    uint8_t count;
    uint8_t end_address[4];
    bool offline_health;
    bool source_up;
};

struct tcp_job_request {
    struct network_job_request network;
    uint16_t ports[64];
};
_Static_assert(sizeof(struct tcp_job_request) <= JOB_QUEUE_INPUT_MAX, "TCP request exceeds queue capacity");

struct health_job_request {
    struct network_job_request network;
    uint16_t ports[8];
    bool full;
};

static struct job_queue queue;
static esp_netif_t *network;
static uint32_t owner = 1;
static bool ready;
static unsigned link_generation;
static uint32_t result_job;

static uint64_t now_ms(void) { return esp_timer_get_time() / 1000; }

static bool source_matches(const struct network_job_request *request)
{
    esp_netif_ip_info_t current = {0};
    return request->link_generation == __atomic_load_n(&link_generation, __ATOMIC_RELAXED) &&
        esp_netif_get_ip_info(network, &current) == ESP_OK &&
        (request->offline_health ? esp_netif_is_netif_up(network) == request->source_up :
            esp_netif_is_netif_up(network)) && current.ip.addr == request->source.ip.addr &&
        current.netmask.addr == request->source.netmask.addr && current.gw.addr == request->source.gw.addr;
}

static int read_backend(enum job_kind kind, unsigned index, char *out, size_t capacity)
{
    if (kind == JOB_HEALTH) return health_target_json(index, out, capacity);
    if (kind == JOB_TCP) return port_scan_json(out, capacity, index);
    if (kind == JOB_ARP) return arp_scan_json(out, capacity, index);
    if (kind == JOB_TRACE) return trace_tool_json(index, out, capacity);
    return kind == JOB_MTU ? mtu_tool_json(out, capacity) : ping_tool_json(out, capacity);
}

static int start_arp(const struct network_job_request *request)
{
    char start[INET_ADDRSTRLEN], end[INET_ADDRSTRLEN];
    if (!inet_ntop(AF_INET, request->address, start, sizeof(start)) ||
        !inet_ntop(AF_INET, request->end_address, end, sizeof(end))) return 1;
    return arp_scan_start(start, end);
}

static int start_tcp(const struct queued_job *job)
{
    struct tcp_job_request request;
    memcpy(&request, job->input, sizeof(request));
    int result = port_scan_config(request.network.address);
    if (!result) result = port_scan_add(request.ports, request.network.count);
    return result ? result : port_scan_start();
}

static int start_health(const struct queued_job *job)
{
    struct health_job_request request;
    memcpy(&request, job->input, sizeof(request));
    return health_target_start_queued(request.network.address, request.ports,
        request.network.count, request.full);
}

static void runner(void *arg)
{
    for (;;) {
        tools_admission_enter();
        bool fresh;
        const struct queued_job *job = job_queue_tick(&queue, now_ms(),
            !tools_backend_busy() && !hotspot_blocks_scan(), &fresh);
        if (job && job->state <= JOB_CANCELLING) {
            struct network_job_request request;
            memcpy(&request, job->input, sizeof(request));
            if (fresh) {
                result_job = 0;
                int rc = -1;
                if (source_matches(&request)) {
                    rc = job->kind == JOB_HEALTH ? start_health(job) :
                        job->kind == JOB_TCP ? start_tcp(job) :
                        job->kind == JOB_ARP ? start_arp(&request) :
                        job->kind == JOB_MTU ? mtu_tool_start(request.address) :
                        job->kind == JOB_TRACE ? trace_tool_start(request.address, request.count) :
                        ping_tool_start(request.address, request.count);
                }
                if (!rc) result_job = job->id;
                if (rc) {
                    int reason = rc == -1 ? ENETDOWN : EIO;
                    if (job->kind == JOB_HEALTH && rc == HEALTH_START_ADDRESS_MODE_UNKNOWN) reason = ENETRESET;
                    job_queue_finish(&queue, job->owner, job->id, reason, now_ms());
                }
            } else {
                if (!source_matches(&request) && job->state == JOB_RUNNING) {
                    queue.jobs[queue.active].state = JOB_CANCELLING;
                    queue.jobs[queue.active].reason = ENETDOWN;
                }
                if (job->state == JOB_CANCELLING) {
                    if (job->kind == JOB_MTU) mtu_tool_cancel();
                    else if (job->kind == JOB_TRACE) trace_tool_cancel();
                    else if (job->kind == JOB_ARP) arp_scan_cancel();
                    else if (job->kind == JOB_TCP) port_scan_cancel();
                    else if (job->kind == JOB_HEALTH) health_target_cancel();
                    else ping_tool_cancel();
                }
                if (!(job->kind == JOB_MTU ? mtu_tool_running() :
                    job->kind == JOB_TRACE ? trace_tool_running() :
                    job->kind == JOB_ARP ? arp_scan_running() :
                    job->kind == JOB_TCP ? port_scan_running() :
                    job->kind == JOB_HEALTH ? health_target_running() : ping_tool_running())) {
                    char result[480];
                    int length = read_backend(job->kind, 0, result, sizeof(result));
                    cJSON *json = length > 0 && length < sizeof(result) ? cJSON_Parse(result) : NULL;
                    int status = cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(json, "state"));
                    int backend_error = (job->kind == JOB_HEALTH || job->kind == JOB_ARP) ?
                        (int)cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(json, "error")) : 0;
                    cJSON_Delete(json);
                    job_queue_finish(&queue, job->owner, job->id,
                        status == 2 ? 0 : status == 3 ? ECANCELED : backend_error ? backend_error : EIO, now_ms());
                }
            }
        }
        tools_admission_leave();
        vTaskDelay(pdMS_TO_TICKS(50));
    }
}

void job_runner_init(esp_netif_t *eth)
{
    network = eth;
    job_queue_init(&queue);
    ready = xTaskCreate(runner, "job_runner", 4096, NULL, 3, NULL) == pdPASS;
}

bool job_runner_reserved(void)
{
    tools_admission_enter();
    bool reserved = ready && job_queue_reserved(&queue);
    tools_admission_leave();
    return reserved;
}

void job_runner_disconnect(void)
{
    tools_admission_enter();
    if (ready) job_queue_disconnect(&queue, owner, now_ms());
    if (!++owner) ++owner;
    tools_admission_leave();
}

static bool integer(const cJSON *item, double min, double max)
{
    return cJSON_IsNumber(item) && item->valuedouble >= min && item->valuedouble <= max &&
        item->valuedouble == (uint32_t)item->valuedouble;
}

uint8_t job_runner_command(const cJSON *input, char *out, size_t capacity)
{
    const char *op = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(input, "op"));
    uint8_t status = 1;
    snprintf(out, capacity, "{}");
    tools_admission_enter();
    if (!ready) { status = 5; goto end; }
    if (!op) goto end;
    if (!strcmp(op, "submit_health")) {
        const char *ip = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(input, "ip"));
        const cJSON *ports = cJSON_GetObjectItemCaseSensitive(input, "ports");
        const cJSON *full = cJSON_GetObjectItemCaseSensitive(input, "full");
        int count = cJSON_GetArraySize(ports);
        struct health_job_request request = {0};
        struct in_addr address;
        if (cJSON_GetArraySize(input) != 4 || !cJSON_IsBool(full) || !ip ||
            inet_pton(AF_INET, ip, &address) != 1 || !cJSON_IsArray(ports) || count > 8) goto end;
        request.full = cJSON_IsTrue(full);
        request.network.offline_health = request.full;
        request.network.link_generation = __atomic_load_n(&link_generation, __ATOMIC_RELAXED);
        request.network.source_up = esp_netif_is_netif_up(network);
        if (esp_netif_get_ip_info(network, &request.network.source) != ESP_OK ||
            (!request.full && (!request.network.source.ip.addr || !request.network.source_up))) goto end;
        memcpy(request.network.address, &address.s_addr, sizeof(request.network.address));
        bool optional = request.full && !address.s_addr && !count;
        if (!optional && (!request.network.address[0] || request.network.address[0] == 127 ||
            request.network.address[0] >= 224)) goto end;
        const cJSON *port;
        cJSON_ArrayForEach(port, ports) {
            if (!integer(port, 1, 65535)) goto end;
            for (unsigned i = 0; i < request.network.count; i++) {
                if (request.ports[i] == port->valueint) goto end;
            }
            request.ports[request.network.count++] = port->valueint;
        }
        if (request.full && net_config_mode() < 0) {
            status = 3;
            snprintf(out, capacity, "{\"error\":\"address_mode_unknown\"}");
            goto end;
        }
        uint32_t id;
        int rc = job_queue_submit(&queue, owner, JOB_HEALTH, &request, sizeof(request),
            request.full ? 35000 : 20000, now_ms(), &id);
        status = rc ? 3 : 0;
        if (!rc) snprintf(out, capacity, "{\"job\":%u,\"state\":1}", (unsigned)id);
        goto end;
    }
    if (!strcmp(op, "submit_tcp")) {
        const char *ip = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(input, "ip"));
        const cJSON *ports = cJSON_GetObjectItemCaseSensitive(input, "ports");
        int count = cJSON_GetArraySize(ports);
        struct tcp_job_request request = {0};
        struct in_addr address;
        request.network.link_generation = __atomic_load_n(&link_generation, __ATOMIC_RELAXED);
        if (cJSON_GetArraySize(input) != 3 || !ip || inet_pton(AF_INET, ip, &address) != 1 ||
            !cJSON_IsArray(ports) || count < 1 || count > 64 ||
            esp_netif_get_ip_info(network, &request.network.source) != ESP_OK ||
            !request.network.source.ip.addr || !esp_netif_is_netif_up(network)) goto end;
        memcpy(request.network.address, &address.s_addr, sizeof(request.network.address));
        if (!request.network.address[0] || request.network.address[0] == 127 ||
            request.network.address[0] >= 224) goto end;
        const cJSON *port;
        cJSON_ArrayForEach(port, ports) {
            if (!integer(port, 1, 65535)) goto end;
            request.ports[request.network.count++] = port->valueint;
        }
        uint32_t id;
        int rc = job_queue_submit(&queue, owner, JOB_TCP, &request, sizeof(request),
            count * 500u + 5000u, now_ms(), &id);
        status = rc ? 3 : 0;
        if (!rc) snprintf(out, capacity, "{\"job\":%u,\"state\":1}", (unsigned)id);
        goto end;
    }
    if (!strcmp(op, "submit_arp")) {
        const char *start = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(input, "start"));
        const char *end = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(input, "end"));
        struct in_addr first, last;
        struct network_job_request request = {0};
        request.link_generation = __atomic_load_n(&link_generation, __ATOMIC_RELAXED);
        if (cJSON_GetArraySize(input) != 3 || !start || !end ||
            inet_pton(AF_INET, start, &first) != 1 || inet_pton(AF_INET, end, &last) != 1 ||
            esp_netif_get_ip_info(network, &request.source) != ESP_OK ||
            !request.source.ip.addr || !esp_netif_is_netif_up(network)) goto end;
        uint32_t lo = ntohl(first.s_addr), hi = ntohl(last.s_addr);
        if (validate_ip_range(lo, hi, ntohl(request.source.ip.addr),
            ntohl(request.source.netmask.addr), 1024)) goto end;
        memcpy(request.address, &first.s_addr, sizeof(request.address));
        memcpy(request.end_address, &last.s_addr, sizeof(request.end_address));
        uint32_t id;
        int rc = job_queue_submit(&queue, owner, JOB_ARP, &request, sizeof(request),
            290000u, now_ms(), &id);
        status = rc ? 3 : 0;
        if (!rc) snprintf(out, capacity, "{\"job\":%u,\"state\":1}", (unsigned)id);
        goto end;
    }
    if (!strcmp(op, "submit") || !strcmp(op, "submit_mtu") || !strcmp(op, "submit_trace")) {
        bool mtu = !strcmp(op, "submit_mtu");
        bool trace = !strcmp(op, "submit_trace");
        const char *ip = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(input, "ip"));
        const cJSON *count = cJSON_GetObjectItemCaseSensitive(input, "count");
        struct network_job_request request = {0};
        request.link_generation = __atomic_load_n(&link_generation, __ATOMIC_RELAXED);
        struct in_addr address;
        if (cJSON_GetArraySize(input) != (mtu ? 2 : 3) || !ip || inet_pton(AF_INET, ip, &address) != 1 ||
            (!mtu && !integer(count, 1, trace ? 16 : 100))) goto end;
        memcpy(request.address, &address.s_addr, 4);
        if (!request.address[0] || request.address[0] == 127 || request.address[0] >= 224 ||
            esp_netif_get_ip_info(network, &request.source) != ESP_OK ||
            !request.source.ip.addr || !esp_netif_is_netif_up(network)) goto end;
        if (!mtu) request.count = count->valuedouble;
        uint32_t id;
        int rc = job_queue_submit(&queue, owner, mtu ? JOB_MTU : trace ? JOB_TRACE : JOB_PING, &request, sizeof(request),
            mtu ? 60000u : request.count * 1000u + 5000u, now_ms(), &id);
        status = rc ? 3 : 0;
        if (!rc) snprintf(out, capacity, "{\"job\":%u,\"state\":1}", (unsigned)id);
        goto end;
    }
    const cJSON *id_value = cJSON_GetObjectItemCaseSensitive(input, "job");
    const cJSON *page = cJSON_GetObjectItemCaseSensitive(input, "index");
    if (cJSON_GetArraySize(input) != (page ? 3 : 2) || !integer(id_value, 1, UINT32_MAX) ||
        (page && (strcmp(op, "read") || !integer(page, 0, 1024)))) goto end;
    uint32_t id = id_value->valuedouble;
    const struct queued_job *job = job_queue_find(&queue, owner, id);
    if (!job) { status = 6; goto end; }
    if (page && job->kind != JOB_ARP &&
        !(job->kind == JOB_TRACE && page->valueint <= 15) &&
        !(job->kind == JOB_TCP && page->valueint <= 64) &&
        !(job->kind == JOB_HEALTH && page->valueint <= 13)) goto end;
    if (!strcmp(op, "ack")) {
        status = job_queue_ack(&queue, owner, id) ? 3 : 0;
        goto end;
    }
    if (!strcmp(op, "cancel")) job_queue_cancel(&queue, owner, id, now_ms());
    else if (strcmp(op, "read")) goto end;
    char result[480] = "null";
    bool running = job->state == JOB_RUNNING || job->state == JOB_CANCELLING;
    if (result_job == id && (running || !job_queue_retain_result(&queue, owner, id, now_ms()))) {
        int n = read_backend(job->kind, page ? page->valueint : 0, result, sizeof(result));
        if (n < 0 || n >= sizeof(result)) strcpy(result, "null");
    }
    unsigned position = 0;
    const char *wait = "";
    if (job->state == JOB_QUEUED) {
        position = 1;
        for (unsigned i = 0; i < JOB_QUEUE_CAPACITY; i++) {
            const struct queued_job *other = &queue.jobs[i];
            if (other->state == JOB_QUEUED && other->ticket < job->ticket) position++;
        }
        if (hotspot_blocks_scan()) wait = "hotspot";
        else if (queue.active >= 0 && queue.jobs[queue.active].state >= JOB_DONE) wait = "result";
        else if (queue.active >= 0 || tools_backend_busy() || position > 1) wait = "busy";
    }
    int n = snprintf(out, capacity,
        "{\"job\":%u,\"state\":%u,\"reason\":%d,\"position\":%u,\"wait\":\"%s\",\"result\":%s}",
        (unsigned)id, job->state, job->reason, position, wait, result);
    status = n < 0 || n >= capacity ? 5 : 0;
    if (status) snprintf(out, capacity, "{}");
end:
    tools_admission_leave();
    return status;
}

bool job_runner_controls_ping(void)
{
    tools_admission_enter();
    bool active = ready && job_queue_controls_tools(&queue);
    tools_admission_leave();
    return active;
}

bool job_runner_controls_mtu(void)
{
    tools_admission_enter();
    bool controlled = ready && queue.active >= 0 && queue.jobs[queue.active].kind == JOB_MTU;
    tools_admission_leave();
    return controlled;
}

bool job_runner_controls_trace(void)
{
    tools_admission_enter();
    bool controlled = ready && queue.active >= 0 && queue.jobs[queue.active].kind == JOB_TRACE;
    tools_admission_leave();
    return controlled;
}

bool job_runner_controls_arp(void)
{
    tools_admission_enter();
    bool controlled = ready && queue.active >= 0 && queue.jobs[queue.active].kind == JOB_ARP;
    tools_admission_leave();
    return controlled;
}

bool job_runner_controls_tcp(void)
{
    tools_admission_enter();
    bool controlled = ready && queue.active >= 0 && queue.jobs[queue.active].kind == JOB_TCP;
    tools_admission_leave();
    return controlled;
}

void job_runner_link_down(void)
{
    __atomic_add_fetch(&link_generation, 1, __ATOMIC_RELAXED);
}

unsigned job_runner_events(struct job_event_snapshot *out, unsigned capacity)
{
    unsigned count = 0;
    tools_admission_enter();
    if (ready) {
        for (unsigned i = 0; i < JOB_QUEUE_CAPACITY && count < capacity; i++) {
            const struct queued_job *job = &queue.jobs[i];
            if (job->state == JOB_FREE || job->owner != owner || job->discard) continue;
            out[count++] = (struct job_event_snapshot){
                .id = job->id, .kind = job->kind, .state = job->state, .reason = job->reason
            };
        }
    }
    tools_admission_leave();
    return count;
}

unsigned job_runner_link_generation(void)
{
    return __atomic_load_n(&link_generation, __ATOMIC_RELAXED);
}
