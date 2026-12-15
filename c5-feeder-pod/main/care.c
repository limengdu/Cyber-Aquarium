#include "care.h"
#include <math.h>
#include <stdlib.h>

void care_reset(care_t *s)
{
    *s=(care_t){.x=512,.y=512,.tool=TOOL_COUNT};
}

static int scaled(float value)
{
    return aqua_clamp(512+(int)value,0,1024);
}

static void wipe(care_t *s,const motion_t *m,uint32_t now)
{
    if (s->sweep_at && now-s->sweep_at<1100) {
        int t=now-s->sweep_at;
        s->x=1024-abs(t-550)*1024/550;
        s->y=s->sweep_y;
        s->wiping=true;
        return;
    }
    // Use tilt for reach and a short sideways stroke for rubbing a single spot.
    int x=scaled(m->roll*14.5f-m->linear_x*205);
    int y=scaled(m->pitch*17.5f-m->linear_y*145);
    if (!s->initialized || s->sweep_at || !m->valid) {
        s->x=s->anchor_x=x;
        s->y=s->anchor_y=y;
        s->sweep_at=s->wipe_at=0;
        s->initialized=m->valid;
    } else {
        s->x+=(x-s->x)/5;
        s->y+=(y-s->y)/5;
        int dx=s->x-s->anchor_x,dy=s->y-s->anchor_y;
        if (dx*dx+dy*dy>=26*26) {
            s->anchor_x=s->x;
            s->anchor_y=s->y;
            s->wipe_at=now;
        }
    }
    s->wiping=s->wipe_at && now-s->wipe_at<160;
}

void care_sweep(care_t *s,int y,uint32_t now)
{
    care_reset(s);
    s->tool=TOOL_SCRUB;
    s->sweep_at=now;
    s->sweep_y=aqua_clamp((y-40)*1024/150,0,1024);
}

static gesture_t pump(care_t *s,const motion_t *m,uint32_t now)
{
    float force=m->linear_y;
    if (m->down<0.65f || (s->lock_at && now-s->lock_at<245)) {
        s->stroke_at=0;
        return GESTURE_NONE;
    }
    if (s->stroke_at && now-s->stroke_at>500) s->stroke_at=0;
    if (force< -0.19f && -force>fabsf(m->linear_x)*0.8f) {
        if (!s->stroke_at) {
            s->pressure=0;
            s->stroke_at=now;
        }
        s->pressure=fmaxf(s->pressure,-force);
    }
    if (s->stroke_at && now-s->stroke_at>=32 && force>0.15f) {
        s->air=aqua_clamp((int)((s->pressure+force*0.45f)*25),6,32);
        s->stroke_at=0;
        s->lock_at=now;
        return GESTURE_AIR;
    }
    return GESTURE_NONE;
}

static gesture_t fish(care_t *s,const motion_t *m,uint32_t now)
{
    if (fabsf(m->forward)>0.975f || m->down< -0.08f || m->impulse>0.9f) {
        care_reset(s);
        return GESTURE_NONE;
    }
    // Arm once per upright hold. A newly received fish stays in its bowl until rearmed.
    if (!s->armed) {
        if (m->down>0.88f && fabsf(m->pitch)<16 && m->impulse<0.2f) {
            if (!s->ready_at) s->ready_at=now;
            if (now-s->ready_at>=180) s->armed=true;
        } else s->ready_at=0;
        return GESTURE_NONE;
    }
    if (s->holding) {
        bool tipped=m->down<0.574f && (m->forward>0.54f || fabsf(m->side)>0.68f);
        if (!tipped || m->impulse>0.33f) s->tip_at=0;
        else if (!s->tip_at) s->tip_at=now;
        else if (now-s->tip_at>=450) {
            care_reset(s);
            return GESTURE_RELEASE;
        }
    } else {
        if (m->pitch<= -28) {
            if (!s->dip_at) s->dip_at=now;
            if (now-s->dip_at>=100) s->dipped=true;
            s->x=scaled(m->roll*12.8f);
        } else if (!s->dipped) s->dip_at=0;
        if (s->dip_at && now-s->dip_at>4500) care_reset(s);
        else if (s->dipped && m->pitch>= -10) {
            s->dipped=s->armed=false;
            s->dip_at=s->ready_at=0;
            return GESTURE_SCOOP;
        }
    }
    return GESTURE_NONE;
}

gesture_t care_step(care_t *s,const motion_t *m,unsigned tool,bool holding,uint32_t now)
{
    if (s->tool!=tool || (tool==TOOL_FISH && holding!=s->holding)) {
        care_reset(s);
        s->tool=tool;
        s->holding=holding;
    }
    if (tool==TOOL_SCRUB) wipe(s,m,now);
    else if (!m->valid) care_reset(s);
    else if (tool==TOOL_AIR) return pump(s,m,now);
    else if (tool==TOOL_FISH) return fish(s,m,now);
    return GESTURE_NONE;
}
