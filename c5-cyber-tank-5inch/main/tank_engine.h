#pragma once
#include "aqua_canvas.h"
#include "aqua_transfer.h"

enum { TANK_W=427, TANK_H=240, PARTICLES=96, ALGAE=18, SPLASH_MS=450, LIFT_MS=420 };
typedef struct {
    uint64_t uid;
    float x,y,vx,vy,phase;
    uint32_t glowing,happy;
    int facing;
} swimmer_t;
typedef struct { float x,y,vx,vy,life; uint8_t kind; } speck_t;
typedef struct {
    aqua_fish_t fish[AQUA_MAX_FISH];
    swimmer_t swimmers[AQUA_MAX_FISH];
    speck_t specks[PARTICLES];
    uint32_t ripple_until,pump_until,splash_until,lift_until;
    unsigned air_left,air_force;
    point_t lifted_at,wipe_anchor;
    char lifted_name[24];
    int lifted_dir;
    bool started;
    int ripple_x,splash_x;
    uint8_t algae[ALGAE];
    float oxygen;
    uint32_t now,pose_at,water_at,scatter_until;
    unsigned growth_index;
    bool clock_started,feeding;
    point_t marker;
    unsigned count,tool;
    bool active,dirty;
} tank_scene_t;

void tank_seed(aqua_transfer_t *,const uint8_t *);
void tank_sync(tank_scene_t *,const aqua_inventory_t *);
void tank_pose(tank_scene_t *,const aqua_pose_t *,uint32_t now);
void tank_action(tank_scene_t *,aqua_type_t,const aqua_action_t *);
void tank_ripple(tank_scene_t *,int x,float impulse);
int tank_aim(uint16_t x);
void tank_step(tank_scene_t *,aqua_inventory_t *,uint32_t now);
point_t tank_spot(unsigned);
uint64_t tank_nearest(const tank_scene_t *,uint16_t x);
aqua_status_t tank_status(const tank_scene_t *);
