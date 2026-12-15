#include "aqua_transfer.h"
#include <string.h>

bool aqua_transfer_busy(const aqua_transfer_t *t)
{
    return t->db.outgoing.id || t->db.incoming.offer.id;
}

bool aqua_save(aqua_transfer_t *t)
{
    return t->persist(&t->db, t->ctx);
}

static bool commit(aqua_transfer_t *t)
{
    if (aqua_save(t))
        return true;
    t->db = t->rollback;
    return false;
}

static int fish_index(const aqua_inventory_t *db, uint64_t uid)
{
    for (int i=0; i<db->count; ++i)
        if (db->fish[i].uid==uid)
            return i;
    return -1;
}

bool aqua_start_transfer(aqua_transfer_t *t, const uint8_t peer[6], uint64_t uid)
{
    if (aqua_transfer_busy(t) || fish_index(&t->db, uid)<0)
        return false;
    t->rollback = t->db;
    memcpy(t->db.outgoing.mac, peer, 6);
    t->db.outgoing.committed = false;
    t->db.outgoing.id = ++t->db.serial;
    t->db.outgoing.uid = uid;
    t->retry_at = 0;
    t->rejected = false;
    return commit(t);
}

static void send_id(aqua_transfer_t *t, const uint8_t *peer, aqua_type_t type, uint64_t id)
{
    t->send(peer, type, &id, sizeof(id), t->ctx);
}

static aqua_receipt_t *receipt_for(aqua_transfer_t *t, const uint8_t *peer)
{
    aqua_receipt_t *empty = NULL;
    for (int i=0; i<AQUA_MAX_PEERS; ++i) {
        aqua_receipt_t *r = &t->db.receipts[i];
        if (r->id && !memcmp(r->mac, peer, 6))
            return r;
        if (!r->id && !empty)
            empty = r;
    }
    return empty;
}

static void receive_offer(aqua_transfer_t *t, const uint8_t *peer, const aqua_offer_t *offer)
{
    aqua_receipt_t *r = receipt_for(t, peer);
    uint64_t id = offer->id;
    if (!id || !offer->fish.uid || offer->fish.species>3)
        return;
    if (r && r->id>=id) {
        send_id(t, peer, r->id==id && r->rejected ? FISH_BUSY : FISH_DONE, id);
    } else if (t->db.incoming.offer.id==id && !memcmp(t->db.incoming.mac, peer, 6)) {
        send_id(t, peer, FISH_READY, id);
    } else if (!r || aqua_transfer_busy(t) || t->db.count>=t->capacity ||
               fish_index(&t->db, offer->fish.uid)>=0) {
        if (r) {
            // Remember a refusal so a delayed duplicate cannot create an orphaned reservation.
            t->rollback = t->db;
            memcpy(r->mac, peer, 6);
            r->id = id;
            r->rejected = true;
            if (!commit(t))
                return;
        }
        send_id(t, peer, FISH_BUSY, id);
    } else {
        t->rollback = t->db;
        memcpy(t->db.incoming.mac, peer, 6);
        t->db.incoming.offer = *offer;
        t->db.incoming.offer.fish.name[23] = 0;
        if (commit(t))
            send_id(t, peer, FISH_READY, id);
    }
}

static void receive_commit(aqua_transfer_t *t, const uint8_t *peer, uint64_t id)
{
    aqua_receipt_t *r = receipt_for(t, peer);
    if (r && r->id>=id) {
        if (r->id!=id || !r->rejected)
            send_id(t, peer, FISH_DONE, id);
    } else if (r && t->db.incoming.offer.id==id && !memcmp(t->db.incoming.mac, peer, 6) &&
               t->db.count<t->capacity) {
        t->rollback = t->db;
        aqua_fish_t *fish = &t->db.fish[t->db.count++];
        *fish = t->db.incoming.offer.fish;
        if (t->capacity > 1) {
            enum { VISIT_BYTES = 24 };
            memmove(fish->visits + VISIT_BYTES, fish->visits, sizeof(fish->visits) - VISIT_BYTES);
            memset(fish->visits, 0, VISIT_BYTES);
            memcpy(fish->visits, t->local_mac, 6);
            memcpy(fish->visits + 6, peer, 6);
            memcpy(fish->visits + 12, &id, sizeof(id));
        }
        memset(&t->db.incoming, 0, sizeof(t->db.incoming));
        memcpy(r->mac, peer, 6);
        r->id = id;
        r->rejected = false;
        if (commit(t))
            send_id(t, peer, FISH_DONE, id);
    }
}

bool aqua_transfer_input(aqua_transfer_t *t, const uint8_t peer[6], aqua_type_t type, const void *data)
{
    if (type<FISH_OFFER || type>FISH_BUSY)
        return false;
    if (type==FISH_OFFER) {
        aqua_offer_t offer;
        memcpy(&offer, data, sizeof(offer));
        receive_offer(t, peer, &offer);
        return true;
    }
    uint64_t id;
    memcpy(&id, data, sizeof(id));
    if (!id)
        return true;
    if (type==FISH_COMMIT) {
        receive_commit(t, peer, id);
        return true;
    }
    if (t->db.outgoing.id!=id || memcmp(t->db.outgoing.mac, peer, 6))
        return true;
    if (type==FISH_READY && !t->db.outgoing.committed) {
        int i = fish_index(&t->db, t->db.outgoing.uid);
        if (i>=0) {
            t->rollback = t->db;
            t->db.fish[i] = t->db.fish[--t->db.count];
            t->db.outgoing.committed = true;
            if (commit(t))
                t->retry_at = 0;
        }
    } else if ((type==FISH_DONE && t->db.outgoing.committed) ||
               (type==FISH_BUSY && !t->db.outgoing.committed)) {
        t->rollback = t->db;
        memset(&t->db.outgoing, 0, sizeof(t->db.outgoing));
        if (commit(t))
            t->rejected = type==FISH_BUSY;
    }
    return true;
}

void aqua_transfer_tick(aqua_transfer_t *t, uint32_t now)
{
    if (!t->db.outgoing.id || (t->retry_at && (int32_t)(now-t->retry_at)<0))
        return;
    t->retry_at = now+250;
    if (t->db.outgoing.committed) {
        send_id(t, t->db.outgoing.mac, FISH_COMMIT, t->db.outgoing.id);
    } else {
        int i = fish_index(&t->db, t->db.outgoing.uid);
        if (i>=0) {
            aqua_offer_t offer = {.id=t->db.outgoing.id, .fish=t->db.fish[i]};
            t->send(t->db.outgoing.mac, FISH_OFFER, &offer, sizeof(offer), t->ctx);
        }
    }
}
