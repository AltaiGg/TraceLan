#include "dhcp_probe_packets.h"
#include <string.h>
#include <stdbool.h>
static uint32_t read32(const uint8_t *p){return ((uint32_t)p[0]<<24)|((uint32_t)p[1]<<16)|((uint32_t)p[2]<<8)|p[3];}
int dhcp_discover_packet(uint32_t id,const uint8_t mac[6],uint8_t *out,size_t capacity){
 unsigned nonzero=0;for(unsigned i=0;i<6;i++)nonzero|=mac[i];
 if(capacity<300||(mac[0]&1)||!nonzero)return -1;
 memset(out,0,300);out[0]=1;out[1]=1;out[2]=6;out[4]=id>>24;out[5]=id>>16;out[6]=id>>8;out[7]=id;out[10]=0x80;memcpy(out+28,mac,6);
 const uint8_t options[]={99,130,83,99,53,1,1,55,5,1,3,6,51,54,255};memcpy(out+236,options,sizeof(options));return 300;
}
enum offer_option { MESSAGE, SERVER, MASK, GATEWAY, DNS, LEASE, OVERLOAD, OFFER_OPTION_COUNT };

struct option_value {
    uint8_t first[4];
    size_t length;
    bool present;
};

// RFC 3396 ordering is options, file, then sname. Lists only need their first address.
static int read_options(const uint8_t *data, size_t length,
                        struct option_value values[OFFER_OPTION_COUNT], bool main_field)
{
    for (size_t position = 0; position < length;) {
        unsigned code = data[position++];
        if (code == 0) continue;
        if (code == 255) return 0;
        if (position == length) return -1;
        size_t size = data[position++];
        if (size > length - position) return -1;

        enum offer_option option;
        switch (code) {
        case 53: option = MESSAGE; break;
        case 54: option = SERVER; break;
        case 1: option = MASK; break;
        case 3: option = GATEWAY; break;
        case 6: option = DNS; break;
        case 51: option = LEASE; break;
        case 52: option = OVERLOAD; break;
        default: position += size; continue;
        }
        if (option == OVERLOAD && !main_field) return -1;
        struct option_value *value = &values[option];
        value->present = true;
        for (size_t i = 0; i < size && value->length + i < sizeof(value->first); i++) {
            value->first[value->length + i] = data[position + i];
        }
        value->length += size;
        position += size;
    }
    return -1;
}

static bool ipv4_list_valid(const struct option_value *value)
{
    return !value->present || (value->length > 0 && value->length % 4 == 0);
}

int dhcp_offer_packet(const uint8_t *data, size_t length, uint32_t id, const uint8_t mac[6],
                      struct dhcp_offer *out)
{
    memset(out, 0, sizeof(*out));
    if (length < 241 || data[0] != 2 || data[1] != 1 || data[2] != 6 ||
        read32(data + 4) != id || memcmp(data + 28, mac, 6) || read32(data + 236) != 0x63825363) return -1;

    struct option_value values[OFFER_OPTION_COUNT] = {0};
    if (read_options(data + 240, length - 240, values, true)) return -1;
    uint8_t overload = values[OVERLOAD].first[0];
    if (values[OVERLOAD].present && (values[OVERLOAD].length != 1 || overload < 1 || overload > 3)) return -1;
    if ((overload & 1) && read_options(data + 108, 128, values, false)) return -1;
    if ((overload & 2) && read_options(data + 44, 64, values, false)) return -1;

    uint8_t server = values[SERVER].first[0];
    if (values[MESSAGE].length != 1 || values[MESSAGE].first[0] != 2 ||
        values[SERVER].length != 4 || !server || server == 127 || server >= 224 ||
        (values[MASK].present && values[MASK].length != 4) ||
        (values[LEASE].present && values[LEASE].length != 4) ||
        !ipv4_list_valid(&values[GATEWAY]) || !ipv4_list_valid(&values[DNS]) ||
        !data[16] || data[16] == 127 || data[16] >= 224) return -1;

    memcpy(out->server, values[SERVER].first, 4);
    memcpy(out->mask, values[MASK].first, 4);
    memcpy(out->gateway, values[GATEWAY].first, 4);
    memcpy(out->dns, values[DNS].first, 4);
    out->lease_seconds = read32(values[LEASE].first);
    memcpy(out->offered, data + 16, 4);
    return 0;
}
