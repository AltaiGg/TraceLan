#pragma once
#include "cJSON.h"
#include <stddef.h>
/* Returns owned root object, or NULL. Caller must cJSON_Delete after dispatch. */
cJSON *probe_json_object(const unsigned char *data,size_t length);
