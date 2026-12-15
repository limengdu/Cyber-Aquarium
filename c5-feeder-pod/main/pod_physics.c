#include "pod_physics.h"
#include "reef_art.h"
#include <assert.h>
#include <math.h>
#include <string.h>

extern const uint8_t reef[] __asm__("_binary_reef_bin_start");
static const unsigned digits[]={ART_NUM0,ART_NUM1,ART_NUM2,ART_NUM3,ART_NUM4,ART_NUM5,
                               ART_NUM6,ART_NUM7,ART_NUM8,ART_NUM9,ART_NUM10};
static const unsigned hex[]={ART_HEX0,ART_HEX1,ART_HEX2,ART_HEX3,ART_HEX4,ART_HEX5,ART_HEX6,ART_HEX7,
                             ART_HEX8,ART_HEX9,ART_HEX10,ART_HEX11,ART_HEX12,ART_HEX13,ART_HEX14,ART_HEX15};
static const unsigned food[]={ART_GRAIN0,ART_GRAIN1,ART_GRAIN2,ART_GRAIN3,ART_GRAIN4,
                              ART_GRAIN5,ART_GRAIN6,ART_GRAIN7,ART_GRAIN8};

static uint16_t mix(uint16_t back,const uint8_t *p)
{
    // Blend in native RGB565 channels, keeping the framebuffer in panel byte order.
    uint32_t fg=(p[0]<<8)|p[1],bg=__builtin_bswap16(back),a=(p[2]+4)>>3;
    fg=(fg|(fg<<16))&0x07e0f81f;
    bg=(bg|(bg<<16))&0x07e0f81f;
    uint32_t out=((fg*a+bg*(32-a))>>5)&0x07e0f81f;
    return __builtin_bswap16(out|(out>>16));
}

enum { WIDTH=240, HEIGHT=296, ROWS=8, STRIPS=HEIGHT/ROWS };
typedef struct { unsigned id; int16_t x,y; bool flip; } layer_t;
typedef struct { layer_t layers[JAR_CAPACITY+JAR_TRAIL+40]; unsigned count; } scene_t;
static scene_t scenes[2],*record=&scenes[0];

static void sprite(canvas_t *c,unsigned id,int x,int y,bool flip)
{
    // The partial renderer records the same drawing calls used by the full-frame renderer.
    if (!c) {
        assert(record->count<sizeof(record->layers)/sizeof(layer_t));
        record->layers[record->count++]=(layer_t){id,x,y,flip};
        return;
    }
    const uint8_t *p=reef+id;
    int bottom=y+p[1];
    if (bottom<=0 || y>=c->h || x>=c->w || x+p[0]<=0) return;
    p+=2;
    if (id==ART_JAR && y<0) {
        // Seek straight to the first visible row in the large run-length encoded body.
        static const uint8_t *row[256];
        if (!row[-y]) {
            const uint8_t *r=p;
            for (int i=0;i<reef[id+1];i++) {
                row[i]=r;
                while (*r!=255) r+=2+(r[1]&127)*(r[1]&128 ? 3:2);
                ++r;
            }
        }
        p=row[-y];
        y=0;
    }
    for (;y<bottom && y<c->h;++y,++p) {
        while (*p!=255) {
            int count=p[1]&127,left=x+(flip ? reef[id]-p[0]-count : p[0]);
            bool blend=p[1]&128;
            p+=2;
            int first=left<0 ? -left : 0,end=left+count>c->w ? c->w-left : count;
            if (y>=0 && end>first) {
                uint16_t *dest=c->pixels+y*c->w+(left+first);
                if (flip) {
                    for (int i=first;i<end;++i,++dest) {
                        const uint8_t *src=p+(count-1-i)*(blend ? 3 : 2);
                        if (blend) *dest=mix(*dest,src);
                        else memcpy(dest,src,2);
                    }
                } else if (!blend) {
                    memcpy(dest,p+first*2,(end-first)*2);
                } else {
                    for (int i=first;i<end;++i,++dest)
                        *dest=mix(*dest,p+3*i);
                }
            }
            p+=count*(blend ? 3 : 2);
        }
    }
}

static void draw(canvas_t *c,unsigned id,int x,int y)
{
    sprite(c,id,x,y,false);
}

static void center(canvas_t *c,unsigned id,int x,int y)
{
    draw(c,id,x-reef[id]/2,y-reef[id+1]/2);
}

static int number(canvas_t *c,unsigned value,int x)
{
    if (value>=10)
        x=number(c,value/10,x);
    draw(c,digits[value%10],x,203);
    return x+12;
}

static int remaining(uint32_t end,uint32_t now,int duration)
{
    int32_t d=(int32_t)(end-now);
    return end && d>0 && d<=duration ? d : 0;
}

static void status(canvas_t *c,const pod_view_t *v)
{
    draw(c,v->connected ? ART_RADIO : ART_LOOK,37,15);
    draw(c,v->connected ? ART_TANK : ART_SEARCH,58,14);
    if (v->connected) {
        for (int i=0;i<4;++i)
            draw(c,hex[(v->target>>(12-4*i))&15],90+i*10,14);
    }
    unsigned title=v->motion.valid ? ART_MOTION : ART_TOUCH_ONLY;
    int start=203-reef[title];
    draw(c,v->motion.valid ? ART_TILT : ART_TOUCH,start-22,14);
    draw(c,title,start,14);
}

static void tabs(canvas_t *c,unsigned tool)
{
    static const unsigned icons[]={ART_FOOD,ART_AIR,ART_CLEAN,ART_FISH};
    static const unsigned titles[]={ART_FEED_TAB,ART_AIR_TAB,ART_CLEAN_TAB,ART_FISH_TAB};
    for (unsigned i=0;i<TOOL_COUNT;++i) {
        int x=POD_TAB_X+POD_TAB_W*i+POD_TAB_W/2;
        if (tool==i) center(c,ART_TAB,x,258);
        center(c,icons[i],x,250);
        center(c,titles[i],x,270);
    }
}

static unsigned expression(uint32_t now,bool happy)
{
    return happy ? ART_WINK : now%3670>3530 ? ART_BLINK : ART_SMILE;
}

static void jar(canvas_t *c,const pod_view_t *v)
{
    static const unsigned swatch[]={ART_COLOR0,ART_COLOR1,ART_COLOR2};
    static const unsigned gates[]={ART_LID,ART_GATE1,ART_GATE2,ART_GATE3,ART_GATE4,ART_GATE5,ART_GATE6};
    const jar_frame_t *state=&v->jar;
    draw(c,ART_JAR,29,55);
    for (unsigned i=0;i<state->count;i++) {
        grain_pose_t p=state->grains[i];
        center(c,food[v->kind*3+p.tint],120+p.x,p.y);
    }
    center(c,expression(v->now,state->happy),120+state->look_x,108+state->look_y);
    int lid=state->gate;
    if (lid) sprite(c,gates[lid<0 ? -lid:lid],68,27,lid<0);
    else draw(c,ART_LID,70,34);
    for (unsigned i=0;i<state->airborne;i++) {
        grain_pose_t p=state->grains[state->count+i];
        center(c,food[v->kind*3+p.tint],120+p.x,p.y);
    }
    if (v->testing) return;
    center(c,ART_INFINITY,31,215);
    unsigned hint=v->motion.valid ? (v->connected ? ART_POUR:ART_PREVIEW)
                                  : (v->connected ? ART_FEED:ART_TEST);
    center(c,state->flowing && v->connected ? ART_FLOW:hint,103,215);
    for (unsigned i=0;i<3;++i) {
        int x=POD_SWATCH_X+POD_SWATCH_W*i+POD_SWATCH_W/2;
        center(c,swatch[i],x,215);
        if (v->kind==i) center(c,ART_CHECK,x,215);
    }
}

typedef struct { int left,right; } span_t;

static void mark(span_t *dirty,const layer_t *layer)
{
    int top=layer->y,bottom=top+reef[layer->id+1];
    int left=layer->x,right=left+reef[layer->id];
    if (bottom<=0 || top>=HEIGHT || right<=0 || left>=WIDTH) return;
    if (left<0) left=0;
    if (right>WIDTH) right=WIDTH;
    for (int i=top<0 ? 0:top/ROWS;i<STRIPS && i*ROWS<bottom;i++) {
        if (left<dirty[i].left) dirty[i].left=left;
        if (right>dirty[i].right) dirty[i].right=right;
    }
}

static bool same(layer_t a,layer_t b)
{
    return a.id==b.id && a.x==b.x && a.y==b.y && a.flip==b.flip;
}

static void draw_tool(canvas_t *c,const pod_view_t *v);

void pod_draw_partial(const pod_view_t *v,bool refresh,pod_flush_t flush)
{
    static uint16_t pixels[WIDTH*ROWS];
    scene_t *last=record;
    record=last==scenes ? scenes+1:scenes;
    record->count=0;
    draw_tool(NULL,v);
    status(NULL,v);
    tabs(NULL,v->tool);

    span_t dirty[STRIPS];
    for (int i=0;i<STRIPS;i++) dirty[i]=refresh ? (span_t){0,WIDTH}:(span_t){WIDTH,0};
    if (!refresh) {
        // The suffix contains fixed controls even as grains leave the scene.
        unsigned a=last->count,b=record->count;
        while (a && b && same(last->layers[a-1],record->layers[b-1])) {--a;--b;}
        for (unsigned i=0;i<a || i<b;i++) {
            if (i<a && i<b && same(last->layers[i],record->layers[i])) continue;
            if (i<a) mark(dirty,last->layers+i);
            if (i<b) mark(dirty,record->layers+i);
        }
    }
    for (int i=0;i<STRIPS;i++) {
        int x=dirty[i].left,y=i*ROWS,w=dirty[i].right-x;
        if (w<=0) continue;
        canvas_t strip={w,ROWS,pixels};
        for (int k=0;k<ROWS;k++)
            memcpy(pixels+k*w,reef+ART_SEA+2*((y+k)*WIDTH+x),2*w);
        for (unsigned k=0;k<record->count;k++) {
            const layer_t *r=record->layers+k;
            sprite(&strip,r->id,r->x-x,r->y-y,r->flip);
        }
        flush(x,y,w,ROWS,pixels);
    }
}

static void meter(canvas_t *c,const pod_view_t *v,int value,unsigned unit,unsigned action)
{
    if (v->testing) return;
    if (!v->has_status) {
        center(c,action,120,215);
        return;
    }
    int end=number(c,aqua_clamp(value,0,100),9);
    draw(c,digits[10],end,203);
    draw(c,unit,end+21,206);
    center(c,action,182,215);
}

static void whale(canvas_t *c,const pod_view_t *v,int bob,float phase)
{
    int left=remaining(v->pump_until,v->now,POD_PLAY_MS);
    float t=1-left/(float)POD_PLAY_MS;
    int dx=aqua_clamp(v->motion.roll*0.35f,-16,16),dy=bob+aqua_clamp(v->motion.pitch*0.14f,-7,7);
    if (left) dy+=(8+v->air/4)*sinf(6.28f*t)*(1-t);
    int x=35+dx,y=aqua_clamp(76+dy,68,82);
    if (left && t<0.65f) {
        draw(c,ART_SPOUT,x+19,y-39);
    } else {
        center(c,ART_BUBBLE,x+52,y-13+3*sinf(phase));
        center(c,ART_FIZZ,x+75,y-30+3*cosf(phase));
    }
    if (left) {
        for (int i=0;i<3+(int)v->air/8;++i) {
            float u=t*1.8f-i*0.14f;
            if (u>0 && u<1)
                center(c,i%2 ? ART_FIZZ : ART_BUBBLE,x+61+(i%2 ? 1 : -1)*(26+(30+i*9)*u),80-36*u);
        }
    }
    draw(c,ART_WHALE,x,y);
    center(c,expression(v->now,left),x+56,y+53);
    meter(c,v,v->tank.oxygen,ART_OXYGEN,left ? ART_BUBBLES:v->motion.valid ? ART_PRESS:ART_PUMP);
}


static void brush(canvas_t *c,const pod_view_t *v,int bob)
{
    static const point_t patches[]={{56,78},{95,61},{164,78},{189,133},{59,155},{149,163},{97,144}};
    static uint32_t cleared[7];
    int x=120+((int)v->aim_x-512)*50/512;
    int y=113+((int)v->aim_y-512)*16/512+bob;
    for (int i=0;i<7;++i) {
        int dx=patches[i].x-x,dy=patches[i].y-y;
        if (v->scrubbing && dx*dx+dy*dy<3000) {
            if (!remaining(cleared[i],v->now,2500)) cleared[i]=v->now+2500;
        }
        int left=remaining(cleared[i],v->now,2500);
        if (!left && (!v->has_status || v->tank.clarity<100-i*10))
            center(c,ART_SPOT,patches[i].x,patches[i].y);
        else if (left>2100)
            center(c,ART_SPARK,patches[i].x,patches[i].y);
    }
    center(c,ART_STAR,x,y);
    center(c,expression(v->now,v->scrubbing && v->now%1400<350),x,y+3);
    center(c,ART_SUDS,x-34,y+45);
    center(c,ART_BUBBLE,x+48,y-23+bob);
    center(c,ART_FIZZ,x+64,y-41);
    if (v->scrubbing) {
        center(c,ART_SPARK,x-54,y-22);
        center(c,ART_SPARK,x+45,y+39);
    }
    meter(c,v,v->tank.clarity,ART_CLARITY,v->scrubbing ? ART_WIPING:v->motion.valid ? ART_WIPE:ART_SCRUB);
}

static unsigned pet(canvas_t *c,const aqua_fish_t *f,uint32_t now,int bob)
{
    static const struct {const char *name; unsigned icon,title;} pets[]={
        {"EMBER KOI",ART_PET0,ART_KOI},{"NEON TETRA",ART_PET1,ART_TETRA},
        {"GOLD FIN",ART_PET2,ART_GOLD},{"MOON JELLY",ART_PET3,ART_JELLY},
        {"PEARL KOI",ART_PET4,ART_PEARL},{"REEF BLUE",ART_PET5,ART_REEF},
    };
    float phase=(now%6400)*0.000981748f;
    int dir=cosf(phase)>0 ? 1 : -1;
    int x=120+22*sinf(phase),y=121+5*cosf(phase*3)+bob;
    for (unsigned i=0;i<sizeof(pets)/sizeof(*pets);++i) {
        if (strncmp(f->name,pets[i].name,sizeof(f->name))) continue;
        sprite(c,pets[i].icon,x-40,y-27,dir<0);
        if (f->species!=3) {
            for (int k=0;k<3;++k)
                if (f->markings[k*160+6]>130)
                    disk(c,x+(k*6-4)*dir,y-4+k%2*3,2,f->secondary);
        }
        return pets[i].title;
    }
    fish_sprite(c,x,y,dir,phase*6,f,false);
    return 0;
}

static void scoop(canvas_t *c,const pod_view_t *v,int bob,float phase)
{
    bool holding=v->fish.uid!=0;
    unsigned title=0;
    int left=remaining(v->net_until,v->now,POD_PLAY_MS);
    if (holding) {
        draw(c,ART_BOWL,36,41+bob);
        title=pet(c,&v->fish,v->now,bob);
        center(c,ART_HEART,162,80+bob);
    } else {
        float u=sinf(left*3.14159f/POD_PLAY_MS);
        int x=37+25*u+aqua_clamp(v->motion.roll*0.35f,-12,12);
        draw(c,ART_NET,x,41+bob-11*u+(v->dipped ? 10:0));
        if (!v->connected) {
            int fish_x=(138+14*sinf(phase))*(1-u)+(x+36)*u;
            draw(c,ART_GUPPY,fish_x,67+6*cosf(phase)+10*u);
            draw(c,ART_FRY,41+9*cosf(phase)-21*u,140+bob+10*u);
        } else if (v->dipped || left) {
            center(c,ART_BUBBLE,x+20,69+bob-12*u);
            center(c,ART_FIZZ,x+91,101-bob-16*u);
        }
    }
    if (v->testing) return;
    if (v->transferring || v->rejected) {
        center(c,v->transferring ? ART_MOVING : ART_BUSY,120,215);
    } else if (holding) {
        if (title) center(c,title,58,215);
        else {
            char name[17];
            memcpy(name,v->fish.name,16);
            name[16]=0;
            label(c,58-3*strlen(name),212,1,0x103853,name);
        }
        center(c,!v->connected ? ART_FIND:v->motion.valid ? ART_RETURN:ART_RELEASE,174,215);
    } else {
        unsigned hint=v->motion.valid ? (v->dipped ? ART_LIFT:ART_DIP):(v->connected ? ART_SCOOP:ART_TEST);
        if (v->connected && v->net_until && remaining(v->net_until+1050,v->now,1050)) hint=ART_MISSED;
        center(c,v->has_status && !v->tank.count ? ART_EMPTY:hint,120,215);
    }
}

static void draw_tool(canvas_t *c,const pod_view_t *v)
{
    float phase=(v->now%3200)*0.0019635f;
    int bob=lroundf(2*sinf(phase));
    switch (v->tool) {
    case TOOL_FEED: jar(c,v);break;
    case TOOL_AIR: whale(c,v,bob,phase);break;
    case TOOL_SCRUB: brush(c,v,bob);break;
    case TOOL_FISH: scoop(c,v,bob,phase);break;
    }
}

void pod_draw(canvas_t *c,const pod_view_t *v)
{
    if (c->w!=240 || c->h!=296) return;
    memcpy(c->pixels,reef+ART_SEA,240*296*2);
    draw_tool(c,v);
    if (v->testing) center(c,ART_DIAG,120,215);
    status(c,v);
    tabs(c,v->tool);
    if (v->calibration!=CAL_IDLE) {
        static const char *const hints[]={"","HOLD UPRIGHT","TILT RIGHT","SAVED","TRY AGAIN"};
        const char *hint=hints[v->calibration];
        int half=(int)strlen(hint)*6+3;
        disk(c,120-half,48,14,0x103853);
        disk(c,120+half,48,14,0x103853);
        rect(c,120-half,34,2*half,29,0x103853);
        label(c,124-half,41,2,0xffefd0,hint);
    }
}
