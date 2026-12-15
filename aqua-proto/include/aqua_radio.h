#pragma once
#include "aqua.h"

typedef struct {
    uint8_t peer[6];
    int8_t rssi;
    uint32_t received_us;
    aqua_packet_t packet;
} aqua_event_t;

void aqua_radio_start(unsigned role);
bool aqua_radio_send(const uint8_t *, aqua_type_t, const void *, size_t, void *);
bool aqua_radio_next(aqua_event_t *);
void aqua_radio_discover(uint32_t now);
bool aqua_radio_target(uint8_t target[6], bool next, uint32_t now);
void aqua_radio_mac(uint8_t mac[6]);
uint8_t aqua_radio_home(void);
bool aqua_radio_channel(uint8_t channel, bool benchmark);
