#pragma once
#include "aqua_canvas.h"
#include "feed_jar.h"

enum { POD_PLAY_MS=800, POD_BAR_Y=233, POD_TAB_X=24, POD_TAB_W=48,
       POD_SWATCH_X=153, POD_SWATCH_W=28 };

typedef struct {
    motion_t motion;
    jar_frame_t jar;
    calibration_t calibration;
    aqua_status_t tank;
    aqua_fish_t fish;
    unsigned tool,kind,channel;
    uint16_t target,aim_x,aim_y;
    unsigned air;
    bool connected, scrubbing, dipped, transferring, testing, rejected, has_status;
    uint32_t pump_until, net_until, now;
} pod_view_t;
void pod_draw(canvas_t *,const pod_view_t *);
typedef void (*pod_flush_t)(int x,int y,int w,int h,const uint16_t *pixels);
void pod_draw_partial(const pod_view_t *,bool refresh,pod_flush_t);
