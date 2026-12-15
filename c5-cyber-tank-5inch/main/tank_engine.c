#include "tank_engine.h"
#include "esp_random.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

enum { WATER=34, FLOOR=TANK_H-38, AIR=3, FOAM=4 };
static const point_t algae_at[ALGAE]={
    {19,73},{52,97},{29,129},{44,151},{76,170},{22,92},{38,61},{60,134},{19,159},
    {398,63},{382,89},{405,116},{379,142},{358,167},{398,145},{369,111},{391,174},{359,73},
};

point_t tank_spot(unsigned i)
{
    return algae_at[i];
}

static uint32_t random_state=0x6bee0431;
static uint32_t random_next(void)
{
    random_state^=random_state<<13;
    random_state^=random_state>>17;
    return random_state^=random_state<<5;
}

void tank_seed(aqua_transfer_t *t,const uint8_t *mac)
{
    static const char *const names[]={"EMBER KOI","NEON TETRA","GOLD FIN","MOON JELLY","PEARL KOI","REEF BLUE"};
    static const uint32_t body[]={0xffbd72,0x55dff8,0xfbc84c,0xcb8bfc,0xf1e6d1,0x78e6c7};
    static const uint32_t accents[]={0xf35b76,0x7279f7,0xf67955,0xf2cbf9,0xea5e51,0x159fac};
    if (t->db.serial || t->db.count)
        return;
    t->db.serial=((uint64_t)esp_random()+1)<<24;
    for (int i=0;i<6;++i) {
        aqua_fish_t *f=&t->db.fish[i];
        f->uid=((uint64_t)esp_random()<<32)|esp_random();
        if (!f->uid) f->uid=i+1;
        snprintf(f->name,sizeof(f->name),"%s",names[i]);
        memcpy(f->home,mac,6);
        f->species=i<4 ? i : i-4;
        f->level=1;
        f->length=32+i*5;
        f->primary=body[i];
        f->secondary=accents[i];
        f->hunger=45+i*7;
        f->trust=30+i*10;
        esp_fill_random(f->markings,sizeof(f->markings));
    }
    t->db.count=6;
    aqua_save(t);
}

void tank_sync(tank_scene_t *s,const aqua_inventory_t *db)
{
    static const point_t spawn[AQUA_MAX_FISH]={
        {88,75},{331,146},{338,72},{216,78},{135,162},{232,143},{170,103},{282,96}
    };
    // Animate ownership changes only after the inventory is committed.
    if (db->count<s->count) {
        for (unsigned j=0;j<s->count;j++) {
            unsigned i=0;
            while (i<db->count && db->fish[i].uid!=s->swimmers[j].uid) ++i;
            if (i<db->count) continue;
            s->lifted_at=(point_t){s->swimmers[j].x,s->swimmers[j].y};
            s->lifted_dir=s->swimmers[j].facing;
            memcpy(s->lifted_name,s->fish[j].name,sizeof(s->lifted_name));
            s->lift_until=s->now+LIFT_MS;
            tank_ripple(s,s->lifted_at.x,6);
            break;
        }
    }
    swimmer_t sorted[AQUA_MAX_FISH]={0};
    for (int i=0;i<db->count;++i) {
        const aqua_fish_t *f=&db->fish[i];
        bool found=false;
        for (unsigned j=0;j<s->count;++j) {
            if (s->swimmers[j].uid==f->uid) {sorted[i]=s->swimmers[j];found=true;break;}
        }
        if (!found) {
            int x=s->started ? TANK_W/2:spawn[i].x,y=s->started ? WATER+15:spawn[i].y;
            int dir=i==1 || i==2 || i==5 ? -1:1;
            sorted[i]=(swimmer_t){.uid=f->uid,.x=x,.y=y,.vx=dir*0.46f,.facing=dir,.phase=i};
            if (s->started) {
                sorted[i].vy=1.9f;
                s->splash_x=TANK_W;
                s->splash_until=s->now+SPLASH_MS;
                s->lift_until=0;
            }
        }
        s->fish[i]=*f;
    }
    s->started=true;
    s->count=db->count;
    memcpy(s->swimmers,sorted,sizeof(sorted));
}

void tank_ripple(tank_scene_t *s,int x,float force)
{
    s->ripple_x=x;
    s->ripple_until=s->now+300+(uint32_t)(force*45);
}

static void sprinkle(tank_scene_t *s,int n,unsigned kind,int x,int y)
{
    // Keep the lower particle slots available for food while bubbles are rising.
    for (int i=40;i<PARTICLES && n>0;++i) {
        speck_t *p=&s->specks[i];
        if (p->life>0) continue;
        float drift=((int)(random_next()%101)-50)*0.021f;
        bool bubble=kind==AIR;
        *p=(speck_t){.x=x+drift*(bubble ? 15:6),.y=y,.vx=drift*(bubble ? 0.55f:0.26f),
            .vy=bubble ? -1.15f-s->air_force*0.027f-(random_next()%90)*0.01f:0,
            .life=bubble ? 200:14,.kind=kind};
        --n;
    }
}

static void drop_food(tank_scene_t *s,unsigned kind,int n)
{
    // Under a sustained pour, recycle the deepest pellets before dropping a fresh one.
    for (int k=0;k<n;k++) {
        int index=-1;
        for (int i=0;i<PARTICLES;i++) {
            const speck_t *a=s->specks+i;
            if (a->life<=0) {index=i;break;}
            if (a->kind<=2 && (index<0 || a->y>s->specks[index].y)) index=i;
        }
        if (index<0) break;
        float drift=((int)(random_next()%101)-50)*0.014f;
        if (n>1) drift=drift*0.6f+0.72f*(2*k-n+1)/(n-1);
        s->specks[index]=(speck_t){.x=TANK_W*0.5f,.y=-3-6*k,.vx=drift,
                        .vy=1.5f+(random_next()%60)*0.01f,.life=330,.kind=kind};
    }
}

int tank_aim(uint16_t x)
{
    return 30+aqua_clamp(x,0,1024)*(TANK_W-60)/1024;
}

void tank_action(tank_scene_t *s,aqua_type_t type,const aqua_action_t *a)
{
    if (type==TOSS && a->kind<=2 && a->amount) {
        drop_food(s,a->kind,aqua_clamp(a->amount,1,12));
    } else if (type==BUBBLE) {
        s->air_force=aqua_clamp(a->amount,0,40);
        s->air_left=aqua_clamp(s->air_left+s->air_force,0,64);
        s->pump_until=s->now+1450;
    }
}

static void wipe(tank_scene_t *s,point_t at)
{
    bool foam=false;
    for (int i=0;i<ALGAE;++i) {
        int dx=at.x-algae_at[i].x,dy=at.y-algae_at[i].y;
        if (!s->algae[i] || dx*dx+dy*dy>=31*31) continue;
        --s->algae[i];
        foam=true;
    }
    sprinkle(s,foam ? 3:1,FOAM,at.x,at.y);
}

void tank_pose(tank_scene_t *s,const aqua_pose_t *p,uint32_t now)
{
    if (p->tool>=TOOL_COUNT) return;
    bool same=s->tool==p->tool && now-s->pose_at<240;
    bool working=same && s->active;
    s->pose_at=now;
    s->tool=p->tool;
    s->active=p->active;
    s->marker.x=s->tool==TOOL_FEED ? TANK_W/2 : s->tool==TOOL_SCRUB ? 20+aqua_clamp(p->x,0,1024)*(TANK_W-40)/1024 : tank_aim(p->x);
    s->marker.y=WATER+aqua_clamp(p->y,0,1024)*(FLOOR-WATER-12)/1024;
    if (s->tool==TOOL_FISH && s->active) {
        if (!working || (int32_t)(s->ripple_until-now)<100) tank_ripple(s,s->marker.x,4);
    }
    if (s->tool!=TOOL_SCRUB || !s->active || !same) {
        s->wipe_anchor=s->marker;
        return;
    }
    // Sample the path by distance. Repeated stationary packets leave the glass unchanged.
    int dx=s->marker.x-s->wipe_anchor.x,dy=s->marker.y-s->wipe_anchor.y;
    int d=dx*dx+dy*dy;
    if (d<9*9) return;
    int steps=(int)sqrtf((float)d)/9;
    for (int k=1;k<=steps;k++) {
        point_t pos={s->wipe_anchor.x+dx*k/steps,s->wipe_anchor.y+dy*k/steps};
        wipe(s,pos);
    }
    s->wipe_anchor=s->marker;
}

uint64_t tank_nearest(const tank_scene_t *s,uint16_t aim)
{
    int x=tank_aim(aim);
    uint64_t result=0;
    float best=1000000;
    for (unsigned i=0;i<s->count;++i) {
        const swimmer_t *f=&s->swimmers[i];
        float dx=f->x-x,dy=f->y-WATER,d=dx*dx+dy*dy;
        if (fabsf(dx)<=86 && d<best) {best=d;result=f->uid;}
    }
    return result;
}

static void swim(tank_scene_t *s,aqua_inventory_t *db,unsigned index)
{
    swimmer_t *p=&s->swimmers[index];
    aqua_fish_t *f=&db->fish[index];
    int closest=-1;
    float nearest=1e6f,fx=0,fy=0;
    float t=s->now*0.001f;
    static const int home_x[AQUA_MAX_FISH]={87,336,339,211,106,222,152,283};
    static const int home_y[AQUA_MAX_FISH]={74,149,73,91,157,164,117,112};
    bool chewing=p->happy && (int32_t)(p->happy-s->now)>395;
    bool returning=s->scatter_until && (int32_t)(s->scatter_until-s->now)>0;
    if (s->feeding) {
        for (int i=0;i<PARTICLES;++i) {
            const speck_t *a=&s->specks[i];
            if (a->life<=0 || a->kind>2) continue;
            float dx=a->x-p->x,dy=fmaxf(WATER,a->y)-p->y;
            float d=dx*dx+dy*dy;
            if (d<nearest) {nearest=d;closest=i;}
        }
    }
    if (closest>=0) {
        speck_t *a=&s->specks[closest];
        float dx=a->x-p->x;
        if (fabsf(dx)>14) p->facing=dx>0 ? 1:-1;
        float reach=f->species==3 ? 0.0f:22.0f*p->facing;
        if (!chewing && a->y>=WATER && fabsf(dx-reach)<19 && fabsf(a->y-p->y)<22) {
            p->happy=s->now+630;
            f->xp=aqua_clamp(f->xp+(a->kind==1 ? 2:1),0,UINT16_MAX);
            f->hunger=f->hunger>7 ? f->hunger-7:0;
            if (f->trust<100) ++f->trust;
            if (f->xp/5+1>f->level && f->level<20) {
                ++f->level;
                if (f->length<64) ++f->length;
            }
            if (a->kind==2) p->glowing=s->now+15000;
            a->life=0;
            s->dirty=true;
            chewing=true;
            sprinkle(s,2,FOAM,p->x+reach,p->y-8);
        }
        // Leave a gap after a bite so another swimmer can reach the same stream.
        float aim_x=chewing ? -46*p->facing:dx-reach;
        float aim_y=chewing ? 33:fmaxf(WATER+8,a->y)-p->y;
        fx=0.29f*(fmaxf(-5,fminf(5,aim_x*0.105f))-p->vx);
        fy=0.26f*(fmaxf(-4,fminf(4,aim_y*0.105f))-p->vy);
    } else {
        float x=home_x[index]+55*sinf(0.35f*t+index*2.53f);
        float y=home_y[index]+21*sinf(0.65f*t+index*2.3f)+9*sinf(0.31f*t+index*0.83f);
        if (s->oxygen<20) y-=18;
        if (returning) {
            x=home_x[index];
            y=home_y[index];
        }
        float pace=returning ? 0.036f:0.017f;
        float speed=returning ? 3.2f:f->species==3 ? 0.48f:0.93f;
        fx=0.135f*(fmaxf(-speed,fminf(speed,(x-p->x)*pace))-p->vx);
        fy=0.13f*(fmaxf(-speed,fminf(speed,(y-p->y)*pace))-p->vy);
        if (fabsf(p->vx)>0.16f) p->facing=p->vx>0 ? 1:-1;
    }
    for (unsigned j=0;j<s->count;++j) {
        if (j==index) continue;
        const swimmer_t *other=&s->swimmers[j];
        float dx=p->x-other->x,dy=p->y-other->y;
        float d=closest<0 ? dx*dx/8100+dy*dy/3600:dx*dx/4489+dy*dy/2209;
        if (d<1) {
            float k=(1-d)*(closest<0 ? 0.019f:0.105f);
            fx+=dx*k*0.5f;
            fy+=(fabsf(dy)<1 ? (index<j ? -2:2):dy)*k;
        }
    }
    bool pumping=(int32_t)(s->pump_until-s->now)>0;
    if (pumping && fabsf(p->x-TANK_W/2)<59 && p->y>114) {
        fy-=0.019f*(p->y-114);
        fx+=p->x<TANK_W/2 ? -0.13f:0.13f;
    }
    p->vx=(p->vx+fx)*0.975f;
    p->vy=(p->vy+fy)*0.954f;
    float limit=closest>=0 ? 4.7f:returning ? 3.2f:pumping ? 2.1f:1.04f;
    if ((int32_t)(p->glowing-s->now)>0) limit*=1.4f;
    p->vx=fmaxf(-limit,fminf(limit,p->vx));
    p->vy=fmaxf(-limit,fminf(limit,p->vy));
    p->x+=p->vx;
    p->y+=p->vy;
    if (p->x<40 || p->x>TANK_W-40) {p->x=p->x<40 ? 40:TANK_W-40;p->vx*= -0.5f;}
    if (p->y<WATER+15 || p->y>FLOOR-28) {p->y=p->y<WATER+15 ? WATER+15:FLOOR-28;p->vy*= -0.4f;}
    p->phase+=(closest>=0 ? 0.25f:0.125f)+0.065f*fabsf(p->vx);
    s->fish[index]=*f;
}

static unsigned growth(const tank_scene_t *s)
{
    unsigned total=0;
    for (int i=0;i<ALGAE;i++) total+=s->algae[i];
    return total;
}

static void water_quality(tank_scene_t *s,uint32_t now)
{
    enum { POINT_MS=360000, MAX_GROWTH=ALGAE*12 };
    if (!s->clock_started) {
        s->clock_started=true;
        s->water_at=now;
    }
    unsigned points=(now-s->water_at)/POINT_MS;
    if (!points) return;
    s->water_at+=points*POINT_MS;
    s->oxygen=fmaxf(12,s->oxygen-points);
    unsigned total=growth(s);
    unsigned dirty=aqua_clamp(total*100/MAX_GROWTH+points,0,100);
    // Convert percentage points back to the smallest matching whole number of algae units.
    unsigned goal=(dirty*MAX_GROWTH+99)/100;
    while (total<goal) {
        unsigned j=s->growth_index++%ALGAE;
        if (s->algae[j]<12) {s->algae[j]++;++total;}
    }
}

void tank_step(tank_scene_t *s,aqua_inventory_t *db,uint32_t now)
{
    s->now=now;
    water_quality(s,now);
    bool feeding=false;
    if (s->air_left) {
        unsigned n=s->air_left>36 ? 2:1;
        if (n>s->air_left) n=s->air_left;
        sprinkle(s,n,AIR,TANK_W/2,FLOOR-8);
        s->air_left-=n;
        s->oxygen=fminf(100,s->oxygen+n*0.44f);
    }
    for (int i=0;i<PARTICLES;++i) {
        speck_t *p=&s->specks[i];
        if (p->life<=0) continue;
        --p->life;
        p->x+=p->vx;
        if (p->kind==AIR) {
            p->x+=sinf(p->life*0.18f+i)*0.5f;
            p->vy=fmaxf(-3.9f,p->vy-0.018f);
            p->y+=p->vy;
            if (p->y<WATER) {tank_ripple(s,p->x,1.8f);p->life=0;}
        } else if (p->kind==FOAM) {
            p->y-=0.65f;
        } else if (p->y<WATER) {
            p->vy+=0.43f;
            p->y+=p->vy;
            if (p->y>=WATER) {
                p->y=WATER;
                p->vy*=0.12f;
                p->vx*=1.65f;
                // Let the crest open before the next impact renews the ripple.
                if (!s->splash_until || (int32_t)(s->splash_until-now)<=SPLASH_MS-210) {
                    s->splash_x=(int)(p->x*2+0.5f);
                    s->splash_until=now+SPLASH_MS;
                }
            }
        } else {
            float sink=p->kind==1 ? 0.11f : p->kind==2 ? 0.065f : 0.018f;
            p->vy=fminf(p->vy+sink,p->kind==1 ? 1.9f : 1.05f);
            p->y=fmaxf(WATER,p->y+p->vy);
            p->vx*=0.98f;
            if (p->y>=FLOOR) p->life=0;
        }
        if (p->life>0 && p->kind<=2) feeding=true;
    }
    if (feeding) s->scatter_until=0;
    else if (s->feeding) s->scatter_until=now+1600;
    s->feeding=feeding;
    for (unsigned i=0;i<s->count;++i)
        swim(s,db,i);
    if (now-s->pose_at>360) s->active=false;
}

aqua_status_t tank_status(const tank_scene_t *s)
{
    return (aqua_status_t){.oxygen=s->oxygen,.clarity=100-growth(s)*100/(ALGAE*12),.count=s->count};
}
