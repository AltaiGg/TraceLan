#include <arpa/inet.h>
#include <stdio.h>
#include <string.h>
#include "probe_json.h"
#include "probe_frame.h"
#include "access_history.h"
#include "history_dispatch.inc"

int main(int argc, char **argv)
{
    if (argc != 2) return 1;
    for (unsigned i = 1; i <= 10; ++i) {
        access_history_sample(htonl(0xc0a86200u + i), inet_addr("255.255.252.0"),
                              inet_addr("192.168.99.1"), i, 100 + i);
    }
    if (!strcmp(argv[1], "reset")) access_history_reset();
    uint8_t in[PROBE_PAYLOAD_MAX + 5], out[PROBE_PAYLOAD_MAX + 6];
    struct probe_frame request;
    size_t size = fread(in, 1, sizeof in, stdin);
    if (probe_frame_decode(in, size, false, &request) || request.command != 11) return 2;
    int len = probe_dispatch(&request, strcmp(argv[1], "offline") != 0, out, sizeof out);
    if (len <= 0 || fwrite(out, 1, len, stdout) != (size_t)len) return 3;
    return 0;
}
