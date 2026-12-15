#pragma once
#include "aqua.h"

typedef struct { uint8_t mac[6]; bool rejected; uint64_t id; } aqua_receipt_t;
typedef struct {
    uint64_t serial;
    uint8_t count;
    aqua_fish_t fish[AQUA_MAX_FISH];
    struct { uint8_t mac[6]; bool committed; uint64_t id, uid; } outgoing;
    struct { uint8_t mac[6]; aqua_offer_t offer; } incoming;
    aqua_receipt_t receipts[AQUA_MAX_PEERS];
} aqua_inventory_t;

typedef struct {
    aqua_inventory_t db, rollback;
    bool (*persist)(const aqua_inventory_t *, void *);
    bool (*send)(const uint8_t *, aqua_type_t, const void *, size_t, void *);
    void *ctx;
    uint32_t retry_at;
    uint8_t capacity;
    uint8_t local_mac[6];
    bool rejected;
} aqua_transfer_t;

void aqua_storage_open(aqua_transfer_t *, unsigned role);
bool aqua_start_transfer(aqua_transfer_t *, const uint8_t peer[6], uint64_t uid);
bool aqua_transfer_input(aqua_transfer_t *, const uint8_t peer[6], aqua_type_t, const void *);
void aqua_transfer_tick(aqua_transfer_t *, uint32_t now);
bool aqua_transfer_busy(const aqua_transfer_t *);
bool aqua_save(aqua_transfer_t *);
