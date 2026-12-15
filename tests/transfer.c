#include "aqua_transfer.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

typedef struct {
    uint8_t mac[6], peer[6];
    aqua_inventory_t saved;
    aqua_type_t sent;
    uint8_t payload[sizeof(aqua_offer_t)];
    bool fail;
} fake_t;

static bool save(const aqua_inventory_t *db,void *ctx)
{
    fake_t *f=ctx;
    if (f->fail)
        return false;
    f->saved=*db;
    return true;
}

static bool send(const uint8_t *peer,aqua_type_t type,const void *data,size_t len,void *ctx)
{
    fake_t *f=ctx;
    assert(len<=sizeof(f->payload));
    memcpy(f->peer,peer,6);
    f->sent=type;
    memcpy(f->payload,data,len);
    return true;
}

static void boot(aqua_transfer_t *t,fake_t *f,unsigned capacity)
{
    memset(t,0,sizeof(*t));
    t->db=f->saved;
    t->persist=save;
    t->send=send;
    t->ctx=f;
    t->capacity=capacity;
    f->sent=0;
}

static void deliver(fake_t *src,fake_t *dst,aqua_transfer_t *t,aqua_type_t expected)
{
    assert(src->sent==expected && !memcmp(src->peer,dst->mac,6));
    assert(aqua_transfer_input(t,src->mac,src->sent,src->payload));
}

int main(void)
{
    static aqua_transfer_t tank,pod;
    static fake_t a={.mac={1}}, b={.mac={2}};
    boot(&tank,&a,8);
    boot(&pod,&b,1);
    tank.db.fish[0]=(aqua_fish_t){.uid=42,.name="KOI",.level=1,.species=1,.length=33};
    tank.db.count=1;

    assert(aqua_start_transfer(&tank,b.mac,42));
    aqua_transfer_tick(&tank,1);
    aqua_packet_t encoded, decoded;
    size_t size=aqua_pack(&encoded,FISH_OFFER,0,1,a.payload,sizeof(aqua_offer_t));
    assert(size>250 && aqua_unpack(&decoded,&encoded,size));
    encoded.bytes[30]^=2;
    assert(!aqua_unpack(&decoded,&encoded,size));
    assert(!aqua_unpack(&decoded,&encoded,size-1));

    b.fail=true;
    deliver(&a,&b,&pod,FISH_OFFER);
    assert(!b.sent && !aqua_transfer_busy(&pod));
    b.fail=false;
    deliver(&a,&b,&pod,FISH_OFFER); // Lost READY
    assert(b.sent==FISH_READY && pod.db.count==0);
    boot(&pod,&b,1);
    deliver(&a,&b,&pod,FISH_OFFER);
    deliver(&b,&a,&tank,FISH_READY);
    assert(!tank.db.count && !pod.db.count);
    boot(&tank,&a,8);
    aqua_transfer_tick(&tank,300);
    deliver(&a,&b,&pod,FISH_COMMIT); // Lost DONE
    assert(pod.db.count==1 && pod.db.fish[0].uid==42);
    boot(&pod,&b,1);
    aqua_transfer_tick(&tank,600);
    deliver(&a,&b,&pod,FISH_COMMIT);
    deliver(&b,&a,&tank,FISH_DONE);
    assert(pod.db.count==1 && !aqua_transfer_busy(&tank) && !aqua_transfer_busy(&pod));

    tank.db.fish[0]=(aqua_fish_t){.uid=43};
    tank.db.count=1;
    assert(aqua_start_transfer(&tank,b.mac,43));
    aqua_transfer_tick(&tank,800);
    deliver(&a,&b,&pod,FISH_OFFER); // Pod full
    assert(b.sent==FISH_BUSY);
    pod.db.count=0; // A retry of the refused offer cannot reserve empty space.
    deliver(&a,&b,&pod,FISH_OFFER);
    deliver(&b,&a,&tank,FISH_BUSY);
    assert(pod.db.count==0 && !aqua_transfer_busy(&pod));
    assert(tank.db.count==1 && tank.rejected);
    puts("Aquarium wire CRC, transfer recovery and refusal tests passed");
}
