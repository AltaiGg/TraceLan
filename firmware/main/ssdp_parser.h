#pragma once
#include <stddef.h>
#include <stdbool.h>
struct ssdp_record {char server[65],location[145],usn[129],service[97];bool truncated;};
int ssdp_parse(const char *packet,size_t length,struct ssdp_record *record);
