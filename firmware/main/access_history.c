#include "access_history.h"
#include <stdio.h>
#include <string.h>
#include <inttypes.h>

struct entry { uint32_t ip, mask, gw, uptime; unsigned generation; };
static struct entry rows[ACCESS_LIMIT];
static unsigned count, active;

void access_history_reset(void)
{
    memset(rows, 0, sizeof rows);
    count = active = 0;
}

void access_history_sample(uint32_t ip, uint32_t mask, uint32_t gw, unsigned generation, uint32_t uptime)
{
    if (!ip) { active = 0; return; }
    if (active && rows[0].ip == ip && rows[0].mask == mask &&
        rows[0].gw == gw && rows[0].generation == generation) return;
    if (count < ACCESS_LIMIT) ++count;
    memmove(rows + 1, rows, (count - 1) * sizeof *rows);
    rows[0] = (struct entry){ip, mask, gw, uptime, generation};
    active = 1;
}

#define OCTETS(x) ((const unsigned char *)&(x))[0], ((const unsigned char *)&(x))[1], \
                  ((const unsigned char *)&(x))[2], ((const unsigned char *)&(x))[3]
#define ADD(...) do { int len = snprintf(out, size, __VA_ARGS__); \
    if (len < 0 || (size_t)len >= size) return 5; \
    out += len; size -= len; } while (0)

int access_history_json(double n, char *out, size_t size)
{
    if (!(n >= 1 && n <= ACCESS_LIMIT) || n != (unsigned)n) return 1;
    if (!out) return 5;
    ADD("{\"rows\":[");
    for (unsigned i = 0; i < count && i < (unsigned)n; ++i) {
        const struct entry *r = &rows[i];
        ADD("%s{\"ip\":\"%u.%u.%u.%u\",\"mask\":\"%u.%u.%u.%u\","
            "\"gw\":\"%u.%u.%u.%u\",\"uptime\":%" PRIu32 "}",
            i ? "," : "", OCTETS(r->ip), OCTETS(r->mask), OCTETS(r->gw), r->uptime);
    }
    ADD("]}");
    return 0;
}
