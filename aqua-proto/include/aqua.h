#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum { AQUA_POD=1, AQUA_TANK=2, AQUA_MAX_FISH=8, AQUA_MAX_PEERS=12, AQUA_WIRE_MAX=1470 };
enum { TOOL_FEED, TOOL_AIR, TOOL_SCRUB, TOOL_FISH, TOOL_COUNT };
typedef enum {
    POSE=1, TOSS, BUBBLE, SCOOP,
    FISH_OFFER=16, FISH_READY, FISH_COMMIT, FISH_DONE, FISH_BUSY,
    STATUS=32, PING, PONG, BEACON,
    TEST_ENTER=48, TEST_READY, TEST_PING, TEST_PONG, TEST_EXIT,
} aqua_type_t;

typedef struct __attribute__((packed)) {
    uint16_t magic;
    uint8_t version, type;
    uint16_t seq;
    uint32_t stamp;
    uint16_t size, crc;
} aqua_header_t;
typedef struct { aqua_header_t h; uint8_t bytes[AQUA_WIRE_MAX-sizeof(aqua_header_t)]; } aqua_packet_t;
typedef struct {
    uint8_t tool, kind;
    int16_t pitch10, roll10;
    uint16_t x, y, mg;
    uint8_t active, reserved;
} aqua_pose_t;
typedef struct {
    uint32_t stamp;
    uint16_t x, mg;
    uint8_t amount, kind;
    uint16_t reserved;
} aqua_action_t;
typedef struct __attribute__((packed)) {
    uint64_t uid;
    char name[24];
    uint8_t home[6], species, level;
    uint16_t length, xp;
    uint8_t hunger, trust;
    uint32_t primary, secondary;
    uint8_t markings[512], visits[192];
} aqua_fish_t;
typedef struct __attribute__((packed)) { uint64_t id; aqua_fish_t fish; } aqua_offer_t;
typedef struct { uint8_t oxygen, clarity, count; } aqua_status_t;
typedef struct __attribute__((packed)) { uint32_t group; uint8_t role, channel; } aqua_beacon_t;
typedef struct __attribute__((packed)) { uint32_t id; uint8_t channel; } aqua_probe_t;

size_t aqua_pack(aqua_packet_t *, aqua_type_t, uint16_t, uint32_t, const void *, size_t);
bool aqua_unpack(aqua_packet_t *, const void *, size_t);
uint32_t aqua_ms(void);
int aqua_clamp(int n, int minimum, int maximum);
