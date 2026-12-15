#pragma once
#include "aqua.h"

typedef enum { GESTURE_NONE,GESTURE_FEED,GESTURE_AIR,GESTURE_SCOOP,GESTURE_RELEASE } gesture_t;
typedef enum { CAL_IDLE,CAL_UPRIGHT,CAL_RIGHT,CAL_SAVED,CAL_RETRY } calibration_t;
typedef struct {
    float pitch,roll,impulse;
    bool valid;
    float side,down,forward,linear_x,linear_y,spin;
} motion_t;
void imu_open(void);
void imu_calibrate(uint32_t now);
calibration_t imu_calibration(uint32_t now);
bool imu_calibrating(void);
void imu_sample(motion_t *,uint32_t now);
