#include "tank_frame.h"
#include "lagoon_art.h"
#include <assert.h>
#include <math.h>
#include <string.h>

_Static_assert(PANEL_H%STRIP_ROWS==0,"Invalid strip layout");
_Static_assert(ART_HEART==PANEL_H*PANEL_W*2,"Backdrop resolution mismatch");
static const unsigned digits[]={ART_NUM0,ART_NUM1,ART_NUM2,ART_NUM3,ART_NUM4,ART_NUM5,
                               ART_NUM6,ART_NUM7,ART_NUM8,ART_NUM9,ART_NUM10};
static const unsigned grains[]={ART_GRAIN0,ART_GRAIN1,ART_GRAIN2,ART_GRAIN3,ART_GRAIN4,
                               ART_GRAIN5,ART_GRAIN6,ART_GRAIN7,ART_GRAIN8};
static const unsigned splash[]={ART_SPLASH0,ART_SPLASH1,ART_SPLASH2,ART_SPLASH3,ART_SPLASH4};
static const unsigned bubbles[]={ART_AIR0,ART_AIR1,ART_AIR2,ART_AIR3};
static const unsigned gauges[]={ART_METER0,ART_METER1,ART_METER2};
static const struct {const char *name; unsigned poses[4];} pets[]={
    {"EMBER KOI",{ART_PET0_0,ART_PET0_1,ART_PET0_2,ART_PET0_3}},
    {"NEON TETRA",{ART_PET1_0,ART_PET1_1,ART_PET1_2,ART_PET1_3}},
    {"GOLD FIN",{ART_PET2_0,ART_PET2_1,ART_PET2_2,ART_PET2_3}},
    {"MOON JELLY",{ART_PET3_0,ART_PET3_1,ART_PET3_2,ART_PET3_3}},
    {"PEARL KOI",{ART_PET4_0,ART_PET4_1,ART_PET4_2,ART_PET4_3}},
    {"REEF BLUE",{ART_PET5_0,ART_PET5_1,ART_PET5_2,ART_PET5_3}},
};

void tank_frame_init(tank_frame_t *f,const uint8_t *art)
{
    memset(f,0,sizeof(*f));
    f->art=art;
    f->fresh=true;
}

void tank_color_check(tank_frame_t *f)
{
    f->bars=true;
    f->full=true;
}

static bool footprint(const uint8_t *art,const sprite_t *item,int y,tank_area_t *area)
{
    int first=y-item->y,end=first+STRIP_ROWS;
    if (first>=item->height || end<=0) return false;
    if (first<0) first=0;
    if (end>item->height) end=item->height;
    const uint8_t *edges=art+item->id+2+2*item->height;
    int left=PANEL_W,right=0,top=PANEL_H,bottom=0;
    for (int row=first;row<end;row++) {
        int l=edges[2*row],r=edges[2*row+1];
        if (item->flip) {
            int tmp=l;
            l=item->width-r;
            r=item->width-tmp;
        }
        if (r>item->width) r=item->width;
        l+=item->x;
        r+=item->x;
        if (l<0) l=0;
        if (r>PANEL_W) r=PANEL_W;
        if (l>=r) continue;
        if (l<left) left=l;
        if (r>right) right=r;
        if (top==PANEL_H) top=item->y+row;
        bottom=item->y+row+1;
    }
    if (left>=right) return false;
    *area=(tank_area_t){left,top,right,bottom};
    return true;
}

unsigned tank_windows(const tank_frame_t *f,int band,tank_area_t *out)
{
    int y=band*STRIP_ROWS;
    if (f->full) {
        out[0]=(tank_area_t){0,y,PANEL_W,y+STRIP_ROWS};
        return 1;
    }
    unsigned n=0;
    for (unsigned i=0;i<f->changes;i++) {
        tank_area_t a;
        if (!footprint(f->art,&f->changed[i],y,&a)) continue;
        // A short gap costs less than setting a second address window.
        unsigned start=0;
        while (start<n && out[start].right+MERGE_GAP<a.left) start++;
        unsigned end=start;
        while (end<n && out[end].left<=a.right+MERGE_GAP) {
            const tank_area_t *b=&out[end++];
            if (b->left<a.left) a.left=b->left;
            if (b->right>a.right) a.right=b->right;
            if (b->top<a.top) a.top=b->top;
            if (b->bottom>a.bottom) a.bottom=b->bottom;
        }
        if (end<n && start+1!=end) memmove(out+start+1,out+end,(n-end)*sizeof(*out));
        out[start]=a;
        n=n-(end-start)+1;
    }
    return n;
}

static uint16_t mix(uint16_t back,const uint8_t *p)
{
    uint32_t fg=(p[0]<<8)|p[1],bg=__builtin_bswap16(back),a=(p[2]+4)>>3;
    fg=(fg|(fg<<16))&0x07e0f81f;
    bg=(bg|(bg<<16))&0x07e0f81f;
    uint32_t out=((fg*a+bg*(32-a))>>5)&0x07e0f81f;
    return __builtin_bswap16(out|(out>>16));
}

static void sprite(tank_frame_t *f,unsigned id,int x,int y,bool flip,int clip)
{
    const uint8_t *p=f->art+id;
    int width=p[0],h=p[1],w=clip<width ? clip:width;
    if (w<=0 || x+w<=0 || y+h<=0 || x>=PANEL_W || y>=PANEL_H) return;
    sprite_t item={id,x,y,w,h,flip};
    assert(f->drawn<SPRITE_MAX);
    // Keep the draw order in the comparison so overlapping alpha is handled too.
    sprite_t *last=&f->previous[f->drawn];
    if (f->drawn>=f->count) f->changed[f->changes++]=item;
    else if (id!=last->id || x!=last->x || y!=last->y || w!=last->width || flip!=last->flip) {
        f->changed[f->changes++]=*last;
        f->changed[f->changes++]=item;
    }
    *last=item;
    f->drawn++;
}

static void blit(const uint8_t *art,const sprite_t *item,uint16_t *strip,const tank_area_t *a)
{
    int x=item->x,y=item->y,w=item->width,last=y+item->height;
    if (x>=a->right || x+w<=a->left || y>=a->bottom || last<=a->top) return;
    const uint8_t *base=art+item->id;
    int width=base[0],row=y<a->top ? a->top-y:0;
    const uint8_t *p=base+((base[2+row*2]<<8)|base[3+row*2]);
    bool flip=item->flip;
    for (y+=row;y<last && y<a->bottom;y++,p++) {
        while (*p!=255) {
            int count=p[1]&127,left=x+(flip ? width-p[0]-count:p[0]);
            int stride=(p[1]&128) ? 3:2;
            p+=2;
            int first=left<a->left ? a->left-left:0,end=left+count>a->right ? a->right-left:count;
            if (left+end>x+w) end=x+w-left;
            if (end>first) {
                uint16_t *dest=strip+(y-a->top)*(a->right-a->left)+(left+first-a->left);
                if (!flip && stride==2) memcpy(dest,p+first*2,(end-first)*2);
                else for (int i=first;i<end;i++,dest++) {
                    const uint8_t *src=p+stride*(flip ? count-1-i:i);
                    if (stride==3) *dest=mix(*dest,src);
                    else memcpy(dest,src,2);
                }
            }
            p+=stride*count;
        }
    }
}

void tank_compose(const tank_frame_t *f,uint16_t *strip,const tank_area_t *a)
{
    const int pitch=a->right-a->left,rows=a->bottom-a->top;
    if (f->bars) {
        static const uint32_t bars[]={0xff0000,0x00ff00,0x0000ff,0xffffff};
        canvas_t test={pitch,rows,strip};
        for (int i=0;i<4;i++)
            rect(&test,i*PANEL_W/4-a->left,0,(i+1)*PANEL_W/4-i*PANEL_W/4,rows,bars[i]);
        return;
    }
    for (int r=0;r<rows;r++)
        memcpy(strip+r*pitch,f->art+2*((a->top+r)*PANEL_W+a->left),2*pitch);
    for (unsigned i=0;i<f->count;++i) blit(f->art,&f->previous[i],strip,a);
}

static void put(tank_frame_t *f,unsigned id,int x,int y)
{
    sprite(f,id,x,y,false,255);
}

static void center(tank_frame_t *f,unsigned id,int x,int y)
{
    put(f,id,x-f->art[id]/2,y-f->art[id+1]/2);
}

static void meter(tank_frame_t *f,int x,unsigned n,unsigned style)
{
    int width=(103*n+50)/100;
    sprite(f,gauges[n<25 ? 2:style],x,443,false,width);
    x+=115;
    if (n==100) {put(f,digits[1],x,434);x+=14;}
    if (n>=10) {put(f,digits[n/10%10],x,434);x+=14;}
    put(f,digits[n%10],x,434);
    put(f,digits[10],x+15,434);
}

static bool active(uint32_t until,uint32_t now)
{
    return until && (int32_t)(until-now)>0;
}

static int species(const char *name)
{
    for (int j=0;j<6;j++) {
        if (!strncmp(pets[j].name,name,24)) return j;
    }
    return 0;
}

static void fish(tank_frame_t *f,const tank_scene_t *s,int i)
{
    const swimmer_t *p=&s->swimmers[i];
    const aqua_fish_t *pet=&s->fish[i];
    int type=species(pet->name);
    bool fed=active(p->happy,s->now);
    float cycle=sinf(p->phase);
    int pose=cycle>0.48f ? 2:cycle< -0.48f ? 0:1;
    if ((fed && p->happy-s->now>460) || (s->now+977u*i)%6200<145) pose=3;
    unsigned id=pets[type].poses[pose];
    int x=(int)(p->x*2),y=(int)(p->y*2+cycle*(type==3 ? 4:1.4f));
    int w=f->art[id],h=f->art[id+1];
    sprite(f,id,x-w/2,y-h/2,p->facing<0 && type!=3,255);
    if (fed) center(f,ART_HEART,x+18*p->facing,y-h/2-18+(int)(p->happy-s->now)/54);
    if (active(p->glowing,s->now)) {
        center(f,ART_SPARK,x-w/3,y-h/3+(int)(cycle*5));
        center(f,ART_SPARK,x+w/4,y+h/3);
    }
}

static void life(tank_frame_t *f,const tank_scene_t *s)
{
    for (int i=0;i<8;i++) {
        int age=(s->now/17+137*i)%310;
        int x=(i%2 ? 694:71)+(i*71)%89+7*sinf(age*0.05f+i);
        if (age<282) center(f,bubbles[i%3],x,367-age);
    }
    static const unsigned spots[]={ART_SPOT0,ART_SPOT1,ART_SPOT2};
    bool scrub=s->tool==TOOL_SCRUB && s->now-s->pose_at<360;
    for (int i=0;i<ALGAE;i++) {
        point_t a=tank_spot(i);
        if (s->algae[i] && (scrub || s->algae[i]>=8)) {
            int stage=s->algae[i]>=6 ? 2:s->algae[i]>=3 ? 1:0;
            center(f,spots[stage],2*a.x,2*a.y);
        }
    }
    for (int i=0;i<PARTICLES;++i) {
        const speck_t *p=&s->specks[i];
        if (p->life<=0) continue;
        unsigned id=p->kind==3 ? bubbles[i%4] : p->kind==4 ? (i%4 ? ART_AIR0:ART_AIR1):grains[p->kind*3+i%3];
        center(f,id,p->x*2,p->y*2);
    }
    for (unsigned i=0;i<s->count;++i) fish(f,s,i);
    if (active(s->ripple_until,s->now)) center(f,ART_RING,s->ripple_x*2,62);
    if (active(s->lift_until,s->now)) {
        float t=1-(s->lift_until-s->now)/(float)LIFT_MS;
        int type=species(s->lifted_name);
        unsigned id=pets[type].poses[(int)(t*8)%3];
        int x=2*s->lifted_at.x,y=2*s->lifted_at.y;
        y-=(int)((y+60)*t*t);
        sprite(f,id,x-f->art[id]/2,y-f->art[id+1]/2,s->lifted_dir<0 && type!=3,255);
    }
    if (active(s->splash_until,s->now)) {
        unsigned elapsed=SPLASH_MS-(s->splash_until-s->now);
        center(f,splash[elapsed*5/SPLASH_MS],s->splash_x,52);
    }
}

void tank_render(tank_frame_t *f,const tank_view_t *v)
{
    f->full=f->fresh;
    f->fresh=false;
    f->changes=0;
    f->drawn=0;
    aqua_status_t status=tank_status(&v->scene);
    put(f,v->link.live ? ART_LIVE:ART_WAIT,23,6);
    put(f,digits[status.count],764,10);
    meter(f,269,status.oxygen,0);
    meter(f,595,status.clarity,1);
    life(f,&v->scene);
    for (unsigned i=f->drawn;i<f->count;++i) f->changed[f->changes++]=f->previous[i];
    f->count=f->drawn;
}
