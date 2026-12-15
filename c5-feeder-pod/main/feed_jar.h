#pragma once
#include "imu_gesture.h"

enum { JAR_STEP_MS=8, JAR_CAPACITY=40, JAR_TRAIL=16, GRAIN_UNIT=256 };
// Positions use 1/256 pixel units; velocities use the same scale per simulation step.
typedef struct { int32_t x,y,vx,vy; unsigned tint; } grain_t;
typedef struct { float x,y,vx,vy; unsigned tint; int side; } spill_t;
typedef struct { int16_t x,y; uint8_t tint; } grain_pose_t;
typedef struct {
    grain_pose_t grains[JAR_CAPACITY+JAR_TRAIL];
    int gate,look_x,look_y;
    unsigned count,airborne;
    bool flowing,happy;
} jar_frame_t;
typedef struct {
    grain_t grains[JAR_CAPACITY];
    spill_t spill[JAR_TRAIL];
    unsigned count,manual,cycle;
    int side,candidate;
    float boost,lid,speed,shake_x,shake_y,spin,gx,gy,look_x,look_y;
    uint32_t brake_until,tick,settled,tilted,released_at,happy_until,manual_until;
    bool armed,active,connected;
} feed_jar_t;

void jar_init(feed_jar_t *);
void jar_cancel(feed_jar_t *);
void jar_tap(feed_jar_t *,const motion_t *,uint32_t);
unsigned jar_step(feed_jar_t *,const motion_t *,uint32_t,bool,bool,bool);
void jar_snapshot(const feed_jar_t *,jar_frame_t *,uint32_t);
