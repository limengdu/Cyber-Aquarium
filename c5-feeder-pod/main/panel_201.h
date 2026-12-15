#pragma once
#include "aqua_canvas.h"
#include "driver/i2c_master.h"

i2c_master_bus_handle_t panel_201_bus(void);
void panel_201_start(i2c_master_bus_handle_t);
bool panel_201_touch(point_t *);
