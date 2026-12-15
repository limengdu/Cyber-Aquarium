#include "aqua_canvas.h"
#include <math.h>
#include <stdlib.h>

static uint16_t rgb565(uint32_t rgb)
{
    return __builtin_bswap16(((rgb>>8)&0xf800)|((rgb>>5)&0x07e0)|((rgb>>3)&0x001f));
}
static void span(canvas_t *c,int y,int x,int end,uint16_t color)
{
    if (y<0 || y>=c->h || end<0 || x>=c->w)
        return;
    x=x<0 ? 0 : x;
    end=end>=c->w ? c->w-1 : end;
    uint16_t *p=c->pixels+y*c->w;
    for (int i=x;i<=end;++i)
        p[i]=color;
}
void rect(canvas_t *c,int x,int y,int w,int h,uint32_t rgb)
{
    uint16_t color=rgb565(rgb);
    for (int j=y<0 ? 0 : y;j<y+h && j<c->h;++j)
        span(c,j,x,x+w-1,color);
}
void ellipse(canvas_t *c,int x,int y,int rx,int ry,uint32_t rgb)
{
    if (rx<=0 || ry<=0)
        return;
    uint16_t color=rgb565(rgb);
    for (int j=-ry;j<=ry;++j) {
        float t=(float)j/ry;
        int width=(int)(rx*sqrtf(1-t*t));
        span(c,y+j,x-width,x+width,color);
    }
}
void disk(canvas_t *c,int x,int y,int r,uint32_t color) { ellipse(c,x,y,r,r,color); }
void line(canvas_t *c,int x,int y,int x2,int y2,uint32_t rgb)
{
    uint16_t color=rgb565(rgb);
    int dx=abs(x2-x),dy=-abs(y2-y),sx=x<x2 ? 1 : -1,sy=y<y2 ? 1 : -1,err=dx+dy;
    for (;;) {
        span(c,y,x,x,color);
        if (x==x2 && y==y2)
            return;
        int step=2*err;
        if (step>=dy) {err+=dy;x+=sx;}
        if (step<=dx) {err+=dx;y+=sy;}
    }
}

// Five bitmap columns per glyph, low bit first.
static const uint8_t font[96][5] = {
 ['A'-32]={126,17,17,17,126},['B'-32]={127,73,73,73,54},['C'-32]={62,65,65,65,34},
 ['D'-32]={127,65,65,34,28},['E'-32]={127,73,73,73,65},['F'-32]={127,9,9,9,1},
 ['G'-32]={62,65,73,73,122},['H'-32]={127,8,8,8,127},['I'-32]={0,65,127,65,0},
 ['J'-32]={32,64,65,63,1},['K'-32]={127,8,20,34,65},['L'-32]={127,64,64,64,64},
 ['M'-32]={127,2,12,2,127},['N'-32]={127,4,8,16,127},['O'-32]={62,65,65,65,62},
 ['P'-32]={127,9,9,9,6},['Q'-32]={62,65,81,33,94},['R'-32]={127,9,25,41,70},
 ['S'-32]={70,73,73,73,49},['T'-32]={1,1,127,1,1},['U'-32]={63,64,64,64,63},
 ['V'-32]={31,32,64,32,31},['W'-32]={63,64,56,64,63},['X'-32]={99,20,8,20,99},
 ['Y'-32]={7,8,112,8,7},['Z'-32]={97,81,73,69,67},
 ['0'-32]={62,81,73,69,62},['1'-32]={0,66,127,64,0},['2'-32]={98,81,73,73,70},
 ['3'-32]={34,65,73,73,54},['4'-32]={24,20,18,127,16},['5'-32]={47,73,73,73,49},
 ['6'-32]={62,73,73,73,50},['7'-32]={1,113,9,5,3},['8'-32]={54,73,73,73,54},
 ['9'-32]={38,73,73,73,62},['.'-32]={0,96,96,0,0},['/'-32]={32,16,8,4,2},
 ['%'-32]={99,19,8,100,99},['-'-32]={8,8,8,8,8},['+'-32]={8,8,62,8,8},
 ['#'-32]={20,127,20,127,20},[':'-32]={0,54,54,0,0},['?'-32]={2,1,89,5,2},
};
void label(canvas_t *c,int x,int y,int scale,uint32_t color,const char *text)
{
    for (const unsigned char *p=(const unsigned char *)text;*p && x<c->w;++p,x+=6*scale) {
        int ch=*p;
        if (ch>='a' && ch<='z') ch-=32;
        if (ch<32 || ch>126) ch='?';
        for (int i=0;i<5;++i)
            for (int j=0;j<7;++j)
                if (font[ch-32][i]&(1<<j))
                    rect(c,x+i*scale,y+j*scale,scale,scale,color);
    }
}

void fish_sprite(canvas_t *c,int x,int y,int dir,float phase,const aqua_fish_t *f,bool glow)
{
    int length=aqua_clamp(f->length,24,65), r=length/5;
    uint32_t body=f->primary, accent=f->secondary;
    if (glow)
        ellipse(c,x,y,2*r,r+6,0x1778a1);
    if (f->species==3) {
        for (int i=-2;i<=2;++i) {
            int stem=x+i*r/3;
            line(c,stem,y,stem+(int)(sinf(phase+i)*5),y+r+5,accent);
        }
        ellipse(c,x,y,r,r*2/3,body);
        line(c,x-r/2,y-r/3,x+r/3,y-r/3,accent);
        return;
    }
    point_t spine[6];
    for (int i=0;i<6;++i) {
        spine[i].x=x+dir*(length/3-i*length/7);
        spine[i].y=y+(int)(sinf(phase-i*0.68f)*i*length/95);
    }
    for (int row=-r;row<=r;++row)
        line(c,spine[5].x,spine[5].y,spine[5].x-dir*r,spine[5].y+row,accent);
    for (int i=5;i>=1;--i)
        ellipse(c,spine[i].x,spine[i].y,r,2+r*(6-i)/5,body);
    ellipse(c,x-dir*r/2,y+r/2,r,r/2,accent);
    for (int row=0;row<3;++row)
        for (int col=1;col<5;++col)
            if (f->markings[(row*5)*32+col*6]>130)
                ellipse(c,spine[col].x,spine[col].y+(row-1)*r/2,1+r/5,1+r/5,accent);
    disk(c,x+dir*(r-1),y-r/4,3,0xe7f9ff);
    disk(c,x+dir*r,y-r/4,2,0x10243a);
}
