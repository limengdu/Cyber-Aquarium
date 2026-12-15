#pragma once
#include "imu_gesture.h"

typedef struct {
    unsigned tool,air;
    bool initialized,holding,armed,dipped,wiping;
    uint32_t ready_at,stroke_at,lock_at,dip_at,tip_at,wipe_at,sweep_at;
    float pressure;
    int x,y,anchor_x,anchor_y,sweep_y;
} care_t;

void care_reset(care_t *);
void care_sweep(care_t *,int y,uint32_t now);
gesture_t care_step(care_t *,const motion_t *,unsigned tool,bool holding,uint32_t now);
