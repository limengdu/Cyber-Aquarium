#pragma once
#include <stdint.h>
#include <stddef.h>

static inline uint32_t esp_random(void)
{
    static uint32_t state=0x19781992u;
    state=state*1664525u+1013904223u;
    return state;
}

static inline void esp_fill_random(void *dest,size_t size)
{
    for (size_t i=0;i<size;++i)
        ((uint8_t *)dest)[i]=esp_random()>>24;
}
