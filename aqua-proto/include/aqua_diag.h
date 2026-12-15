#pragma once
#include "aqua_radio.h"

enum { DIAG_SAMPLES=100 };
typedef struct { uint32_t p50, p99, jitter; uint16_t sent, count; } diag_band_t;
typedef struct {
    diag_band_t result[2];
    uint32_t samples[DIAG_SAMPLES], next, deadline, id, stamp, last, jitter;
    uint16_t pairs;
    uint8_t peer[6], state, band;
    bool finished;
} aqua_diag_t;
void aqua_diag_start(aqua_diag_t *, const uint8_t *, uint32_t);
void aqua_diag_stop(aqua_diag_t *);
void aqua_diag_tick(aqua_diag_t *, uint32_t);
bool aqua_diag_receive(aqua_diag_t *, const aqua_event_t *, bool responder, bool available, uint32_t);
