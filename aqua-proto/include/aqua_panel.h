#pragma once
#include "aqua_canvas.h"

typedef struct { uint8_t command,len,delay,data[14]; } panel_command_t;
void panel_start(int w,int h,int vertical_offset,int spi_mhz,int reset,
                 const panel_command_t *,size_t count);
canvas_t *panel_canvas(void);
void panel_present(void);
void panel_patch(int x,int y,int w,int h,const uint16_t *pixels);
