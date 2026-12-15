#include "aqua_diag.h"
#include "esp_random.h"
#include "esp_timer.h"
#include <stdlib.h>
#include <string.h>

enum { IDLE, START, TUNE, RUN, WAIT, ARM_REMOTE, RUN_REMOTE };
static uint8_t channel(const aqua_diag_t *d) { return d->band ? aqua_radio_home() : 6; }
static bool send(aqua_diag_t *d, aqua_type_t type, uint32_t id)
{
    aqua_probe_t probe = {id,channel(d)};
    return aqua_radio_send(d->peer,type,&probe,sizeof(probe),NULL);
}

void aqua_diag_start(aqua_diag_t *d, const uint8_t *peer, uint32_t now)
{
    memset(d,0,sizeof(*d));
    memcpy(d->peer,peer,6);
    d->state = START;
    d->id = esp_random();
    d->deadline = now+1100;
}

void aqua_diag_stop(aqua_diag_t *d)
{
    if (d->state) {
        send(d,TEST_EXIT,d->id);
        aqua_radio_channel(aqua_radio_home(),false);
    }
    d->state = IDLE;
}

static int compare(const void *a,const void *b)
{
    uint32_t x=*(const uint32_t *)a, y=*(const uint32_t *)b;
    return (x>y)-(x<y);
}

static void finish(aqua_diag_t *d, uint32_t now)
{
    diag_band_t *r = &d->result[d->band];
    if (r->count) {
        qsort(d->samples,r->count,sizeof(d->samples[0]),compare);
        r->p50 = d->samples[(r->count-1)/2];
        r->p99 = d->samples[(r->count*99+99)/100-1];
        r->jitter = d->pairs ? d->jitter/d->pairs : 0;
    }
    aqua_diag_stop(d);
    d->state = WAIT;
    d->next = now+1400;
}

void aqua_diag_tick(aqua_diag_t *d, uint32_t now)
{
    if (!d->state || (int32_t)(now-d->next)<0)
        return;
    switch (d->state) {
    case START:
        if ((int32_t)(now-d->deadline)>=0)
            finish(d,now);
        else if (send(d,TEST_ENTER,d->id))
            d->next=now+125;
        break;
    case TUNE:
        if (!aqua_radio_channel(channel(d),true))
            finish(d,now);
        else {
            d->state=RUN;
            d->next=now+35;
            d->deadline=now+4000;
        }
        break;
    case RUN: {
        diag_band_t *r=&d->result[d->band];
        if (d->stamp)
            d->last=0;
        d->stamp=0;
        if (r->sent==DIAG_SAMPLES || (int32_t)(now-d->deadline)>=0)
            finish(d,now);
        else {
            uint32_t stamp=esp_timer_get_time();
            if (send(d,TEST_PING,d->id+r->sent+1)) {
                ++r->sent;
                d->stamp=stamp;
                d->next=now+20;
            }
        }
        break;
    }
    case WAIT:
        if (d->band) {
            d->state=IDLE;
            d->finished=true;
        } else {
            d->band=1;
            d->id=esp_random();
            d->state=START;
            d->deadline=now+1100;
            d->stamp=d->last=d->jitter=d->pairs=0;
        }
        break;
    case ARM_REMOTE:
        if (aqua_radio_channel(channel(d),true)) {
            d->state=RUN_REMOTE;
            d->next=now+1250;
        } else {
            aqua_diag_stop(d);
        }
        break;
    case RUN_REMOTE:
        aqua_diag_stop(d);
        break;
    default: break;
    }
}

bool aqua_diag_receive(aqua_diag_t *d, const aqua_event_t *event, bool responder,
                       bool available, uint32_t now)
{
    aqua_type_t type=event->packet.h.type;
    if (type<TEST_ENTER || type>TEST_EXIT)
        return false;
    aqua_probe_t msg;
    memcpy(&msg,event->packet.bytes,sizeof(msg));
    if (msg.channel!=6 && msg.channel!=aqua_radio_home())
        return true;
    if (responder && type==TEST_ENTER && available && !d->state) {
        memcpy(d->peer,event->peer,6);
        d->id=msg.id;
        d->band=msg.channel!=6;
        if (send(d,TEST_READY,d->id)) {
            d->state=ARM_REMOTE;
            d->next=now+75;
        }
        return true;
    }
    if (memcmp(event->peer,d->peer,6) || msg.channel!=channel(d))
        return true;
    if (type==TEST_READY && d->state==START && msg.id==d->id) {
        d->state=TUNE;
        d->next=now+100;
    } else if (d->state>=ARM_REMOTE && type==TEST_EXIT && msg.id==d->id) {
        aqua_diag_stop(d);
    } else if (d->state==RUN_REMOTE && type==TEST_PING) {
        send(d,TEST_PONG,msg.id);
        d->next=now+1250;
    } else if (d->state==RUN && type==TEST_PONG && d->stamp) {
        diag_band_t *r=&d->result[d->band];
        if (msg.id==d->id+r->sent) {
            uint32_t sample=event->received_us-d->stamp;
            d->samples[r->count++]=sample;
            if (d->last) {
                d->jitter+=sample>d->last ? sample-d->last : d->last-sample;
                ++d->pairs;
            }
            d->last=sample;
            d->stamp=0;
        }
    }
    return true;
}
