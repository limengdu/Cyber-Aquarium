#pragma once
#include "aqua.h"

typedef struct { int w,h; uint16_t *pixels; } canvas_t;
typedef struct { int x,y; } point_t;
void rect(canvas_t *, int x,int y,int w,int h,uint32_t color);
void disk(canvas_t *, int x,int y,int r,uint32_t color);
void ellipse(canvas_t *, int x,int y,int rx,int ry,uint32_t color);
void line(canvas_t *, int x,int y,int x2,int y2,uint32_t color);
void label(canvas_t *, int x,int y,int scale,uint32_t color,const char *);
void fish_sprite(canvas_t *, int x,int y,int dir,float phase,const aqua_fish_t *,bool glow);
