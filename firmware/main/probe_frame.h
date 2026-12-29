#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#define PROBE_PAYLOAD_MAX 4096
struct probe_frame { uint8_t command,sequence,status; const uint8_t *payload; uint16_t length; bool response; };
/* Complete request/response frames only. JSON syntax and command authorization are separate gates. */
int probe_frame_decode(const uint8_t *data,size_t size,bool response,struct probe_frame *out);
int probe_frame_encode(uint8_t command,uint8_t sequence,uint8_t status,bool response,const uint8_t *payload,size_t length,uint8_t *out,size_t capacity);
