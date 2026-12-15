#include "aqua.h"
#include <string.h>

_Static_assert(sizeof(aqua_header_t)==14 && sizeof(aqua_pose_t)==14, "Wire layout");
_Static_assert(sizeof(aqua_offer_t)+sizeof(aqua_header_t)<=AQUA_WIRE_MAX &&
               sizeof(aqua_offer_t)>250, "One ESP-NOW v2 packet");

static size_t payload_size(aqua_type_t t)
{
    switch (t) {
    case POSE: return sizeof(aqua_pose_t);
    case TOSS: case BUBBLE: case SCOOP: return sizeof(aqua_action_t);
    case FISH_OFFER: return sizeof(aqua_offer_t);
    case FISH_READY: case FISH_COMMIT: case FISH_DONE: case FISH_BUSY: return sizeof(uint64_t);
    case BEACON: return sizeof(aqua_beacon_t);
    case STATUS: return sizeof(aqua_status_t);
    case PING: case PONG: return sizeof(uint32_t);
    case TEST_ENTER: case TEST_READY: case TEST_PING: case TEST_PONG: case TEST_EXIT:
        return sizeof(aqua_probe_t);
    }
    return 0;
}

static uint16_t crc16(uint16_t crc, const uint8_t *data, size_t size)
{
    for (size_t i=0; i<size; ++i) {
        crc ^= (uint16_t)data[i]<<8;
        for (int bit=0; bit<8; ++bit)
            crc = (uint16_t)((crc<<1) ^ ((crc&0x8000) ? 0x1021 : 0));
    }
    return crc;
}

static uint16_t checksum(const aqua_packet_t *p)
{
    return crc16(crc16(0xffff, (const uint8_t *)&p->h, offsetof(aqua_header_t, crc)),
                 p->bytes, p->h.size);
}

size_t aqua_pack(aqua_packet_t *p, aqua_type_t t, uint16_t seq, uint32_t stamp,
                 const void *data, size_t size)
{
    if (!size || size!=payload_size(t) || size>sizeof(p->bytes))
        return 0;
    p->h = (aqua_header_t){0xc5f1, 2, t, seq, stamp, size, 0};
    memcpy(p->bytes, data, size);
    p->h.crc = checksum(p);
    return sizeof(p->h)+size;
}

bool aqua_unpack(aqua_packet_t *p, const void *data, size_t size)
{
    if (size<sizeof(p->h) || size>AQUA_WIRE_MAX)
        return false;
    memcpy(&p->h, data, sizeof(p->h));
    if (p->h.magic!=0xc5f1 || p->h.version!=2 || !p->h.size ||
        p->h.size!=size-sizeof(p->h) || p->h.size!=payload_size(p->h.type))
        return false;
    memcpy(p->bytes, (const uint8_t *)data+sizeof(p->h), p->h.size);
    return p->h.crc==checksum(p);
}

int aqua_clamp(int n, int min, int max)
{
    if (n<min) return min;
    return n>max ? max : n;
}
