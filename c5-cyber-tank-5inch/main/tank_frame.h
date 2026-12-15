#pragma once
#include "tank_engine.h"

typedef struct {
    tank_scene_t scene;
    struct {
        uint32_t rtt,jitter;
        unsigned rate,loss,channel;
        int8_t rssi;
        bool live;
    } link;
} tank_view_t;

enum { PANEL_W=TANK_W*2, PANEL_H=TANK_H*2, STRIP_ROWS=12, BAND_COUNT=PANEL_H/STRIP_ROWS };
enum { MERGE_GAP=12, MAX_WINDOWS=1+PANEL_W/(MERGE_GAP+1) };
enum { SPRITE_MAX=PARTICLES+ALGAE+4*AQUA_MAX_FISH+32 };
typedef struct {
    unsigned id;
    int16_t x,y;
    uint8_t width,height;
    bool flip;
} sprite_t;

typedef struct {
    sprite_t previous[SPRITE_MAX];
    unsigned count,drawn;
    const uint8_t *art;
    sprite_t changed[SPRITE_MAX*2];
    unsigned changes;
    bool fresh,full,bars;
} tank_frame_t;

typedef struct {
    int left,top,right,bottom;
} tank_area_t;

void tank_frame_init(tank_frame_t *,const uint8_t *);
void tank_color_check(tank_frame_t *);
void tank_render(tank_frame_t *,const tank_view_t *);
unsigned tank_windows(const tank_frame_t *,int,tank_area_t *);
void tank_compose(const tank_frame_t *,uint16_t *,const tank_area_t *);
