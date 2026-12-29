#pragma once
#include "esp_netif.h"
#include "cJSON.h"
void job_runner_init(esp_netif_t *eth);
void job_runner_disconnect(void);
bool job_runner_reserved(void);
uint8_t job_runner_command(const cJSON *input, char *out, size_t capacity);
bool job_runner_controls_ping(void);
void job_runner_link_down(void);
bool job_runner_controls_mtu(void);
bool job_runner_controls_trace(void);
bool job_runner_controls_arp(void);
bool job_runner_controls_tcp(void);

struct job_event_snapshot { uint32_t id; uint8_t kind, state; int32_t reason; };
unsigned job_runner_events(struct job_event_snapshot *out, unsigned capacity);

unsigned job_runner_link_generation(void);
